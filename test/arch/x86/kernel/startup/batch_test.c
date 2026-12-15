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

// ====== main ======

int main(void) {
    static LIFECYCLE_WORK_ITEM items[5];
    source.Clock = (KERNEL_CLOCK){ read_timer_private, NULL, 0x00ffffffU, KERNEL_PM_TIMER_HZ };
    source.MaxPolls = 100U;
    xis_native.Count = 4U;
    ks_atomic_store_release(&xis_native.Published, 1U);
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
