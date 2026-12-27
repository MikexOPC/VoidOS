#include "internal.h"

// ====== lifecycle internal store ======

LIFECYCLE_STAGE_STORE    g_lifecycle_stage;
LIFECYCLE_RUNTIME_STORE  g_lifecycle_rt;
LIFECYCLE_ALLOC_PAGES_FN g_lifecycle_alloc_pages;
LIFECYCLE_FREE_PAGES_FN  g_lifecycle_free_pages;
void                    *g_lifecycle_alloc_ctx;

static LIFECYCLE_PROTECT_RO_FN g_protect_ro;

// Static fallback used only when no dynamic allocator is registered (legacy host tests).
_Alignas(4096) static unsigned char g_fallback_policy_page[LIFECYCLE_PAGE_BYTES];
static LIFECYCLE_POLICY_NODE g_fallback_stage_nodes[LIFECYCLE_MAX_NODES];
static LIFECYCLE_RUST_EDGE g_fallback_stage_edges[LIFECYCLE_MAX_NODES * 2U];
static LIFECYCLE_RUNTIME_NODE g_fallback_rt_nodes[LIFECYCLE_MAX_NODES];
static uint32_t g_fallback_scratch[LIFECYCLE_MAX_NODES * 16U];

// ====== copy_name_private ======

static void copy_name_private(char dst[LIFECYCLE_NAME_BYTES], const char *src) {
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

// ====== free_stage_private ======

static void free_stage_private(void) {
    if (g_lifecycle_stage.Nodes &&
        g_lifecycle_stage.NodePages > 0U &&
        g_lifecycle_free_pages
    ) {
        g_lifecycle_free_pages(g_lifecycle_alloc_ctx, g_lifecycle_stage.Nodes, g_lifecycle_stage.NodePages);
    }
    if (g_lifecycle_stage.Edges &&
        g_lifecycle_stage.EdgePages > 0U &&
        g_lifecycle_free_pages
    ) {
        g_lifecycle_free_pages(g_lifecycle_alloc_ctx, g_lifecycle_stage.Edges, g_lifecycle_stage.EdgePages);
    }
    lifecycle_zero_bytes(&g_lifecycle_stage, sizeof(g_lifecycle_stage));
}

// ====== ensure_stage_nodes_private ======

static int ensure_stage_nodes_private(uint32_t needed) {
    if (needed > LIFECYCLE_NODE_LIMIT) {
        return LIFECYCLE_ERR_FULL;
    }
    if (needed <= g_lifecycle_stage.NodeCap) {
        return LIFECYCLE_OK;
    }
    if (!g_lifecycle_alloc_pages || !g_lifecycle_free_pages) {
        if (needed > LIFECYCLE_MAX_NODES) {
            return LIFECYCLE_ERR_NOMEM;
        }
        g_lifecycle_stage.Nodes = g_fallback_stage_nodes;
        g_lifecycle_stage.NodeCap = LIFECYCLE_MAX_NODES;
        g_lifecycle_stage.NodePages = 0U;
        return LIFECYCLE_OK;
    }
    uint32_t next_cap = g_lifecycle_stage.NodeCap ? g_lifecycle_stage.NodeCap * 2U : 16U;
    while (next_cap < needed) {
        next_cap *= 2U;
    }
    if (next_cap > LIFECYCLE_NODE_LIMIT) {
        next_cap = LIFECYCLE_NODE_LIMIT;
    }
    uint32_t pages = lifecycle_pages_for_bytes(next_cap * (uint32_t)sizeof(LIFECYCLE_POLICY_NODE));
    LIFECYCLE_POLICY_NODE *buf = (LIFECYCLE_POLICY_NODE *)g_lifecycle_alloc_pages(g_lifecycle_alloc_ctx, pages);
    if (!buf) {
        return LIFECYCLE_ERR_NOMEM;
    }
    lifecycle_zero_bytes(buf, (size_t)pages * LIFECYCLE_PAGE_BYTES);
    if (g_lifecycle_stage.Nodes && g_lifecycle_stage.NodeCount > 0U) {
        lifecycle_copy_bytes(buf, g_lifecycle_stage.Nodes,
            (size_t)g_lifecycle_stage.NodeCount * sizeof(LIFECYCLE_POLICY_NODE));
    }
    if (g_lifecycle_stage.Nodes && g_lifecycle_stage.NodePages > 0U) {
        g_lifecycle_free_pages(g_lifecycle_alloc_ctx, g_lifecycle_stage.Nodes, g_lifecycle_stage.NodePages);
    }
    g_lifecycle_stage.Nodes = buf;
    g_lifecycle_stage.NodeCap = next_cap;
    g_lifecycle_stage.NodePages = pages;
    return LIFECYCLE_OK;
}

// ====== ensure_stage_edges_private ======

static int ensure_stage_edges_private(uint32_t needed) {
    if (needed > LIFECYCLE_EDGE_LIMIT) {
        return LIFECYCLE_ERR_FULL;
    }
    if (needed <= g_lifecycle_stage.EdgeCap) {
        return LIFECYCLE_OK;
    }
    if (!g_lifecycle_alloc_pages || !g_lifecycle_free_pages) {
        if (needed > LIFECYCLE_MAX_NODES * 2U) {
            return LIFECYCLE_ERR_NOMEM;
        }
        g_lifecycle_stage.Edges = g_fallback_stage_edges;
        g_lifecycle_stage.EdgeCap = LIFECYCLE_MAX_NODES * 2U;
        g_lifecycle_stage.EdgePages = 0U;
        return LIFECYCLE_OK;
    }
    uint32_t next_cap = g_lifecycle_stage.EdgeCap ? g_lifecycle_stage.EdgeCap * 2U : 32U;
    while (next_cap < needed) {
        next_cap *= 2U;
    }
    if (next_cap > LIFECYCLE_EDGE_LIMIT) {
        next_cap = LIFECYCLE_EDGE_LIMIT;
    }
    uint32_t pages = lifecycle_pages_for_bytes(next_cap * (uint32_t)sizeof(LIFECYCLE_RUST_EDGE));
    LIFECYCLE_RUST_EDGE *buf = (LIFECYCLE_RUST_EDGE *)g_lifecycle_alloc_pages(g_lifecycle_alloc_ctx, pages);
    if (!buf) {
        return LIFECYCLE_ERR_NOMEM;
    }
    lifecycle_zero_bytes(buf, (size_t)pages * LIFECYCLE_PAGE_BYTES);
    if (g_lifecycle_stage.Edges && g_lifecycle_stage.EdgeCount > 0U) {
        lifecycle_copy_bytes(buf, g_lifecycle_stage.Edges,
            (size_t)g_lifecycle_stage.EdgeCount * sizeof(LIFECYCLE_RUST_EDGE));
    }
    if (g_lifecycle_stage.Edges && g_lifecycle_stage.EdgePages > 0U) {
        g_lifecycle_free_pages(g_lifecycle_alloc_ctx, g_lifecycle_stage.Edges, g_lifecycle_stage.EdgePages);
    }
    g_lifecycle_stage.Edges = buf;
    g_lifecycle_stage.EdgeCap = next_cap;
    g_lifecycle_stage.EdgePages = pages;
    return LIFECYCLE_OK;
}

// ====== lifecycle_handoff_init ======

void lifecycle_handoff_init(LIFECYCLE_BOOT_HANDOFF *out,
                            uint16_t profile,
                            uint16_t max_weight,
                            uint32_t loader_boot_ms) {
    if (!out) {
        return;
    }
    out->Magic = LIFECYCLE_HANDOFF_MAGIC;
    out->Version = LIFECYCLE_HANDOFF_VERSION;
    out->Profile = profile;
    out->MaxWeight = max_weight;
    out->Flags = 0U;
    out->LoaderBootMs = loader_boot_ms;
    out->Checksum = 0U;
    out->Reserved = 0U;
    out->Checksum = lifecycle_handoff_checksum(out);
}

// ====== lifecycle_handoff_is_valid ======

int lifecycle_handoff_is_valid(const LIFECYCLE_BOOT_HANDOFF *in) {
    if (!in) {
        return 0;
    }
    return lifecycle_handoff_validate(in) != 0U ? 1 : 0;
}

// ====== lifecycle_set_allocator ======

void lifecycle_set_allocator(LIFECYCLE_ALLOC_PAGES_FN alloc_fn,
                             LIFECYCLE_FREE_PAGES_FN free_fn,
                             void *ctx) {
    if (lifecycle_is_sealed()) {
        return;
    }
    g_lifecycle_alloc_pages = alloc_fn;
    g_lifecycle_free_pages = free_fn;
    g_lifecycle_alloc_ctx = ctx;
}

// ====== lifecycle_init ======

int lifecycle_init(const LIFECYCLE_BOOT_HANDOFF *handoff) {
    if (lifecycle_is_sealed()) {
        return LIFECYCLE_ERR_SEALED;
    }

    LIFECYCLE_BOOT_HANDOFF active;
    if (handoff) {
        if (!lifecycle_handoff_is_valid(handoff)) {
            return LIFECYCLE_ERR_INVALID;
        }
        active = *handoff;
    }
    else {
        lifecycle_handoff_init(&active, LIFECYCLE_PROFILE_ORDINARY, 4U, 0U);
    }

    free_stage_private();
    if (g_lifecycle_rt.Policy &&
        g_lifecycle_rt.PolicyPages > 0U &&
        g_lifecycle_free_pages &&
        !g_lifecycle_rt.RoProtected
    ) {
        g_lifecycle_free_pages(g_lifecycle_alloc_ctx, g_lifecycle_rt.Policy, g_lifecycle_rt.PolicyPages);
    }
    if (g_lifecycle_rt.Nodes &&
        g_lifecycle_rt.RuntimePages > 0U &&
        g_lifecycle_free_pages
    ) {
        g_lifecycle_free_pages(g_lifecycle_alloc_ctx, g_lifecycle_rt.Nodes, g_lifecycle_rt.RuntimePages);
    }
    lifecycle_zero_bytes(&g_lifecycle_rt, sizeof(g_lifecycle_rt));

    g_lifecycle_stage.Initialized = 1;
    g_lifecycle_stage.ExpectedCanary = LIFECYCLE_DEFAULT_CANARY;
    g_lifecycle_stage.Handoff = active;
    g_lifecycle_rt.Phase = LC_CONFIGURING;
    return LIFECYCLE_OK;
}

// ====== lifecycle_set_canary ======

int lifecycle_set_canary(uint64_t canary) {
    if (!lifecycle_policy_intact()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (lifecycle_is_sealed()) {
        return LIFECYCLE_ERR_SEALED;
    }
    if (canary == 0ULL) {
        return LIFECYCLE_ERR_INVALID;
    }
    g_lifecycle_stage.ExpectedCanary = canary;
    return LIFECYCLE_OK;
}

// ====== lifecycle_set_protect_ro ======

void lifecycle_set_protect_ro(LIFECYCLE_PROTECT_RO_FN fn) {
    if (lifecycle_is_sealed()) {
        return;
    }
    g_protect_ro = fn;
}

// ====== lifecycle_is_ro_protected ======

int lifecycle_is_ro_protected(void) {
    return g_lifecycle_rt.RoProtected != 0U ? 1 : 0;
}

// ====== lifecycle_register ======

int lifecycle_register(const LIFECYCLE_NODE_DESC *desc) {
    if (!lifecycle_policy_intact()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (lifecycle_is_sealed()) {
        return LIFECYCLE_ERR_SEALED;
    }
    if (!desc ||
        !desc->Name ||
        desc->Name[0] == '\0' ||
        desc->Weight == 0U ||
        desc->Id == LIFECYCLE_PARENT_NONE ||
        (desc->Flags & ~LIFECYCLE_FLAGS_MASK) != 0U ||
        (desc->DepCount > 0U && !desc->Deps) ||
        desc->MaxRetries > LIFECYCLE_MAX_RETRIES ||
        (desc->MaxRetries > 0U && (desc->Flags & LIFECYCLE_FLAG_RECOVERABLE) == 0U)
    ) {
        return LIFECYCLE_ERR_INVALID;
    }
    if (desc->DepCount > LIFECYCLE_EDGE_LIMIT ||
        g_lifecycle_stage.EdgeCount > LIFECYCLE_EDGE_LIMIT - desc->DepCount
    ) {
        return LIFECYCLE_ERR_FULL;
    }
    for (uint32_t d = 0U; d < desc->DepCount; ++d) {
        uint32_t kind = desc->Deps[d].Kind;
        if (desc->Deps[d].TargetId == LIFECYCLE_PARENT_NONE ||
            (kind != LIFECYCLE_DEP_REQUIRED &&
             kind != LIFECYCLE_DEP_OPTIONAL &&
             kind != LIFECYCLE_DEP_ANY_OF)
        ) {
            return LIFECYCLE_ERR_INVALID;
        }
    }

    int rc = ensure_stage_nodes_private(g_lifecycle_stage.NodeCount + 1U);
    if (rc != LIFECYCLE_OK) {
        return rc;
    }
    if (desc->DepCount > 0U) {
        rc = ensure_stage_edges_private(g_lifecycle_stage.EdgeCount + desc->DepCount);
        if (rc != LIFECYCLE_OK) {
            return rc;
        }
    }

    LIFECYCLE_POLICY_NODE *pn = &g_lifecycle_stage.Nodes[g_lifecycle_stage.NodeCount];
    pn->Spec.Id = desc->Id;
    pn->Spec.ParentId = desc->ParentId;
    pn->Spec.Weight = desc->Weight;
    pn->Spec.Subweight = desc->Subweight;
    pn->Spec.Flags = desc->Flags;
    copy_name_private(pn->Name, desc->Name);
    pn->StartFn = desc->StartFn;
    pn->StopFn = desc->StopFn;
    pn->Context = desc->Context;
    pn->MaxRetries = desc->MaxRetries;
    pn->RetryCooldownMs = desc->RetryCooldownMs;

    for (uint32_t d = 0U; d < desc->DepCount; ++d) {
        LIFECYCLE_RUST_EDGE *edge = &g_lifecycle_stage.Edges[g_lifecycle_stage.EdgeCount + d];
        edge->FromId = desc->Id;
        edge->ToId = desc->Deps[d].TargetId;
        edge->Kind = desc->Deps[d].Kind;
    }

    g_lifecycle_stage.NodeCount++;
    g_lifecycle_stage.EdgeCount += desc->DepCount;
    return LIFECYCLE_OK;
}

// ====== lifecycle_seal ======

int lifecycle_seal(void) {
    if (g_lifecycle_rt.Phase == LC_SEALING ||
        g_lifecycle_rt.Phase == LC_SEAL_FAILED
    ) {
        return LIFECYCLE_ERR_INVALID;
    }
    if (!lifecycle_policy_intact()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (lifecycle_is_sealed()) {
        return LIFECYCLE_OK;
    }
    if (g_lifecycle_stage.NodeCount == 0U) {
        return LIFECYCLE_ERR_INVALID;
    }

    uint32_t n = g_lifecycle_stage.NodeCount;
    uint32_t m = g_lifecycle_stage.EdgeCount;
    uint32_t nodes_off = lifecycle_align_up_u32((uint32_t)sizeof(LIFECYCLE_POLICY_HEADER), 8U);
    uint32_t edges_off = lifecycle_align_up_u32(nodes_off + n * (uint32_t)sizeof(LIFECYCLE_POLICY_NODE), 8U);
    uint32_t startup_off = lifecycle_align_up_u32(edges_off + m * (uint32_t)sizeof(LIFECYCLE_RUST_EDGE), 4U);
    uint32_t shutdown_off = lifecycle_align_up_u32(startup_off + n * (uint32_t)sizeof(uint32_t), 4U);
    uint32_t tail_off = lifecycle_align_up_u32(shutdown_off + n * (uint32_t)sizeof(uint32_t), 8U);
    uint32_t policy_bytes = tail_off + (uint32_t)sizeof(uint64_t);
    uint32_t policy_pages = lifecycle_pages_for_bytes(policy_bytes);
    uint32_t rt_bytes = n * (uint32_t)sizeof(LIFECYCLE_RUNTIME_NODE);
    uint32_t rt_pages = lifecycle_pages_for_bytes(rt_bytes);

    uint32_t specs_bytes = lifecycle_align_up_u32(n * (uint32_t)sizeof(LIFECYCLE_RUST_SPEC), 8U);
    uint32_t plan_scratch = lifecycle_plan_scratch_bytes(n, m);
    if (!plan_scratch) {
        g_lifecycle_rt.Phase = LC_SEAL_FAILED;
        return LIFECYCLE_ERR_PLAN;
    }
    uint32_t total_scratch = specs_bytes + plan_scratch;
    uint32_t scratch_pages = lifecycle_pages_for_bytes(total_scratch);

    unsigned char *policy_mem = NULL;
    LIFECYCLE_RUNTIME_NODE *rt_mem = NULL;
    unsigned char *scratch_mem = NULL;
    int dynamic = (g_lifecycle_alloc_pages != NULL && g_lifecycle_free_pages != NULL);

    if (dynamic) {
        policy_mem = (unsigned char *)g_lifecycle_alloc_pages(g_lifecycle_alloc_ctx, policy_pages);
        rt_mem = (LIFECYCLE_RUNTIME_NODE *)g_lifecycle_alloc_pages(g_lifecycle_alloc_ctx, rt_pages);
        scratch_mem = (unsigned char *)g_lifecycle_alloc_pages(g_lifecycle_alloc_ctx, scratch_pages);
        if (!policy_mem || !rt_mem || !scratch_mem) {
            if (policy_mem) {
                g_lifecycle_free_pages(g_lifecycle_alloc_ctx, policy_mem, policy_pages);
            }
            if (rt_mem) {
                g_lifecycle_free_pages(g_lifecycle_alloc_ctx, rt_mem, rt_pages);
            }
            if (scratch_mem) {
                g_lifecycle_free_pages(g_lifecycle_alloc_ctx, scratch_mem, scratch_pages);
            }
            g_lifecycle_rt.Phase = LC_SEAL_FAILED;
            return LIFECYCLE_ERR_NOMEM;
        }
        lifecycle_zero_bytes(policy_mem, (size_t)policy_pages * LIFECYCLE_PAGE_BYTES);
        lifecycle_zero_bytes(rt_mem, (size_t)rt_pages * LIFECYCLE_PAGE_BYTES);
        lifecycle_zero_bytes(scratch_mem, (size_t)scratch_pages * LIFECYCLE_PAGE_BYTES);
    }
    else {
        if (policy_bytes > sizeof(g_fallback_policy_page) ||
            n > LIFECYCLE_MAX_NODES ||
            total_scratch > sizeof(g_fallback_scratch)
        ) {
            g_lifecycle_rt.Phase = LC_SEAL_FAILED;
            return LIFECYCLE_ERR_NOMEM;
        }
        policy_mem = g_fallback_policy_page;
        rt_mem = g_fallback_rt_nodes;
        scratch_mem = (unsigned char *)g_fallback_scratch;
        lifecycle_zero_bytes(policy_mem, sizeof(g_fallback_policy_page));
        lifecycle_zero_bytes(rt_mem, sizeof(g_fallback_rt_nodes));
        lifecycle_zero_bytes(scratch_mem, sizeof(g_fallback_scratch));
    }

    LIFECYCLE_RUST_SPEC *specs = (LIFECYCLE_RUST_SPEC *)scratch_mem;
    uint8_t *rust_scratch = (uint8_t *)(scratch_mem + specs_bytes);
    for (uint32_t i = 0U; i < n; ++i) {
        specs[i] = g_lifecycle_stage.Nodes[i].Spec;
    }

    uint32_t *startup_out = (uint32_t *)(policy_mem + startup_off);
    uint32_t *shutdown_out = (uint32_t *)(policy_mem + shutdown_off);
    uint32_t startup_count = 0U;
    uint32_t shutdown_count = 0U;

    int32_t rc = lifecycle_plan_build_dag(
        specs,
        n,
        g_lifecycle_stage.Edges,
        m,
        g_lifecycle_stage.Handoff.Profile,
        g_lifecycle_stage.Handoff.MaxWeight,
        rust_scratch,
        plan_scratch,
        startup_out,
        &startup_count,
        shutdown_out,
        &shutdown_count
    );

    uint32_t wave_count = 0U;
    uint32_t critical_depth = 0U;
    if (rc == 0 &&
        startup_count == shutdown_count &&
        startup_count <= n
    ) {
        rc = lifecycle_plan_metrics(
            specs,
            n,
            g_lifecycle_stage.Edges,
            m,
            startup_out,
            startup_count,
            rust_scratch,
            plan_scratch,
            &wave_count,
            &critical_depth
        );
    }

    if (dynamic) {
        g_lifecycle_free_pages(g_lifecycle_alloc_ctx, scratch_mem, scratch_pages);
    }

    if (rc != 0 ||
        startup_count != shutdown_count ||
        startup_count > n
    ) {
        if (dynamic) {
            g_lifecycle_free_pages(g_lifecycle_alloc_ctx, policy_mem, policy_pages);
            g_lifecycle_free_pages(g_lifecycle_alloc_ctx, rt_mem, rt_pages);
        }
        g_lifecycle_rt.Phase = LC_SEAL_FAILED;
        return LIFECYCLE_ERR_PLAN;
    }

    LIFECYCLE_POLICY_HEADER *hdr = (LIFECYCLE_POLICY_HEADER *)policy_mem;
    hdr->HeadCanary = g_lifecycle_stage.ExpectedCanary;
    hdr->ExpectedCanary = g_lifecycle_stage.ExpectedCanary;
    hdr->Initialized = 1;
    hdr->Sealed = 1;
    hdr->Handoff = g_lifecycle_stage.Handoff;
    hdr->NodeCount = n;
    hdr->EdgeCount = m;
    hdr->PlannedCount = startup_count;
    hdr->PolicyBytes = policy_bytes;
    hdr->NodesOffset = nodes_off;
    hdr->EdgesOffset = edges_off;
    hdr->StartupOffset = startup_off;
    hdr->ShutdownOffset = shutdown_off;
    hdr->TailOffset = tail_off;
    hdr->WaveCount = wave_count;
    hdr->CriticalDepth = critical_depth;
    hdr->Reserved = 0U;

    lifecycle_copy_bytes(policy_mem + nodes_off, g_lifecycle_stage.Nodes,
        (size_t)n * sizeof(LIFECYCLE_POLICY_NODE));
    if (m > 0U) {
        lifecycle_copy_bytes(policy_mem + edges_off, g_lifecycle_stage.Edges,
            (size_t)m * sizeof(LIFECYCLE_RUST_EDGE));
    }
    *(uint64_t *)(policy_mem + tail_off) = g_lifecycle_stage.ExpectedCanary ^ LIFECYCLE_TAIL_XOR;

    g_lifecycle_rt.Phase = LC_SEALING;
    if (g_protect_ro) {
        uint64_t ro_bytes = dynamic
            ? (uint64_t)policy_pages * LIFECYCLE_PAGE_BYTES
            : (uint64_t)sizeof(g_fallback_policy_page);
        if (!g_protect_ro(policy_mem, ro_bytes)) {
            if (dynamic) {
                g_lifecycle_free_pages(g_lifecycle_alloc_ctx, policy_mem, policy_pages);
                g_lifecycle_free_pages(g_lifecycle_alloc_ctx, rt_mem, rt_pages);
            }
            g_lifecycle_rt.Phase = LC_SEAL_FAILED;
            return LIFECYCLE_ERR_INVALID;
        }
        g_lifecycle_rt.RoProtected = 1U;
    }

    free_stage_private();
    g_lifecycle_rt.Policy = hdr;
    g_lifecycle_rt.PolicyPages = dynamic ? policy_pages : 0U;
    g_lifecycle_rt.Nodes = rt_mem;
    g_lifecycle_rt.RuntimePages = dynamic ? rt_pages : 0U;
    g_lifecycle_rt.Phase = LC_READY;
    return LIFECYCLE_OK;
}

// ====== lifecycle_collect ======

int lifecycle_collect(const LIFECYCLE_NODE_DESC *const *entries, uint32_t count,
    const uint32_t *required, uint32_t required_count, LIFECYCLE_NODE_DESC *nodes,
    uint32_t capacity, void *context) {
    if (!entries ||
        !nodes ||
        !count ||
        count > capacity ||
        count > LIFECYCLE_NODE_LIMIT ||
        required_count > count ||
        (required_count && !required)
    ) {
        return LIFECYCLE_ERR_INVALID;
    }

    for (uint32_t i = 0U; i < count; ++i) {
        const LIFECYCLE_NODE_DESC *entry = entries[i];
        if (!entry ||
            entry->Id == LIFECYCLE_PARENT_NONE ||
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

// ====== lifecycle_query_node ======

int lifecycle_query_node(uint32_t index, LIFECYCLE_NODE_STATUS *out) {
    if (!lifecycle_policy_intact()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (!out) {
        return LIFECYCLE_ERR_INVALID;
    }

    if (g_lifecycle_rt.Policy) {
        const LIFECYCLE_POLICY_HEADER *h = g_lifecycle_rt.Policy;
        if (index >= h->NodeCount) {
            return LIFECYCLE_ERR_INVALID;
        }
        const LIFECYCLE_POLICY_NODE *pn = &lifecycle_policy_nodes(h)[index];
        const LIFECYCLE_RUNTIME_NODE *rn = &g_lifecycle_rt.Nodes[index];
        out->Id = pn->Spec.Id;
        out->ParentId = pn->Spec.ParentId;
        out->Weight = pn->Spec.Weight;
        out->Subweight = pn->Spec.Subweight;
        out->Flags = pn->Spec.Flags;
        out->State = rn->State;
        out->StartMs = rn->StartMs;
        out->StopMs = rn->StopMs;
        out->RetryCount = rn->RetryCount;
        copy_name_private(out->Name, pn->Name);
        return LIFECYCLE_OK;
    }

    if (index >= g_lifecycle_stage.NodeCount) {
        return LIFECYCLE_ERR_INVALID;
    }
    const LIFECYCLE_POLICY_NODE *pn = &g_lifecycle_stage.Nodes[index];
    out->Id = pn->Spec.Id;
    out->ParentId = pn->Spec.ParentId;
    out->Weight = pn->Spec.Weight;
    out->Subweight = pn->Spec.Subweight;
    out->Flags = pn->Spec.Flags;
    out->State = LIFECYCLE_STATE_IDLE;
    out->StartMs = 0U;
    out->StopMs = 0U;
    out->RetryCount = 0U;
    copy_name_private(out->Name, pn->Name);
    return LIFECYCLE_OK;
}

// ====== lifecycle_stats ======

int lifecycle_stats(LIFECYCLE_STATS *out) {
    if (!lifecycle_policy_intact()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (!out) {
        return LIFECYCLE_ERR_INVALID;
    }

    if (!g_lifecycle_rt.Policy) {
        out->Profile = g_lifecycle_stage.Handoff.Profile;
        out->MaxWeight = g_lifecycle_stage.Handoff.MaxWeight;
        out->RegisteredNodes = g_lifecycle_stage.NodeCount;
        out->PlannedNodes = 0U;
        out->StartedNodes = 0U;
        out->DegradedNodes = 0U;
        out->FailedNodes = 0U;
        out->SkippedNodes = 0U;
        out->DeferredNodes = 0U;
        out->StoppedNodes = 0U;
        out->RecoveriesRun = 0U;
        out->TotalStartMs = 0U;
        out->TotalStopMs = 0U;
        out->WaveCount = 0U;
        out->CriticalDepth = 0U;
        out->Sealed = 0U;
        out->ShutdownDone = 0U;
        return LIFECYCLE_OK;
    }

    const LIFECYCLE_POLICY_HEADER *h = g_lifecycle_rt.Policy;
    out->Profile = h->Handoff.Profile;
    out->MaxWeight = h->Handoff.MaxWeight;
    out->RegisteredNodes = h->NodeCount;
    out->PlannedNodes = h->PlannedCount;
    out->StartedNodes = 0U;
    out->DegradedNodes = 0U;
    out->FailedNodes = 0U;
    out->SkippedNodes = 0U;
    out->DeferredNodes = 0U;
    out->StoppedNodes = 0U;
    out->RecoveriesRun = g_lifecycle_rt.RecoveriesRun;
    for (uint32_t i = 0U; i < h->NodeCount; ++i) {
        if (g_lifecycle_rt.Nodes[i].State == LIFECYCLE_STATE_STARTED) {
            out->StartedNodes++;
        }
        else if (g_lifecycle_rt.Nodes[i].State == LIFECYCLE_STATE_DEGRADED) {
            out->DegradedNodes++;
        }
        else if (g_lifecycle_rt.Nodes[i].State == LIFECYCLE_STATE_FAILED) {
            out->FailedNodes++;
        }
        else if (g_lifecycle_rt.Nodes[i].State == LIFECYCLE_STATE_SKIPPED) {
            out->SkippedNodes++;
        }
        else if (g_lifecycle_rt.Nodes[i].State == LIFECYCLE_STATE_DEFERRED) {
            out->DeferredNodes++;
        }
        else if (g_lifecycle_rt.Nodes[i].State == LIFECYCLE_STATE_STOPPED) {
            out->StoppedNodes++;
        }
    }
    out->TotalStartMs = g_lifecycle_rt.TotalStartMs;
    out->TotalStopMs = g_lifecycle_rt.TotalStopMs;
    out->WaveCount = h->WaveCount;
    out->CriticalDepth = h->CriticalDepth;
    out->Sealed = (h->Sealed &&
        g_lifecycle_rt.Phase != LC_SEALING &&
        g_lifecycle_rt.Phase != LC_SEAL_FAILED) ? 1U : 0U;
    out->ShutdownDone = g_lifecycle_rt.Phase == LC_STOPPED ? 1U : 0U;
    return LIFECYCLE_OK;
}
