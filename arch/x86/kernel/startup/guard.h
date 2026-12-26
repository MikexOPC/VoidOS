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

// Intel SDM 253668-082US Vol. 3A 11.5.4: LVT Timer (+320h, bit 16 mask,
// bits 18:17=00 oneshot), Initial Count (+380h), Current Count (+390h,
// saturates at 0 in oneshot), Divide (+3E0h, 3 = /16).
#define BSP_LAPIC_LVT_MASKED 0x10041U
#define BSP_LAPIC_DIVIDE_16  3U
#define BSP_LAPIC_SPAN       0xFFFFFFFFU
#define BSP_LAPIC_MAX_10MS   200ULL

static uint64_t                 guard_state;
static uint64_t                 guard_elapsed_ms;
static X86_BOOT_WAIT            bsp_wait;
static const X86_LAPIC_MAPPING *bsp_lapic_mapping;
static uint32_t                 bsp_lapic_limit;
static BOOT_U32                 bsp_lapic_lvt_saved;
static BOOT_U32                 bsp_lapic_div_saved;

// ====== boot_elapsed_ms_private ======

static inline uint64_t boot_elapsed_ms_private(const X86_BOOT_WAIT *wait) {
    uint64_t ticks = wait->Watch.Total;
    uint64_t hz = wait->Source->Clock.Hz;
    return ticks / hz * 1000ULL + ticks % hz * 1000ULL / hz;
}

// ====== bsp_lapic_stop_private ======

static inline int bsp_lapic_stop_private(const X86_LAPIC_MAPPING *mapping,
    BOOT_U32 saved_lvt, BOOT_U32 saved_div) {
    BOOT_U32 lvt = 0U;
    BOOT_U32 div = 0U;
    BOOT_U32 init = 0U;
    BOOT_U32 curr = 0U;
    int masked = x86_timer_write(mapping, 0x320U, BSP_LAPIC_LVT_MASKED) &&
        x86_timer_read(mapping, 0x320U, &lvt) &&
        lvt == BSP_LAPIC_LVT_MASKED;
    int stopped = x86_timer_write(mapping, 0x380U, 0U) &&
        x86_timer_read(mapping, 0x380U, &init) &&
        init == 0U &&
        x86_timer_read(mapping, 0x390U, &curr) &&
        curr == 0U;
    int restored_div = x86_timer_write(mapping, 0x3e0U, saved_div) &&
        x86_timer_read(mapping, 0x3e0U, &div) &&
        div == saved_div;
    int restored_lvt = x86_timer_write(mapping, 0x320U, saved_lvt) &&
        x86_timer_read(mapping, 0x320U, &lvt) &&
        lvt == saved_lvt;
    return masked && stopped && restored_div && restored_lvt;
}

// ====== bsp_lapic_begin_private ======

static inline int bsp_lapic_begin_private(void) {
    if (!x86_timer_ready()) {
        return 0;
    }
    const X86_LAPIC_TIMER *owner = x86_timer_owner();
    if (!owner ||
        !owner->Mapping ||
        !owner->Reload
    ) {
        return 0;
    }
    uint64_t limit = BSP_LAPIC_MAX_10MS * (uint64_t)owner->Reload;
    if (!limit ||
        limit >= (uint64_t)BSP_LAPIC_SPAN
    ) {
        return 0;
    }
    BOOT_U32 saved_lvt = 0U;
    BOOT_U32 saved_div = 0U;
    BOOT_U32 lvt = 0U;
    BOOT_U32 divide = 0U;
    BOOT_U32 init = 0U;
    BOOT_U32 curr = 0U;
    if (!x86_timer_read(owner->Mapping, 0x320U, &saved_lvt) ||
        (saved_lvt & 0x10000U) == 0U ||
        !x86_timer_read(owner->Mapping, 0x3e0U, &saved_div) ||
        !x86_timer_read(owner->Mapping, 0x380U, &init) ||
        init != 0U ||
        !x86_timer_read(owner->Mapping, 0x390U, &curr) ||
        curr != 0U
    ) {
        return 0;
    }
    if (!x86_timer_write(owner->Mapping, 0x320U, BSP_LAPIC_LVT_MASKED) ||
        !x86_timer_read(owner->Mapping, 0x320U, &lvt) ||
        lvt != BSP_LAPIC_LVT_MASKED ||
        !x86_timer_write(owner->Mapping, 0x3e0U, BSP_LAPIC_DIVIDE_16) ||
        !x86_timer_read(owner->Mapping, 0x3e0U, &divide) ||
        divide != BSP_LAPIC_DIVIDE_16 ||
        !x86_timer_write(owner->Mapping, 0x380U, BSP_LAPIC_SPAN) ||
        !x86_timer_read(owner->Mapping, 0x380U, &init) ||
        init != BSP_LAPIC_SPAN
    ) {
        (void)bsp_lapic_stop_private(owner->Mapping, saved_lvt, saved_div);
        return 0;
    }
    bsp_lapic_lvt_saved = saved_lvt;
    bsp_lapic_div_saved = saved_div;
    bsp_lapic_mapping = owner->Mapping;
    bsp_lapic_limit = (uint32_t)limit;
    return 1;
}

// ====== bsp_clock_begin_private ======

static inline int bsp_clock_begin_private(void) {
    X86_BOOT_WAIT wait = {0};
    bsp_lapic_mapping = NULL;
    bsp_lapic_limit = 0U;
    if (!x86_boot_wait_begin(&wait, x86_percpu_wait_current())) {
        return 0;
    }
    if (wait.Source->Clock.Mask < 0xFFFFFFFFU &&
        !bsp_lapic_begin_private()
    ) {
        return 0;
    }
    bsp_wait = wait;
    return 1;
}

// ====== bsp_clock_sample_private ======

static inline uint64_t bsp_clock_sample_private(void) {
    uint64_t previous = bsp_wait.Watch.Total;
    if (!bsp_wait.Watch.Lost) {
        int ok = 1;
        if (bsp_lapic_mapping) {
            BOOT_U32 curr = 0U;
            BOOT_U32 init = 0U;
            ok = x86_timer_read(bsp_lapic_mapping, 0x390U, &curr) &&
                curr != 0U &&
                (BSP_LAPIC_SPAN - curr) < bsp_lapic_limit;
            if (ok) {
                ok = x86_boot_wait_sample(&bsp_wait) &&
                    x86_timer_write(bsp_lapic_mapping, 0x380U, BSP_LAPIC_SPAN) &&
                    x86_timer_read(bsp_lapic_mapping, 0x380U, &init) &&
                    init == BSP_LAPIC_SPAN;
            }
        }
        else {
            ok = x86_boot_wait_sample(&bsp_wait);
        }
        if (!ok) {
            bsp_wait.Watch.Total = previous;
            bsp_wait.Watch.Lost = 1U;
        }
    }
    return boot_elapsed_ms_private(&bsp_wait);
}

// ====== bsp_clock_end_private ======

static inline int bsp_clock_end_private(void) {
    int lost = bsp_wait.Watch.Lost != 0U;
    if (bsp_lapic_mapping) {
        const X86_LAPIC_MAPPING *mapping = bsp_lapic_mapping;
        BOOT_U32 saved_lvt = bsp_lapic_lvt_saved;
        BOOT_U32 saved_div = bsp_lapic_div_saved;
        bsp_lapic_mapping = NULL;
        bsp_lapic_limit = 0U;
        if (!bsp_lapic_stop_private(mapping, saved_lvt, saved_div)) {
            kernel_panic("LIFECYCLE_BSP_CLOCK_STOP_FAILED");
        }
    }
    bsp_wait.Source = NULL;
    return lost;
}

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
        uint64_t now = boot_elapsed_ms_private(&wait);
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
