#ifndef X86_STARTUP_BATCH_H
#define X86_STARTUP_BATCH_H

#include "kernel/sync/internal.h"
#include "manager/lifecycle/lifecycle.h"

#define AP_BOOT_IDLE        0ULL
#define AP_BOOT_PENDING     1ULL
#define AP_BOOT_RUNNING     2ULL
#define AP_BOOT_DONE        3ULL
#define AP_BOOT_TIMEOUT_MS  10000ULL

typedef __declspec(align(64)) struct {
    LIFECYCLE_WORK_ITEM *Item;
    uint64_t             State;
    uint64_t             Pad[6];
} X86_AP_BOOT_SLOT;

typedef struct {
    KERNEL_STOPWATCH         Watch;
    const KERNEL_LOCK_WAIT  *Source;
    uint32_t                 Stalled;
} X86_BOOT_WAIT;

// ====== x86_boot_publish ======

static inline int x86_boot_publish(X86_AP_BOOT_SLOT *slot, LIFECYCLE_WORK_ITEM *item) {
    if (ks_atomic_load_acquire(&slot->State) != AP_BOOT_IDLE) {
        return 0;
    }
    slot->Item = item;
    ks_atomic_store_release(&slot->State, AP_BOOT_PENDING);
    return 1;
}

// ====== x86_boot_claim ======

static inline LIFECYCLE_WORK_ITEM *x86_boot_claim(X86_AP_BOOT_SLOT *slot) {
    if (ks_atomic_load_acquire(&slot->State) != AP_BOOT_PENDING ||
        !ks_atomic_compare(&slot->State, AP_BOOT_PENDING, AP_BOOT_RUNNING)
    ) {
        return NULL;
    }
    return slot->Item;
}

// ====== x86_boot_finish ======

static inline void x86_boot_finish(X86_AP_BOOT_SLOT *slot) {
    slot->Item = NULL;
    ks_atomic_store_release(&slot->State, AP_BOOT_DONE);
}

// ====== x86_boot_reclaim ======

static inline int x86_boot_reclaim(X86_AP_BOOT_SLOT *slot, int cancel) {
    if (cancel &&
        ks_atomic_compare(&slot->State, AP_BOOT_PENDING, AP_BOOT_IDLE)
    ) {
        slot->Item = NULL;
        return 1;
    }
    if (ks_atomic_load_acquire(&slot->State) != AP_BOOT_DONE) {
        return 0;
    }
    ks_atomic_store_release(&slot->State, AP_BOOT_IDLE);
    return 1;
}

// ====== x86_boot_wait_begin ======

static inline int x86_boot_wait_begin(X86_BOOT_WAIT *wait, const KERNEL_LOCK_WAIT *source) {
    wait->Source = source;
    wait->Stalled = 0U;
    return source && source->MaxPolls && kernel_stopwatch_start(&source->Clock, &wait->Watch);
}

// ====== x86_boot_wait_sample ======

static inline int x86_boot_wait_sample(X86_BOOT_WAIT *wait) {
    const KERNEL_CLOCK *clock = &wait->Source->Clock;
    uint64_t before = wait->Watch.Total;
    if (!kernel_stopwatch_sample(clock, &wait->Watch) ||
        wait->Watch.Lost
    ) {
        return 0;
    }
    if (before == wait->Watch.Total) {
        if (++wait->Stalled >= wait->Source->MaxPolls) {
            return 0;
        }
    }
    else {
        wait->Stalled = 0U;
    }
    return 1;
}

// ====== x86_boot_wait_expired ======

static inline int x86_boot_wait_expired(X86_BOOT_WAIT *wait) {
    return !x86_boot_wait_sample(wait) ||
        wait->Watch.Total >= AP_BOOT_TIMEOUT_MS * wait->Source->Clock.Hz / 1000ULL;
}

#endif
