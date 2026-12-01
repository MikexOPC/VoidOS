#include "tsc.h"
#include <intrin.h>
#include "kernel/diagnostics/log.h"

#define X86_TSC_CAL_SAMPLES      3U
#define X86_TSC_CAL_MAX_ATTEMPTS 6U
#define X86_TSC_CAL_MAX_POLLS    20000000U

static X86_TSC_INFO x86_tsc_state;

// ====== read_tsc_hw_private ======

static uint64_t read_tsc_hw_private(void *context)
{
    (void)context;
    // Intel SDM Vol. 2B, LFENCE & RDTSC: serialize prior instructions before reading 64-bit IA32_TIME_STAMP_COUNTER.
    _mm_lfence();
    return __rdtsc();
}

// ====== cpu_has_invariant_tsc_private ======

static int cpu_has_invariant_tsc_private(void)
{
    int regs[4] = {0, 0, 0, 0};

    // Intel SDM Vol. 2A, CPUID Leaf 01H: EDX[4] = TSC supported.
    __cpuid(regs, 1);
    if (((uint32_t)regs[3] & (1U << 4)) == 0U)
        return 0;

    // Intel SDM Vol. 2A, CPUID Leaf 80000000H: EAX = maximum extended leaf.
    __cpuid(regs, (int)0x80000000U);
    if ((uint32_t)regs[0] < 0x80000007U)
        return 0;

    // Intel SDM Vol. 2A, CPUID Leaf 80000007H: EDX[8] = Invariant TSC across P/C/T-states.
    __cpuid(regs, (int)0x80000007U);
    return (((uint32_t)regs[3] & (1U << 8)) != 0U) ? 1 : 0;
}

// ====== probe_cpuid15_private ======

static int probe_cpuid15_private(uint64_t *hz_out)
{
    int regs[4] = {0, 0, 0, 0};
    if (!hz_out)
        return 0;

    // Intel SDM Vol. 2A, CPUID Leaf 00H: EAX = maximum basic leaf.
    __cpuid(regs, 0);
    if ((uint32_t)regs[0] < 0x15U)
        return 0;

    // Intel SDM Vol. 3B §20.7.3 & Vol. 2A, CPUID Leaf 15H: TSC / core crystal clock ratio.
    __cpuid(regs, 0x15);
    return x86_tsc_hz_from_cpuid15(
        (uint32_t)regs[0],
        (uint32_t)regs[1],
        (uint32_t)regs[2],
        hz_out
    );
}

// ====== mul_div_u64_private ======

static int mul_div_u64_private(uint64_t a, uint64_t b, uint64_t divisor, uint64_t *out)
{
    if (!divisor || !out)
        return 0;

    uint64_t hi = 0ULL;
    uint64_t lo = _umul128(a, b, &hi);
    if (hi >= divisor)
        return 0;

    uint64_t rem = 0ULL;
    *out = _udiv128(hi, lo, divisor, &rem);
    return 1;
}

// ====== x86_tsc_compute_mult ======

int x86_tsc_compute_mult(uint64_t tsc_hz, uint64_t *mult_out)
{
    if (!mult_out || tsc_hz < X86_TSC_HZ_MIN || tsc_hz > X86_TSC_HZ_MAX)
        return 0;

    uint64_t numerator = ((uint64_t)X86_TSC_CLOCK_HZ << X86_TSC_SCALE_SHIFT) + (tsc_hz / 2ULL);
    uint64_t mult = numerator / tsc_hz;
    if (!mult)
        return 0;

    *mult_out = mult;
    return 1;
}

// ====== x86_tsc_scale_us ======

uint64_t x86_tsc_scale_us(uint64_t delta_tsc, uint64_t mult)
{
    uint64_t hi = 0ULL;
    uint64_t lo = _umul128(delta_tsc, mult, &hi);
    return (hi << 32) | (lo >> 32);
}

// ====== x86_tsc_hz_from_cpuid15 ======

int x86_tsc_hz_from_cpuid15(uint32_t eax, uint32_t ebx, uint32_t ecx, uint64_t *hz_out)
{
    if (!hz_out || !eax || !ebx || !ecx)
        return 0;

    uint64_t product = (uint64_t)ecx * (uint64_t)ebx;
    uint64_t hz = product / (uint64_t)eax;
    if (hz < X86_TSC_HZ_MIN || hz > X86_TSC_HZ_MAX)
        return 0;

    *hz_out = hz;
    return 1;
}

// ====== calibrate_sample_private ======

static int calibrate_sample_private(
    const KERNEL_CLOCK *ref_clock,
    uint32_t target_ticks,
    X86_TSC_READ_FN read_tsc,
    void *tsc_ctx,
    uint64_t *hz_out
)
{
    uint32_t ref0 = 0U;
    uint32_t ref0_after = 0U;
    uint32_t ref1 = 0U;
    uint32_t ref1_after = 0U;

    if (!kernel_clock_now(ref_clock, &ref0))
        return 0;
    uint64_t tsc0 = read_tsc(tsc_ctx);
    if (!kernel_clock_now(ref_clock, &ref0_after))
        return 0;

    uint32_t start_jitter = kernel_clock_delta(ref_clock, ref0, ref0_after);
    if (start_jitter > target_ticks / 4U)
        return 0;

    uint32_t elapsed_ref = 0U;
    uint32_t poll = 0U;
    for (; poll < X86_TSC_CAL_MAX_POLLS; ++poll) {
        if (!kernel_clock_now(ref_clock, &ref1))
            return 0;
        elapsed_ref = kernel_clock_delta(ref_clock, ref0_after, ref1);
        if (elapsed_ref >= target_ticks)
            break;
        _mm_pause();
    }
    if (poll == X86_TSC_CAL_MAX_POLLS || elapsed_ref >= ref_clock->Mask / 2U)
        return 0;

    uint64_t tsc1 = read_tsc(tsc_ctx);
    if (!kernel_clock_now(ref_clock, &ref1_after))
        return 0;

    uint32_t end_jitter = kernel_clock_delta(ref_clock, ref1, ref1_after);
    if (end_jitter > target_ticks / 4U || tsc1 <= tsc0)
        return 0;

    uint32_t ref_mid = elapsed_ref + (start_jitter + end_jitter) / 2U;
    if (!ref_mid || ref_mid >= ref_clock->Mask / 2U)
        return 0;

    uint64_t delta_tsc = tsc1 - tsc0;
    uint64_t hz = 0ULL;
    if (!mul_div_u64_private(delta_tsc, (uint64_t)ref_clock->Hz, (uint64_t)ref_mid, &hz))
        return 0;
    if (hz < X86_TSC_HZ_MIN || hz > X86_TSC_HZ_MAX)
        return 0;

    *hz_out = hz;
    return 1;
}

// ====== x86_tsc_calibrate_with_ops ======

int x86_tsc_calibrate_with_ops(
    const KERNEL_CLOCK *ref_clock,
    X86_TSC_READ_FN read_tsc,
    void *tsc_ctx,
    uint64_t *hz_out
)
{
    if (!ref_clock || !ref_clock->Read || !ref_clock->Hz || !ref_clock->Mask || !read_tsc || !hz_out)
        return 0;

    uint32_t target_ticks = ref_clock->Hz / 100U;
    if (target_ticks < 16U)
        target_ticks = 16U;
    if (target_ticks >= ref_clock->Mask / 4U)
        return 0;

    uint64_t samples[X86_TSC_CAL_SAMPLES] = {0ULL, 0ULL, 0ULL};
    uint32_t collected = 0U;
    for (uint32_t attempt = 0U; attempt < X86_TSC_CAL_MAX_ATTEMPTS && collected < X86_TSC_CAL_SAMPLES; ++attempt) {
        uint64_t sample_hz = 0ULL;
        if (calibrate_sample_private(ref_clock, target_ticks, read_tsc, tsc_ctx, &sample_hz)) {
            samples[collected] = sample_hz;
            ++collected;
        }
    }
    if (collected < X86_TSC_CAL_SAMPLES)
        return 0;

    // Sort 3 samples and select the median to reject single-sample host/SMI jitter.
    if (samples[0] > samples[1]) {
        uint64_t tmp = samples[0];
        samples[0] = samples[1];
        samples[1] = tmp;
    }
    if (samples[1] > samples[2]) {
        uint64_t tmp = samples[1];
        samples[1] = samples[2];
        samples[2] = tmp;
    }
    if (samples[0] > samples[1]) {
        uint64_t tmp = samples[0];
        samples[0] = samples[1];
        samples[1] = tmp;
    }

    if (samples[2] > samples[0] * 2ULL)
        return 0;

    *hz_out = samples[1];
    return 1;
}

// ====== x86_tsc_initialize ======

int x86_tsc_initialize(const KERNEL_CLOCK *ref_clock)
{
    if (x86_tsc_state.Ready)
        return 1;

    x86_tsc_state.Hz = 0ULL;
    x86_tsc_state.MultUs = 0ULL;
    x86_tsc_state.BaseTsc = 0ULL;
    x86_tsc_state.Ready = 0U;
    x86_tsc_state.Source = X86_TSC_SOURCE_NONE;

    if (!cpu_has_invariant_tsc_private())
        return 0;

    uint64_t hz = 0ULL;
    uint32_t source = X86_TSC_SOURCE_NONE;
    if (probe_cpuid15_private(&hz)) {
        source = X86_TSC_SOURCE_CPUID15;
    } else if (ref_clock && x86_tsc_calibrate_with_ops(ref_clock, read_tsc_hw_private, NULL, &hz)) {
        source = X86_TSC_SOURCE_PM_CAL;
    } else {
        return 0;
    }

    uint64_t mult = 0ULL;
    if (!x86_tsc_compute_mult(hz, &mult))
        return 0;

    x86_tsc_state.Hz = hz;
    x86_tsc_state.MultUs = mult;
    x86_tsc_state.BaseTsc = read_tsc_hw_private(NULL);
    x86_tsc_state.Source = source;
    x86_tsc_state.Ready = 1U;
    return 1;
}

// ====== x86_tsc_report ======

int x86_tsc_report(void)
{
    if (!x86_tsc_state.Ready)
        return kernel_log(2, "KERNEL_TSC_ABSENT");

    return kernel_text("KERNEL_TSC_HZ: ") &&
        kernel_number(x86_tsc_state.Hz) &&
        kernel_text("\nKERNEL_TSC_SOURCE: ") &&
        kernel_number(x86_tsc_state.Source) &&
        kernel_text("\n") &&
        kernel_log(0, "KERNEL_TSC_READY");
}

// ====== x86_tsc_ready ======

int x86_tsc_ready(void)
{
    return x86_tsc_state.Ready != 0U;
}

// ====== x86_tsc_hz ======

uint64_t x86_tsc_hz(void)
{
    return x86_tsc_state.Ready ? x86_tsc_state.Hz : 0ULL;
}

// ====== x86_tsc_source ======

uint32_t x86_tsc_source(void)
{
    return x86_tsc_state.Ready ? x86_tsc_state.Source : X86_TSC_SOURCE_NONE;
}

// ====== x86_tsc_now_us ======

uint64_t x86_tsc_now_us(void)
{
    if (!x86_tsc_state.Ready)
        return 0ULL;

    uint64_t now = read_tsc_hw_private(NULL);
    if (now <= x86_tsc_state.BaseTsc)
        return 0ULL;

    return x86_tsc_scale_us(now - x86_tsc_state.BaseTsc, x86_tsc_state.MultUs);
}

// ====== x86_tsc_uptime_ms ======

uint64_t x86_tsc_uptime_ms(void)
{
    return x86_tsc_now_us() / 1000ULL;
}

// ====== x86_tsc_clock_read ======

int x86_tsc_clock_read(void *context, uint32_t *value)
{
    const X86_TSC_INFO *info = (const X86_TSC_INFO *)context;
    if (!info || info != &x86_tsc_state || !info->Ready || !value)
        return 0;

    uint64_t now = read_tsc_hw_private(NULL);
    uint64_t delta = (now > info->BaseTsc) ? (now - info->BaseTsc) : 0ULL;
    *value = (uint32_t)x86_tsc_scale_us(delta, info->MultUs);
    return 1;
}

// ====== x86_tsc_clock_init ======

int x86_tsc_clock_init(KERNEL_CLOCK *out)
{
    if (!out || !x86_tsc_state.Ready)
        return 0;

    out->Read = x86_tsc_clock_read;
    out->Context = &x86_tsc_state;
    out->Mask = 0xffffffffU;
    out->Hz = X86_TSC_CLOCK_HZ;
    return 1;
}
