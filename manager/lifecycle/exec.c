#include "internal.h"

// ====== stop_started_private ======

static int stop_started_private(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx) {
    if (!lifecycle_policy_intact() || !g_lifecycle_rt.Policy) {
        return LIFECYCLE_ERR_CORRUPT;
    }

    const LIFECYCLE_POLICY_HEADER *h = g_lifecycle_rt.Policy;
    const LIFECYCLE_POLICY_NODE *nodes = lifecycle_policy_nodes(h);
    const uint32_t *shutdown_order = lifecycle_policy_shutdown(h);

    g_lifecycle_rt.Phase = LC_STOPPING;
    int any_stop_failed = 0;
    uint64_t total_t0 = lifecycle_read_clock(clock_ms, clock_ctx);
    for (uint32_t step = 0U; step < h->PlannedCount; ++step) {
        uint32_t idx = shutdown_order[step];
        const LIFECYCLE_POLICY_NODE *pn = &nodes[idx];
        LIFECYCLE_RUNTIME_NODE *rn = &g_lifecycle_rt.Nodes[idx];
        if (rn->State != LIFECYCLE_STATE_STARTED &&
            rn->State != LIFECYCLE_STATE_DEGRADED
        ) {
            continue;
        }
        uint64_t t0 = lifecycle_read_clock(clock_ms, clock_ctx);
        int stop_ok = pn->StopFn ? pn->StopFn(pn->Context) : 1;
        uint64_t t1 = lifecycle_read_clock(clock_ms, clock_ctx);
        rn->StopMs = (t1 >= t0) ? (uint32_t)(t1 - t0) : 0U;
        if (!stop_ok) {
            rn->State = LIFECYCLE_STATE_FAILED;
            any_stop_failed = 1;
        }
        else {
            rn->State = LIFECYCLE_STATE_STOPPED;
        }
    }

    uint64_t total_t1 = lifecycle_read_clock(clock_ms, clock_ctx);
    g_lifecycle_rt.TotalStopMs = (total_t1 >= total_t0) ? (uint32_t)(total_t1 - total_t0) : 0U;
    if (any_stop_failed) {
        g_lifecycle_rt.Phase = LC_STOP_FAILED;
        return LIFECYCLE_ERR_STOP_FAILED;
    }

    g_lifecycle_rt.Phase = LC_STOPPED;
    return LIFECYCLE_OK;
}

// ====== rollback_private ======

static int rollback_private(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx, uint64_t start) {
    uint64_t end = lifecycle_read_clock(clock_ms, clock_ctx);
    g_lifecycle_rt.TotalStartMs = end >= start ? (uint32_t)(end - start) : 0U;

    int result = stop_started_private(clock_ms, clock_ctx);
    return result == LIFECYCLE_OK ? LIFECYCLE_ERR_START_FAILED : result;
}

// ====== node_state_by_id_private ======

static uint32_t node_state_by_id_private(const LIFECYCLE_POLICY_HEADER *h, uint32_t id) {
    const LIFECYCLE_POLICY_NODE *nodes = lifecycle_policy_nodes(h);
    for (uint32_t i = 0U; i < h->NodeCount; ++i) {
        if (nodes[i].Spec.Id == id) {
            return g_lifecycle_rt.Nodes[i].State;
        }
    }
    return LIFECYCLE_STATE_FAILED;
}

// ====== deps_satisfied_private ======

static int deps_satisfied_private(const LIFECYCLE_POLICY_HEADER *h, const LIFECYCLE_POLICY_NODE *pn) {
    if (pn->Spec.ParentId != LIFECYCLE_PARENT_NONE) {
        if (node_state_by_id_private(h, pn->Spec.ParentId) != LIFECYCLE_STATE_STARTED) {
            return 0;
        }
    }
    const LIFECYCLE_RUST_EDGE *edges = lifecycle_policy_edges(h);
    int has_any = 0;
    int any_started = 0;
    for (uint32_t e = 0U; e < h->EdgeCount; ++e) {
        if (edges[e].FromId != pn->Spec.Id) {
            continue;
        }
        uint32_t st = node_state_by_id_private(h, edges[e].ToId);
        if (edges[e].Kind == LIFECYCLE_DEP_REQUIRED) {
            if (st != LIFECYCLE_STATE_STARTED) {
                return 0;
            }
        }
        else if (edges[e].Kind == LIFECYCLE_DEP_ANY_OF) {
            has_any = 1;
            if (st == LIFECYCLE_STATE_STARTED) {
                any_started = 1;
            }
        }
    }
    if (has_any && !any_started) {
        return 0;
    }
    return 1;
}

// ====== node_should_defer_private ======

static int node_should_defer_private(const LIFECYCLE_POLICY_HEADER *h, const LIFECYCLE_POLICY_NODE *pn) {
    if (h->Handoff.Profile != LIFECYCLE_PROFILE_FAST) {
        return 0;
    }
    if ((pn->Spec.Flags & LIFECYCLE_FLAG_ESSENTIAL) != 0U) {
        return 0;
    }
    if ((pn->Spec.Flags & LIFECYCLE_FLAG_DEFER_OK) != 0U) {
        return 1;
    }
    if (pn->Spec.ParentId != LIFECYCLE_PARENT_NONE &&
        node_state_by_id_private(h, pn->Spec.ParentId) == LIFECYCLE_STATE_DEFERRED
    ) {
        return 1;
    }
    const LIFECYCLE_RUST_EDGE *edges = lifecycle_policy_edges(h);
    int has_any = 0;
    int any_started = 0;
    int any_deferred = 0;
    for (uint32_t e = 0U; e < h->EdgeCount; ++e) {
        if (edges[e].FromId != pn->Spec.Id) {
            continue;
        }
        uint32_t st = node_state_by_id_private(h, edges[e].ToId);
        if (edges[e].Kind == LIFECYCLE_DEP_REQUIRED && st == LIFECYCLE_STATE_DEFERRED) {
            return 1;
        }
        if (edges[e].Kind == LIFECYCLE_DEP_ANY_OF) {
            has_any = 1;
            if (st == LIFECYCLE_STATE_STARTED) {
                any_started = 1;
            }
            else if (st == LIFECYCLE_STATE_DEFERRED) {
                any_deferred = 1;
            }
        }
    }
    return has_any && !any_started && any_deferred;
}

// ====== step_to_state_private ======

static uint32_t step_to_state_private(int rc) {
    if (rc == LIFECYCLE_STEP_DEGRADED) {
        return LIFECYCLE_STATE_DEGRADED;
    }
    return rc == LIFECYCLE_STEP_OK ? LIFECYCLE_STATE_STARTED : LIFECYCLE_STATE_FAILED;
}

// ====== lifecycle_run_startup ======

int lifecycle_run_startup(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx) {
    if (!lifecycle_policy_intact()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (!lifecycle_is_sealed()) {
        return LIFECYCLE_ERR_NOT_SEALED;
    }
    if (g_lifecycle_rt.Phase == LC_STOP_FAILED) {
        return LIFECYCLE_ERR_STOP_FAILED;
    }
    if (g_lifecycle_rt.Phase == LC_RUNNING) {
        return LIFECYCLE_OK;
    }
    if (g_lifecycle_rt.Phase != LC_READY) {
        return LIFECYCLE_ERR_INVALID;
    }

    const LIFECYCLE_POLICY_HEADER *h = g_lifecycle_rt.Policy;
    const LIFECYCLE_POLICY_NODE *nodes = lifecycle_policy_nodes(h);
    const uint32_t *startup_order = lifecycle_policy_startup(h);

    g_lifecycle_rt.Phase = LC_STARTING;
    uint64_t total_t0 = lifecycle_read_clock(clock_ms, clock_ctx);
    for (uint32_t step = 0U; step < h->PlannedCount; ++step) {
        uint32_t idx = startup_order[step];
        const LIFECYCLE_POLICY_NODE *pn = &nodes[idx];
        LIFECYCLE_RUNTIME_NODE *rn = &g_lifecycle_rt.Nodes[idx];
        if (node_should_defer_private(h, pn)) {
            rn->State = LIFECYCLE_STATE_DEFERRED;
            continue;
        }
        if (!deps_satisfied_private(h, pn)) {
            rn->State = LIFECYCLE_STATE_SKIPPED;
            if ((pn->Spec.Flags & LIFECYCLE_FLAG_ESSENTIAL) != 0U) {
                return rollback_private(clock_ms, clock_ctx, total_t0);
            }
            continue;
        }
        uint64_t t0 = lifecycle_read_clock(clock_ms, clock_ctx);
        int rc = pn->StartFn ? pn->StartFn(pn->Context) : LIFECYCLE_STEP_OK;
        uint32_t state = step_to_state_private(rc);

        while (state == LIFECYCLE_STATE_FAILED &&
               (pn->Spec.Flags & LIFECYCLE_FLAG_RECOVERABLE) != 0U &&
               rn->RetryCount < pn->MaxRetries
        ) {
            rn->State = LIFECYCLE_STATE_RECOVERING;
            rn->RetryCount++;
            rn->LastAttemptMs = lifecycle_read_clock(clock_ms, clock_ctx);
            g_lifecycle_rt.RecoveriesRun++;
            int clean = pn->StopFn ? pn->StopFn(pn->Context) : 1;
            if (!clean) {
                state = LIFECYCLE_STATE_FAILED;
                break;
            }
            rc = pn->StartFn ? pn->StartFn(pn->Context) : LIFECYCLE_STEP_OK;
            state = step_to_state_private(rc);
        }

        uint64_t t1 = lifecycle_read_clock(clock_ms, clock_ctx);
        rn->StartMs = (t1 >= t0) ? (uint32_t)(t1 - t0) : 0U;
        rn->State = state;

        if (state == LIFECYCLE_STATE_FAILED &&
            (pn->Spec.Flags & LIFECYCLE_FLAG_ESSENTIAL) != 0U
        ) {
            return rollback_private(clock_ms, clock_ctx, total_t0);
        }
    }

    uint64_t total_t1 = lifecycle_read_clock(clock_ms, clock_ctx);
    g_lifecycle_rt.TotalStartMs = (total_t1 >= total_t0) ? (uint32_t)(total_t1 - total_t0) : 0U;
    g_lifecycle_rt.Phase = LC_RUNNING;
    return LIFECYCLE_OK;
}

// ====== planned_index_by_id_private ======

static uint32_t planned_index_by_id_private(const LIFECYCLE_POLICY_HEADER *h, uint32_t id) {
    const LIFECYCLE_POLICY_NODE *nodes = lifecycle_policy_nodes(h);
    const uint32_t *startup = lifecycle_policy_startup(h);
    for (uint32_t s = 0U; s < h->PlannedCount; ++s) {
        if (nodes[startup[s]].Spec.Id == id) {
            return startup[s];
        }
    }
    return h->NodeCount;
}

// ====== wave_deps_done_private ======

static int wave_deps_done_private(const LIFECYCLE_POLICY_HEADER *h,
    const LIFECYCLE_POLICY_NODE *pn, const uint8_t *done) {
    if (pn->Spec.ParentId != LIFECYCLE_PARENT_NONE) {
        uint32_t pidx = planned_index_by_id_private(h, pn->Spec.ParentId);
        if (pidx < h->NodeCount && !done[pidx]) {
            return 0;
        }
    }
    const LIFECYCLE_RUST_EDGE *edges = lifecycle_policy_edges(h);
    for (uint32_t e = 0U; e < h->EdgeCount; ++e) {
        if (edges[e].FromId != pn->Spec.Id) {
            continue;
        }
        uint32_t tidx = planned_index_by_id_private(h, edges[e].ToId);
        if (tidx < h->NodeCount && !done[tidx]) {
            return 0;
        }
    }
    return 1;
}

// ====== finalize_node_start_private ======

static uint32_t finalize_node_start_private(const LIFECYCLE_POLICY_NODE *pn,
    LIFECYCLE_RUNTIME_NODE *rn, int initial_rc, uint32_t elapsed_ms,
    LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx) {
    uint32_t state = step_to_state_private(initial_rc);
    uint64_t t0 = lifecycle_read_clock(clock_ms, clock_ctx);

    while (state == LIFECYCLE_STATE_FAILED &&
           (pn->Spec.Flags & LIFECYCLE_FLAG_RECOVERABLE) != 0U &&
           rn->RetryCount < pn->MaxRetries
    ) {
        rn->State = LIFECYCLE_STATE_RECOVERING;
        rn->RetryCount++;
        rn->LastAttemptMs = lifecycle_read_clock(clock_ms, clock_ctx);
        g_lifecycle_rt.RecoveriesRun++;
        int clean = pn->StopFn ? pn->StopFn(pn->Context) : 1;
        if (!clean) {
            state = LIFECYCLE_STATE_FAILED;
            break;
        }
        int rc = pn->StartFn ? pn->StartFn(pn->Context) : LIFECYCLE_STEP_OK;
        state = step_to_state_private(rc);
    }

    uint64_t t1 = lifecycle_read_clock(clock_ms, clock_ctx);
    uint32_t retry_ms = (t1 >= t0) ? (uint32_t)(t1 - t0) : 0U;
    rn->StartMs = elapsed_ms + retry_ms;
    rn->State = state;
    return state;
}

// ====== lifecycle_run_startup_parallel ======

int lifecycle_run_startup_parallel(const LIFECYCLE_PARALLEL_EXEC *exec,
    LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx) {
    if (!exec ||
        !exec->RunBatch ||
        exec->MaxWorkers <= 1U
    ) {
        return lifecycle_run_startup(clock_ms, clock_ctx);
    }
    if (!lifecycle_policy_intact()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (!lifecycle_is_sealed()) {
        return LIFECYCLE_ERR_NOT_SEALED;
    }
    if (g_lifecycle_rt.Phase == LC_STOP_FAILED) {
        return LIFECYCLE_ERR_STOP_FAILED;
    }
    if (g_lifecycle_rt.Phase == LC_RUNNING) {
        return LIFECYCLE_OK;
    }
    if (g_lifecycle_rt.Phase != LC_READY) {
        return LIFECYCLE_ERR_INVALID;
    }

    const LIFECYCLE_POLICY_HEADER *h = g_lifecycle_rt.Policy;
    const LIFECYCLE_POLICY_NODE *nodes = lifecycle_policy_nodes(h);
    const uint32_t *startup_order = lifecycle_policy_startup(h);
    uint32_t n = h->NodeCount;
    uint32_t planned = h->PlannedCount;
    if (planned == 0U) {
        g_lifecycle_rt.Phase = LC_RUNNING;
        return LIFECYCLE_OK;
    }

    uint32_t items_bytes = lifecycle_align_up_u32(planned * (uint32_t)sizeof(LIFECYCLE_WORK_ITEM), 8U);
    uint32_t bsp_bytes = lifecycle_align_up_u32(planned * (uint32_t)sizeof(uint32_t), 4U);
    uint32_t total_ws = items_bytes + bsp_bytes + n;
    uint32_t ws_pages = lifecycle_pages_for_bytes(total_ws);

    unsigned char stack_ws[LIFECYCLE_MAX_NODES * (sizeof(LIFECYCLE_WORK_ITEM) + sizeof(uint32_t) + 1U) + 16U];
    unsigned char *ws = NULL;
    int ws_dynamic = 0;
    if (g_lifecycle_alloc_pages && g_lifecycle_free_pages) {
        ws = (unsigned char *)g_lifecycle_alloc_pages(g_lifecycle_alloc_ctx, ws_pages);
        if (!ws) {
            return LIFECYCLE_ERR_NOMEM;
        }
        lifecycle_zero_bytes(ws, (size_t)ws_pages * LIFECYCLE_PAGE_BYTES);
        ws_dynamic = 1;
    }
    else {
        if (total_ws > sizeof(stack_ws)) {
            return LIFECYCLE_ERR_NOMEM;
        }
        ws = stack_ws;
        lifecycle_zero_bytes(ws, total_ws);
    }

    LIFECYCLE_WORK_ITEM *par_items = (LIFECYCLE_WORK_ITEM *)ws;
    uint32_t *bsp_wave = (uint32_t *)(ws + items_bytes);
    uint8_t *done = ws + items_bytes + bsp_bytes;

    g_lifecycle_rt.Phase = LC_STARTING;
    uint64_t total_t0 = lifecycle_read_clock(clock_ms, clock_ctx);
    uint32_t completed = 0U;
    int essential_failed = 0;

    while (completed < planned && !essential_failed) {
        uint32_t par_count = 0U;
        uint32_t bsp_count = 0U;
        uint32_t wave_total = 0U;

        for (uint32_t s = 0U; s < planned; ++s) {
            uint32_t idx = startup_order[s];
            if (done[idx]) {
                continue;
            }
            const LIFECYCLE_POLICY_NODE *pn = &nodes[idx];
            if (!wave_deps_done_private(h, pn, done)) {
                continue;
            }
            ++wave_total;
            if (node_should_defer_private(h, pn)) {
                g_lifecycle_rt.Nodes[idx].State = LIFECYCLE_STATE_DEFERRED;
                done[idx] = 1U;
                ++completed;
                continue;
            }
            if (!deps_satisfied_private(h, pn)) {
                g_lifecycle_rt.Nodes[idx].State = LIFECYCLE_STATE_SKIPPED;
                done[idx] = 1U;
                ++completed;
                if ((pn->Spec.Flags & LIFECYCLE_FLAG_ESSENTIAL) != 0U) {
                    essential_failed = 1;
                    break;
                }
                continue;
            }
            int can_parallel = (pn->Spec.Flags & LIFECYCLE_FLAG_PARALLEL) != 0U &&
                               (pn->Spec.Flags & LIFECYCLE_FLAG_BSP_ONLY) == 0U;
            if (can_parallel) {
                par_items[par_count].NodeIndex = idx;
                par_items[par_count].StartFn = pn->StartFn;
                par_items[par_count].Context = pn->Context;
                par_items[par_count].Result = LIFECYCLE_STEP_NOT_RUN;
                par_items[par_count].ElapsedMs = 0U;
                ++par_count;
            }
            else {
                bsp_wave[bsp_count++] = idx;
            }
        }

        if (essential_failed || wave_total == 0U) {
            if (wave_total == 0U) {
                essential_failed = 1;
            }
            break;
        }

        if (par_count > 1U) {
            int batch_ok = exec->RunBatch(exec->Context, par_items, par_count, exec->MaxWorkers);
            for (uint32_t p = 0U; p < par_count; ++p) {
                if (par_items[p].Result == LIFECYCLE_STEP_NOT_RUN) {
                    batch_ok = 0;
                }
            }
            if (!batch_ok) {
                essential_failed = 1;
            }
            for (uint32_t p = 0U; p < par_count; ++p) {
                uint32_t idx = par_items[p].NodeIndex;
                const LIFECYCLE_POLICY_NODE *pn = &nodes[idx];
                int rc = par_items[p].Result;
                if (!batch_ok) {
                    g_lifecycle_rt.Nodes[idx].StartMs = par_items[p].ElapsedMs;
                    g_lifecycle_rt.Nodes[idx].State = rc == LIFECYCLE_STEP_NOT_RUN
                        ? LIFECYCLE_STATE_SKIPPED : step_to_state_private(rc);
                    continue;
                }
                uint32_t st = finalize_node_start_private(
                    pn, &g_lifecycle_rt.Nodes[idx], rc, par_items[p].ElapsedMs, clock_ms, clock_ctx);
                done[idx] = 1U;
                ++completed;
                if (st == LIFECYCLE_STATE_FAILED &&
                    (pn->Spec.Flags & LIFECYCLE_FLAG_ESSENTIAL) != 0U
                ) {
                    essential_failed = 1;
                }
            }
        }
        else if (par_count == 1U) {
            bsp_wave[bsp_count++] = par_items[0].NodeIndex;
        }

        for (uint32_t b = 0U; b < bsp_count && !essential_failed; ++b) {
            uint32_t idx = bsp_wave[b];
            const LIFECYCLE_POLICY_NODE *pn = &nodes[idx];
            uint64_t t0 = lifecycle_read_clock(clock_ms, clock_ctx);
            int rc = pn->StartFn ? pn->StartFn(pn->Context) : LIFECYCLE_STEP_OK;
            uint64_t t1 = lifecycle_read_clock(clock_ms, clock_ctx);
            uint32_t elapsed = (t1 >= t0) ? (uint32_t)(t1 - t0) : 0U;
            uint32_t st = finalize_node_start_private(
                pn, &g_lifecycle_rt.Nodes[idx], rc, elapsed, clock_ms, clock_ctx);
            done[idx] = 1U;
            ++completed;
            if (st == LIFECYCLE_STATE_FAILED &&
                (pn->Spec.Flags & LIFECYCLE_FLAG_ESSENTIAL) != 0U
            ) {
                essential_failed = 1;
            }
        }
    }

    if (ws_dynamic) {
        g_lifecycle_free_pages(g_lifecycle_alloc_ctx, ws, ws_pages);
    }
    if (essential_failed) {
        return rollback_private(clock_ms, clock_ctx, total_t0);
    }

    uint64_t total_t1 = lifecycle_read_clock(clock_ms, clock_ctx);
    g_lifecycle_rt.TotalStartMs = (total_t1 >= total_t0) ? (uint32_t)(total_t1 - total_t0) : 0U;
    g_lifecycle_rt.Phase = LC_RUNNING;
    return LIFECYCLE_OK;
}

// ====== lifecycle_run_deferred ======

int lifecycle_run_deferred(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx) {
    if (!lifecycle_policy_intact()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (!lifecycle_is_sealed()) {
        return LIFECYCLE_ERR_NOT_SEALED;
    }
    if (g_lifecycle_rt.Phase == LC_STOP_FAILED) {
        return LIFECYCLE_ERR_STOP_FAILED;
    }
    if (g_lifecycle_rt.Phase != LC_RUNNING) {
        return LIFECYCLE_ERR_INVALID;
    }

    const LIFECYCLE_POLICY_HEADER *h = g_lifecycle_rt.Policy;
    const LIFECYCLE_POLICY_NODE *nodes = lifecycle_policy_nodes(h);
    const uint32_t *startup_order = lifecycle_policy_startup(h);

    uint32_t pending = 0U;
    for (uint32_t s = 0U; s < h->PlannedCount; ++s) {
        if (g_lifecycle_rt.Nodes[startup_order[s]].State == LIFECYCLE_STATE_DEFERRED) {
            ++pending;
        }
    }
    if (pending == 0U) {
        return LIFECYCLE_OK;
    }

    g_lifecycle_rt.Phase = LC_STARTING;
    uint64_t total_t0 = lifecycle_read_clock(clock_ms, clock_ctx);
    for (uint32_t s = 0U; s < h->PlannedCount; ++s) {
        uint32_t idx = startup_order[s];
        const LIFECYCLE_POLICY_NODE *pn = &nodes[idx];
        LIFECYCLE_RUNTIME_NODE *rn = &g_lifecycle_rt.Nodes[idx];
        if (rn->State != LIFECYCLE_STATE_DEFERRED) {
            continue;
        }
        if (!deps_satisfied_private(h, pn)) {
            rn->State = LIFECYCLE_STATE_SKIPPED;
            continue;
        }
        uint64_t t0 = lifecycle_read_clock(clock_ms, clock_ctx);
        int rc = pn->StartFn ? pn->StartFn(pn->Context) : LIFECYCLE_STEP_OK;
        uint64_t t1 = lifecycle_read_clock(clock_ms, clock_ctx);
        uint32_t elapsed = (t1 >= t0) ? (uint32_t)(t1 - t0) : 0U;
        (void)finalize_node_start_private(pn, rn, rc, elapsed, clock_ms, clock_ctx);
    }

    uint64_t total_t1 = lifecycle_read_clock(clock_ms, clock_ctx);
    uint32_t extra_ms = (total_t1 >= total_t0) ? (uint32_t)(total_t1 - total_t0) : 0U;
    g_lifecycle_rt.TotalStartMs += extra_ms;
    g_lifecycle_rt.Phase = LC_RUNNING;
    return LIFECYCLE_OK;
}

// ====== lifecycle_run_deferred_parallel ======

int lifecycle_run_deferred_parallel(const LIFECYCLE_PARALLEL_EXEC *exec,
    LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx) {
    if (!exec ||
        !exec->RunBatch ||
        exec->MaxWorkers <= 1U
    ) {
        return lifecycle_run_deferred(clock_ms, clock_ctx);
    }
    if (!lifecycle_policy_intact()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (!lifecycle_is_sealed()) {
        return LIFECYCLE_ERR_NOT_SEALED;
    }
    if (g_lifecycle_rt.Phase == LC_STOP_FAILED) {
        return LIFECYCLE_ERR_STOP_FAILED;
    }
    if (g_lifecycle_rt.Phase != LC_RUNNING) {
        return LIFECYCLE_ERR_INVALID;
    }

    const LIFECYCLE_POLICY_HEADER *h = g_lifecycle_rt.Policy;
    const LIFECYCLE_POLICY_NODE *nodes = lifecycle_policy_nodes(h);
    const uint32_t *startup_order = lifecycle_policy_startup(h);
    uint32_t n = h->NodeCount;
    uint32_t planned = h->PlannedCount;

    uint32_t pending = 0U;
    for (uint32_t s = 0U; s < planned; ++s) {
        if (g_lifecycle_rt.Nodes[startup_order[s]].State == LIFECYCLE_STATE_DEFERRED) {
            ++pending;
        }
    }
    if (pending == 0U) {
        return LIFECYCLE_OK;
    }

    uint32_t items_bytes = lifecycle_align_up_u32(planned * (uint32_t)sizeof(LIFECYCLE_WORK_ITEM), 8U);
    uint32_t bsp_bytes = lifecycle_align_up_u32(planned * (uint32_t)sizeof(uint32_t), 4U);
    uint32_t total_ws = items_bytes + bsp_bytes + n;
    uint32_t ws_pages = lifecycle_pages_for_bytes(total_ws);

    unsigned char stack_ws[LIFECYCLE_MAX_NODES * (sizeof(LIFECYCLE_WORK_ITEM) + sizeof(uint32_t) + 1U) + 16U];
    unsigned char *ws = NULL;
    int ws_dynamic = 0;
    if (g_lifecycle_alloc_pages && g_lifecycle_free_pages) {
        ws = (unsigned char *)g_lifecycle_alloc_pages(g_lifecycle_alloc_ctx, ws_pages);
        if (!ws) {
            return LIFECYCLE_ERR_NOMEM;
        }
        lifecycle_zero_bytes(ws, (size_t)ws_pages * LIFECYCLE_PAGE_BYTES);
        ws_dynamic = 1;
    }
    else {
        if (total_ws > sizeof(stack_ws)) {
            return LIFECYCLE_ERR_NOMEM;
        }
        ws = stack_ws;
        lifecycle_zero_bytes(ws, total_ws);
    }

    LIFECYCLE_WORK_ITEM *par_items = (LIFECYCLE_WORK_ITEM *)ws;
    uint32_t *bsp_wave = (uint32_t *)(ws + items_bytes);
    uint8_t *done = ws + items_bytes + bsp_bytes;

    uint32_t completed = 0U;
    for (uint32_t s = 0U; s < planned; ++s) {
        uint32_t idx = startup_order[s];
        if (g_lifecycle_rt.Nodes[idx].State != LIFECYCLE_STATE_DEFERRED) {
            done[idx] = 1U;
            ++completed;
        }
    }

    g_lifecycle_rt.Phase = LC_STARTING;
    uint64_t total_t0 = lifecycle_read_clock(clock_ms, clock_ctx);
    int batch_failed = 0;

    while (completed < planned && !batch_failed) {
        uint32_t par_count = 0U;
        uint32_t bsp_count = 0U;
        uint32_t wave_total = 0U;

        for (uint32_t s = 0U; s < planned; ++s) {
            uint32_t idx = startup_order[s];
            if (done[idx]) {
                continue;
            }
            const LIFECYCLE_POLICY_NODE *pn = &nodes[idx];
            if (!wave_deps_done_private(h, pn, done)) {
                continue;
            }
            ++wave_total;
            if (!deps_satisfied_private(h, pn)) {
                g_lifecycle_rt.Nodes[idx].State = LIFECYCLE_STATE_SKIPPED;
                done[idx] = 1U;
                ++completed;
                continue;
            }
            int can_parallel = (pn->Spec.Flags & LIFECYCLE_FLAG_PARALLEL) != 0U &&
                               (pn->Spec.Flags & LIFECYCLE_FLAG_BSP_ONLY) == 0U;
            if (can_parallel) {
                par_items[par_count].NodeIndex = idx;
                par_items[par_count].StartFn = pn->StartFn;
                par_items[par_count].Context = pn->Context;
                par_items[par_count].Result = LIFECYCLE_STEP_NOT_RUN;
                par_items[par_count].ElapsedMs = 0U;
                ++par_count;
            }
            else {
                bsp_wave[bsp_count++] = idx;
            }
        }

        if (wave_total == 0U) {
            batch_failed = 1;
            break;
        }

        if (par_count > 1U) {
            int batch_ok = exec->RunBatch(exec->Context, par_items, par_count, exec->MaxWorkers);
            for (uint32_t p = 0U; p < par_count; ++p) {
                if (par_items[p].Result == LIFECYCLE_STEP_NOT_RUN) {
                    batch_ok = 0;
                }
            }
            if (!batch_ok) {
                batch_failed = 1;
            }
            for (uint32_t p = 0U; p < par_count; ++p) {
                uint32_t idx = par_items[p].NodeIndex;
                const LIFECYCLE_POLICY_NODE *pn = &nodes[idx];
                int rc = par_items[p].Result;
                if (!batch_ok) {
                    g_lifecycle_rt.Nodes[idx].StartMs = par_items[p].ElapsedMs;
                    g_lifecycle_rt.Nodes[idx].State = rc == LIFECYCLE_STEP_NOT_RUN
                        ? LIFECYCLE_STATE_SKIPPED : step_to_state_private(rc);
                    continue;
                }
                (void)finalize_node_start_private(
                    pn, &g_lifecycle_rt.Nodes[idx], rc, par_items[p].ElapsedMs, clock_ms, clock_ctx);
                done[idx] = 1U;
                ++completed;
            }
        }
        else if (par_count == 1U) {
            bsp_wave[bsp_count++] = par_items[0].NodeIndex;
        }

        for (uint32_t b = 0U; b < bsp_count && !batch_failed; ++b) {
            uint32_t idx = bsp_wave[b];
            const LIFECYCLE_POLICY_NODE *pn = &nodes[idx];
            uint64_t t0 = lifecycle_read_clock(clock_ms, clock_ctx);
            int rc = pn->StartFn ? pn->StartFn(pn->Context) : LIFECYCLE_STEP_OK;
            uint64_t t1 = lifecycle_read_clock(clock_ms, clock_ctx);
            uint32_t elapsed = (t1 >= t0) ? (uint32_t)(t1 - t0) : 0U;
            (void)finalize_node_start_private(
                pn, &g_lifecycle_rt.Nodes[idx], rc, elapsed, clock_ms, clock_ctx);
            done[idx] = 1U;
            ++completed;
        }
    }

    if (ws_dynamic) {
        g_lifecycle_free_pages(g_lifecycle_alloc_ctx, ws, ws_pages);
    }

    uint64_t total_t1 = lifecycle_read_clock(clock_ms, clock_ctx);
    uint32_t extra_ms = (total_t1 >= total_t0) ? (uint32_t)(total_t1 - total_t0) : 0U;
    g_lifecycle_rt.TotalStartMs += extra_ms;
    g_lifecycle_rt.Phase = LC_RUNNING;
    return batch_failed ? LIFECYCLE_ERR_START_FAILED : LIFECYCLE_OK;
}

// ====== lifecycle_recover_node ======

int lifecycle_recover_node(uint32_t id, LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx) {
    if (!lifecycle_policy_intact()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (!lifecycle_is_sealed()) {
        return LIFECYCLE_ERR_NOT_SEALED;
    }
    if (g_lifecycle_rt.Phase != LC_RUNNING) {
        return LIFECYCLE_ERR_INVALID;
    }

    const LIFECYCLE_POLICY_HEADER *h = g_lifecycle_rt.Policy;
    const LIFECYCLE_POLICY_NODE *nodes = lifecycle_policy_nodes(h);
    uint32_t idx = h->NodeCount;
    for (uint32_t i = 0U; i < h->NodeCount; ++i) {
        if (nodes[i].Spec.Id == id) {
            idx = i;
            break;
        }
    }
    if (idx >= h->NodeCount) {
        return LIFECYCLE_ERR_INVALID;
    }

    const LIFECYCLE_POLICY_NODE *pn = &nodes[idx];
    LIFECYCLE_RUNTIME_NODE *rn = &g_lifecycle_rt.Nodes[idx];
    if ((pn->Spec.Flags & LIFECYCLE_FLAG_RECOVERABLE) == 0U ||
        pn->MaxRetries == 0U
    ) {
        return LIFECYCLE_ERR_INVALID;
    }
    if (rn->State != LIFECYCLE_STATE_FAILED &&
        rn->State != LIFECYCLE_STATE_DEGRADED
    ) {
        return LIFECYCLE_ERR_INVALID;
    }
    if (rn->RetryCount >= pn->MaxRetries) {
        return LIFECYCLE_ERR_EXHAUSTED;
    }

    uint64_t now = lifecycle_read_clock(clock_ms, clock_ctx);
    if (rn->RetryCount > 0U &&
        pn->RetryCooldownMs > 0U &&
        (now < rn->LastAttemptMs || now - rn->LastAttemptMs < (uint64_t)pn->RetryCooldownMs)
    ) {
        return LIFECYCLE_ERR_COOLDOWN;
    }

    g_lifecycle_rt.Phase = LC_STARTING;
    rn->State = LIFECYCLE_STATE_RECOVERING;
    rn->RetryCount++;
    rn->LastAttemptMs = now;
    g_lifecycle_rt.RecoveriesRun++;

    int clean = pn->StopFn ? pn->StopFn(pn->Context) : 1;
    if (!clean) {
        rn->State = LIFECYCLE_STATE_FAILED;
        g_lifecycle_rt.Phase = LC_RUNNING;
        return LIFECYCLE_ERR_STOP_FAILED;
    }

    int rc = pn->StartFn ? pn->StartFn(pn->Context) : LIFECYCLE_STEP_OK;
    rn->State = step_to_state_private(rc);
    g_lifecycle_rt.Phase = LC_RUNNING;
    return rn->State == LIFECYCLE_STATE_FAILED ? LIFECYCLE_ERR_START_FAILED : LIFECYCLE_OK;
}

// ====== lifecycle_run_shutdown ======

int lifecycle_run_shutdown(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx) {
    if (!lifecycle_policy_intact()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (!lifecycle_is_sealed()) {
        return LIFECYCLE_ERR_NOT_SEALED;
    }
    if (g_lifecycle_rt.Phase == LC_STOP_FAILED) {
        return LIFECYCLE_ERR_STOP_FAILED;
    }
    if (g_lifecycle_rt.Phase == LC_STOPPED) {
        return LIFECYCLE_OK;
    }
    if (g_lifecycle_rt.Phase != LC_RUNNING) {
        return LIFECYCLE_ERR_INVALID;
    }
    return stop_started_private(clock_ms, clock_ctx);
}

// ====== lifecycle_boot ======

int lifecycle_boot(const LIFECYCLE_BOOT *boot) {
    if (!boot ||
        !boot->Nodes ||
        !boot->Count ||
        boot->Count > LIFECYCLE_NODE_LIMIT ||
        !boot->Canary ||
        !boot->Protect
    ) {
        return LIFECYCLE_ERR_INVALID;
    }

    if (boot->AllocPages && boot->FreePages) {
        lifecycle_set_allocator(boot->AllocPages, boot->FreePages, boot->AllocContext);
    }

    int result = lifecycle_init(boot->Handoff);
    if (result != LIFECYCLE_OK) {
        return result;
    }
    result = lifecycle_set_canary(boot->Canary);
    if (result != LIFECYCLE_OK) {
        return result;
    }

    for (uint32_t i = 0U; i < boot->Count; ++i) {
        result = lifecycle_register(&boot->Nodes[i]);
        if (result != LIFECYCLE_OK) {
            return result;
        }
    }

    lifecycle_set_protect_ro(boot->Protect);
    result = lifecycle_seal();
    if (result != LIFECYCLE_OK) {
        return result;
    }
    if (boot->Parallel && boot->Parallel->RunBatch && boot->Parallel->MaxWorkers > 1U) {
        return lifecycle_run_startup_parallel(boot->Parallel, boot->Clock, boot->ClockContext);
    }
    return lifecycle_run_startup(boot->Clock, boot->ClockContext);
}
