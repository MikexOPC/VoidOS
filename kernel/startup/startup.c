#include "services.h"
#include "integrity/integrity.h"
#include "kernel/diagnostics/log.h"
#include "kernel/net/net.h"
#include "kernel/security/random.h"
#include "kernel/vfs/vfs.h"

// ====== integrity_check_vfs_private ======

static uint32_t integrity_check_vfs_private(void *ctx, uint32_t *err_out) {
    (void)ctx;
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs ||
        vfs->MountCount == 0U
    ) {
        if (err_out) {
            *err_out = 1U;
        }
        return INTEGRITY_STATE_FAILED;
    }
    return INTEGRITY_STATE_OK;
}

// ====== integrity_check_net_private ======

static uint32_t integrity_check_net_private(void *ctx, uint32_t *err_out) {
    (void)ctx;
    KERNEL_NET_INFO info = {0};
    if (!kernel_net_info(&info) ||
        !info.Present
    ) {
        return INTEGRITY_STATE_OK;
    }
    if (!info.LinkUp) {
        if (err_out) {
            *err_out = 1U;
        }
        return INTEGRITY_STATE_DEGRADED;
    }
    return INTEGRITY_STATE_OK;
}

// ====== integrity_recover_net_private ======

static int integrity_recover_net_private(void *ctx) {
    (void)ctx;
    kernel_net_poll();
    KERNEL_NET_INFO info = {0};
    return kernel_net_info(&info) && (!info.Present || info.LinkUp);
}

// ====== integrity_check_lifecycle_private ======

static uint32_t integrity_check_lifecycle_private(void *ctx, uint32_t *err_out) {
    (void)ctx;
    LIFECYCLE_STATS st = {0};
    if (lifecycle_stats(&st) != LIFECYCLE_OK ||
        !st.Sealed
    ) {
        if (err_out) {
            *err_out = 1U;
        }
        return INTEGRITY_STATE_FAILED;
    }
    if (st.FailedNodes > 0U) {
        if (err_out) {
            *err_out = st.FailedNodes;
        }
        return INTEGRITY_STATE_DEGRADED;
    }
    return INTEGRITY_STATE_OK;
}

// ====== kernel_startup_integrity ======

int kernel_startup_integrity(void) {
    uint64_t canary = 0ULL;
    if (integrity_init() != INTEGRITY_OK ||
        !kernel_random_u64(&canary) ||
        !canary ||
        integrity_set_canary(canary) != INTEGRITY_OK
    ) {
        return 0;
    }

    if (integrity_register("heap", INTEGRITY_PHASE_ESSENTIAL | INTEGRITY_PHASE_BACKGROUND,
            startup_arch_check_heap, NULL, NULL, NULL) != INTEGRITY_OK ||
        integrity_register("vfs", INTEGRITY_PHASE_ESSENTIAL,
            integrity_check_vfs_private, NULL, NULL, NULL) != INTEGRITY_OK ||
        integrity_register("net", INTEGRITY_PHASE_BACKGROUND,
            integrity_check_net_private, integrity_recover_net_private, NULL, NULL) != INTEGRITY_OK ||
        integrity_register("lifecycle", INTEGRITY_PHASE_BACKGROUND,
            integrity_check_lifecycle_private, NULL, NULL, NULL) != INTEGRITY_OK ||
        !startup_arch_register_checks()
    ) {
        return 0;
    }

    integrity_set_protect_ro(startup_arch_protect_ro);
    integrity_seal();
    if (!integrity_is_ro_protected() ||
        !integrity_run_boot_checks(startup_arch_clock_ms())
    ) {
        return 0;
    }
    return kernel_log(0, "KERNEL_INTEGRITY_BOOT_OK");
}

// ====== startup_clock_private ======

static uint64_t startup_clock_private(void *ctx) {
    (void)ctx;
    return startup_arch_clock_ms();
}

// ====== kernel_startup_services ======

int kernel_startup_services(const LIFECYCLE_BOOT_HANDOFF *handoff,
    const LIFECYCLE_NODE_DESC *nodes, uint32_t count) {
    uint64_t canary = 0ULL;
    if (!kernel_random_u64(&canary)) {
        return 0;
    }

    const LIFECYCLE_PARALLEL_EXEC parallel = {
        .RunBatch = startup_arch_parallel_batch,
        .Context = NULL,
        .MaxWorkers = startup_arch_parallel_workers()
    };
    const LIFECYCLE_BOOT boot = {
        .Handoff = handoff,
        .Nodes = nodes,
        .Count = count,
        .Canary = canary,
        .Protect = startup_arch_protect_ro,
        .Clock = startup_clock_private,
        .ClockContext = NULL,
        .AllocPages = startup_arch_alloc_pages,
        .FreePages = startup_arch_free_pages,
        .AllocContext = NULL,
        .Parallel = parallel.MaxWorkers > 1U ? &parallel : NULL
    };
    int result = lifecycle_boot(&boot);
    if (result != LIFECYCLE_OK) {
        if (result == LIFECYCLE_ERR_STOP_FAILED) {
            kernel_log(3, "KERNEL_LIFECYCLE_ROLLBACK_FAILED");
        }
        return 0;
    }
    LIFECYCLE_STATS st = {0};
    if (lifecycle_stats(&st) == LIFECYCLE_OK) {
        if (st.FailedNodes > 0U) {
            (void)kernel_log(1, "KERNEL_LIFECYCLE_BOOT_DEGRADED");
        }
        LIFECYCLE_NODE_STATUS slowest = {0};
        int has_slowest = 0;
        for (uint32_t i = 0U; i < st.RegisteredNodes; ++i) {
            LIFECYCLE_NODE_STATUS ns = {0};
            if (lifecycle_query_node(i, &ns) == LIFECYCLE_OK &&
                (ns.State == LIFECYCLE_STATE_STARTED || ns.State == LIFECYCLE_STATE_DEGRADED) &&
                (!has_slowest || ns.StartMs > slowest.StartMs)
            ) {
                slowest = ns;
                has_slowest = 1;
            }
        }
        if (!kernel_text("KERNEL_LIFECYCLE_WORKERS: ") ||
            !kernel_number(parallel.MaxWorkers) ||
            !kernel_text("\nKERNEL_LIFECYCLE_WAVES: ") ||
            !kernel_number(st.WaveCount) ||
            !kernel_text("\nKERNEL_LIFECYCLE_START_MS: ") ||
            !kernel_number(st.TotalStartMs) ||
            !kernel_text("\n") ||
            (has_slowest &&
                (!kernel_text("KERNEL_LIFECYCLE_SLOWEST: ") ||
                 !kernel_text(slowest.Name) ||
                 !kernel_text(" ") ||
                 !kernel_number(slowest.StartMs) ||
                 !kernel_text("\n")))
        ) {
            (void)kernel_services_shutdown(kernel_services_sync());
            return 0;
        }
    }
    if (!kernel_log(0, "KERNEL_LIFECYCLE_BOOT_OK")) {
        (void)kernel_services_shutdown(kernel_services_sync());
        return 0;
    }
    return 1;
}

// ====== kernel_services_poll ======

void kernel_services_poll(void) {
    startup_arch_poll();
    kernel_net_try_poll();
    integrity_poll_background(startup_arch_clock_ms());
}

// ====== kernel_services_sync ======

int kernel_services_sync(void) {
    KERNEL_VFS *vfs = kernel_vfs();
    int sync_status = vfs ? kernel_vfs_sync(vfs) : KERNEL_STORAGE_OK;

    if (sync_status != KERNEL_STORAGE_OK) {
        kernel_log(3, "KERNEL_VFS_SYNC_FAILED");
    }

    return sync_status == KERNEL_STORAGE_OK;
}

// ====== kernel_services_shutdown ======

int kernel_services_shutdown(int synced) {
    if (lifecycle_run_shutdown(startup_clock_private, NULL) != LIFECYCLE_OK) {
        kernel_log(3, "KERNEL_LIFECYCLE_SHUTDOWN_FAILED");
        return 0;
    }

    if (!synced) {
        return 0;
    }

    (void)kernel_log(0, "KERNEL_LIFECYCLE_SHUTDOWN_OK");
    return 1;
}
