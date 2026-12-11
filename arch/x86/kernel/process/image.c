#include "internal.h"
#include "arch/x86/mm/heap/binding.h"
#include "kernel/mm/physical/holdings.h"
#include "kernel/security/random.h"

// Intel SDM Vol. 3A Â§4.5 (4-level paging): dedicated supervisor PML4 slot for per-process guarded kstacks.
// Stride = 8 pages: page 0 lower guard (P=0), pages 1..4 stack (16 KiB, RW+NX, U/S=0), pages 5..7 upper guard (P=0).
// 64 slots per PT x 16 PTs = 1024 concurrent guarded process/thread kernel stacks.
#define KSTACK_STRIDE_PAGES  8U
#define KSTACK_SLOTS_PER_PT  64U
#define KSTACK_MAX_PTS       16U
#define KSTACK_MAX_SLOTS     (KSTACK_MAX_PTS * KSTACK_SLOTS_PER_PT)

typedef struct {
    volatile long           Lock;
    BOOT_U32                Ready;
    KERNEL_HOLDING          Holding;
    BOOT_U64                HeldPages;
    KERNEL_PHYSICAL_LEASE   RootTables;
    KERNEL_PHYSICAL_LEASE   PtLeases[KSTACK_MAX_PTS];
    BOOT_U32                PtPresent[KSTACK_MAX_PTS];
    BOOT_U64                UsedBitmap[KSTACK_MAX_PTS];
} X86_KSTACK_POOL;

static X86_KSTACK_POOL kstack_pool;

// ====== kstack_pool_lock_private ======

static BOOT_U64 kstack_pool_lock_private(void)
{
    BOOT_U64 saved_if = ks_irq_save();
    while (_InterlockedCompareExchange(&kstack_pool.Lock, 1L, 0L) != 0L) {
        _mm_pause();
    }
    return saved_if;
}

// ====== kstack_pool_unlock_private ======

static void kstack_pool_unlock_private(BOOT_U64 saved_if)
{
    _InterlockedExchange(&kstack_pool.Lock, 0L);
    ks_irq_restore(saved_if);
}

// ====== kstack_holdings_add_private ======

static int kstack_holdings_add_private(int64_t delta_pages)
{
    if (delta_pages < 0
        && (BOOT_U64)(-delta_pages) > kstack_pool.HeldPages
    ) {
        return 0;
    }
    BOOT_U64 next = delta_pages >= 0
        ? (kstack_pool.HeldPages + (BOOT_U64)delta_pages)
        : (kstack_pool.HeldPages - (BOOT_U64)(-delta_pages));
    if (!kernel_holdings_update(&kstack_pool.Holding, next)) {
        return 0;
    }
    kstack_pool.HeldPages = next;
    return 1;
}

// ====== kstack_ensure_pt_private ======

// Intel SDM Vol. 3A Â§4.5: allocate PDPT+PD once and PT[pt_idx] on demand under kstack_pool.Lock (IF=0).
static int kstack_ensure_pt_private(BOOT_U32 pt_idx)
{
    if (pt_idx >= KSTACK_MAX_PTS
        || !process_rt.Window
    ) {
        return 0;
    }
    if (!kstack_pool.Ready) {
        volatile BOOT_U64 *root = x86_window_entries(0);
        if (!root
            || root[X86_LAYOUT_KSTACK_SLOT] != 0ULL
        ) {
            return 0;
        }
        if (!kernel_holdings_register(&kstack_pool.Holding, 0ULL)) {
            return 0;
        }
        KERNEL_PHYSICAL_LEASE root_tables = {0};
        if (!x86_page_window_allocate_lease(process_rt.Window, 2U, &root_tables)) {
            (void)kernel_holdings_unregister(&kstack_pool.Holding);
            return 0;
        }
        if (!kstack_holdings_add_private(2)) {
            (void)x86_page_window_free_lease(process_rt.Window, &root_tables);
            (void)kernel_holdings_unregister(&kstack_pool.Holding);
            return 0;
        }
        BOOT_U64 zero_page[512];
        for (BOOT_U32 i = 0U; i < 512U; ++i) {
            zero_page[i] = 0ULL;
        }
        if (!x86_page_window_write_lease(process_rt.Window, &root_tables, PAGE_BYTES, zero_page, sizeof(zero_page))) {
            (void)kstack_holdings_add_private(-2);
            (void)x86_page_window_free_lease(process_rt.Window, &root_tables);
            (void)kernel_holdings_unregister(&kstack_pool.Holding);
            return 0;
        }
        zero_page[0] = (root_tables.Base + PAGE_BYTES) | PTE_PRESENT | PTE_WRITE;
        if (!x86_page_window_write_lease(process_rt.Window, &root_tables, 0ULL, zero_page, sizeof(zero_page))) {
            (void)kstack_holdings_add_private(-2);
            (void)x86_page_window_free_lease(process_rt.Window, &root_tables);
            (void)kernel_holdings_unregister(&kstack_pool.Holding);
            return 0;
        }
        root[X86_LAYOUT_KSTACK_SLOT] = root_tables.Base | PTE_PRESENT | PTE_WRITE;
        kstack_pool.RootTables = root_tables;
        kstack_pool.Ready = 1U;
    }
    if (kstack_pool.PtPresent[pt_idx]) {
        return 1;
    }
    KERNEL_PHYSICAL_LEASE pt_lease = {0};
    if (!x86_page_window_allocate_lease(process_rt.Window, 1U, &pt_lease)) {
        return 0;
    }
    if (!kstack_holdings_add_private(1)) {
        (void)x86_page_window_free_lease(process_rt.Window, &pt_lease);
        return 0;
    }
    BOOT_U64 zero_page[512];
    for (BOOT_U32 i = 0U; i < 512U; ++i) {
        zero_page[i] = 0ULL;
    }
    if (!x86_page_window_write_lease(process_rt.Window, &pt_lease, 0ULL, zero_page, sizeof(zero_page))) {
        (void)kstack_holdings_add_private(-1);
        (void)x86_page_window_free_lease(process_rt.Window, &pt_lease);
        return 0;
    }
    volatile BOOT_U64 *pd = (volatile BOOT_U64 *)(uintptr_t)X86_LAYOUT_RECURSIVE_VIEW(
        X86_BOOT_RECURSIVE_SLOT, X86_BOOT_RECURSIVE_SLOT, X86_LAYOUT_KSTACK_SLOT, 0U);
    pd[pt_idx] = pt_lease.Base | PTE_PRESENT | PTE_WRITE;
    // Intel SDM Vol. 3A Â§4.10.4.1: reload CR3 once when linking a brand-new PT so recursive views see it.
    __writecr3(__readcr3());
    kstack_pool.PtLeases[pt_idx] = pt_lease;
    kstack_pool.PtPresent[pt_idx] = 1U;
    return 1;
}

// ====== kstack_alloc_private ======

static int kstack_alloc_private(KERNEL_PHYSICAL_LEASE *lease_out, BOOT_U32 *slot_out, BOOT_U64 *base_out)
{
    if (!lease_out
        || !slot_out
        || !base_out
        || !process_rt.Window
    ) {
        return 0;
    }
    BOOT_U64 saved_if = kstack_pool_lock_private();
    BOOT_U32 chosen_pt = KSTACK_MAX_PTS;
    BOOT_U32 chosen_bit = KSTACK_SLOTS_PER_PT;
    for (BOOT_U32 pt = 0U; pt < KSTACK_MAX_PTS; ++pt) {
        if (~kstack_pool.UsedBitmap[pt] != 0ULL) {
            for (BOOT_U32 bit = 0U; bit < KSTACK_SLOTS_PER_PT; ++bit) {
                if ((kstack_pool.UsedBitmap[pt] & (1ULL << bit)) == 0ULL) {
                    chosen_pt = pt;
                    chosen_bit = bit;
                    break;
                }
            }
            break;
        }
    }
    if (chosen_pt >= KSTACK_MAX_PTS
        || !kstack_ensure_pt_private(chosen_pt)
    ) {
        kstack_pool_unlock_private(saved_if);
        return 0;
    }
    KERNEL_PHYSICAL_LEASE stack_lease = {0};
    if (!x86_page_window_allocate_lease(process_rt.Window, X86_PROCESS_KSTACK_PAGES, &stack_lease)) {
        kstack_pool_unlock_private(saved_if);
        return 0;
    }
    if (!kstack_holdings_add_private((int64_t)X86_PROCESS_KSTACK_PAGES)) {
        (void)x86_page_window_free_lease(process_rt.Window, &stack_lease);
        kstack_pool_unlock_private(saved_if);
        return 0;
    }
    BOOT_U32 slot_idx = chosen_pt * KSTACK_SLOTS_PER_PT + chosen_bit;
    BOOT_U32 first = chosen_bit * KSTACK_STRIDE_PAGES;
    volatile BOOT_U64 *pt = (volatile BOOT_U64 *)(uintptr_t)X86_LAYOUT_RECURSIVE_VIEW(
        X86_BOOT_RECURSIVE_SLOT, X86_LAYOUT_KSTACK_SLOT, 0U, chosen_pt);
    // Page 0: lower guard (P=0). Pages 1..4: 16 KiB supervisor RW+NX. Pages 5..7: upper guards (P=0).
    pt[first] = 0ULL;
    for (BOOT_U32 p = 0U; p < X86_PROCESS_KSTACK_PAGES; ++p) {
        pt[first + 1U + p] = (stack_lease.Base + (BOOT_U64)p * PAGE_BYTES) | PTE_PRESENT | PTE_WRITE | PTE_NX;
    }
    for (BOOT_U32 p = 1U + X86_PROCESS_KSTACK_PAGES; p < KSTACK_STRIDE_PAGES; ++p) {
        pt[first + p] = 0ULL;
    }
    BOOT_U64 guard_va = X86_LAYOUT_KSTACK_VIRTUAL + (BOOT_U64)slot_idx * KSTACK_STRIDE_PAGES * PAGE_BYTES;
    BOOT_U64 base_va = guard_va + PAGE_BYTES;
    // Intel SDM Vol. 3A Â§4.10.4.2: invalidate local TLB and bump paging generation for SMP coherence.
    x86_invalidate_page(guard_va);
    for (BOOT_U32 p = 0U; p < X86_PROCESS_KSTACK_PAGES; ++p) {
        x86_invalidate_page(base_va + (BOOT_U64)p * PAGE_BYTES);
    }
    kstack_pool.UsedBitmap[chosen_pt] |= (1ULL << chosen_bit);
    kstack_pool_unlock_private(saved_if);

    *(volatile BOOT_U64 *)(uintptr_t)base_va = STACK_CANARY;
    *lease_out = stack_lease;
    *slot_out = slot_idx;
    *base_out = base_va;
    return 1;
}

// ====== kstack_free_private ======

static void kstack_free_private(KERNEL_PHYSICAL_LEASE *lease, BOOT_U32 slot_idx)
{
    if (!lease
        || !lease->Id
        || slot_idx >= KSTACK_MAX_SLOTS
        || !process_rt.Window
    ) {
        return;
    }
    BOOT_U32 pt_idx = slot_idx / KSTACK_SLOTS_PER_PT;
    BOOT_U32 bit = slot_idx % KSTACK_SLOTS_PER_PT;
    BOOT_U32 first = bit * KSTACK_STRIDE_PAGES;
    BOOT_U64 guard_va = X86_LAYOUT_KSTACK_VIRTUAL + (BOOT_U64)slot_idx * KSTACK_STRIDE_PAGES * PAGE_BYTES;
    BOOT_U64 base_va = guard_va + PAGE_BYTES;
    BOOT_U64 saved_if = kstack_pool_lock_private();
    if (kstack_pool.Ready
        && kstack_pool.PtPresent[pt_idx]
    ) {
        volatile BOOT_U64 *pt = (volatile BOOT_U64 *)(uintptr_t)X86_LAYOUT_RECURSIVE_VIEW(
            X86_BOOT_RECURSIVE_SLOT, X86_LAYOUT_KSTACK_SLOT, 0U, pt_idx);
        for (BOOT_U32 p = 0U; p < X86_PROCESS_KSTACK_PAGES; ++p) {
            pt[first + 1U + p] = 0ULL;
        }
        for (BOOT_U32 p = 0U; p < X86_PROCESS_KSTACK_PAGES; ++p) {
            x86_invalidate_page(base_va + (BOOT_U64)p * PAGE_BYTES);
        }
    }
    if (!x86_page_window_free_lease(process_rt.Window, lease)) {
        kstack_pool_unlock_private(saved_if);
        process_die("PROCESS_KSTACK_FREE_FAILED");
    }
    if (!kstack_holdings_add_private(-(int64_t)X86_PROCESS_KSTACK_PAGES)) {
        kstack_pool_unlock_private(saved_if);
        process_die("PROCESS_KSTACK_HOLDING_UNDERFLOW");
    }
    kstack_pool.UsedBitmap[pt_idx] &= ~(1ULL << bit);
    kstack_pool_unlock_private(saved_if);
    *lease = (KERNEL_PHYSICAL_LEASE){0};
}

// ====== x86_process_kstack_pool_shutdown ======

void x86_process_kstack_pool_shutdown(void)
{
    if (!kstack_pool.Ready) {
        return;
    }
    BOOT_U64 saved_if = kstack_pool_lock_private();
    volatile BOOT_U64 *root = x86_window_entries(0);
    if (root) {
        root[X86_LAYOUT_KSTACK_SLOT] = 0ULL;
    }
    __writecr3(__readcr3());
    for (BOOT_U32 pt = 0U; pt < KSTACK_MAX_PTS; ++pt) {
        if (kstack_pool.PtPresent[pt]) {
            if (!x86_page_window_free_lease(process_rt.Window, &kstack_pool.PtLeases[pt])) {
                kstack_pool_unlock_private(saved_if);
                process_die("PROCESS_KSTACK_PT_FREE_FAILED");
            }
            kstack_pool.PtPresent[pt] = 0U;
            kstack_pool.UsedBitmap[pt] = 0ULL;
        }
    }
    if (!x86_page_window_free_lease(process_rt.Window, &kstack_pool.RootTables)) {
        kstack_pool_unlock_private(saved_if);
        process_die("PROCESS_KSTACK_ROOT_FREE_FAILED");
    }
    kstack_pool.HeldPages = 0ULL;
    (void)kernel_holdings_unregister(&kstack_pool.Holding);
    kstack_pool.Ready = 0U;
    kstack_pool_unlock_private(saved_if);
}

// ====== advance ======

static void advance(BOOT_U32 next)
{
    if (!x86_process_state_next(process_rt.State, next)) process_die("PROCESS_STATE_INVALID");
    process_rt.State = next;
}

// ====== roots_stable ======

static int roots_stable(void)
{
    const volatile BOOT_U64 *root = x86_window_entries(0);
    return root[SLOT_IMAGE] == process_rt.ExpectedImage && root[X86_LAYOUT_WINDOWS_SLOT] == process_rt.ExpectedWindows;
}

// ====== find_plan_page_private ======

static int find_plan_page_private(const PROCESS_PLAN *plan, BOOT_U64 page_virt, BOOT_U64 *index_out)
{
    BOOT_U64 lo = 0ULL;
    BOOT_U64 hi = plan->Count;
    while (lo < hi) {
        BOOT_U64 mid = lo + (hi - lo) / 2ULL;
        BOOT_U64 v = plan->Pages[mid].Virt;
        if (v == page_virt) {
            *index_out = mid;
            return 1;
        }
        if (v < page_virt)
            lo = mid + 1ULL;
        else
            hi = mid;
    }
    return 0;
}

// ====== apply_pie_relocations_private ======

static int apply_pie_relocations_private(
    const X86_PROCESS_IMAGE *image,
    const PROCESS_PLAN *plan,
    const KERNEL_PHYSICAL_LEASE *lease_out
)
{
    for (BOOT_U64 i = 0ULL; i < plan->RelaCount; ++i) {
        BOOT_U64 off = plan->RelaFileOffset + i * 24ULL;
        if (off + 24ULL > image->Length)
            return 0;
        const unsigned char *rec = image->Bytes + off;
        BOOT_U64 r_offset = 0ULL;
        BOOT_U64 r_addend_u = 0ULL;
        for (BOOT_U32 b = 0U; b < 8U; ++b) {
            r_offset |= ((BOOT_U64)rec[b]) << (b * 8U);
            r_addend_u |= ((BOOT_U64)rec[16U + b]) << (b * 8U);
        }
        BOOT_U64 target_virt = r_offset + plan->Slide;
        BOOT_U64 page_virt = target_virt & ~4095ULL;
        BOOT_U64 in_page = target_virt & 4095ULL;
        BOOT_U64 page_idx = 0ULL;
        if (in_page > 4088ULL || !find_plan_page_private(plan, page_virt, &page_idx))
            return 0;
        if ((plan->Pages[page_idx].Flags & 1ULL) == 0ULL)
            return 0;
        BOOT_U64 value = plan->Slide + r_addend_u;
        BOOT_U64 lease_page = TABLE_PAGES + page_idx;
        if (!x86_page_window_write_lease(process_rt.Window, lease_out,
                lease_page * PAGE_BYTES + in_page, &value, sizeof(value)))
            return 0;
    }
    return 1;
}

// ====== map_image ======

static int map_image(const X86_PROCESS_IMAGE *image, const PROCESS_PLAN *plan,
    KERNEL_PHYSICAL_LEASE *lease_out, BOOT_U64 *stack_top_out)
{
    uint64_t rnd = 0ULL;
    (void)kernel_random_u64(&rnd);
    BOOT_U32 stack_pd_count = STACK_PD_END - STACK_PD_START;
    BOOT_U32 stack_pd = STACK_PD_START + (BOOT_U32)(rnd % (uint64_t)stack_pd_count);
    BOOT_U32 max_page_slots = 512U - STACK_PAGES - 1U;
    BOOT_U32 stack_page_off = 1U + (BOOT_U32)((rnd >> 16) % (uint64_t)max_page_slots);
    BOOT_U64 subpage_jitter = ((rnd >> 32) & 0xFULL) * 16ULL;
    BOOT_U64 stack_base = ((BOOT_U64)stack_pd * 0x200000ULL) + ((BOOT_U64)stack_page_off * PAGE_BYTES);
    BOOT_U64 stack_top = stack_base + ((BOOT_U64)STACK_PAGES * PAGE_BYTES) - subpage_jitter;

    BOOT_U64 img_pdpt = 0ULL;
    BOOT_U64 win_pdpt = 0ULL;
    BOOT_U64 ap_pdpt = 0ULL;
    if (!x86_process_kpti_shadow_get(&img_pdpt, &win_pdpt, &ap_pdpt)) {
        return 0;
    }
    BOOT_U64 pages = TABLE_PAGES + plan->Count + STACK_PAGES;
    if (!x86_page_window_allocate_lease(process_rt.Window, pages, lease_out)) {
        return 0;
    }
    BOOT_U64 base = lease_out->Base;
    BOOT_U64 branch = PTE_PRESENT | PTE_WRITE | PTE_USER;
    BOOT_U64 entry = (base + PAGE_BYTES) | branch;
    if (!x86_page_window_write_lease(process_rt.Window, lease_out, 0, &entry, sizeof(entry))) goto fail;
    // Full KPTI (D-001): UserRoot maps ONLY minimal sparse shadow subtrees (trampoline .kpti,
    // GDT/TSS/IDT, per-CPU GS/process_cpu, and per-CPU syscall/IST stacks).
    entry = img_pdpt | PTE_PRESENT | PTE_WRITE;
    if (!x86_page_window_write_lease(process_rt.Window, lease_out, (BOOT_U64)SLOT_IMAGE * 8ULL, &entry, sizeof(entry))) goto fail;
    entry = win_pdpt | PTE_PRESENT | PTE_WRITE;
    if (!x86_page_window_write_lease(process_rt.Window, lease_out, (BOOT_U64)X86_LAYOUT_WINDOWS_SLOT * 8ULL, &entry, sizeof(entry))) goto fail;
    if (process_rt.Permanent && ap_pdpt) {
        entry = ap_pdpt | PTE_PRESENT | PTE_WRITE;
        if (!x86_page_window_write_lease(process_rt.Window, lease_out, (BOOT_U64)X86_LAYOUT_AP_SLOT * 8ULL, &entry, sizeof(entry))) goto fail;
    }
    entry = (base + 2ULL * PAGE_BYTES) | branch;
    if (!x86_page_window_write_lease(process_rt.Window, lease_out, 512ULL * 8ULL, &entry, sizeof(entry))) goto fail;
    for (BOOT_U64 pt_idx = 0; pt_idx < USER_PT_COUNT; ++pt_idx) {
        entry = (base + (3ULL + pt_idx) * PAGE_BYTES) | branch;
        if (!x86_page_window_write_lease(process_rt.Window, lease_out,
            (1024ULL + 2ULL + pt_idx) * 8ULL, &entry, sizeof(entry))) goto fail;
    }
    entry = (base + (BOOT_U64)STACK_PT_PAGE * PAGE_BYTES) | branch;
    if (!x86_page_window_write_lease(process_rt.Window, lease_out,
        (1024ULL + (BOOT_U64)stack_pd) * 8ULL, &entry, sizeof(entry))) goto fail;
    for (BOOT_U64 index = 0; index < plan->Count; ++index) {
        BOOT_U64 lease = TABLE_PAGES + index;
        BOOT_U64 flags = PTE_PRESENT | PTE_USER;
        if (plan->Pages[index].Flags & 1ULL) flags |= PTE_WRITE;
        if (!(plan->Pages[index].Flags & 2ULL)) flags |= PTE_NX;
        entry = (base + lease * PAGE_BYTES) | flags;
        if (!x86_page_window_write_lease(process_rt.Window, lease_out,
                (BOOT_U64)PT_OFFSET(plan->Pages[index].Virt) * 8ULL, &entry, sizeof(entry))) {
            goto fail;
        }
        if (plan->Pages[index].FileBytes) {
            if (!x86_page_window_write_lease(process_rt.Window, lease_out,
                    lease * PAGE_BYTES,
                    image->Bytes + plan->Pages[index].FileOffset,
                    plan->Pages[index].FileBytes)) {
                goto fail;
            }
        }
    }
    if (plan->RelaCount && !apply_pie_relocations_private(image, plan, lease_out)) {
        goto fail;
    }
    for (BOOT_U64 index = 0; index < STACK_PAGES; ++index) {
        BOOT_U64 lease = TABLE_PAGES + plan->Count + index;
        entry = (base + lease * PAGE_BYTES) | branch | PTE_NX;
        BOOT_U64 pt_entry_offset = ((BOOT_U64)STACK_PT_PAGE * 512ULL + (BOOT_U64)stack_page_off + index) * 8ULL;
        if (!x86_page_window_write_lease(process_rt.Window, lease_out,
                pt_entry_offset, &entry, sizeof(entry))) {
            goto fail;
        }
    }
    if (stack_top_out) *stack_top_out = stack_top;
    return 1;
fail:
    if (!x86_page_window_free_lease(process_rt.Window, lease_out)) {
        process_die("PROCESS_RELEASE_FAILED");
    }
    return 0;
}

// ====== kernel_root_active_private ======

static int kernel_root_active_private(const X86_PROCESS_CPU *cpu)
{
    BOOT_U64 cr3 = __readcr3();
    if ((cr3 & X86_CR3_ADDR_MASK) != (cpu->KernelRoot & X86_CR3_ADDR_MASK))
        return 0;
    if (x86_user_pcid_enabled() && (cr3 & 0xFFFULL) != X86_PCID_KERNEL)
        return 0;
    return 1;
}

// ====== user_root_encode_private ======

static BOOT_U64 user_root_encode_private(BOOT_U64 phys_root, int noflush)
{
    if (!x86_user_pcid_enabled())
        return phys_root;
    BOOT_U64 encoded = (phys_root & X86_CR3_ADDR_MASK) | X86_PCID_USER;
    if (noflush)
        encoded |= X86_CR3_NOFLUSH;
    return encoded;
}

// ====== reap ======

static int reap(X86_PROCESS_CPU *cpu, KERNEL_PHYSICAL_LEASE *lease)
{
    BOOT_U64 canary_addr = cpu->SyscallTop ? (cpu->SyscallTop - X86_KERNEL_SYSCALL_BYTES) : X86_KERNEL_SYSCALL_BASE;
    if (!kernel_root_active_private(cpu) || !roots_stable() || *(volatile BOOT_U64 *)canary_addr != STACK_CANARY) return 0;
    if (!x86_page_window_free_lease(process_rt.Window, lease)) process_die("PROCESS_RELEASE_FAILED");
    if (!cpu->InSyscall) {
        cpu->UserRoot = 0;
    }
    return x86_page_window_idle_valid(process_rt.Window);
}

// ====== turn_finish ======

static void turn_finish(X86_PROCESS_CPU *cpu, X86_PROCESS_RESULT *result)
{
    process_timer_quiesce();
    if (cpu->ExitKind == X86_PROCESS_FAULT) {
        result->Kind = X86_PROCESS_FAULT;
        result->Vector = cpu->Fault[0];
        result->Error = cpu->Fault[1];
        result->Rip = cpu->Fault[2];
        result->Cr2 = cpu->FaultCr2;
    }
    __writemsr(MSR_FS_BASE, 0);
    __writemsr(MSR_KERNEL_GS, 0);
    cpu->Active = 0;
    cpu->LeaveRequested = 0;
    cpu->RenewBudget = 0;
    cpu->Current = 0;
}

// ====== x86_process_run ======

int x86_process_run(const X86_PROCESS_IMAGE *image, X86_PROCESS_RESULT *result)
{
    BOOT_U64 budget;
    X86_PROCESS_CPU *cpu = x86_process_cpu_current();
    KERNEL_HEAP *heap = kernel_heap();
    if (!process_rt.Opened || !cpu || !image || !result || !heap) return 0;
    for (BOOT_U32 index = 0; index < 8; ++index) ((BOOT_U64 *)result)[index] = 0;
    process_rt.State = 0;
    advance(1);
    if (!kernel_physical_budget_read(process_rt.Window->Pool, &budget)) return 0;
    uint64_t pie_seed = 0ULL;
    if (!kernel_random_u64(&pie_seed)) return 0;
    PROCESS_PLAN *plan = kernel_heap_alloc(heap, sizeof(*plan), 16);
    if (!plan) return 0;
    BOOT_U32 rejected = x86_process_plan_budgeted_aslr(image->Bytes, image->Length, MAX_IMAGE_PAGES, pie_seed, plan);
    if (rejected) {
        (void)kernel_heap_free(heap, plan);
        result->Kind = X86_PROCESS_REJECTED;
        result->Code = rejected;
        advance(5);
        return kernel_physical_budget_matches(process_rt.Window->Pool, budget);
    }
    BOOT_U64 entry_rip = plan->Entry;
    BOOT_U64 stack_top = STACK_TOP;
    int mapped = map_image(image, plan, &process_rt.Held, &stack_top);
    (void)kernel_heap_free(heap, plan);
    if (!mapped) return 0;
    cpu->UserRoot = user_root_encode_private(process_rt.Held.Base, 1);
    advance(2);
    cpu->Current = result;
    cpu->WrittenBytes = 0;
    cpu->ExitKind = 0;
    cpu->LeaveRequested = 0;
    cpu->RenewBudget = 0;
    cpu->Active = 1;
    advance(3);
    process_timer_start();
#ifdef KERNEL_TEST_K6_PROCESS
    if (process_probe_armed) process_probe_send();
#endif
    x86_process_enter(entry_rip, stack_top, 0);
    advance(4);
    turn_finish(cpu, result);
    if (!reap(cpu, &process_rt.Held) || !kernel_physical_budget_matches(process_rt.Window->Pool, budget)) {
        process_die(roots_stable() ? "PROCESS_REAP_FAILED" : "PROCESS_ROOT_CHANGED");
    }
    advance(5);
    return result->Kind != 0;
}

// ====== x86_process_slot_prepare_budgeted ======

int x86_process_slot_prepare_budgeted(X86_PROCESS_SLOT *slot, const X86_PROCESS_IMAGE *image,
    BOOT_U32 max_image_pages, BOOT_U32 cpu_budget_ms)
{
    X86_PROCESS_CPU *cpu = x86_process_cpu_current();
    KERNEL_HEAP *heap = kernel_heap();
    uint64_t pie_seed = 0ULL;
    if (!process_rt.Opened || !cpu || !heap || (cpu->Current && !cpu->InSyscall) || !slot || slot->Lease.Id || !image ||
        !max_image_pages || max_image_pages > MAX_IMAGE_PAGES || !cpu_budget_ms ||
        !kernel_random_u64(&pie_seed)) {
        return 0;
    }
    PROCESS_PLAN *plan = kernel_heap_alloc(heap, sizeof(*plan), 16);
    if (!plan)
        return 0;
    if (x86_process_plan_budgeted_aslr(image->Bytes, image->Length, max_image_pages, pie_seed, plan)) {
        (void)kernel_heap_free(heap, plan);
        return 0;
    }
    BOOT_U64 entry_rip = plan->Entry;
    BOOT_U64 stack_top = STACK_TOP;
    BOOT_U32 ticks = kernel_clock_ms(cpu->BudgetClock, cpu_budget_ms);
    int mapped = (ticks != UINT32_MAX) && map_image(image, plan, &slot->Lease, &stack_top);
    (void)kernel_heap_free(heap, plan);
    if (!mapped) return 0;
    if (!kstack_alloc_private(&slot->KernelStackLease, &slot->KernelStackSlot, &slot->KernelStackBase)) {
        (void)reap(cpu, &slot->Lease);
        return 0;
    }
    slot->SyscallResumeRsp = 0;
    slot->SyscallSuspended = 0;
    slot->SyscallPreempts = 0;
    slot->KernelRoot = cpu->KernelRoot;
    slot->ImageEntry = process_rt.ExpectedImage;
    slot->WindowEntry = process_rt.ExpectedWindows;
    slot->Entry = entry_rip;
    slot->StackTop = stack_top;
    slot->RemainingTicks = ticks;
    slot->RemainingIrqs = x86_process_budget_initial();
    return 1;
}

// ====== x86_process_slot_prepare ======

int x86_process_slot_prepare(X86_PROCESS_SLOT *slot, const X86_PROCESS_IMAGE *image)
{
    return x86_process_slot_prepare_budgeted(slot, image, MAX_IMAGE_PAGES, PROCESS_BUDGET_MS);
}

// ====== x86_process_slot_prepare_thread ======

int x86_process_slot_prepare_thread(X86_PROCESS_SLOT *slot, const X86_PROCESS_SLOT *parent,
    BOOT_U64 entry_rip, BOOT_U64 stack_top, BOOT_U64 fs_base, BOOT_U32 cpu_budget_ms)
{
    X86_PROCESS_CPU *cpu = x86_process_cpu_current();
    KERNEL_HEAP *heap = kernel_heap();
    if (!process_rt.Opened
        || !cpu
        || !heap
        || !slot
        || !parent
        || !parent->Lease.Id
        || !cpu_budget_ms
    ) {
        return 0;
    }
    // Intel SDM Vol. 3A Â§3.4.4: MSR_FS_BASE must be canonical user-space address (< 2^47).
    if (fs_base >= (1ULL << 47)
        || (stack_top & 15ULL) != 0ULL
        || stack_top < 4096ULL
        || x86_process_copy_range(stack_top - 16ULL, 16ULL) != 1U
        || !x86_process_return_valid(entry_rip, 0x33ULL, 0x202ULL, stack_top, 0x2bULL)
    ) {
        return 0;
    }
    BOOT_U32 ticks = kernel_clock_ms(cpu->BudgetClock, cpu_budget_ms);
    if (ticks == UINT32_MAX) {
        return 0;
    }
    KERNEL_PHYSICAL_LEASE kstack_lease = {0};
    BOOT_U32 kstack_slot = 0U;
    BOOT_U64 kstack_base = 0ULL;
    if (!kstack_alloc_private(&kstack_lease, &kstack_slot, &kstack_base)) {
        return 0;
    }
    *slot = (X86_PROCESS_SLOT){0};
    slot->Lease = parent->Lease;
    slot->KernelStackLease = kstack_lease;
    slot->KernelStackSlot = kstack_slot;
    slot->KernelStackBase = kstack_base;
    slot->KernelRoot = parent->KernelRoot;
    slot->ImageEntry = parent->ImageEntry;
    slot->WindowEntry = parent->WindowEntry;
    slot->Entry = entry_rip;
    slot->StackTop = stack_top;
    slot->FsBase = fs_base;
    slot->SharedAddressSpace = 1U;
    slot->RemainingTicks = ticks;
    slot->RemainingIrqs = x86_process_budget_initial();
    return 1;
}

// ====== x86_process_slot_step ======

int x86_process_slot_step(X86_PROCESS_SLOT *slot, X86_PROCESS_RESULT *result,
    IPC_CHANNEL *channel, BOOT_U64 endpoint, int renew_budget)
{
    X86_PROCESS_CPU *cpu = x86_process_cpu_current();
    if (!process_rt.Opened || !cpu || cpu->Current || !slot || !slot->Lease.Id || !result || result->Kind ||
        (!!channel != !!endpoint) || (slot->Waiting && !channel)) return 0;
    if (slot->KernelRoot != cpu->KernelRoot || slot->ImageEntry != process_rt.ExpectedImage ||
        slot->WindowEntry != process_rt.ExpectedWindows || !roots_stable()) return 0;
    if (renew_budget) {
        BOOT_U32 ticks = kernel_clock_ms(cpu->BudgetClock, PROCESS_BUDGET_MS);
        if (ticks == UINT32_MAX) return 0;
        slot->RemainingTicks = ticks;
        slot->RemainingIrqs = x86_process_budget_initial();
    }
    if (slot->Waiting) {
        BOOT_U64 ready = x86_ipc_receive_ready(channel, endpoint, endpoint);
        if (ready == IPC_WOULD_BLOCK) return 0;
        GPR(slot->Frame, GPR_RAX) = ready;
        slot->Waiting = 0;
    }
    cpu->UserRoot = user_root_encode_private(slot->Lease.Base, 1);
    cpu->Current = result;
    cpu->WrittenBytes = slot->Written;
    cpu->BudgetLeft = slot->RemainingIrqs;
    cpu->ExitKind = 0;
    cpu->Yielded = 0;
    cpu->Waiting = 0;
    cpu->RenewBudget = renew_budget ? 1U : 0U;
    cpu->LeaveRequested = 0;
    cpu->Active = 1;
    cpu->KernelStackBase = 0;
    cpu->KernelStackTop = 0;
    cpu->SyscallResumeRsp = 0;
    cpu->SyscallSuspended = 0;
    cpu->SyscallNoSuspend = 0;
    cpu->YieldFrame = slot->Frame;
    cpu->IpcChannel = channel;
    cpu->IpcEndpoint = endpoint;
    if (!kernel_deadline_start(cpu->BudgetClock, slot->RemainingTicks, &cpu->BudgetDeadline)) process_die("PROCESS_CLOCK_FAILED");
    process_timer_arm();
    if (slot->Yields) x86_process_resume(slot->Frame);
    else x86_process_enter(slot->Entry, slot->StackTop ? slot->StackTop : STACK_TOP, endpoint);
    BOOT_U32 elapsed = kernel_clock_elapsed(cpu->BudgetClock, cpu->BudgetDeadline.Start);
    cpu->YieldFrame = 0;
    cpu->IpcChannel = 0;
    cpu->IpcEndpoint = 0;
    turn_finish(cpu, result);
    if (!kernel_root_active_private(cpu) || !roots_stable() || STACK_WORD != STACK_CANARY)
        process_die("PROCESS_ROOT_CHANGED");
    slot->Written = cpu->WrittenBytes;
    slot->RemainingIrqs = cpu->BudgetLeft;
    if (cpu->Yielded) {
        ++slot->Yields;
        slot->Waiting = cpu->Waiting;
        if (!renew_budget) {
            if (elapsed >= slot->RemainingTicks) result->Kind = X86_PROCESS_BUDGET;
            else slot->RemainingTicks -= elapsed;
        }
    }
    return 1;
}

// ====== x86_process_slot_step_managed ======

int x86_process_slot_step_managed(X86_PROCESS_SLOT *slot, X86_PROCESS_RESULT *result,
    KERNEL_PROCESS_TABLE *table, BOOT_U64 pid, BOOT_U64 initial_arg,
    BOOT_U64 *wait_handle_io, int renew_budget)
{
    uint64_t saved_if = ks_irq_save();
    X86_PROCESS_CPU *cpu = x86_process_cpu_current();
    if (!process_rt.Opened || !cpu || cpu->Current || !slot || !slot->Lease.Id || !result || result->Kind ||
        !table || !pid || !wait_handle_io) {
        ks_irq_restore(saved_if);
        return 0;
    }
    if (slot->KernelRoot != cpu->KernelRoot || slot->ImageEntry != process_rt.ExpectedImage ||
        slot->WindowEntry != process_rt.ExpectedWindows || !roots_stable()) {
        ks_irq_restore(saved_if);
        return 0;
    }
    if (renew_budget) {
        BOOT_U32 ticks = kernel_clock_ms(cpu->BudgetClock, PROCESS_BUDGET_MS);
        if (ticks == UINT32_MAX) {
            ks_irq_restore(saved_if);
            return 0;
        }
        slot->RemainingTicks = ticks;
        slot->RemainingIrqs = x86_process_budget_initial();
    }
    if (slot->Waiting) {
        if (*wait_handle_io == 0ULL) {
            GPR(slot->Frame, GPR_RAX) = 0;
            slot->Waiting = 0;
        } else {
            BOOT_U64 ready = kernel_ipc_receive_ready(table, pid, *wait_handle_io);
            if (ready == KERNEL_IPC_WOULD_BLOCK) {
                ks_irq_restore(saved_if);
                return 0;
            }
            GPR(slot->Frame, GPR_RAX) = ready;
            slot->Waiting = 0;
            *wait_handle_io = 0;
        }
    }
    // When resuming a suspended syscall, clear CR3.NOFLUSH so returning to Ring 3 flushes any stale PCID 2 entries.
    cpu->UserRoot = user_root_encode_private(slot->Lease.Base, slot->SyscallSuspended ? 0 : 1);
    cpu->Current = result;
    cpu->WrittenBytes = slot->Written;
    cpu->BudgetLeft = slot->RemainingIrqs;
    cpu->ExitKind = 0;
    cpu->Yielded = 0;
    cpu->Waiting = 0;
    cpu->WaitHandle = 0;
    cpu->RenewBudget = renew_budget ? 1U : 0U;
    cpu->LeaveRequested = 0;
    cpu->Active = 1;
    cpu->KernelStackBase = slot->KernelStackBase;
    cpu->KernelStackTop = slot->KernelStackBase ? (slot->KernelStackBase + X86_PROCESS_KSTACK_BYTES) : 0;
    cpu->SyscallResumeRsp = 0;
    cpu->SyscallSuspended = 0;
    cpu->SyscallNoSuspend = 0;
    cpu->YieldFrame = slot->Frame;
    cpu->IpcChannel = 0;
    cpu->IpcEndpoint = 0;
    cpu->Table = table;
    cpu->Pid = pid;
    if (!kernel_deadline_start(cpu->BudgetClock, slot->RemainingTicks, &cpu->BudgetDeadline)) process_die("PROCESS_CLOCK_FAILED");
    process_timer_arm();
    // Intel SDM Vol. 3A Â§3.4.4: load per-thread TLS pointer into MSR_FS_BASE (0xC0000100).
    __writemsr(MSR_FS_BASE, slot->FsBase);
    if (slot->SyscallSuspended) {
        BOOT_U64 resume_rsp = slot->SyscallResumeRsp;
        slot->SyscallSuspended = 0;
        slot->SyscallResumeRsp = 0;
        cpu->InSyscall = 1;
        x86_process_syscall_resume(resume_rsp);
    } else if (slot->Yields) {
        x86_process_resume(slot->Frame);
    } else {
        x86_process_enter(slot->Entry, slot->StackTop ? slot->StackTop : STACK_TOP, initial_arg);
    }
    BOOT_U32 elapsed = kernel_clock_elapsed(cpu->BudgetClock, cpu->BudgetDeadline.Start);
    cpu->YieldFrame = 0;
    cpu->KernelStackBase = 0;
    cpu->KernelStackTop = 0;
    cpu->Table = 0;
    cpu->Pid = 0;
    turn_finish(cpu, result);
    BOOT_U64 canary_addr = cpu->SyscallTop - X86_KERNEL_SYSCALL_BYTES;
    if (!kernel_root_active_private(cpu) || !roots_stable() || *(volatile BOOT_U64 *)canary_addr != STACK_CANARY ||
        (slot->KernelStackBase && *(volatile BOOT_U64 *)(uintptr_t)slot->KernelStackBase != STACK_CANARY))
        process_die("PROCESS_ROOT_CHANGED");
    slot->Written = cpu->WrittenBytes;
    slot->RemainingIrqs = cpu->BudgetLeft;
    if (cpu->Yielded) {
        ++slot->Yields;
        slot->Waiting = cpu->Waiting;
        *wait_handle_io = cpu->Waiting ? cpu->WaitHandle : 0;
        if (cpu->SyscallSuspended) {
            slot->SyscallSuspended = 1;
            slot->SyscallResumeRsp = cpu->SyscallResumeRsp;
            ++slot->SyscallPreempts;
        }
        if (!renew_budget) {
            if (elapsed >= slot->RemainingTicks) result->Kind = X86_PROCESS_BUDGET;
            else slot->RemainingTicks -= elapsed;
        }
    }
    ks_irq_restore(saved_if);
    return 1;
}

// ====== x86_process_slot_reap ======

int x86_process_slot_reap(X86_PROCESS_SLOT *slot)
{
    X86_PROCESS_CPU *cpu = x86_process_cpu_current();
    if (!process_rt.Opened || !cpu || (cpu->Current && !cpu->InSyscall) || !slot || !slot->Lease.Id) return 0;
    if (!slot->SharedAddressSpace) {
        x86_process_mmap_release(slot);
        if (!reap(cpu, &slot->Lease)) return 0;
    }
    if (slot->KernelStackLease.Id) {
        kstack_free_private(&slot->KernelStackLease, slot->KernelStackSlot);
    }
    *slot = (X86_PROCESS_SLOT){0};
    return 1;
}
