#include "lifecycle.h"
#include <stddef.h>

// ====== Rust planner FFI ======

typedef struct {
    uint32_t  Id;
    uint32_t  ParentId;
    uint16_t  Weight;
    uint16_t  Subweight;
    uint32_t  Flags;
} LIFECYCLE_RUST_SPEC;

extern uint32_t lifecycle_handoff_checksum(const LIFECYCLE_BOOT_HANDOFF *handoff);
extern uint32_t lifecycle_handoff_validate(const LIFECYCLE_BOOT_HANDOFF *handoff);
extern int32_t lifecycle_plan_build(const LIFECYCLE_RUST_SPEC *specs,
                                    uint32_t count,
                                    uint16_t profile,
                                    uint16_t max_weight,
                                    uint32_t *startup_out,
                                    uint32_t *startup_count_out,
                                    uint32_t *shutdown_out,
                                    uint32_t *shutdown_count_out);

// ====== lifecycle internal store ======

#define LIFECYCLE_DEFAULT_CANARY 0x6C6966656379636CULL

typedef struct {
    LIFECYCLE_RUST_SPEC  Spec;
    char                 Name[LIFECYCLE_NAME_BYTES];
    LIFECYCLE_STEP_FN    StartFn;
    LIFECYCLE_STEP_FN    StopFn;
    void                *Context;
    uint32_t             State;
    uint32_t             StartMs;
    uint32_t             StopMs;
} LIFECYCLE_NODE;

typedef struct {
    uint64_t                HeadCanary;
    int                     Initialized;
    int                     Sealed;
    int                     StartupDone;
    int                     ShutdownDone;
    LIFECYCLE_BOOT_HANDOFF  Handoff;
    uint32_t                NodeCount;
    uint32_t                PlannedCount;
    uint32_t                TotalStartMs;
    uint32_t                TotalStopMs;
    uint32_t                StartupOrder[LIFECYCLE_MAX_NODES];
    uint32_t                ShutdownOrder[LIFECYCLE_MAX_NODES];
    LIFECYCLE_NODE          Nodes[LIFECYCLE_MAX_NODES];
    uint64_t                TailCanary;
} LIFECYCLE_STORE;

static LIFECYCLE_STORE g_lifecycle;
static uint64_t g_lifecycle_canary = LIFECYCLE_DEFAULT_CANARY;

// ====== zero_store_private ======

static void zero_store_private(void)
{
    unsigned char *dst = (unsigned char *)&g_lifecycle;
    for (size_t i = 0; i < sizeof(g_lifecycle); ++i)
        dst[i] = 0U;
}

// ====== copy_name_private ======

static void copy_name_private(char dst[LIFECYCLE_NAME_BYTES], const char *src)
{
    size_t i = 0;
    if (src) {
        while (i + 1U < LIFECYCLE_NAME_BYTES && src[i] != '\0') {
            dst[i] = src[i];
            ++i;
        }
    }
    while (i < LIFECYCLE_NAME_BYTES) {
        dst[i] = '\0';
        ++i;
    }
}

// ====== store_intact_private ======

static int store_intact_private(void)
{
    if (!g_lifecycle.Initialized)
        return 0;
    if (g_lifecycle.HeadCanary != g_lifecycle_canary ||
        g_lifecycle.TailCanary != (g_lifecycle_canary ^ 0xA5A5A5A5A5A5A5A5ULL))
        return 0;
    if (g_lifecycle.NodeCount > LIFECYCLE_MAX_NODES ||
        g_lifecycle.PlannedCount > g_lifecycle.NodeCount)
        return 0;
    return 1;
}

// ====== read_clock_private ======

static uint64_t read_clock_private(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx)
{
    return clock_ms ? clock_ms(clock_ctx) : 0ULL;
}

// ====== lifecycle_handoff_init ======

void lifecycle_handoff_init(LIFECYCLE_BOOT_HANDOFF *out,
                            uint16_t profile,
                            uint16_t max_weight,
                            uint32_t loader_boot_ms)
{
    if (!out)
        return;
    out->Magic = LIFECYCLE_HANDOFF_MAGIC;
    out->Version = LIFECYCLE_HANDOFF_VERSION;
    out->Profile = profile;
    out->MaxWeight = max_weight;
    out->Flags = 0U;
    out->LoaderBootMs = loader_boot_ms;
    out->Reserved = 0U;
    out->Checksum = lifecycle_handoff_checksum(out);
}

// ====== lifecycle_handoff_is_valid ======

int lifecycle_handoff_is_valid(const LIFECYCLE_BOOT_HANDOFF *in)
{
    return lifecycle_handoff_validate(in) != 0U ? 1 : 0;
}

// ====== lifecycle_init ======

int lifecycle_init(const LIFECYCLE_BOOT_HANDOFF *handoff)
{
    if (g_lifecycle.Initialized && g_lifecycle.Sealed)
        return LIFECYCLE_ERR_SEALED;
    LIFECYCLE_BOOT_HANDOFF chosen;
    if (handoff) {
        if (!lifecycle_handoff_is_valid(handoff))
            return LIFECYCLE_ERR_INVALID;
        chosen = *handoff;
    } else {
        lifecycle_handoff_init(&chosen, LIFECYCLE_PROFILE_ORDINARY, 4U, 0U);
    }

    zero_store_private();
    g_lifecycle_canary = LIFECYCLE_DEFAULT_CANARY;
    g_lifecycle.HeadCanary = g_lifecycle_canary;
    g_lifecycle.TailCanary = g_lifecycle_canary ^ 0xA5A5A5A5A5A5A5A5ULL;
    g_lifecycle.Handoff = chosen;
    g_lifecycle.Initialized = 1;
    return LIFECYCLE_OK;
}

// ====== lifecycle_set_canary ======

int lifecycle_set_canary(uint64_t canary)
{
    if (!store_intact_private())
        return LIFECYCLE_ERR_CORRUPT;
    if (g_lifecycle.Sealed)
        return LIFECYCLE_ERR_SEALED;
    if (canary == 0ULL)
        return LIFECYCLE_ERR_INVALID;
    g_lifecycle_canary = canary;
    g_lifecycle.HeadCanary = canary;
    g_lifecycle.TailCanary = canary ^ 0xA5A5A5A5A5A5A5A5ULL;
    return LIFECYCLE_OK;
}

// ====== lifecycle_register ======

int lifecycle_register(const LIFECYCLE_NODE_DESC *desc)
{
    if (!store_intact_private())
        return LIFECYCLE_ERR_CORRUPT;
    if (g_lifecycle.Sealed)
        return LIFECYCLE_ERR_SEALED;
    if (!desc || !desc->Name || desc->Name[0] == '\0' || desc->Weight == 0U ||
        desc->Id == LIFECYCLE_PARENT_NONE || (desc->Flags & ~LIFECYCLE_FLAGS_MASK) != 0U)
        return LIFECYCLE_ERR_INVALID;
    if (g_lifecycle.NodeCount >= LIFECYCLE_MAX_NODES)
        return LIFECYCLE_ERR_FULL;

    LIFECYCLE_NODE *node = &g_lifecycle.Nodes[g_lifecycle.NodeCount];
    node->Spec.Id = desc->Id;
    node->Spec.ParentId = desc->ParentId;
    node->Spec.Weight = desc->Weight;
    node->Spec.Subweight = desc->Subweight;
    node->Spec.Flags = desc->Flags;
    copy_name_private(node->Name, desc->Name);
    node->StartFn = desc->StartFn;
    node->StopFn = desc->StopFn;
    node->Context = desc->Context;
    node->State = LIFECYCLE_STATE_IDLE;
    node->StartMs = 0U;
    node->StopMs = 0U;
    g_lifecycle.NodeCount++;
    return LIFECYCLE_OK;
}

// ====== lifecycle_seal ======

int lifecycle_seal(void)
{
    if (!store_intact_private())
        return LIFECYCLE_ERR_CORRUPT;
    if (g_lifecycle.Sealed)
        return LIFECYCLE_OK;
    if (g_lifecycle.NodeCount == 0U)
        return LIFECYCLE_ERR_INVALID;

    LIFECYCLE_RUST_SPEC specs[LIFECYCLE_MAX_NODES];
    for (uint32_t i = 0; i < g_lifecycle.NodeCount; ++i)
        specs[i] = g_lifecycle.Nodes[i].Spec;

    uint32_t s_count = 0U;
    uint32_t d_count = 0U;
    int32_t rc = lifecycle_plan_build(specs,
                                      g_lifecycle.NodeCount,
                                      g_lifecycle.Handoff.Profile,
                                      g_lifecycle.Handoff.MaxWeight,
                                      g_lifecycle.StartupOrder,
                                      &s_count,
                                      g_lifecycle.ShutdownOrder,
                                      &d_count);
    if (rc != 0 || s_count != d_count || s_count > g_lifecycle.NodeCount)
        return LIFECYCLE_ERR_PLAN;

    for (uint32_t i = 0; i < g_lifecycle.NodeCount; ++i)
        g_lifecycle.Nodes[i].State = LIFECYCLE_STATE_SKIPPED;
    for (uint32_t i = 0; i < s_count; ++i) {
        uint32_t idx = g_lifecycle.StartupOrder[i];
        if (idx >= g_lifecycle.NodeCount)
            return LIFECYCLE_ERR_PLAN;
        g_lifecycle.Nodes[idx].State = LIFECYCLE_STATE_IDLE;
    }

    g_lifecycle.PlannedCount = s_count;
    g_lifecycle.Sealed = 1;
    return LIFECYCLE_OK;
}

// ====== lifecycle_run_startup ======

int lifecycle_run_startup(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx)
{
    if (!store_intact_private())
        return LIFECYCLE_ERR_CORRUPT;
    if (!g_lifecycle.Sealed)
        return LIFECYCLE_ERR_NOT_SEALED;
    if (g_lifecycle.StartupDone)
        return LIFECYCLE_OK;

    uint64_t total_t0 = read_clock_private(clock_ms, clock_ctx);
    for (uint32_t step = 0; step < g_lifecycle.PlannedCount; ++step) {
        uint32_t idx = g_lifecycle.StartupOrder[step];
        LIFECYCLE_NODE *node = &g_lifecycle.Nodes[idx];
        if (node->Spec.ParentId != LIFECYCLE_PARENT_NONE) {
            int parent_started = 0;
            for (uint32_t p = 0; p < g_lifecycle.NodeCount; ++p) {
                if (g_lifecycle.Nodes[p].Spec.Id == node->Spec.ParentId) {
                    parent_started = (g_lifecycle.Nodes[p].State == LIFECYCLE_STATE_STARTED);
                    break;
                }
            }
            if (!parent_started) {
                node->State = LIFECYCLE_STATE_SKIPPED;
                continue;
            }
        }
        uint64_t t0 = read_clock_private(clock_ms, clock_ctx);
        int ok = node->StartFn ? node->StartFn(node->Context) : 1;
        uint64_t t1 = read_clock_private(clock_ms, clock_ctx);
        node->StartMs = (t1 >= t0) ? (uint32_t)(t1 - t0) : 0U;

        if (!ok) {
            node->State = LIFECYCLE_STATE_FAILED;
            if ((node->Spec.Flags & LIFECYCLE_FLAG_ESSENTIAL) != 0U) {
                // Roll back already-started nodes in strict reverse order.
                for (uint32_t back = step; back > 0U; --back) {
                    uint32_t r_idx = g_lifecycle.StartupOrder[back - 1U];
                    LIFECYCLE_NODE *r_node = &g_lifecycle.Nodes[r_idx];
                    if (r_node->State == LIFECYCLE_STATE_STARTED) {
                        uint64_t s0 = read_clock_private(clock_ms, clock_ctx);
                        if (r_node->StopFn)
                            (void)r_node->StopFn(r_node->Context);
                        uint64_t s1 = read_clock_private(clock_ms, clock_ctx);
                        r_node->StopMs = (s1 >= s0) ? (uint32_t)(s1 - s0) : 0U;
                        r_node->State = LIFECYCLE_STATE_STOPPED;
                    }
                }
                uint64_t total_t1 = read_clock_private(clock_ms, clock_ctx);
                g_lifecycle.TotalStartMs = (total_t1 >= total_t0) ? (uint32_t)(total_t1 - total_t0) : 0U;
                return LIFECYCLE_ERR_START_FAILED;
            }
        } else {
            node->State = LIFECYCLE_STATE_STARTED;
        }
    }

    uint64_t total_t1 = read_clock_private(clock_ms, clock_ctx);
    g_lifecycle.TotalStartMs = (total_t1 >= total_t0) ? (uint32_t)(total_t1 - total_t0) : 0U;
    g_lifecycle.StartupDone = 1;
    return LIFECYCLE_OK;
}

// ====== lifecycle_run_shutdown ======

int lifecycle_run_shutdown(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx)
{
    if (!store_intact_private())
        return LIFECYCLE_ERR_CORRUPT;
    if (!g_lifecycle.Sealed)
        return LIFECYCLE_ERR_NOT_SEALED;
    if (g_lifecycle.ShutdownDone)
        return LIFECYCLE_OK;

    int any_stop_failed = 0;
    uint64_t total_t0 = read_clock_private(clock_ms, clock_ctx);
    for (uint32_t step = 0; step < g_lifecycle.PlannedCount; ++step) {
        uint32_t idx = g_lifecycle.ShutdownOrder[step];
        LIFECYCLE_NODE *node = &g_lifecycle.Nodes[idx];
        if (node->State != LIFECYCLE_STATE_STARTED)
            continue;
        uint64_t t0 = read_clock_private(clock_ms, clock_ctx);
        int stop_ok = node->StopFn ? node->StopFn(node->Context) : 1;
        uint64_t t1 = read_clock_private(clock_ms, clock_ctx);
        node->StopMs = (t1 >= t0) ? (uint32_t)(t1 - t0) : 0U;
        if (!stop_ok) {
            node->State = LIFECYCLE_STATE_FAILED;
            any_stop_failed = 1;
        } else {
            node->State = LIFECYCLE_STATE_STOPPED;
        }
    }

    uint64_t total_t1 = read_clock_private(clock_ms, clock_ctx);
    g_lifecycle.TotalStopMs = (total_t1 >= total_t0) ? (uint32_t)(total_t1 - total_t0) : 0U;
    g_lifecycle.ShutdownDone = 1;
    return any_stop_failed ? LIFECYCLE_ERR_STOP_FAILED : LIFECYCLE_OK;
}

// ====== lifecycle_query_node ======

int lifecycle_query_node(uint32_t index, LIFECYCLE_NODE_STATUS *out)
{
    if (!store_intact_private())
        return LIFECYCLE_ERR_CORRUPT;
    if (!out || index >= g_lifecycle.NodeCount)
        return LIFECYCLE_ERR_INVALID;

    const LIFECYCLE_NODE *node = &g_lifecycle.Nodes[index];
    out->Id = node->Spec.Id;
    out->ParentId = node->Spec.ParentId;
    out->Weight = node->Spec.Weight;
    out->Subweight = node->Spec.Subweight;
    out->Flags = node->Spec.Flags;
    out->State = node->State;
    out->StartMs = node->StartMs;
    out->StopMs = node->StopMs;
    copy_name_private(out->Name, node->Name);
    return LIFECYCLE_OK;
}

// ====== lifecycle_stats ======

int lifecycle_stats(LIFECYCLE_STATS *out)
{
    if (!store_intact_private())
        return LIFECYCLE_ERR_CORRUPT;
    if (!out)
        return LIFECYCLE_ERR_INVALID;

    out->Profile = g_lifecycle.Handoff.Profile;
    out->MaxWeight = g_lifecycle.Handoff.MaxWeight;
    out->RegisteredNodes = g_lifecycle.NodeCount;
    out->PlannedNodes = g_lifecycle.PlannedCount;
    out->StartedNodes = 0U;
    out->FailedNodes = 0U;
    out->StoppedNodes = 0U;
    for (uint32_t i = 0; i < g_lifecycle.NodeCount; ++i) {
        if (g_lifecycle.Nodes[i].State == LIFECYCLE_STATE_STARTED)
            out->StartedNodes++;
        else if (g_lifecycle.Nodes[i].State == LIFECYCLE_STATE_FAILED)
            out->FailedNodes++;
        else if (g_lifecycle.Nodes[i].State == LIFECYCLE_STATE_STOPPED)
            out->StoppedNodes++;
    }
    out->TotalStartMs = g_lifecycle.TotalStartMs;
    out->TotalStopMs = g_lifecycle.TotalStopMs;
    out->Sealed = (uint32_t)g_lifecycle.Sealed;
    out->ShutdownDone = (uint32_t)g_lifecycle.ShutdownDone;
    return LIFECYCLE_OK;
}
