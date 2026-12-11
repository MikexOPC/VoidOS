#include "internal.h"
#include "arch/x86/mm/heap/binding.h"
#include "arch/x86/kernel/cpu/percpu/resources/geometry.h"
#include "kernel/mm/physical/holdings.h"

extern const unsigned char x86_kpti_transition_begin[];
extern const unsigned char x86_kpti_transition_end[];
extern const unsigned char x86_kpti_terminal_begin[];
extern const unsigned char x86_kpti_terminal_end[];
extern const unsigned char x86_irq_begin[];
extern const unsigned char x86_irq_end[];

// Intel SDM Vol. 3A §4.5, §4.10.2.4: shared minimal KPTI shadow page tables for UserRoot.
// Replaces wholesale cloning of SLOT_IMAGE (511), WINDOWS_SLOT (488) and AP_SLOT (487) with
// sparse PTs mapping ONLY trampoline .kpti code, GDT/TSS/IDT, per-CPU GS/process_cpu, and
// per-CPU syscall/IST stacks. All normal kernel .text, .rdata, .data/.bss, LAPIC MMIO,
// arena, page window, heap, kstacks and AP main stacks stay unmapped (P=0) in Ring 3.
#define KPTI_SHADOW_IMAGE_PAGES    4U   // [0]=PDPT, [1]=PD, [2]=PT0, [3]=PT1 (4 MiB image window)
#define KPTI_SHADOW_WINDOWS_PAGES  3U   // [4]=PDPT, [5]=PD, [6]=PT0 (BSP syscall + IST stacks)
#define KPTI_SHADOW_AP_PAGES       3U   // [7]=PDPT, [8]=PD, [9]=PT1 (AP metadata + syscall + IST)
#define KPTI_SHADOW_TOTAL_PAGES    (KPTI_SHADOW_IMAGE_PAGES + KPTI_SHADOW_WINDOWS_PAGES + KPTI_SHADOW_AP_PAGES)
#define PTE_GLOBAL                 (1ULL << 8)

typedef struct {
    volatile long           Lock;
    BOOT_U32                Ready;
    BOOT_U32                HasAp;
    BOOT_U32                ImageMappedPages;
    KERNEL_HOLDING          Holding;
    KERNEL_PHYSICAL_LEASE   Tables;
    BOOT_U64                ImagePdpt;
    BOOT_U64                WindowsPdpt;
    BOOT_U64                ApPdpt;
} X86_KPTI_SHADOW;

static X86_KPTI_SHADOW kpti_shadow;

// ====== kpti_clone_leaf_private ======

static void kpti_clone_leaf_private(
    BOOT_U64 va,
    BOOT_U32 expected_pml4,
    BOOT_U32 expected_pdpt,
    BOOT_U32 base_pd,
    BOOT_U32 pt_count,
    BOOT_U64 (*pt_bufs)[512],
    BOOT_U32 *mapped_count
)
{
    BOOT_U32 pml4_i = (BOOT_U32)((va >> 39) & 511ULL);
    BOOT_U32 pdpt_i = (BOOT_U32)((va >> 30) & 511ULL);
    BOOT_U32 pd_i = (BOOT_U32)((va >> 21) & 511ULL);
    BOOT_U32 pt_i = (BOOT_U32)((va >> 12) & 511ULL);
    if (pml4_i != expected_pml4
        || pdpt_i != expected_pdpt
        || pd_i < base_pd
        || (pd_i - base_pd) >= pt_count
    ) {
        return;
    }
    const volatile BOOT_U64 *kpt = (const volatile BOOT_U64 *)(uintptr_t)X86_LAYOUT_RECURSIVE_VIEW(
        X86_BOOT_RECURSIVE_SLOT, pml4_i, pdpt_i, pd_i);
    BOOT_U64 pte = kpt[pt_i];
    if ((pte & PTE_PRESENT) == 0ULL
        || (pte & PTE_USER) != 0ULL
    ) {
        return;
    }
    BOOT_U32 local_pt = pd_i - base_pd;
    if (pt_bufs[local_pt][pt_i] == 0ULL
        && mapped_count
    ) {
        ++(*mapped_count);
    }
    pt_bufs[local_pt][pt_i] = pte & ~PTE_GLOBAL;
}

// ====== kpti_clone_range_private ======

static void kpti_clone_range_private(
    BOOT_U64 start_va,
    BOOT_U64 bytes,
    BOOT_U32 expected_pml4,
    BOOT_U32 expected_pdpt,
    BOOT_U32 base_pd,
    BOOT_U32 pt_count,
    BOOT_U64 (*pt_bufs)[512],
    BOOT_U32 *mapped_count
)
{
    if (!start_va
        || !bytes
    ) {
        return;
    }
    BOOT_U64 first = start_va & ~4095ULL;
    BOOT_U64 last = (start_va + bytes - 1ULL) & ~4095ULL;
    for (BOOT_U64 va = first; ; va += PAGE_BYTES) {
        kpti_clone_leaf_private(va, expected_pml4, expected_pdpt, base_pd, pt_count, pt_bufs, mapped_count);
        if (va == last) {
            break;
        }
    }
}

// ====== x86_process_kpti_shadow_get ======

int x86_process_kpti_shadow_get(BOOT_U64 *image_pdpt, BOOT_U64 *windows_pdpt, BOOT_U64 *ap_pdpt)
{
    if (!image_pdpt
        || !windows_pdpt
        || !ap_pdpt
    ) {
        return 0;
    }
    if (!kpti_shadow.Ready) {
        BOOT_U64 saved_if = ks_irq_save();
        while (_InterlockedCompareExchange(&kpti_shadow.Lock, 1L, 0L) != 0L) {
            _mm_pause();
        }
        if (!kpti_shadow.Ready) {
            if (!process_rt.Window) {
                _InterlockedExchange(&kpti_shadow.Lock, 0L);
                ks_irq_restore(saved_if);
                return 0;
            }
            const volatile BOOT_U64 *root = x86_window_entries(0);
            int need_ap = (process_rt.Permanent && root && (root[X86_LAYOUT_AP_SLOT] & PTE_PRESENT) != 0ULL) ? 1 : 0;
            BOOT_U32 total_pages = need_ap
                ? KPTI_SHADOW_TOTAL_PAGES
                : (KPTI_SHADOW_IMAGE_PAGES + KPTI_SHADOW_WINDOWS_PAGES);
            if (!kernel_holdings_register(&kpti_shadow.Holding, 0ULL)) {
                _InterlockedExchange(&kpti_shadow.Lock, 0L);
                ks_irq_restore(saved_if);
                return 0;
            }
            KERNEL_PHYSICAL_LEASE tables = {0};
            if (!x86_page_window_allocate_lease(process_rt.Window, total_pages, &tables)) {
                (void)kernel_holdings_unregister(&kpti_shadow.Holding);
                _InterlockedExchange(&kpti_shadow.Lock, 0L);
                ks_irq_restore(saved_if);
                return 0;
            }
            if (!kernel_holdings_update(&kpti_shadow.Holding, total_pages)) {
                (void)x86_page_window_free_lease(process_rt.Window, &tables);
                (void)kernel_holdings_unregister(&kpti_shadow.Holding);
                _InterlockedExchange(&kpti_shadow.Lock, 0L);
                ks_irq_restore(saved_if);
                return 0;
            }

            KERNEL_HEAP *heap = kernel_heap();
            BOOT_U64 (*scratch)[512] = heap
                ? (BOOT_U64 (*)[512])kernel_heap_alloc(heap, 4ULL * PAGE_BYTES, 16U)
                : NULL;
            if (!scratch) {
                (void)x86_page_window_free_lease(process_rt.Window, &tables);
                (void)kernel_holdings_unregister(&kpti_shadow.Holding);
                _InterlockedExchange(&kpti_shadow.Lock, 0L);
                ks_irq_restore(saved_if);
                return 0;
            }

            int ok = 1;
            BOOT_U32 img_mapped = 0U;
            // 1) Shadow SLOT_IMAGE (511): PDPT[510] -> PD[0..1] -> 2 sparse PTs.
            for (BOOT_U32 p = 0U; p < 4U; ++p) {
                for (BOOT_U32 i = 0U; i < 512U; ++i) {
                    scratch[p][i] = 0ULL;
                }
            }
            BOOT_U64 (*img_pts)[512] = &scratch[2];
            kpti_clone_range_private((BOOT_U64)(uintptr_t)x86_kpti_transition_begin,
                (BOOT_U64)((uintptr_t)x86_kpti_transition_end - (uintptr_t)x86_kpti_transition_begin),
                SLOT_IMAGE, 510U, 0U, 2U, img_pts, &img_mapped);
            kpti_clone_range_private((BOOT_U64)(uintptr_t)x86_kpti_terminal_begin,
                (BOOT_U64)((uintptr_t)x86_kpti_terminal_end - (uintptr_t)x86_kpti_terminal_begin),
                SLOT_IMAGE, 510U, 0U, 2U, img_pts, &img_mapped);
            kpti_clone_range_private((BOOT_U64)(uintptr_t)x86_irq_begin,
                (BOOT_U64)((uintptr_t)x86_irq_end - (uintptr_t)x86_irq_begin),
                SLOT_IMAGE, 510U, 0U, 2U, img_pts, &img_mapped);

            // GDT, TSS, active IDT, process_rt.Idt, x86_user_fault_active, per-CPU GS locals, x86_process_cpus.
            X86_GDT_POINTER gdtr = {0};
            x86_kernel_segments_read(&gdtr);
            BOOT_U64 gdt_base = 0ULL;
            uint16_t gdt_limit = (uint16_t)((uint16_t)gdtr.Bytes[0] | ((uint16_t)gdtr.Bytes[1] << 8));
            for (BOOT_U32 b = 0U; b < 8U; ++b) {
                gdt_base |= (BOOT_U64)gdtr.Bytes[2U + b] << (b * 8U);
            }
            kpti_clone_range_private(gdt_base, (BOOT_U64)gdt_limit + 1ULL,
                SLOT_IMAGE, 510U, 0U, 2U, img_pts, &img_mapped);
            if (process_rt.TssField) {
                kpti_clone_range_private((BOOT_U64)(uintptr_t)process_rt.TssField - 4ULL, 104ULL,
                    SLOT_IMAGE, 510U, 0U, 2U, img_pts, &img_mapped);
            }
            X86_KERNEL_IDTR idtr = {0};
            x86_exception_read_idt(&idtr);
            BOOT_U64 idt_base = 0ULL;
            uint16_t idt_limit = (uint16_t)((uint16_t)idtr.Bytes[0] | ((uint16_t)idtr.Bytes[1] << 8));
            for (BOOT_U32 b = 0U; b < 8U; ++b) {
                idt_base |= (BOOT_U64)idtr.Bytes[2U + b] << (b * 8U);
            }
            kpti_clone_range_private(idt_base, (BOOT_U64)idt_limit + 1ULL,
                SLOT_IMAGE, 510U, 0U, 2U, img_pts, &img_mapped);
            kpti_clone_range_private((BOOT_U64)(uintptr_t)&process_rt.Idt, sizeof(process_rt.Idt),
                SLOT_IMAGE, 510U, 0U, 2U, img_pts, &img_mapped);
            kpti_clone_range_private((BOOT_U64)(uintptr_t)&x86_user_fault_active, sizeof(x86_user_fault_active),
                SLOT_IMAGE, 510U, 0U, 2U, img_pts, &img_mapped);
            const X86_CPU_LOCAL *bsp_local = x86_percpu_bsp();
            if (bsp_local) {
                kpti_clone_range_private((BOOT_U64)(uintptr_t)bsp_local,
                    (BOOT_U64)X86_PERCPU_CAPACITY * sizeof(X86_CPU_LOCAL),
                    SLOT_IMAGE, 510U, 0U, 2U, img_pts, &img_mapped);
            }
            kpti_clone_range_private((BOOT_U64)(uintptr_t)x86_process_cpus, sizeof(x86_process_cpus),
                SLOT_IMAGE, 510U, 0U, 2U, img_pts, &img_mapped);

            scratch[0][510] = (tables.Base + PAGE_BYTES) | PTE_PRESENT | PTE_WRITE;
            scratch[1][0] = (tables.Base + 2ULL * PAGE_BYTES) | PTE_PRESENT | PTE_WRITE;
            scratch[1][1] = (tables.Base + 3ULL * PAGE_BYTES) | PTE_PRESENT | PTE_WRITE;
            for (BOOT_U32 p = 0U; ok && p < 4U; ++p) {
                ok = x86_page_window_write_lease(process_rt.Window, &tables,
                    (BOOT_U64)p * PAGE_BYTES, scratch[p], PAGE_BYTES);
            }

            // 2) Shadow X86_LAYOUT_WINDOWS_SLOT (488): PDPT[0] -> PD[0] -> PT0 (BSP syscall + IST stacks only).
            if (ok) {
                for (BOOT_U32 p = 0U; p < 3U; ++p) {
                    for (BOOT_U32 i = 0U; i < 512U; ++i) {
                        scratch[p][i] = 0ULL;
                    }
                }
                BOOT_U64 (*win_pts)[512] = &scratch[2];
                kpti_clone_range_private(X86_KERNEL_SYSCALL_BASE, X86_KERNEL_SYSCALL_BYTES,
                    X86_LAYOUT_WINDOWS_SLOT, 0U, 0U, 1U, win_pts, NULL);
                kpti_clone_range_private(
                    X86_LAYOUT_WINDOWS_VIRTUAL + (BOOT_U64)(X86_KERNEL_IST_LEAF + 1U) * PAGE_BYTES,
                    15ULL * PAGE_BYTES,
                    X86_LAYOUT_WINDOWS_SLOT, 0U, 0U, 1U, win_pts, NULL);
                scratch[0][0] = (tables.Base + 5ULL * PAGE_BYTES) | PTE_PRESENT | PTE_WRITE;
                scratch[1][0] = (tables.Base + 6ULL * PAGE_BYTES) | PTE_PRESENT | PTE_WRITE;
                for (BOOT_U32 p = 0U; ok && p < 3U; ++p) {
                    ok = x86_page_window_write_lease(process_rt.Window, &tables,
                        (BOOT_U64)(4U + p) * PAGE_BYTES, scratch[p], PAGE_BYTES);
                }
            }

            // 3) Shadow X86_LAYOUT_AP_SLOT (487): PDPT[0] -> PD[1] -> PT1 (AP metadata + syscall + IST only).
            if (ok && need_ap) {
                for (BOOT_U32 p = 0U; p < 3U; ++p) {
                    for (BOOT_U32 i = 0U; i < 512U; ++i) {
                        scratch[p][i] = 0ULL;
                    }
                }
                BOOT_U64 (*ap_pts)[512] = &scratch[2];
                BOOT_U32 cpus = x86_percpu_online_count();
                if (cpus > 8U) {
                    cpus = 8U;
                }
                for (BOOT_U32 cpu_idx = 1U; cpu_idx < cpus; ++cpu_idx) {
                    for (BOOT_U32 ist = 1U; ist <= 3U; ++ist) {
                        kpti_clone_range_private(X86_AP_IST_BASE(cpu_idx, ist), X86_AP_IST_BYTES,
                            X86_LAYOUT_AP_SLOT, 0U, 1U, 1U, ap_pts, NULL);
                    }
                    kpti_clone_range_private(X86_AP_SYSCALL_BASE(cpu_idx), X86_AP_SYSCALL_PAGES * PAGE_BYTES,
                        X86_LAYOUT_AP_SLOT, 0U, 1U, 1U, ap_pts, NULL);
                    kpti_clone_range_private(X86_AP_METADATA(cpu_idx), PAGE_BYTES,
                        X86_LAYOUT_AP_SLOT, 0U, 1U, 1U, ap_pts, NULL);
                }
                scratch[0][0] = (tables.Base + 8ULL * PAGE_BYTES) | PTE_PRESENT | PTE_WRITE;
                scratch[1][1] = (tables.Base + 9ULL * PAGE_BYTES) | PTE_PRESENT | PTE_WRITE;
                for (BOOT_U32 p = 0U; ok && p < 3U; ++p) {
                    ok = x86_page_window_write_lease(process_rt.Window, &tables,
                        (BOOT_U64)(7U + p) * PAGE_BYTES, scratch[p], PAGE_BYTES);
                }
            }

            (void)kernel_heap_free(heap, scratch);
            if (!ok) {
                (void)x86_page_window_free_lease(process_rt.Window, &tables);
                (void)kernel_holdings_unregister(&kpti_shadow.Holding);
                _InterlockedExchange(&kpti_shadow.Lock, 0L);
                ks_irq_restore(saved_if);
                return 0;
            }

            kpti_shadow.Tables = tables;
            kpti_shadow.ImagePdpt = tables.Base;
            kpti_shadow.WindowsPdpt = tables.Base + 4ULL * PAGE_BYTES;
            kpti_shadow.ApPdpt = need_ap ? (tables.Base + 7ULL * PAGE_BYTES) : 0ULL;
            kpti_shadow.HasAp = need_ap ? 1U : 0U;
            kpti_shadow.ImageMappedPages = img_mapped;
            kpti_shadow.Ready = 1U;
            (void)(kernel_text("KERNEL_KPTI_SHADOW_IMAGE_PAGES: ") && kernel_number(img_mapped) &&
                kernel_text("\n") && kernel_log(0, "KERNEL_KPTI_FULL_OK"));
        }
        _InterlockedExchange(&kpti_shadow.Lock, 0L);
        ks_irq_restore(saved_if);
    }
    *image_pdpt = kpti_shadow.ImagePdpt;
    *windows_pdpt = kpti_shadow.WindowsPdpt;
    *ap_pdpt = kpti_shadow.HasAp ? kpti_shadow.ApPdpt : 0ULL;
    return 1;
}

// ====== x86_process_kpti_shadow_shutdown ======

void x86_process_kpti_shadow_shutdown(void)
{
    if (!kpti_shadow.Ready) {
        return;
    }
    BOOT_U64 saved_if = ks_irq_save();
    while (_InterlockedCompareExchange(&kpti_shadow.Lock, 1L, 0L) != 0L) {
        _mm_pause();
    }
    if (kpti_shadow.Ready) {
        if (!x86_page_window_free_lease(process_rt.Window, &kpti_shadow.Tables)) {
            _InterlockedExchange(&kpti_shadow.Lock, 0L);
            ks_irq_restore(saved_if);
            process_die("PROCESS_KPTI_FREE_FAILED");
        }
        (void)kernel_holdings_unregister(&kpti_shadow.Holding);
        kpti_shadow.ImagePdpt = 0ULL;
        kpti_shadow.WindowsPdpt = 0ULL;
        kpti_shadow.ApPdpt = 0ULL;
        kpti_shadow.HasAp = 0U;
        kpti_shadow.ImageMappedPages = 0U;
        kpti_shadow.Ready = 0U;
    }
    _InterlockedExchange(&kpti_shadow.Lock, 0L);
    ks_irq_restore(saved_if);
}

// ====== x86_process_kpti_shadow_image_pages ======

BOOT_U32 x86_process_kpti_shadow_image_pages(void)
{
    return kpti_shadow.Ready ? kpti_shadow.ImageMappedPages : 0U;
}
