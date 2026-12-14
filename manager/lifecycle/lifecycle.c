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
#define LIFECYCLE_TAIL_XOR       0xA5A5A5A5A5A5A5A5ULL

typedef struct {
    LIFECYCLE_RUST_SPEC  Spec;
    char                 Name[LIFECYCLE_NAME_BYTES];
    LIFECYCLE_STEP_FN    StartFn;
    LIFECYCLE_STEP_FN    StopFn;
    void                *Context;
} LIFECYCLE_POLICY_NODE;

typedef struct {
    uint32_t  State;
    uint32_t  StartMs;
    uint32_t  StopMs;
} LIFECYCLE_RUNTIME_NODE;

typedef struct {
    uint64_t                HeadCanary;
    uint64_t                ExpectedCanary;
    int                     Initialized;
    int                     Sealed;
    LIFECYCLE_BOOT_HANDOFF  Handoff;
    uint32_t                NodeCount;
    uint32_t                PlannedCount;
    uint32_t                StartupOrder[LIFECYCLE_MAX_NODES];
    uint32_t                ShutdownOrder[LIFECYCLE_MAX_NODES];
    LIFECYCLE_POLICY_NODE   Nodes[LIFECYCLE_MAX_NODES];
    uint64_t                TailCanary;
} LIFECYCLE_POLICY_STORE;

typedef union {
    LIFECYCLE_POLICY_STORE  Data;
    unsigned char           Page[4096];
} LIFECYCLE_POLICY_PAGE;

_Static_assert(sizeof(LIFECYCLE_POLICY_STORE) <= 4096, "LIFECYCLE_POLICY_STORE must fit in one 4 KiB RO page");

typedef enum {
    LC_CONFIGURING,
    LC_SEALING,
    LC_SEAL_FAILED,
    LC_READY,
    LC_STARTING,
    LC_RUNNING,
    LC_STOPPING,
    LC_STOP_FAILED,
    LC_STOPPED
} LIFECYCLE_PHASE;

typedef struct {
    LIFECYCLE_PHASE         Phase;
    uint32_t                RoProtected;
    uint32_t                TotalStartMs;
    uint32_t                TotalStopMs;
    LIFECYCLE_RUNTIME_NODE  Nodes[LIFECYCLE_MAX_NODES];
} LIFECYCLE_RUNTIME_STORE;

_Alignas(4096) static LIFECYCLE_POLICY_PAGE g_lifecycle_policy_page;
#define g_lifecycle_policy (g_lifecycle_policy_page.Data)

static LIFECYCLE_RUNTIME_STORE g_lifecycle_rt;
static LIFECYCLE_PROTECT_RO_FN g_lifecycle_protect_ro;

// ====== zero_store_private ======

static void zero_store_private(void)
{
    unsigned char *dst = (unsigned char *)&g_lifecycle_policy_page;
    for (size_t i = 0; i < sizeof(g_lifecycle_policy_page); ++i) {
        dst[i] = 0U;
    }
    unsigned char *rt = (unsigned char *)&g_lifecycle_rt;
    for (size_t i = 0; i < sizeof(g_lifecycle_rt); ++i) {
        rt[i] = 0U;
    }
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
    uint64_t expected = g_lifecycle_policy.ExpectedCanary;
    if (!g_lifecycle_policy.Initialized
        || !expected
    ) {
        return 0;
    }
    if (g_lifecycle_policy.HeadCanary != expected
        || g_lifecycle_policy.TailCanary != (expected ^ LIFECYCLE_TAIL_XOR)
    ) {
        return 0;
    }
    if (g_lifecycle_policy.NodeCount > LIFECYCLE_MAX_NODES
        || g_lifecycle_policy.PlannedCount > g_lifecycle_policy.NodeCount
    ) {
        return 0;
    }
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
    if (!out) {
        return;
    }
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
    if (g_lifecycle_policy.Initialized
        && g_lifecycle_policy.Sealed
    ) {
        return LIFECYCLE_ERR_SEALED;
    }
    LIFECYCLE_BOOT_HANDOFF chosen;
    if (handoff) {
        if (!lifecycle_handoff_is_valid(handoff)) {
            return LIFECYCLE_ERR_INVALID;
        }
        chosen = *handoff;
    } else {
        lifecycle_handoff_init(&chosen, LIFECYCLE_PROFILE_ORDINARY, 4U, 0U);
    }

    zero_store_private();
    g_lifecycle_policy.ExpectedCanary = LIFECYCLE_DEFAULT_CANARY;
    g_lifecycle_policy.HeadCanary = LIFECYCLE_DEFAULT_CANARY;
    g_lifecycle_policy.TailCanary = LIFECYCLE_DEFAULT_CANARY ^ LIFECYCLE_TAIL_XOR;
    g_lifecycle_policy.Handoff = chosen;
    g_lifecycle_policy.Initialized = 1;
    return LIFECYCLE_OK;
}

// ====== lifecycle_set_canary ======

int lifecycle_set_canary(uint64_t canary)
{
    if (!store_intact_private()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (g_lifecycle_policy.Sealed) {
        return LIFECYCLE_ERR_SEALED;
    }
    if (canary == 0ULL) {
        return LIFECYCLE_ERR_INVALID;
    }
    g_lifecycle_policy.ExpectedCanary = canary;
    g_lifecycle_policy.HeadCanary = canary;
    g_lifecycle_policy.TailCanary = canary ^ LIFECYCLE_TAIL_XOR;
    return LIFECYCLE_OK;
}

// ====== lifecycle_set_protect_ro ======

void lifecycle_set_protect_ro(LIFECYCLE_PROTECT_RO_FN fn)
{
    if (g_lifecycle_policy.Initialized
        && g_lifecycle_policy.Sealed
    ) {
        return;
    }
    g_lifecycle_protect_ro = fn;
}

// ====== lifecycle_is_ro_protected ======

int lifecycle_is_ro_protected(void)
{
    return g_lifecycle_rt.RoProtected != 0U ? 1 : 0;
}

// ====== lifecycle_register ======

int lifecycle_register(const LIFECYCLE_NODE_DESC *desc)
{
    if (!store_intact_private()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (g_lifecycle_policy.Sealed) {
        return LIFECYCLE_ERR_SEALED;
    }
    if (!desc
        || !desc->Name
        || desc->Name[0] == '\0'
        || desc->Weight == 0U
        || desc->Id == LIFECYCLE_PARENT_NONE
        || (desc->Flags & ~LIFECYCLE_FLAGS_MASK) != 0U
    ) {
        return LIFECYCLE_ERR_INVALID;
    }
    if (g_lifecycle_policy.NodeCount >= LIFECYCLE_MAX_NODES) {
        return LIFECYCLE_ERR_FULL;
    }

    uint32_t idx = g_lifecycle_policy.NodeCount;
    LIFECYCLE_POLICY_NODE *pn = &g_lifecycle_policy.Nodes[idx];
    LIFECYCLE_RUNTIME_NODE *rn = &g_lifecycle_rt.Nodes[idx];
    pn->Spec.Id = desc->Id;
    pn->Spec.ParentId = desc->ParentId;
    pn->Spec.Weight = desc->Weight;
    pn->Spec.Subweight = desc->Subweight;
    pn->Spec.Flags = desc->Flags;
    copy_name_private(pn->Name, desc->Name);
    pn->StartFn = desc->StartFn;
    pn->StopFn = desc->StopFn;
    pn->Context = desc->Context;
    rn->State = LIFECYCLE_STATE_IDLE;
    rn->StartMs = 0U;
    rn->StopMs = 0U;
    g_lifecycle_policy.NodeCount++;
    return LIFECYCLE_OK;
}

// ====== lifecycle_seal ======

int lifecycle_seal(void)
{
    if (!store_intact_private()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (g_lifecycle_policy.Sealed) {
        if (g_lifecycle_rt.Phase == LC_SEALING ||
            g_lifecycle_rt.Phase == LC_SEAL_FAILED
        ) {
            return LIFECYCLE_ERR_INVALID;
        }
        return LIFECYCLE_OK;
    }
    if (g_lifecycle_policy.NodeCount == 0U) {
        return LIFECYCLE_ERR_INVALID;
    }

    LIFECYCLE_RUST_SPEC specs[LIFECYCLE_MAX_NODES];
    for (uint32_t i = 0; i < g_lifecycle_policy.NodeCount; ++i) {
        specs[i] = g_lifecycle_policy.Nodes[i].Spec;
    }

    uint32_t s_count = 0U;
    uint32_t d_count = 0U;
    int32_t rc = lifecycle_plan_build(specs,
                                      g_lifecycle_policy.NodeCount,
                                      g_lifecycle_policy.Handoff.Profile,
                                      g_lifecycle_policy.Handoff.MaxWeight,
                                      g_lifecycle_policy.StartupOrder,
                                      &s_count,
                                      g_lifecycle_policy.ShutdownOrder,
                                      &d_count);
    if (rc != 0
        || s_count != d_count
        || s_count > g_lifecycle_policy.NodeCount
    ) {
        return LIFECYCLE_ERR_PLAN;
    }

    for (uint32_t i = 0; i < g_lifecycle_policy.NodeCount; ++i) {
        g_lifecycle_rt.Nodes[i].State = LIFECYCLE_STATE_SKIPPED;
    }
    for (uint32_t i = 0; i < s_count; ++i) {
        uint32_t idx = g_lifecycle_policy.StartupOrder[i];
        if (idx >= g_lifecycle_policy.NodeCount) {
            return LIFECYCLE_ERR_PLAN;
        }
        g_lifecycle_rt.Nodes[idx].State = LIFECYCLE_STATE_IDLE;
    }

    g_lifecycle_policy.PlannedCount = s_count;
    g_lifecycle_rt.Phase = LC_SEALING;
    g_lifecycle_policy.Sealed = 1;
    if (g_lifecycle_protect_ro) {
        if (!g_lifecycle_protect_ro(&g_lifecycle_policy_page, sizeof(g_lifecycle_policy_page))) {
            g_lifecycle_rt.Phase = LC_SEAL_FAILED;
            return LIFECYCLE_ERR_INVALID;
        }
        g_lifecycle_rt.RoProtected = 1U;
    }
    g_lifecycle_rt.Phase = LC_READY;
    return LIFECYCLE_OK;
}

// ====== stop_started_private ======

static int stop_started_private(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx) {
    if (!store_intact_private()) {
        return LIFECYCLE_ERR_CORRUPT;
    }

    g_lifecycle_rt.Phase = LC_STOPPING;
    int any_stop_failed = 0;
    uint64_t total_t0 = read_clock_private(clock_ms, clock_ctx);
    for (uint32_t step = 0; step < g_lifecycle_policy.PlannedCount; ++step) {
        uint32_t idx = g_lifecycle_policy.ShutdownOrder[step];
        const LIFECYCLE_POLICY_NODE *pn = &g_lifecycle_policy.Nodes[idx];
        LIFECYCLE_RUNTIME_NODE *rn = &g_lifecycle_rt.Nodes[idx];
        if (rn->State != LIFECYCLE_STATE_STARTED) {
            continue;
        }
        uint64_t t0 = read_clock_private(clock_ms, clock_ctx);
        int stop_ok = pn->StopFn ? pn->StopFn(pn->Context) : 1;
        uint64_t t1 = read_clock_private(clock_ms, clock_ctx);
        rn->StopMs = (t1 >= t0) ? (uint32_t)(t1 - t0) : 0U;
        if (!stop_ok) {
            rn->State = LIFECYCLE_STATE_FAILED;
            any_stop_failed = 1;
        } else {
            rn->State = LIFECYCLE_STATE_STOPPED;
        }
    }

    uint64_t total_t1 = read_clock_private(clock_ms, clock_ctx);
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
    uint64_t end = read_clock_private(clock_ms, clock_ctx);
    g_lifecycle_rt.TotalStartMs = end >= start ? (uint32_t)(end - start) : 0U;

    int result = stop_started_private(clock_ms, clock_ctx);
    return result == LIFECYCLE_OK ? LIFECYCLE_ERR_START_FAILED : result;
}

// ====== lifecycle_run_startup ======

int lifecycle_run_startup(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx) {
    if (!store_intact_private()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (!g_lifecycle_policy.Sealed) {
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

    g_lifecycle_rt.Phase = LC_STARTING;
    uint64_t total_t0 = read_clock_private(clock_ms, clock_ctx);
    for (uint32_t step = 0; step < g_lifecycle_policy.PlannedCount; ++step) {
        uint32_t idx = g_lifecycle_policy.StartupOrder[step];
        const LIFECYCLE_POLICY_NODE *pn = &g_lifecycle_policy.Nodes[idx];
        LIFECYCLE_RUNTIME_NODE *rn = &g_lifecycle_rt.Nodes[idx];
        if (pn->Spec.ParentId != LIFECYCLE_PARENT_NONE) {
            int parent_started = 0;
            for (uint32_t p = 0; p < g_lifecycle_policy.NodeCount; ++p) {
                if (g_lifecycle_policy.Nodes[p].Spec.Id == pn->Spec.ParentId) {
                    parent_started = (g_lifecycle_rt.Nodes[p].State == LIFECYCLE_STATE_STARTED);
                    break;
                }
            }
            if (!parent_started) {
                rn->State = LIFECYCLE_STATE_SKIPPED;
                if (pn->Spec.Flags & LIFECYCLE_FLAG_ESSENTIAL) {
                    return rollback_private(clock_ms, clock_ctx, total_t0);
                }
                continue;
            }
        }
        uint64_t t0 = read_clock_private(clock_ms, clock_ctx);
        int ok = pn->StartFn ? pn->StartFn(pn->Context) : 1;
        uint64_t t1 = read_clock_private(clock_ms, clock_ctx);
        rn->StartMs = (t1 >= t0) ? (uint32_t)(t1 - t0) : 0U;

        if (!ok) {
            rn->State = LIFECYCLE_STATE_FAILED;
            if ((pn->Spec.Flags & LIFECYCLE_FLAG_ESSENTIAL) != 0U) {
                return rollback_private(clock_ms, clock_ctx, total_t0);
            }
        } else {
            rn->State = LIFECYCLE_STATE_STARTED;
        }
    }

    uint64_t total_t1 = read_clock_private(clock_ms, clock_ctx);
    g_lifecycle_rt.TotalStartMs = (total_t1 >= total_t0) ? (uint32_t)(total_t1 - total_t0) : 0U;
    g_lifecycle_rt.Phase = LC_RUNNING;
    return LIFECYCLE_OK;
}

// ====== lifecycle_run_shutdown ======

int lifecycle_run_shutdown(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx) {
    if (!store_intact_private()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (!g_lifecycle_policy.Sealed) {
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

// ====== lifecycle_collect ======

int lifecycle_collect(const LIFECYCLE_NODE_DESC *const *entries, uint32_t count,
    const uint32_t *required, uint32_t required_count, LIFECYCLE_NODE_DESC *nodes,
    uint32_t capacity, void *context) {
    if (!entries ||
        !nodes ||
        !count ||
        count > capacity ||
        count > LIFECYCLE_MAX_NODES ||
        required_count > count ||
        (required_count && !required)
    ) {
        return LIFECYCLE_ERR_INVALID;
    }

    for (uint32_t i = 0U; i < count; ++i) {
        const LIFECYCLE_NODE_DESC *entry = entries[i];
        if (!entry ||
            !entry->StartFn ||
            !entry->Name ||
            !entry->Name[0]
        ) {
            return LIFECYCLE_ERR_INVALID;
        }

        uint32_t pos = i;
        while (pos && nodes[pos - 1U].Id > entry->Id) {
            nodes[pos] = nodes[pos - 1U];
            --pos;
        }
        if (pos && nodes[pos - 1U].Id == entry->Id) {
            return LIFECYCLE_ERR_INVALID;
        }
        nodes[pos] = *entry;
        if (!nodes[pos].Context) {
            nodes[pos].Context = context;
        }
    }

    for (uint32_t i = 0U; i < required_count; ++i) {
        uint32_t pos = 0U;
        while (pos < count && nodes[pos].Id != required[i]) {
            ++pos;
        }
        if (pos == count) {
            return LIFECYCLE_ERR_PLAN;
        }
    }
    return LIFECYCLE_OK;
}

// ====== lifecycle_boot ======

int lifecycle_boot(const LIFECYCLE_BOOT *boot) {
    if (!boot ||
        !boot->Nodes ||
        !boot->Count ||
        boot->Count > LIFECYCLE_MAX_NODES ||
        !boot->Canary ||
        !boot->Protect
    ) {
        return LIFECYCLE_ERR_INVALID;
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
    return lifecycle_run_startup(boot->Clock, boot->ClockContext);
}

// ====== lifecycle_query_node ======

int lifecycle_query_node(uint32_t index, LIFECYCLE_NODE_STATUS *out)
{
    if (!store_intact_private()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (!out
        || index >= g_lifecycle_policy.NodeCount
    ) {
        return LIFECYCLE_ERR_INVALID;
    }

    const LIFECYCLE_POLICY_NODE *pn = &g_lifecycle_policy.Nodes[index];
    const LIFECYCLE_RUNTIME_NODE *rn = &g_lifecycle_rt.Nodes[index];
    out->Id = pn->Spec.Id;
    out->ParentId = pn->Spec.ParentId;
    out->Weight = pn->Spec.Weight;
    out->Subweight = pn->Spec.Subweight;
    out->Flags = pn->Spec.Flags;
    out->State = rn->State;
    out->StartMs = rn->StartMs;
    out->StopMs = rn->StopMs;
    copy_name_private(out->Name, pn->Name);
    return LIFECYCLE_OK;
}

// ====== lifecycle_stats ======

int lifecycle_stats(LIFECYCLE_STATS *out)
{
    if (!store_intact_private()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (!out) {
        return LIFECYCLE_ERR_INVALID;
    }

    out->Profile = g_lifecycle_policy.Handoff.Profile;
    out->MaxWeight = g_lifecycle_policy.Handoff.MaxWeight;
    out->RegisteredNodes = g_lifecycle_policy.NodeCount;
    out->PlannedNodes = g_lifecycle_policy.PlannedCount;
    out->StartedNodes = 0U;
    out->FailedNodes = 0U;
    out->StoppedNodes = 0U;
    for (uint32_t i = 0; i < g_lifecycle_policy.NodeCount; ++i) {
        if (g_lifecycle_rt.Nodes[i].State == LIFECYCLE_STATE_STARTED) {
            out->StartedNodes++;
        }
        else if (g_lifecycle_rt.Nodes[i].State == LIFECYCLE_STATE_FAILED) {
            out->FailedNodes++;
        }
        else if (g_lifecycle_rt.Nodes[i].State == LIFECYCLE_STATE_STOPPED) {
            out->StoppedNodes++;
        }
    }
    out->TotalStartMs = g_lifecycle_rt.TotalStartMs;
    out->TotalStopMs = g_lifecycle_rt.TotalStopMs;
    out->Sealed = g_lifecycle_policy.Sealed &&
        g_lifecycle_rt.Phase != LC_SEALING &&
        g_lifecycle_rt.Phase != LC_SEAL_FAILED;
    out->ShutdownDone = g_lifecycle_rt.Phase == LC_STOPPED;
    return LIFECYCLE_OK;
}
