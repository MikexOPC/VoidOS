#ifndef OS_X86_KERNEL_PROTECTION_H
#define OS_X86_KERNEL_PROTECTION_H
#include "kernel/boot/contract.h"

// Intel SDM Vol. 3A, §§2.5, 4.10.1, 4.10.4.1: CR4.PCIDE = bit 17, CR3.NOFLUSH = bit 63, PCID in bits 11:0.
#define X86_CR4_PCIDE      (1ULL << 17)
#define X86_CR3_NOFLUSH    (1ULL << 63)
#define X86_CR3_ADDR_MASK  0x000FFFFFFFFFF000ULL
#define X86_PCID_KERNEL    1ULL
#define X86_PCID_USER      2ULL

int x86_user_protection_boot(void);
int x86_user_protection_ap(void);
int x86_user_mode_allowed(void);
int x86_user_pcid_enabled(void);
#endif
