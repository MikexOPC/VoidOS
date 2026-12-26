#include <assert.h>
#include <intrin.h>
#include <setjmp.h>
#include <string.h>

#ifdef NDEBUG
#error Startup batch tests require active assertions
#endif

static int irq_enabled;
#define _enable()  (irq_enabled = 1)
#define _disable() (irq_enabled = 0)
#include "arch/x86/kernel/startup/batch.inl"
#undef _enable
#undef _disable

XIS_NATIVE xis_native;

static KERNEL_LOCK_WAIT      source;
static LIFECYCLE_WORK_ITEM  *held;
static uint32_t              ticks;
static uint32_t              reads;
static uint32_t              sends;
static uint32_t              complete_at;
static uint32_t              fail_send;
static uint32_t              fail_publish;
static uint32_t              hold_send;
static uint32_t              drop_send;
static uint32_t              fail_read;
static int                   no_source;
static uint32_t              calls[5];
static jmp_buf               stopped;
static const char           *expect_panic;
static uint32_t              simulated_bsp;
static uint32_t              stop_at;
static uint32_t              heartbeat_at;
static X86_LAPIC_MAPPING     sim_lapic_mapping;
static X86_LAPIC_TIMER       sim_lapic_owner;
static int                   sim_lapic_ready;
static BOOT_U32              sim_lapic_lvt;
static BOOT_U32              sim_lapic_div;
static BOOT_U32              sim_lapic_init;
static BOOT_U32              sim_lapic_curr;
static int                   sim_lapic_fail_write;
static int                   sim_lapic_fail_read;

// ====== sim_lapic_reset_private ======

static void sim_lapic_reset_private(void) {
    memset(&sim_lapic_mapping, 0, sizeof(sim_lapic_mapping));
    memset(&sim_lapic_owner, 0, sizeof(sim_lapic_owner));
    sim_lapic_owner.Mapping = &sim_lapic_mapping;
    sim_lapic_owner.Reload = 10000U;
    sim_lapic_ready = 1;
    sim_lapic_lvt = BSP_LAPIC_LVT_MASKED;
    sim_lapic_div = BSP_LAPIC_DIVIDE_16;
    sim_lapic_init = 0U;
    sim_lapic_curr = 0U;
    sim_lapic_fail_write = 0;
    sim_lapic_fail_read = 0;
}

// ====== sim_lapic_advance_ms_private ======

static void sim_lapic_advance_ms_private(uint64_t ms) {
    uint64_t dec = (ms * (uint64_t)sim_lapic_owner.Reload) / 10ULL;
    if (dec >= (uint64_t)sim_lapic_curr) {
        sim_lapic_curr = 0U;
    }
    else {
        sim_lapic_curr -= (BOOT_U32)dec;
    }
}

// ====== x86_timer_ready ======

int x86_timer_ready(void) {
    return sim_lapic_ready;
}

// ====== x86_timer_owner ======

X86_LAPIC_TIMER *x86_timer_owner(void) {
    return &sim_lapic_owner;
}

// ====== x86_timer_read ======

int x86_timer_read(const X86_LAPIC_MAPPING *mapping, BOOT_U32 offset, BOOT_U32 *output) {
    if (sim_lapic_fail_read ||
        mapping != &sim_lapic_mapping ||
        !output
    ) {
        return 0;
    }
    if (offset == 0x320U) {
        *output = sim_lapic_lvt;
        return 1;
    }
    if (offset == 0x3e0U) {
        *output = sim_lapic_div;
        return 1;
    }
    if (offset == 0x380U) {
        *output = sim_lapic_init;
        return 1;
    }
    if (offset == 0x390U) {
        *output = sim_lapic_curr;
        return 1;
    }
    return 0;
}

// ====== x86_timer_write ======

int x86_timer_write(const X86_LAPIC_MAPPING *mapping, BOOT_U32 offset, BOOT_U32 value) {
    if (sim_lapic_fail_write ||
        mapping != &sim_lapic_mapping
    ) {
        return 0;
    }
    if (offset == 0x320U) {
        sim_lapic_lvt = value;
        return 1;
    }
    if (offset == 0x3e0U) {
        sim_lapic_div = value;
        return 1;
    }
    if (offset == 0x380U) {
        sim_lapic_init = value;
        sim_lapic_curr = value;
        return 1;
    }
    return 0;
}

// ====== ks_boot_cpu ======

uint32_t ks_boot_cpu(void) {
    return simulated_bsp;
}

// ====== read_timer_private ======

static int read_timer_private(void *ctx, uint32_t *value) {
    (void)ctx;
    assert(++reads < 50U);
    if (reads == fail_read) {
        return 0;
    }
    ticks = (ticks + KERNEL_PM_TIMER_HZ) & source.Clock.Mask;
    *value = ticks;
    return 1;
}

// ====== x86_percpu_wait_current ======

const KERNEL_LOCK_WAIT *x86_percpu_wait_current(void) {
    return no_source ? NULL : &source;
}

// ====== startup_arch_clock_ms ======

uint64_t startup_arch_clock_ms(void) {
    return 0ULL;
}

// ====== xis_publish ======

uint64_t xis_publish(uint32_t index, uint32_t caller) {
    assert(index && index < xis_native.Count && caller == 0U);
    return index == fail_publish ? XIS_INVALID : index;
}

// ====== xis_native_send ======

int xis_native_send(uint32_t index) {
    ++sends;
    if (sends == hold_send) {
        assert(index == 1U && !held);
        held = x86_boot_claim(&g_ap_boot_slots[index]);
        assert(held);
    }
    else if (sends != drop_send &&
        sends != fail_send
    ) {
        x86_startup_ap_poll(index);
    }
    return sends != fail_send;
}

// ====== ks_pause ======

void ks_pause(void) {
    assert(!irq_enabled);
    if (reads == heartbeat_at) {
        assert(guard_clock_private() == (reads - 1ULL) * 1000ULL);
    }
    if (reads == stop_at) {
        ks_atomic_store_release(&guard_state, BSP_GUARD_STOP);
    }
    if (held &&
        reads >= complete_at
    ) {
        run_boot_item_private(held);
        held = NULL;
        x86_boot_finish(&g_ap_boot_slots[1]);
    }
}

// ====== kernel_panic ======

__declspec(noreturn) void kernel_panic(const char *reason) {
    assert(expect_panic && !strcmp(reason, expect_panic));
    longjmp(stopped, 1);
}

// ====== count_start_private ======

static int count_start_private(void *ctx) {
    uint32_t *count = ctx;
    assert(++*count == 1U);
    return LIFECYCLE_STEP_OK;
}

// ====== prepare_private ======

static void prepare_private(LIFECYCLE_WORK_ITEM *items) {
    held = NULL;
    ticks = reads = sends = 0U;
    complete_at = hold_send = drop_send = fail_send = fail_publish = 0U;
    fail_read = 0U;
    no_source = 0;
    memset(calls, 0, sizeof(calls));
    for (uint32_t i = 0U; i < 5U; ++i) {
        items[i] = (LIFECYCLE_WORK_ITEM){
            i, count_start_private, &calls[i], LIFECYCLE_STEP_NOT_RUN, 0U
        };
    }
}

// ====== verify_private ======

static void verify_private(LIFECYCLE_WORK_ITEM *items, uint32_t mask) {
    assert(!held && !irq_enabled);
    for (uint32_t i = 1U; i < xis_native.Count; ++i) {
        x86_startup_ap_poll(i);
        assert(!g_ap_boot_slots[i].Item);
        assert(ks_atomic_load_acquire(&g_ap_boot_slots[i].State) == AP_BOOT_IDLE);
    }
    for (uint32_t i = 0U; i < 5U; ++i) {
        uint32_t ran = (mask >> i) & 1U;
        assert(calls[i] == ran);
        assert(items[i].Result == (ran ? LIFECYCLE_STEP_OK : LIFECYCLE_STEP_NOT_RUN));
    }
}

// ====== test_bsp_guard_private ======

static void test_bsp_guard_private(void) {
    xis_native.Count = 1U;
    guard_begin_private();
    assert(!sends && startup_arch_parallel_workers() == 1U);
    guard_end_private();
    xis_native.Count = 4U;
    ks_atomic_store_release(&guard_state, BSP_GUARD_REQUESTED);
    assert(!guard_poll_private(1U));
    simulated_bsp = 1U;
    heartbeat_at = 20U;
    stop_at = 41U;
    assert(guard_poll_private(3U));
    assert(reads == 41U && ks_atomic_load_acquire(&guard_state) == BSP_GUARD_OFF);

    reads = 0U;
    simulated_bsp = 0U;
    ks_atomic_store_release(&guard_state, BSP_GUARD_REQUESTED);
    expect_panic = "LIFECYCLE_BSP_STALLED";
    if (!setjmp(stopped)) {
        (void)guard_poll_private(3U);
        assert(0 && "AP progress masked a stalled BSP");
    }
    assert(reads == 31U && ks_atomic_load_acquire(&guard_state) == BSP_GUARD_EXPIRED);

    reads = 0U;
    heartbeat_at = stop_at = 0U;
    fail_read = 3U;
    ks_atomic_store_release(&guard_state, BSP_GUARD_REQUESTED);
    expect_panic = "LIFECYCLE_BSP_CLOCK_FAILED";
    if (!setjmp(stopped)) {
        (void)guard_poll_private(3U);
        assert(0 && "broken clock accepted");
    }
    assert(reads == 3U);
    ks_atomic_store_release(&guard_state, BSP_GUARD_ACTIVE);
    assert(startup_arch_parallel_workers() == 3U);
    xis_native.Count = 2U;
    assert(startup_arch_parallel_workers() == 1U);
    xis_native.Count = 4U;
    ks_atomic_store_release(&guard_state, BSP_GUARD_OFF);
    reads = fail_read = 0U;
    fail_send = 1U;
    expect_panic = "LIFECYCLE_GUARD_SEND_FAILED";
    if (!setjmp(stopped)) {
        guard_begin_private();
        assert(0 && "failed guard dispatch accepted");
    }
    assert(sends == 1U && !reads);
    ks_atomic_store_release(&guard_state, BSP_GUARD_OFF);
    drop_send = 2U;
    expect_panic = "LIFECYCLE_GUARD_HANDSHAKE_FAILED";
    if (!setjmp(stopped)) {
        guard_begin_private();
        assert(0 && "boot started without guard acknowledgement");
    }
    assert(sends == 2U && reads == 11U);
    ks_atomic_store_release(&guard_state, BSP_GUARD_ACTIVE);
    if (!setjmp(stopped)) {
        guard_end_private();
        assert(0 && "guard released without acknowledgement");
    }
    assert(reads == 22U && ks_atomic_load_acquire(&guard_state) == BSP_GUARD_STOP);
    ks_atomic_store_release(&guard_state, BSP_GUARD_OFF);
    expect_panic = NULL;
}

// ====== test_bsp_clock_private ======

static void test_bsp_clock_private(void) {
    sim_lapic_reset_private();
    no_source = 1;
    assert(!bsp_clock_begin_private());
    assert(!bsp_wait.Source);
    no_source = 0;
    fail_read = 1U;
    assert(!bsp_clock_begin_private());
    assert(!bsp_wait.Source);
    fail_read = 0U;

    sim_lapic_ready = 0;
    assert(!bsp_clock_begin_private());
    assert(!bsp_wait.Source);
    sim_lapic_reset_private();

    sim_lapic_init = 1U;
    assert(!bsp_clock_begin_private());
    assert(!bsp_wait.Source);
    sim_lapic_reset_private();

    ticks = source.Clock.Mask - KERNEL_PM_TIMER_HZ;
    assert(bsp_clock_begin_private());
    assert(sim_lapic_init == BSP_LAPIC_SPAN);
    for (uint32_t seconds = 1U; seconds <= 12U; ++seconds) {
        sim_lapic_advance_ms_private(1000ULL);
        assert(bsp_clock_sample_private() == 1000ULL * seconds);
        assert(!bsp_wait.Watch.Lost);
        assert(sim_lapic_curr == BSP_LAPIC_SPAN);
    }

    fail_read = reads + 1U;
    sim_lapic_advance_ms_private(1000ULL);
    assert(bsp_clock_sample_private() == 12000ULL);
    assert(bsp_wait.Watch.Lost);
    assert(bsp_clock_sample_private() == 12000ULL);
    assert(reads == fail_read);
    fail_read = 0U;
    assert(bsp_clock_end_private() == 1);
    assert(sim_lapic_init == 0U && sim_lapic_curr == 0U);

    assert(bsp_clock_begin_private());
    sim_lapic_advance_ms_private(1000ULL);
    assert(bsp_clock_sample_private() == 1000ULL);
    ticks += 2U * KERNEL_PM_TIMER_HZ;
    sim_lapic_advance_ms_private(1000ULL);
    assert(bsp_clock_sample_private() == 1000ULL);
    assert(bsp_wait.Watch.Lost);
    assert(bsp_clock_end_private() == 1);
    assert(sim_lapic_init == 0U && sim_lapic_curr == 0U);

    /* D-014: 5.0 s gap (> 1 full 24-bit PM wrap) where PM delta wraps < Mask/2. */
    assert(bsp_clock_begin_private());
    sim_lapic_advance_ms_private(1000ULL);
    assert(bsp_clock_sample_private() == 1000ULL);
    ticks = (ticks + 4U * KERNEL_PM_TIMER_HZ) & source.Clock.Mask;
    sim_lapic_advance_ms_private(5000ULL);
    assert(bsp_clock_sample_private() == 1000ULL);
    assert(bsp_wait.Watch.Lost);
    assert(bsp_clock_end_private() == 1);
    assert(sim_lapic_init == 0U && sim_lapic_curr == 0U);

    /* D-014: LAPIC one-shot counter saturated at 0 on extreme stall. */
    assert(bsp_clock_begin_private());
    sim_lapic_curr = 0U;
    assert(bsp_clock_sample_private() == 0ULL);
    assert(bsp_wait.Watch.Lost);
    assert(bsp_clock_end_private() == 1);
    assert(sim_lapic_init == 0U && sim_lapic_curr == 0U);

    /* D-014: LAPIC stop failure during bsp_clock_end_private panics cleanly. */
    assert(bsp_clock_begin_private());
    sim_lapic_fail_write = 1;
    expect_panic = "LIFECYCLE_BSP_CLOCK_STOP_FAILED";
    if (!setjmp(stopped)) {
        (void)bsp_clock_end_private();
        assert(0 && "LAPIC stop failure accepted");
    }
    expect_panic = NULL;
    sim_lapic_reset_private();
    bsp_wait.Source = NULL;
    reads = ticks = 0U;
}

// ====== main ======

int main(void) {
    static LIFECYCLE_WORK_ITEM items[5];
    source.Clock = (KERNEL_CLOCK){ read_timer_private, NULL, 0x00ffffffU, KERNEL_PM_TIMER_HZ };
    source.MaxPolls = 100U;
    xis_native.Count = 4U;
    ks_atomic_store_release(&xis_native.Published, 1U);
    test_bsp_clock_private();
    test_bsp_guard_private();

    prepare_private(items);
    no_source = 1;
    assert(startup_arch_parallel_workers() == 1U);
    assert(startup_arch_parallel_batch(NULL, items, 5U, 4U));
    assert(!sends && !reads);
    verify_private(items, 31U);

    prepare_private(items);
    drop_send = 1U;
    fail_read = 1U;
    assert(!startup_arch_parallel_batch(NULL, items, 2U, 2U));
    verify_private(items, 1U);

    prepare_private(items);
    hold_send = 1U;
    fail_read = 3U;
    complete_at = 5U;
    assert(!startup_arch_parallel_batch(NULL, items, 2U, 2U));
    verify_private(items, 3U);

    prepare_private(items);
    assert(startup_arch_parallel_batch(NULL, items, 5U, 2U));
    verify_private(items, 31U);

    prepare_private(items);
    fail_send = 2U;
    assert(!startup_arch_parallel_batch(NULL, items, 5U, 2U));
    verify_private(items, 3U);

    prepare_private(items);
    hold_send = 1U;
    fail_publish = 2U;
    complete_at = 3U;
    assert(!startup_arch_parallel_batch(NULL, items, 4U, 4U));
    verify_private(items, 2U);

    prepare_private(items);
    fail_send = hold_send = 1U;
    complete_at = 2U;
    assert(!startup_arch_parallel_batch(NULL, items, 2U, 2U));
    verify_private(items, 2U);

    prepare_private(items);
    drop_send = 1U;
    assert(!startup_arch_parallel_batch(NULL, items, 2U, 2U));
    assert(reads >= 11U);
    verify_private(items, 1U);

    prepare_private(items);
    hold_send = 1U;
    complete_at = 14U;
    assert(!startup_arch_parallel_batch(NULL, items, 2U, 2U));
    verify_private(items, 3U);

    prepare_private(items);
    hold_send = 1U;
    complete_at = UINT32_MAX;
    expect_panic = "LIFECYCLE_AP_DRAIN_FAILED";
    if (!setjmp(stopped)) {
        (void)startup_arch_parallel_batch(NULL, items, 2U, 2U);
        return 1;
    }
    assert(held == &items[1] && reads >= 22U);
    assert(ks_atomic_load_acquire(&g_ap_boot_slots[1].State) == AP_BOOT_RUNNING);
    return 0;
}
