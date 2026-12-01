#ifndef OS_X86_TSC_H
#define OS_X86_TSC_H

#include <stdint.h>
#include "kernel/time/clock.h"

#define X86_TSC_CLOCK_HZ     1000000U
#define X86_TSC_HZ_MIN       10000000ULL
#define X86_TSC_HZ_MAX       20000000000ULL
#define X86_TSC_SCALE_SHIFT  32U

#define X86_TSC_SOURCE_NONE    0U
#define X86_TSC_SOURCE_CPUID15 1U
#define X86_TSC_SOURCE_PM_CAL  2U

typedef uint64_t (*X86_TSC_READ_FN)(void *context);

typedef struct {
    uint64_t  Hz;
    uint64_t  MultUs;
    uint64_t  BaseTsc;
    uint32_t  Ready;
    uint32_t  Source;
} X86_TSC_INFO;

// ====== x86_tsc_contract ======

int x86_tsc_compute_mult(uint64_t tsc_hz, uint64_t *mult_out);
uint64_t x86_tsc_scale_us(uint64_t delta_tsc, uint64_t mult);
int x86_tsc_hz_from_cpuid15(uint32_t eax, uint32_t ebx, uint32_t ecx, uint64_t *hz_out);
int x86_tsc_calibrate_with_ops(
    const KERNEL_CLOCK *ref_clock,
    X86_TSC_READ_FN read_tsc,
    void *tsc_ctx,
    uint64_t *hz_out
);

int x86_tsc_initialize(const KERNEL_CLOCK *ref_clock);
int x86_tsc_report(void);
int x86_tsc_ready(void);
uint64_t x86_tsc_hz(void);
uint32_t x86_tsc_source(void);
uint64_t x86_tsc_now_us(void);
uint64_t x86_tsc_uptime_ms(void);
int x86_tsc_clock_init(KERNEL_CLOCK *out);
int x86_tsc_clock_read(void *context, uint32_t *value);

#endif
