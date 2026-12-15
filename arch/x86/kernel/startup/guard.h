#ifndef X86_STARTUP_GUARD_H
#define X86_STARTUP_GUARD_H

#include "batch.h"
#include "arch/x86/kernel/cpu/percpu/internal.h"
#include "arch/x86/kernel/cpu/percpu/clock/clock.h"
#include "arch/x86/kernel/cpu/percpu/service/native/native.h"
#include "kernel/diagnostics/log.h"
#include <intrin.h>

#define BSP_GUARD_OFF        0ULL
#define BSP_GUARD_REQUESTED  1ULL
#define BSP_GUARD_STOP       2ULL
#define BSP_GUARD_EXPIRED    3ULL
#define BSP_GUARD_ACTIVE     4ULL
#define BSP_GUARD_MS         (3ULL * AP_BOOT_TIMEOUT_MS)

static uint64_t guard_state;
static uint64_t guard_elapsed_ms;

// ====== startup_wait_pause_private ======

// Intel SDM 253668-082US Vol. 3A 6.8.1: STI defers INTR through the next instruction.
static inline void startup_wait_pause_private(void) {
    _enable();
    __nop();
    __nop();
    _disable();
    ks_pause();
}

// ====== guard_clock_private ======

static inline uint64_t guard_clock_private(void) {
    uint64_t state = ks_atomic_load_acquire(&guard_state);
    if (state >= BSP_GUARD_ACTIVE &&
        ks_boot_cpu() &&
        !ks_atomic_compare(&guard_state, state, state + 1ULL)
    ) {
        kernel_panic("LIFECYCLE_BSP_GUARD_LOST");
    }
    return ks_atomic_load_acquire(&guard_elapsed_ms);
}

// ====== guard_poll_private ======

static inline int guard_poll_private(uint32_t cpu) {
    if (ks_atomic_load_acquire(&guard_state) != BSP_GUARD_REQUESTED ||
        cpu + 1U != xis_native.Count
    ) {
        return 0;
    }
    X86_BOOT_WAIT wait = {0};
    if (!x86_boot_wait_begin(&wait, x86_percpu_wait_current())) {
        kernel_panic("LIFECYCLE_BSP_CLOCK_UNAVAILABLE");
    }
    uint64_t progress = BSP_GUARD_ACTIVE;
    uint64_t last_ms = 0ULL;
    ks_atomic_store_release(&guard_state, progress);
    for (;;) {
        uint64_t state = ks_atomic_load_acquire(&guard_state);
        if (state == BSP_GUARD_STOP) {
            ks_atomic_store_release(&guard_state, BSP_GUARD_OFF);
            return 1;
        }
        if (!x86_boot_wait_sample(&wait)) {
            kernel_panic("LIFECYCLE_BSP_CLOCK_FAILED");
        }
        uint64_t now = wait.Watch.Total * 1000ULL / wait.Source->Clock.Hz;
        ks_atomic_store_release(&guard_elapsed_ms, now);
        if (state != progress) {
            progress = state;
            last_ms = now;
        }
        if (now - last_ms >= BSP_GUARD_MS &&
            ks_atomic_compare(&guard_state, progress, BSP_GUARD_EXPIRED)
        ) {
            kernel_panic("LIFECYCLE_BSP_STALLED");
        }
        startup_wait_pause_private();
    }
}

// ====== guard_wait_private ======

static inline void guard_wait_private(uint64_t expected) {
    X86_BOOT_WAIT wait = {0};
    if (!x86_boot_wait_begin(&wait, x86_percpu_wait_current())) {
        kernel_panic("LIFECYCLE_GUARD_CLOCK_UNAVAILABLE");
    }
    while (ks_atomic_load_acquire(&guard_state) != expected) {
        if (x86_boot_wait_expired(&wait)) {
            kernel_panic("LIFECYCLE_GUARD_HANDSHAKE_FAILED");
        }
        startup_wait_pause_private();
    }
}

// ====== guard_begin_private ======

static inline void guard_begin_private(void) {
    if (!ks_atomic_load_acquire(&xis_native.Published) ||
        xis_native.Count < 2U
    ) {
        return;
    }
    uint32_t cpu = xis_native.Count - 1U;
    if (cpu >= X86_PERCPU_CAPACITY ||
        ks_atomic_load_acquire(&guard_state) != BSP_GUARD_OFF
    ) {
        kernel_panic("LIFECYCLE_GUARD_INVALID");
    }
    ks_atomic_store_release(&guard_elapsed_ms, 0ULL);
    ks_atomic_store_release(&guard_state, BSP_GUARD_REQUESTED);
    uint64_t token = xis_publish(cpu, 0U);
    if (!token ||
        token == XIS_INVALID ||
        !xis_native_send(cpu)
    ) {
        kernel_panic("LIFECYCLE_GUARD_SEND_FAILED");
    }
    guard_wait_private(BSP_GUARD_ACTIVE);
}

// ====== guard_end_private ======

static inline void guard_end_private(void) {
    uint64_t state = ks_atomic_load_acquire(&guard_state);
    if (state == BSP_GUARD_OFF) {
        return;
    }
    if (state < BSP_GUARD_ACTIVE ||
        !ks_atomic_compare(&guard_state, state, BSP_GUARD_STOP)
    ) {
        kernel_panic("LIFECYCLE_BSP_GUARD_LOST");
    }
    guard_wait_private(BSP_GUARD_OFF);
}

#endif
