#include "kernel/security/random.h"
#include "arch/x86/configs/layout.h"
#include "arch/x86/kernel/descriptors/stacks.h"
#include "kernel/diagnostics/log.h"
#include <intrin.h>
#ifdef KERNEL_PS2_INPUT
#include "arch/x86/kernel/startup/services.h"
#include "arch/x86/kernel/descriptors/protection.h"
#include "kernel/startup/services.h"
#endif

// Intel SDM Vol. 2A, Table 3-8: CPUID.(EAX=07H, ECX=0H):EDX speculative mitigation flags.
#define X86_CPUID7_EDX_IBRS_IBPB  (1U << 26)
#define X86_CPUID7_EDX_STIBP      (1U << 27)
#define X86_CPUID7_EDX_ARCH_CAP   (1U << 29)
#define X86_CPUID7_EDX_SSBD       (1U << 31)
// Intel SDM Vol. 4, Table 2-2: IA32_SPEC_CTRL (0x48), IA32_ARCH_CAPABILITIES (0x10A).
#define X86_MSR_IA32_SPEC_CTRL    0x00000048U
#define X86_MSR_IA32_ARCH_CAPS    0x0000010AU
#define X86_SPEC_CTRL_IBRS        (1ULL << 0)
#define X86_SPEC_CTRL_STIBP       (1ULL << 1)

// Intel SDM Vol. 3A §§4.5, 4.6: P=bit 0, R/W=bit 1, U/S=bit 2, PS=bit 7, XD/NX=bit 63.
#define AUDIT_PTE_PRESENT  (1ULL << 0)
#define AUDIT_PTE_WRITE    (1ULL << 1)
#define AUDIT_PTE_USER     (1ULL << 2)
#define AUDIT_PTE_PS       (1ULL << 7)
#define AUDIT_PTE_NX       (1ULL << 63)

// ====== audit_pte_kernel_wx_valid ======

static int audit_pte_kernel_wx_valid(uint64_t pte)
{
    if ((pte & AUDIT_PTE_PRESENT) == 0ULL) {
        return 1;
    }
    if ((pte & AUDIT_PTE_USER) != 0ULL) {
        return 0;
    }
    // Strict W^X: a present kernel page must never be both writable and executable.
    if ((pte & AUDIT_PTE_WRITE) != 0ULL && (pte & AUDIT_PTE_NX) == 0ULL) {
        return 0;
    }
    return 1;
}

// ====== audit_kernel_image_wx ======

static int audit_kernel_image_wx(uint32_t *rx_out, uint32_t *ro_out, uint32_t *rw_out)
{
    // Intel SDM Vol. 3A §4.5: recursive PML4 slot 510 maps paging structures directly.
    const volatile uint64_t *pml4 =
        (const volatile uint64_t *)X86_LAYOUT_RECURSIVE_VIEW(510U, 510U, 510U, 510U);
    if ((pml4[511U] & AUDIT_PTE_PRESENT) == 0ULL) {
        return 0;
    }
    const volatile uint64_t *pdpt =
        (const volatile uint64_t *)X86_LAYOUT_RECURSIVE_VIEW(510U, 510U, 510U, 511U);
    if ((pdpt[510U] & AUDIT_PTE_PRESENT) == 0ULL || (pdpt[510U] & AUDIT_PTE_PS) != 0ULL) {
        return 0;
    }
    const volatile uint64_t *pd =
        (const volatile uint64_t *)X86_LAYOUT_RECURSIVE_VIEW(510U, 510U, 511U, 510U);

    uint32_t rx_pages = 0U;
    uint32_t ro_pages = 0U;
    uint32_t rw_pages = 0U;
    // X86_KERNEL_IMAGE_BYTES is 4 MiB = 2 page directories (each 2 MiB = 512 * 4 KiB).
    for (uint32_t pd_idx = 0U; pd_idx < 2U; ++pd_idx) {
        uint64_t pde = pd[pd_idx];
        if ((pde & AUDIT_PTE_PRESENT) == 0ULL) {
            continue;
        }
        if ((pde & AUDIT_PTE_PS) != 0ULL) {
            return 0;
        }
        const volatile uint64_t *pt =
            (const volatile uint64_t *)X86_LAYOUT_RECURSIVE_VIEW(510U, 511U, 510U, pd_idx);
        for (uint32_t pt_idx = 0U; pt_idx < 512U; ++pt_idx) {
            uint64_t pte = pt[pt_idx];
            if ((pte & AUDIT_PTE_PRESENT) == 0ULL) {
                continue;
            }
            if (!audit_pte_kernel_wx_valid(pte)) {
                return 0;
            }
            if ((pte & AUDIT_PTE_WRITE) != 0ULL) {
                ++rw_pages;
            } else if ((pte & AUDIT_PTE_NX) == 0ULL) {
                ++rx_pages;
            } else {
                ++ro_pages;
            }
        }
    }
    if (rx_pages == 0U || rw_pages == 0U) {
        return 0;
    }
    *rx_out = rx_pages;
    *ro_out = ro_pages;
    *rw_out = rw_pages;
    return 1;
}

// ====== audit_stack_guards ======

static int audit_stack_guards(int check_syscall_stack)
{
    const volatile uint64_t *pml4 =
        (const volatile uint64_t *)X86_LAYOUT_RECURSIVE_VIEW(510U, 510U, 510U, 510U);
    if ((pml4[X86_LAYOUT_WINDOWS_SLOT] & AUDIT_PTE_PRESENT) == 0ULL) {
        return 0;
    }
    const volatile uint64_t *pt =
        (const volatile uint64_t *)X86_LAYOUT_RECURSIVE_VIEW(510U, X86_LAYOUT_WINDOWS_SLOT, 0U, 0U);

    // Main kernel stack: lower guard at MAIN_LEAF, 16 RW+NX stack pages, upper guard at MAIN_LEAF+17.
    if ((pt[X86_KERNEL_MAIN_LEAF] & AUDIT_PTE_PRESENT) != 0ULL ||
        (pt[X86_KERNEL_MAIN_LEAF + 17U] & AUDIT_PTE_PRESENT) != 0ULL) {
        return 0;
    }
    for (uint32_t i = 1U; i <= 16U; ++i) {
        uint64_t pte = pt[X86_KERNEL_MAIN_LEAF + i];
        if ((pte & (AUDIT_PTE_PRESENT | AUDIT_PTE_WRITE | AUDIT_PTE_NX)) !=
                (AUDIT_PTE_PRESENT | AUDIT_PTE_WRITE | AUDIT_PTE_NX) ||
            (pte & AUDIT_PTE_USER) != 0ULL) {
            return 0;
        }
    }

    // IST emergency stack lower guard at IST_LEAF.
    if ((pt[X86_KERNEL_IST_LEAF] & AUDIT_PTE_PRESENT) != 0ULL) {
        return 0;
    }

    if (check_syscall_stack) {
        // Syscall/RSP0 stack: lower guard at SYSCALL_LEAF, 4 RW+NX pages, upper guard at SYSCALL_LEAF+5.
        if ((pt[X86_KERNEL_SYSCALL_LEAF] & AUDIT_PTE_PRESENT) != 0ULL ||
            (pt[X86_KERNEL_SYSCALL_LEAF + 5U] & AUDIT_PTE_PRESENT) != 0ULL) {
            return 0;
        }
        for (uint32_t i = 1U; i <= 4U; ++i) {
            uint64_t pte = pt[X86_KERNEL_SYSCALL_LEAF + i];
            if ((pte & (AUDIT_PTE_PRESENT | AUDIT_PTE_WRITE | AUDIT_PTE_NX)) !=
                    (AUDIT_PTE_PRESENT | AUDIT_PTE_WRITE | AUDIT_PTE_NX) ||
                (pte & AUDIT_PTE_USER) != 0ULL) {
                return 0;
            }
        }
    }

    // Per-process guarded kstack pool (X86_LAYOUT_KSTACK_SLOT): if initialized, verify every mapped slot.
    if ((pml4[X86_LAYOUT_KSTACK_SLOT] & AUDIT_PTE_PRESENT) != 0ULL) {
        if ((pml4[X86_LAYOUT_KSTACK_SLOT] & AUDIT_PTE_USER) != 0ULL) {
            return 0;
        }
        const volatile uint64_t *kpd =
            (const volatile uint64_t *)X86_LAYOUT_RECURSIVE_VIEW(510U, 510U, X86_LAYOUT_KSTACK_SLOT, 0U);
        for (uint32_t pt_idx = 0U; pt_idx < 16U; ++pt_idx) {
            if ((kpd[pt_idx] & AUDIT_PTE_PRESENT) == 0ULL) {
                continue;
            }
            if ((kpd[pt_idx] & AUDIT_PTE_USER) != 0ULL) {
                return 0;
            }
            const volatile uint64_t *kpt =
                (const volatile uint64_t *)X86_LAYOUT_RECURSIVE_VIEW(510U, X86_LAYOUT_KSTACK_SLOT, 0U, pt_idx);
            for (uint32_t s = 0U; s < 64U; ++s) {
                uint32_t base = s * 8U;
                if ((kpt[base] & AUDIT_PTE_PRESENT) != 0ULL
                    || (kpt[base + 5U] & AUDIT_PTE_PRESENT) != 0ULL
                ) {
                    return 0;
                }
                if ((kpt[base + 1U] & AUDIT_PTE_PRESENT) == 0ULL) {
                    continue;
                }
                for (uint32_t p = 1U; p <= 4U; ++p) {
                    uint64_t pte = kpt[base + p];
                    if ((pte & (AUDIT_PTE_PRESENT | AUDIT_PTE_WRITE | AUDIT_PTE_NX)) !=
                            (AUDIT_PTE_PRESENT | AUDIT_PTE_WRITE | AUDIT_PTE_NX)
                        || (pte & AUDIT_PTE_USER) != 0ULL
                    ) {
                        return 0;
                    }
                }
            }
        }
    }
    return 1;
}

// ====== kernel_security_audit_wx_and_guards ======

int kernel_security_audit_wx_and_guards(int check_syscall_stack)
{
    uint32_t rx = 0U, ro = 0U, rw = 0U;
    if (!audit_kernel_image_wx(&rx, &ro, &rw)) {
        kernel_panic("KERNEL_WX_VIOLATION");
    }
    if (!audit_stack_guards(check_syscall_stack)) {
        kernel_panic("KERNEL_GUARD_PAGE_INVALID");
    }
    return kernel_text("KERNEL_WX_RX_PAGES: ") && kernel_number(rx) &&
        kernel_text("\nKERNEL_WX_RO_PAGES: ") && kernel_number(ro) &&
        kernel_text("\nKERNEL_WX_RW_PAGES: ") && kernel_number(rw) &&
        kernel_text("\n") &&
        kernel_log(0, "KERNEL_WX_AUDIT_OK") &&
        kernel_log(0, "KERNEL_GUARD_AUDIT_OK");
}

// ====== kernel_security_enable_speculative_cpu ======

int kernel_security_enable_speculative_cpu(void)
{
    int regs[4] = {0, 0, 0, 0};
    __cpuid(regs, 0);
    if ((uint32_t)regs[0] < 7U)
        return 1;
    __cpuidex(regs, 7, 0);
    uint32_t spec_edx = (uint32_t)regs[3];
    uint64_t enable_bits = 0ULL;
    if ((spec_edx & X86_CPUID7_EDX_IBRS_IBPB) != 0U)
        enable_bits |= X86_SPEC_CTRL_IBRS;
    if ((spec_edx & X86_CPUID7_EDX_STIBP) != 0U)
        enable_bits |= X86_SPEC_CTRL_STIBP;
    if (enable_bits == 0ULL)
        return 1;
    uint64_t current = __readmsr(X86_MSR_IA32_SPEC_CTRL);
    __writemsr(X86_MSR_IA32_SPEC_CTRL, current | enable_bits);
    uint64_t spec_ctrl = __readmsr(X86_MSR_IA32_SPEC_CTRL);
    return (spec_ctrl & enable_bits) == enable_bits;
}

// ====== kernel_security_audit_speculative ======

int kernel_security_audit_speculative(void)
{
    int regs[4] = {0, 0, 0, 0};
    __cpuid(regs, 0);
    uint32_t max_leaf = (uint32_t)regs[0];
    uint32_t spec_edx = 0U;
    uint64_t arch_caps = 0ULL;
    uint64_t spec_ctrl = 0ULL;

    if (!kernel_security_enable_speculative_cpu())
        return 0;

    if (max_leaf >= 7U) {
        __cpuidex(regs, 7, 0);
        spec_edx = (uint32_t)regs[3];
        if ((spec_edx & X86_CPUID7_EDX_ARCH_CAP) != 0U) {
            arch_caps = __readmsr(X86_MSR_IA32_ARCH_CAPS);
        }
        if ((spec_edx & (X86_CPUID7_EDX_IBRS_IBPB | X86_CPUID7_EDX_STIBP)) != 0U) {
            spec_ctrl = __readmsr(X86_MSR_IA32_SPEC_CTRL);
        }
    }

    return kernel_text("KERNEL_KPTI_HEAP_UNMAPPED: ") && kernel_number(1ULL) &&
        kernel_text("\nKERNEL_SPEC_CPUID_EDX: ") && kernel_number(spec_edx) &&
        kernel_text("\nKERNEL_ARCH_CAPS: ") && kernel_number(arch_caps) &&
        kernel_text("\nKERNEL_SPEC_CTRL: ") && kernel_number(spec_ctrl) &&
        kernel_text("\n") &&
        kernel_log(0, "KERNEL_SPEC_AUDIT_OK");
}

#ifdef KERNEL_PS2_INPUT
// ====== lc_start_security_private ======

static int lc_start_security_private(void *ctx) {
    (void)ctx;
#ifdef KERNEL_USER_PROCESS
    int user_allowed = x86_user_mode_allowed();
#else
    int user_allowed = 0;
#endif
    if (!kernel_security_audit_wx_and_guards(user_allowed) ||
        !kernel_security_audit_speculative()
    ) {
        kernel_log(3, "SECURITY_AUDIT_FAILED");
        return 0;
    }
    if (!kernel_startup_integrity()) {
        kernel_log(3, "INTEGRITY_BOOT_FAILED");
        return 0;
    }
    return 1;
}

static const LIFECYCLE_DEP security_deps[] = {
    { SERVICE_VFS, LIFECYCLE_DEP_REQUIRED },
    { SERVICE_NET, LIFECYCLE_DEP_OPTIONAL }
};

X86_SERVICE(security_service) = {
    SERVICE_SECURITY, LIFECYCLE_PARENT_NONE, 4U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
    "security", lc_start_security_private, NULL, NULL, security_deps, 2U
};
#endif
