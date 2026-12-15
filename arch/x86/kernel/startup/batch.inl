#include "batch.h"
#include "guard.h"
#include "services.h"
#include "arch/x86/kernel/cpu/percpu/clock/clock.h"
#include "arch/x86/kernel/cpu/percpu/service/native/native.h"
#include "kernel/startup/services.h"
#include "kernel/diagnostics/log.h"
#include <intrin.h>

static X86_AP_BOOT_SLOT g_ap_boot_slots[X86_PERCPU_CAPACITY];

// ====== run_boot_item_private ======

static void run_boot_item_private(LIFECYCLE_WORK_ITEM *item) {
    uint64_t start = startup_arch_clock_ms();
    item->Result = item->StartFn ? item->StartFn(item->Context) : LIFECYCLE_STEP_OK;
    uint64_t end = startup_arch_clock_ms();
    item->ElapsedMs = end >= start ? (uint32_t)(end - start) : 0U;
}

// ====== x86_startup_ap_poll ======

void x86_startup_ap_poll(uint32_t cpu) {
    if (!cpu ||
        cpu >= X86_PERCPU_CAPACITY
    ) {
        return;
    }
    if (guard_poll_private(cpu)) {
        return;
    }
    X86_AP_BOOT_SLOT *slot = &g_ap_boot_slots[cpu];
    LIFECYCLE_WORK_ITEM *item = x86_boot_claim(slot);
    if (item) {
        run_boot_item_private(item);
        x86_boot_finish(slot);
    }
}

// ====== startup_arch_parallel_workers ======

uint32_t startup_arch_parallel_workers(void) {
    if (!ks_atomic_load_acquire(&xis_native.Published) ||
        xis_native.Count < 2U ||
        !x86_percpu_wait_current()
    ) {
        return 1U;
    }
    uint32_t available = xis_native.Count;
    if (ks_atomic_load_acquire(&guard_state) >= BSP_GUARD_ACTIVE) {
        --available;
    }
    return available > 4U ? 4U : available;
}

// ====== join_boot_workers_private ======

static int join_boot_workers_private(uint32_t published, int dispatched,
    const KERNEL_LOCK_WAIT *source) {
    X86_BOOT_WAIT wait = {0};
    int timed = x86_boot_wait_begin(&wait, source);
    int aborting = !dispatched || !timed;

    for (uint32_t k = 1U; k <= published; ++k) {
        X86_AP_BOOT_SLOT *slot = &g_ap_boot_slots[k];
        while (!x86_boot_reclaim(slot, aborting)) {
            if (!timed ||
                x86_boot_wait_expired(&wait)
            ) {
                if (aborting) {
                    if (x86_boot_reclaim(slot, 1)) {
                        break;
                    }
                    kernel_panic("LIFECYCLE_AP_DRAIN_FAILED");
                }
                aborting = 1;
                timed = x86_boot_wait_begin(&wait, source);
                continue;
            }
            startup_wait_pause_private();
        }
    }
    return !aborting;
}

// ====== startup_arch_parallel_batch ======

int startup_arch_parallel_batch(void *exec_ctx, LIFECYCLE_WORK_ITEM *items,
    uint32_t count, uint32_t max_workers) {
    (void)exec_ctx;
    if (!items ||
        !count ||
        !max_workers
    ) {
        return 0;
    }
    uint32_t avail = startup_arch_parallel_workers();
    if (max_workers < avail) {
        avail = max_workers;
    }
    const KERNEL_LOCK_WAIT *source = x86_percpu_wait_current();
    for (uint32_t offset = 0U; offset < count;) {
        uint32_t chunk = count - offset;
        if (chunk > avail) {
            chunk = avail;
        }
        uint32_t published = 0U;
        int dispatched = 1;
        for (uint32_t k = 1U; k < chunk; ++k) {
            if (!x86_boot_publish(&g_ap_boot_slots[k], &items[offset + k])) {
                kernel_panic("LIFECYCLE_AP_SLOT_BUSY");
            }
            ++published;
            uint64_t token = xis_publish(k, 0U);
            if (!token ||
                token == XIS_INVALID ||
                !xis_native_send(k)
            ) {
                dispatched = 0;
                break;
            }
        }

        if (dispatched) {
            run_boot_item_private(&items[offset]);
        }
        if (published &&
            !join_boot_workers_private(published, dispatched, source)
        ) {
            return 0;
        }
        offset += chunk;
    }
    return 1;
}
