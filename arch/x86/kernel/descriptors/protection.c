#include "protection.h"
#include "kernel/diagnostics/log.h"
#include <intrin.h>

// Intel SDM 3A §2.3: EFLAGS.AC is bit 18.
#define X86_EFLAGS_AC (1ULL << 18)

void x86_user_cpu_features(BOOT_U32 *max_leaf, BOOT_U32 *leaf7_ebx, BOOT_U32 *leaf7_ecx);
BOOT_U32 x86_user_protection_apply(BOOT_U64 bits);
BOOT_U64 x86_user_protection_bits(BOOT_U32 max_leaf, BOOT_U32 leaf7_ebx, BOOT_U32 leaf7_ecx);
BOOT_U32 x86_user_mode_permitted(BOOT_U64 bits);

static BOOT_U64 published;
static volatile BOOT_U32 allowed;
static volatile BOOT_U32 pcid_enabled;

// ====== cpu_supports_pcid_private ======

static int cpu_supports_pcid_private(void)
{
    // Intel SDM Vol. 2A, CPUID Leaf 01H: ECX[17] = PCID.
    int regs[4] = {0};
    __cpuid(regs, 1);
    return ((unsigned int)regs[2] & (1U << 17)) != 0U;
}

// ====== pcid_enable_local_private ======

static int pcid_enable_local_private(void)
{
    if (!cpu_supports_pcid_private())
        return 0;
    // Intel SDM Vol. 3A, §4.10.1: setting CR4.PCIDE requires CR3[11:0] == 0.
    BOOT_U64 cr3 = __readcr3();
    if ((cr3 & 0xFFFULL) != 0ULL)
        return 0;
    BOOT_U64 cr4 = __readcr4();
    if ((cr4 & X86_CR4_PCIDE) == 0ULL) {
        __writecr4(cr4 | X86_CR4_PCIDE);
        if ((__readcr4() & X86_CR4_PCIDE) == 0ULL)
            return 0;
    }
    __writecr3((cr3 & X86_CR3_ADDR_MASK) | X86_PCID_KERNEL);
    return (__readcr3() & 0xFFFULL) == X86_PCID_KERNEL;
}

// ====== cpu_bits ======

static BOOT_U64 cpu_bits(void)
{
    BOOT_U32 max_leaf, leaf7_ebx, leaf7_ecx;
    x86_user_cpu_features(&max_leaf, &leaf7_ebx, &leaf7_ecx);
    return x86_user_protection_bits(max_leaf, leaf7_ebx, leaf7_ecx);
}

// ====== x86_user_protection_boot ======

int x86_user_protection_boot(void)
{
    BOOT_U64 bits = cpu_bits();
    if ((__readeflags() & X86_EFLAGS_AC) || !x86_user_protection_apply(bits)) return 0;
    published = bits;
    allowed = x86_user_mode_permitted(bits);
    pcid_enabled = pcid_enable_local_private() ? 1U : 0U;
    if (!kernel_text("KERNEL_USER_PROTECTION: ") || !kernel_number(bits) || !kernel_text("\n")) return 0;
    if (!kernel_log(0, pcid_enabled ? "KERNEL_PCID_ENABLED" : "KERNEL_PCID_ABSENT")) return 0;
    return allowed ? kernel_log(0, "KERNEL_USER_MODE_ALLOWED") : kernel_log(2, "USER_MODE_DISABLED");
}

// ====== x86_user_protection_ap ======

int x86_user_protection_ap(void)
{
    BOOT_U64 bits = cpu_bits() & published;
    if (bits != published) allowed = 0;
    if ((__readeflags() & X86_EFLAGS_AC) || !x86_user_protection_apply(bits))
        return 0;
    if (pcid_enabled && !pcid_enable_local_private())
        return 0;
    return 1;
}

// ====== x86_user_mode_allowed ======

int x86_user_mode_allowed(void)
{
    return allowed != 0;
}

// ====== x86_user_pcid_enabled ======

int x86_user_pcid_enabled(void)
{
    return pcid_enabled != 0;
}
