#include "internal.h"
#include "manager.h"
#include "arch/x86/mm/heap/binding.h"
#include "kernel/process/vma.h"
#include "lib/memory/copy.h"

// Intel SDM Vol. 3A §4.5: PML4[0]->PDPT[1] is at byte offset 513 * 8 inside slot->Lease.
#define X86_MMAP_PDPT1_BYTE_OFFSET (513ULL * 8ULL)
#define X86_MMAP_PD_SLOTS          512U

typedef struct {
    KERNEL_VMA_TABLE       Table;
    KERNEL_PHYSICAL_LEASE  PdLease;
    KERNEL_PHYSICAL_LEASE  PtLeases[X86_MMAP_PD_SLOTS];
    uint16_t               PtRefCount[X86_MMAP_PD_SLOTS];
} X86_MMAP_STATE;

// ====== mmap_leaf_pte_private ======

// Intel SDM Vol. 3A §4.5 (Table 4-19): P=bit0, R/W=bit1, U/S=bit2, XD=bit63.
static BOOT_U64 mmap_leaf_pte_private(BOOT_U64 phys_addr, uint32_t prot) {
    if (prot == KERNEL_VMA_PROT_NONE) {
        return 0ULL;
    }
    BOOT_U64 flags = PTE_PRESENT | PTE_USER;
    if ((prot & KERNEL_VMA_PROT_WRITE) != 0U) {
        flags |= PTE_WRITE;
    }
    if ((prot & KERNEL_VMA_PROT_EXEC) == 0U) {
        flags |= PTE_NX;
    }
    return (phys_addr & PTE_ADDRESS) | flags;
}

// ====== mmap_flush_user_tlb_private ======

// Intel SDM Vol. 3A §4.10.4.1: clearing CR3.NOFLUSH (bit 63) flushes X86_PCID_USER on return.
static void mmap_flush_user_tlb_private(X86_PROCESS_CPU *cpu) {
    if (cpu
        && x86_user_pcid_enabled()
    ) {
        cpu->UserRoot &= ~X86_CR3_NOFLUSH;
    }
}

// ====== mmap_unmap_pages_private ======

static void mmap_unmap_pages_private(
    X86_MMAP_STATE *state,
    uint64_t start,
    uint64_t pages
) {
    BOOT_U64 zero = 0ULL;
    for (uint64_t p = 0ULL; p < pages; ++p) {
        uint64_t rel = (start + p * PAGE_BYTES) - KERNEL_VMA_BASE;
        uint32_t pd_idx = (uint32_t)(rel >> 21);
        uint32_t pt_idx = (uint32_t)((rel >> 12) & 511ULL);
        if (pd_idx >= X86_MMAP_PD_SLOTS
            || state->PtLeases[pd_idx].Id == 0ULL
        ) {
            continue;
        }
        (void)x86_page_window_write_lease(
            process_rt.Window,
            &state->PtLeases[pd_idx],
            (BOOT_U64)pt_idx * 8ULL,
            &zero,
            sizeof(zero)
        );
        if (state->PtRefCount[pd_idx] > 0U) {
            --state->PtRefCount[pd_idx];
        }
        if (state->PtRefCount[pd_idx] == 0U) {
            (void)x86_page_window_write_lease(
                process_rt.Window,
                &state->PdLease,
                (BOOT_U64)pd_idx * 8ULL,
                &zero,
                sizeof(zero)
            );
            (void)x86_page_window_free_lease(process_rt.Window, &state->PtLeases[pd_idx]);
            state->PtLeases[pd_idx] = (KERNEL_PHYSICAL_LEASE){0};
        }
    }
}

// ====== mmap_ensure_state_private ======

static X86_MMAP_STATE *mmap_ensure_state_private(X86_PROCESS_SLOT *slot, KERNEL_HEAP *heap) {
    if (slot->MmapState) {
        return (X86_MMAP_STATE *)slot->MmapState;
    }
    X86_MMAP_STATE *state = (X86_MMAP_STATE *)kernel_heap_alloc(heap, sizeof(X86_MMAP_STATE), 8ULL);
    if (!state) {
        return NULL;
    }
    os_mem_zero(state, sizeof(X86_MMAP_STATE));
    kernel_vma_init(&state->Table);

    BOOT_U64 saved_if = ks_irq_save();
    if (!x86_page_window_allocate_lease(process_rt.Window, 1ULL, &state->PdLease)) {
        ks_irq_restore(saved_if);
        (void)kernel_heap_free(heap, state);
        return NULL;
    }
    BOOT_U64 pdpt_entry = state->PdLease.Base | PTE_PRESENT | PTE_WRITE | PTE_USER;
    if (!x86_page_window_write_lease(
        process_rt.Window,
        &slot->Lease,
        X86_MMAP_PDPT1_BYTE_OFFSET,
        &pdpt_entry,
        sizeof(pdpt_entry)
    )) {
        (void)x86_page_window_free_lease(process_rt.Window, &state->PdLease);
        ks_irq_restore(saved_if);
        (void)kernel_heap_free(heap, state);
        return NULL;
    }
    ks_irq_restore(saved_if);

    slot->MmapState = state;
    return state;
}

// ====== x86_process_sys_mmap ======

BOOT_U64 x86_process_sys_mmap(X86_PROCESS_CPU *cpu, BOOT_U64 hint, BOOT_U64 length, BOOT_U64 prot_flags) {
    if (!cpu
        || !cpu->Pid
        || !process_rt.Opened
    ) {
        return RESULT_UNKNOWN;
    }
    X86_PROCESS_SLOT *slot = x86_process_slot_for_pid(cpu->Pid);
    if (slot
        && slot->SharedAddressSpace
        && slot->OwnerPid
    ) {
        slot = x86_process_slot_for_pid(slot->OwnerPid);
    }
    KERNEL_HEAP *heap = kernel_heap();
    if (!slot
        || !heap
    ) {
        return RESULT_UNKNOWN;
    }

    uint32_t prot = (uint32_t)(prot_flags & 0xFFFFFFFFULL);
    uint32_t flags = (uint32_t)(prot_flags >> 32);
    if (!kernel_vma_prot_valid(prot)) {
        return RESULT_RANGE;
    }

    X86_MMAP_STATE *state = mmap_ensure_state_private(slot, heap);
    if (!state) {
        return RESULT_QUOTA;
    }

    uint64_t addr = 0ULL;
    uint32_t vma_idx = 0U;
    if (!kernel_vma_reserve(&state->Table, heap, hint, length, prot, flags, &addr, &vma_idx)) {
        return RESULT_RANGE;
    }

    uint64_t pages = state->Table.Regions[vma_idx].Pages;
    KERNEL_PHYSICAL_LEASE backing = {0};
    BOOT_U64 saved_if = ks_irq_save();
    if (!x86_page_window_allocate_lease(process_rt.Window, pages, &backing)) {
        ks_irq_restore(saved_if);
        (void)kernel_vma_remove(&state->Table, vma_idx, NULL);
        return RESULT_QUOTA;
    }

    BOOT_U64 branch = PTE_PRESENT | PTE_WRITE | PTE_USER;
    uint64_t mapped = 0ULL;
    for (uint64_t p = 0ULL; p < pages; ++p) {
        uint64_t rel = (addr + p * PAGE_BYTES) - KERNEL_VMA_BASE;
        uint32_t pd_idx = (uint32_t)(rel >> 21);
        uint32_t pt_idx = (uint32_t)((rel >> 12) & 511ULL);
        if (pd_idx >= X86_MMAP_PD_SLOTS) {
            goto fail_map;
        }
        if (state->PtLeases[pd_idx].Id == 0ULL) {
            if (!x86_page_window_allocate_lease(process_rt.Window, 1ULL, &state->PtLeases[pd_idx])) {
                goto fail_map;
            }
            BOOT_U64 pde = state->PtLeases[pd_idx].Base | branch;
            if (!x86_page_window_write_lease(
                process_rt.Window,
                &state->PdLease,
                (BOOT_U64)pd_idx * 8ULL,
                &pde,
                sizeof(pde)
            )) {
                (void)x86_page_window_free_lease(process_rt.Window, &state->PtLeases[pd_idx]);
                state->PtLeases[pd_idx] = (KERNEL_PHYSICAL_LEASE){0};
                goto fail_map;
            }
        }
        BOOT_U64 pte = mmap_leaf_pte_private(backing.Base + p * PAGE_BYTES, prot);
        if (!x86_page_window_write_lease(
            process_rt.Window,
            &state->PtLeases[pd_idx],
            (BOOT_U64)pt_idx * 8ULL,
            &pte,
            sizeof(pte)
        )) {
            goto fail_map;
        }
        ++state->PtRefCount[pd_idx];
        ++mapped;
    }
    ks_irq_restore(saved_if);

    state->Table.Regions[vma_idx].BackingId = backing.Id;
    state->Table.Regions[vma_idx].BackingBase = backing.Base;
    state->Table.Regions[vma_idx].BackingOwner = backing.Owner;
    mmap_flush_user_tlb_private(cpu);
    return addr;

fail_map:
    mmap_unmap_pages_private(state, addr, mapped);
    (void)x86_page_window_free_lease(process_rt.Window, &backing);
    ks_irq_restore(saved_if);
    (void)kernel_vma_remove(&state->Table, vma_idx, NULL);
    return RESULT_QUOTA;
}

// ====== x86_process_sys_mprotect ======

BOOT_U64 x86_process_sys_mprotect(X86_PROCESS_CPU *cpu, BOOT_U64 addr, BOOT_U64 length, BOOT_U64 prot_val) {
    if (!cpu
        || !cpu->Pid
        || !process_rt.Opened
    ) {
        return RESULT_UNKNOWN;
    }
    X86_PROCESS_SLOT *slot = x86_process_slot_for_pid(cpu->Pid);
    if (slot
        && slot->SharedAddressSpace
        && slot->OwnerPid
    ) {
        slot = x86_process_slot_for_pid(slot->OwnerPid);
    }
    if (!slot
        || !slot->MmapState
    ) {
        return RESULT_RANGE;
    }
    if (prot_val > KERNEL_VMA_PROT_MASK
        || !kernel_vma_prot_valid((uint32_t)prot_val)
    ) {
        return RESULT_RANGE;
    }

    X86_MMAP_STATE *state = (X86_MMAP_STATE *)slot->MmapState;
    uint32_t vma_idx = 0U;
    if (!kernel_vma_set_prot(&state->Table, addr, length, (uint32_t)prot_val, &vma_idx)) {
        return RESULT_RANGE;
    }

    const KERNEL_VMA_REGION *region = &state->Table.Regions[vma_idx];
    BOOT_U64 saved_if = ks_irq_save();
    for (uint64_t p = 0ULL; p < region->Pages; ++p) {
        uint64_t rel = (region->Start + p * PAGE_BYTES) - KERNEL_VMA_BASE;
        uint32_t pd_idx = (uint32_t)(rel >> 21);
        uint32_t pt_idx = (uint32_t)((rel >> 12) & 511ULL);
        if (pd_idx >= X86_MMAP_PD_SLOTS
            || state->PtLeases[pd_idx].Id == 0ULL
        ) {
            continue;
        }
        BOOT_U64 pte = mmap_leaf_pte_private(region->BackingBase + p * PAGE_BYTES, (uint32_t)prot_val);
        (void)x86_page_window_write_lease(
            process_rt.Window,
            &state->PtLeases[pd_idx],
            (BOOT_U64)pt_idx * 8ULL,
            &pte,
            sizeof(pte)
        );
    }
    ks_irq_restore(saved_if);
    mmap_flush_user_tlb_private(cpu);
    return 0ULL;
}

// ====== x86_process_sys_munmap ======

BOOT_U64 x86_process_sys_munmap(X86_PROCESS_CPU *cpu, BOOT_U64 addr, BOOT_U64 length) {
    if (!cpu
        || !cpu->Pid
        || !process_rt.Opened
    ) {
        return RESULT_UNKNOWN;
    }
    X86_PROCESS_SLOT *slot = x86_process_slot_for_pid(cpu->Pid);
    if (slot
        && slot->SharedAddressSpace
        && slot->OwnerPid
    ) {
        slot = x86_process_slot_for_pid(slot->OwnerPid);
    }
    if (!slot
        || !slot->MmapState
    ) {
        return RESULT_RANGE;
    }

    X86_MMAP_STATE *state = (X86_MMAP_STATE *)slot->MmapState;
    uint32_t vma_idx = 0U;
    if (!kernel_vma_find_exact(&state->Table, addr, length, &vma_idx)) {
        return RESULT_RANGE;
    }

    KERNEL_VMA_REGION removed = {0};
    if (!kernel_vma_remove(&state->Table, vma_idx, &removed)) {
        return RESULT_RANGE;
    }

    KERNEL_PHYSICAL_LEASE backing = {
        .Id    = removed.BackingId,
        .Base  = removed.BackingBase,
        .Pages = removed.Pages,
        .Owner = removed.BackingOwner,
    };
    BOOT_U64 saved_if = ks_irq_save();
    mmap_unmap_pages_private(state, removed.Start, removed.Pages);
    if (backing.Id != 0ULL) {
        (void)x86_page_window_free_lease(process_rt.Window, &backing);
    }
    ks_irq_restore(saved_if);
    mmap_flush_user_tlb_private(cpu);
    return 0ULL;
}

// ====== x86_process_mmap_release ======

void x86_process_mmap_release(X86_PROCESS_SLOT *slot) {
    if (!slot
        || !slot->MmapState
    ) {
        return;
    }
    X86_MMAP_STATE *state = (X86_MMAP_STATE *)slot->MmapState;
    slot->MmapState = NULL;

    BOOT_U64 saved_if = ks_irq_save();
    for (uint32_t i = 0U; i < state->Table.Count; ++i) {
        const KERNEL_VMA_REGION *r = &state->Table.Regions[i];
        if (r->BackingId != 0ULL) {
            KERNEL_PHYSICAL_LEASE backing = {
                .Id    = r->BackingId,
                .Base  = r->BackingBase,
                .Pages = r->Pages,
                .Owner = r->BackingOwner,
            };
            (void)x86_page_window_free_lease(process_rt.Window, &backing);
        }
    }
    for (uint32_t pd_idx = 0U; pd_idx < X86_MMAP_PD_SLOTS; ++pd_idx) {
        if (state->PtLeases[pd_idx].Id != 0ULL) {
            (void)x86_page_window_free_lease(process_rt.Window, &state->PtLeases[pd_idx]);
        }
    }
    if (state->PdLease.Id != 0ULL) {
        (void)x86_page_window_free_lease(process_rt.Window, &state->PdLease);
    }
    ks_irq_restore(saved_if);

    KERNEL_HEAP *heap = kernel_heap();
    kernel_vma_destroy(&state->Table, heap);
    if (heap) {
        (void)kernel_heap_free(heap, state);
    }
}
