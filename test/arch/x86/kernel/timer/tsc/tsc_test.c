#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <windows.h>
#include "arch/x86/kernel/timer/tsc/tsc.h"

// ====== stub_log_private ======

int kernel_text(const char *text)
{
    (void)text;
    return 1;
}

int kernel_number(uint64_t value)
{
    (void)value;
    return 1;
}

int kernel_log(uint32_t level, const char *message)
{
    (void)level;
    (void)message;
    return 1;
}

// ====== check_private ======

static void check_private(int cond, const char *expr, int line)
{
    if (!cond) {
        fprintf(stderr, "FAIL line %d: %s\n", line, expr);
        exit(1);
    }
}

#define CHECK(expr) check_private((expr) ? 1 : 0, #expr, __LINE__)

// ====== test_compute_mult_and_scale ======

static void test_compute_mult_and_scale(void)
{
    uint64_t mult = 0ULL;
    CHECK(!x86_tsc_compute_mult(0ULL, &mult));
    CHECK(!x86_tsc_compute_mult(X86_TSC_HZ_MIN - 1ULL, &mult));
    CHECK(!x86_tsc_compute_mult(X86_TSC_HZ_MAX + 1ULL, &mult));
    CHECK(!x86_tsc_compute_mult(3000000000ULL, NULL));

    static const uint64_t freqs[] = {
        X86_TSC_HZ_MIN,
        100000000ULL,
        2400000000ULL,
        3579545000ULL,
        5000000000ULL,
        X86_TSC_HZ_MAX
    };

    for (size_t i = 0; i < sizeof(freqs) / sizeof(freqs[0]); ++i) {
        uint64_t hz = freqs[i];
        CHECK(x86_tsc_compute_mult(hz, &mult));
        CHECK(mult > 0ULL);

        uint64_t one_sec_us = x86_tsc_scale_us(hz, mult);
        CHECK(one_sec_us >= 999998ULL && one_sec_us <= 1000002ULL);

        uint64_t one_day_ticks = hz * 86400ULL;
        uint64_t one_day_us = x86_tsc_scale_us(one_day_ticks, mult);
        uint64_t expected_day_us = 86400000000ULL;
        uint64_t diff = (one_day_us > expected_day_us)
            ? (one_day_us - expected_day_us)
            : (expected_day_us - one_day_us);
        CHECK(diff <= 250000ULL);
    }
}

// ====== test_cpuid15_formula ======

static void test_cpuid15_formula(void)
{
    uint64_t hz = 0ULL;
    CHECK(x86_tsc_hz_from_cpuid15(2U, 208U, 24000000U, &hz));
    CHECK(hz == 2496000000ULL);

    CHECK(x86_tsc_hz_from_cpuid15(2U, 300U, 25000000U, &hz));
    CHECK(hz == 3750000000ULL);

    CHECK(!x86_tsc_hz_from_cpuid15(0U, 208U, 24000000U, &hz));
    CHECK(!x86_tsc_hz_from_cpuid15(2U, 0U, 24000000U, &hz));
    CHECK(!x86_tsc_hz_from_cpuid15(2U, 208U, 0U, &hz));
    CHECK(!x86_tsc_hz_from_cpuid15(2U, 208U, 24000000U, NULL));
    CHECK(!x86_tsc_hz_from_cpuid15(1000U, 1U, 1000000U, &hz));
    CHECK(!x86_tsc_hz_from_cpuid15(1U, 10000U, 10000000U, &hz));
}

// ====== mock_clock_private ======

typedef struct {
    uint64_t  Ns;
    uint32_t  PmBase;
    uint32_t  PmMask;
    uint64_t  TscHz;
    uint64_t  TscBase;
    uint32_t  StepNs;
    int       StuckRef;
    int       StuckTsc;
    int       BackwardTsc;
    uint32_t  ReadCount;
    int       InjectJitterOnce;
} MOCK_CAL_ENV;

static int mock_pm_read_private(void *context, uint32_t *value)
{
    MOCK_CAL_ENV *env = (MOCK_CAL_ENV *)context;
    if (!env || !value)
        return 0;

    if (!env->StuckRef) {
        env->Ns += env->StepNs;
        if (env->InjectJitterOnce && env->ReadCount == 1U) {
            env->Ns += 5000000ULL;
            env->InjectJitterOnce = 0;
        }
    }
    ++env->ReadCount;

    uint64_t pm_ticks = (env->Ns * (uint64_t)KERNEL_PM_TIMER_HZ) / 1000000000ULL;
    *value = (uint32_t)((env->PmBase + pm_ticks) & env->PmMask);
    return 1;
}

static uint64_t mock_tsc_read_private(void *context)
{
    MOCK_CAL_ENV *env = (MOCK_CAL_ENV *)context;
    if (env->StuckTsc)
        return env->TscBase;
    if (env->BackwardTsc) {
        if (env->TscBase >= 1000ULL)
            env->TscBase -= 1000ULL;
        return env->TscBase;
    }
    uint64_t ticks = (env->Ns / 1000ULL) * (env->TscHz / 1000000ULL);
    return env->TscBase + ticks;
}

// ====== test_calibrate_with_ops ======

static void test_calibrate_with_ops(void)
{
    MOCK_CAL_ENV env = {
        0ULL,
        0x00FFFE00U,
        0x00FFFFFFU,
        3000000000ULL,
        123456789ULL,
        50000U,
        0,
        0,
        0,
        0U,
        1
    };
    KERNEL_CLOCK ref = {
        mock_pm_read_private,
        &env,
        0x00FFFFFFU,
        KERNEL_PM_TIMER_HZ
    };

    uint64_t measured = 0ULL;
    CHECK(x86_tsc_calibrate_with_ops(&ref, mock_tsc_read_private, &env, &measured));
    CHECK(measured >= 2970000000ULL && measured <= 3030000000ULL);

    // Stuck TSC must fail.
    env.Ns = 0ULL;
    env.StuckTsc = 1;
    CHECK(!x86_tsc_calibrate_with_ops(&ref, mock_tsc_read_private, &env, &measured));

    // Backward TSC must fail.
    env.StuckTsc = 0;
    env.BackwardTsc = 1;
    env.TscBase = 1000000ULL;
    CHECK(!x86_tsc_calibrate_with_ops(&ref, mock_tsc_read_private, &env, &measured));

    // Invalid args must fail.
    CHECK(!x86_tsc_calibrate_with_ops(NULL, mock_tsc_read_private, &env, &measured));
    CHECK(!x86_tsc_calibrate_with_ops(&ref, NULL, &env, &measured));
    CHECK(!x86_tsc_calibrate_with_ops(&ref, mock_tsc_read_private, &env, NULL));
}

// ====== qpc_clock_read_private ======

static int qpc_clock_read_private(void *context, uint32_t *value)
{
    (void)context;
    LARGE_INTEGER counter;
    if (!value || !QueryPerformanceCounter(&counter))
        return 0;
    *value = (uint32_t)counter.QuadPart;
    return 1;
}

// ====== test_live_host_cpu_tsc ======

static void test_live_host_cpu_tsc(void)
{
    LARGE_INTEGER freq;
    CHECK(QueryPerformanceFrequency(&freq));
    CHECK(freq.QuadPart > 0 && (uint64_t)freq.QuadPart <= UINT32_MAX);

    KERNEL_CLOCK qpc = {
        qpc_clock_read_private,
        NULL,
        0xffffffffU,
        (uint32_t)freq.QuadPart
    };

    int ok = x86_tsc_initialize(&qpc);
    if (!ok) {
        CHECK(!x86_tsc_ready());
        KERNEL_CLOCK clk = {0};
        CHECK(!x86_tsc_clock_init(&clk));
        printf("INFO tsc_host: host CPU has no Invariant TSC (fallback path verified)\n");
        return;
    }

    CHECK(x86_tsc_ready());
    uint64_t hz = x86_tsc_hz();
    CHECK(hz >= X86_TSC_HZ_MIN && hz <= X86_TSC_HZ_MAX);

    KERNEL_CLOCK clk = {0};
    CHECK(x86_tsc_clock_init(&clk));
    CHECK(clk.Mask == 0xffffffffU);
    CHECK(clk.Hz == X86_TSC_CLOCK_HZ);

    uint32_t t0 = 0U;
    uint32_t t1 = 0U;
    uint64_t ms0 = x86_tsc_uptime_ms();
    CHECK(kernel_clock_now(&clk, &t0));
    Sleep(50);
    CHECK(kernel_clock_now(&clk, &t1));
    uint64_t ms1 = x86_tsc_uptime_ms();

    uint32_t delta_us = kernel_clock_delta(&clk, t0, t1);
    uint64_t delta_ms = ms1 - ms0;
    CHECK(delta_us >= 35000U && delta_us <= 250000U);
    CHECK(delta_ms >= 35ULL && delta_ms <= 250ULL);
    printf("INFO tsc_host: live host CPU TSC ready hz=%llu source=%u sleep50ms=%u us\n",
        (unsigned long long)hz, x86_tsc_source(), delta_us);
}

// ====== main ======

int main(void)
{
    test_compute_mult_and_scale();
    test_cpuid15_formula();
    test_calibrate_with_ops();
    test_live_host_cpu_tsc();
    printf("PASS tsc_host\n");
    return 0;
}
