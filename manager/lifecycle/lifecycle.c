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

typedef struct {
    uint32_t  FromId;
    uint32_t  ToId;
    uint32_t  Kind;
} LIFECYCLE_RUST_EDGE;

_Static_assert(sizeof(LIFECYCLE_RUST_SPEC) == 16U, "LifecycleNodeSpec ABI size");
_Static_assert(sizeof(LIFECYCLE_RUST_EDGE) == 12U, "LifecycleDepEdge ABI size");

extern uint32_t lifecycle_handoff_checksum(const LIFECYCLE_BOOT_HANDOFF *handoff);
extern uint32_t lifecycle_handoff_validate(const LIFECYCLE_BOOT_HANDOFF *handoff);
extern uint32_t lifecycle_plan_scratch_bytes(uint32_t node_count, uint32_t edge_count);
extern int32_t lifecycle_plan_build_dag(const LIFECYCLE_RUST_SPEC *specs,
                                        uint32_t count,
                                        const LIFECYCLE_RUST_EDGE *edges,
                                        uint32_t edge_count,
                                        uint16_t profile,
                                        uint16_t max_weight,
                                        uint8_t *scratch,
                                        uint32_t scratch_bytes,
                                        uint32_t *startup_out,
                                        uint32_t *startup_count_out,
                                        uint32_t *shutdown_out,
                                        uint32_t *shutdown_count_out);

// ====== lifecycle internal store ======

#define LIFECYCLE_DEFAULT_CANARY 0x6C6966656379636CULL
#define LIFECYCLE_TAIL_XOR       0xA5A5A5A5A5A5A5A5ULL
#define LIFECYCLE_PAGE_BYTES     4096U

typedef struct {
    LIFECYCLE_RUST_SPEC  Spec;
    char                 Name[LIFECYCLE_NAME_BYTES];
    LIFECYCLE_STEP_FN    StartFn;
    LIFECYCLE_STEP_FN    StopFn;
    void                *Context;
    uint32_t             MaxRetries;
    uint32_t             RetryCooldownMs;
} LIFECYCLE_POLICY_NODE;

typedef struct {
    uint32_t  State;
    uint32_t  StartMs;
    uint32_t  StopMs;
    uint32_t  RetryCount;
    uint64_t  LastAttemptMs;
} LIFECYCLE_RUNTIME_NODE;

typedef struct {
    uint64_t                HeadCanary;
    uint64_t                ExpectedCanary;
    int                     Initialized;
    int                     Sealed;
    LIFECYCLE_BOOT_HANDOFF  Handoff;
    uint32_t                NodeCount;
    uint32_t                EdgeCount;
    uint32_t                PlannedCount;
    uint32_t                PolicyBytes;
    uint32_t                NodesOffset;
    uint32_t                EdgesOffset;
    uint32_t                StartupOffset;
    uint32_t                ShutdownOffset;
    uint32_t                TailOffset;
    uint32_t                Reserved;
} LIFECYCLE_POLICY_HEADER;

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
    int                     Initialized;
    uint64_t                ExpectedCanary;
    LIFECYCLE_BOOT_HANDOFF  Handoff;
    LIFECYCLE_POLICY_NODE  *Nodes;
    uint32_t                NodeCount;
    uint32_t                NodeCap;
    uint32_t                NodePages;
    LIFECYCLE_RUST_EDGE    *Edges;
    uint32_t                EdgeCount;
    uint32_t                EdgeCap;
    uint32_t                EdgePages;
} LIFECYCLE_STAGE_STORE;

typedef struct {
    LIFECYCLE_PHASE          Phase;
    uint32_t                 RoProtected;
    uint32_t                 RecoveriesRun;
    uint32_t                 TotalStartMs;
    uint32_t                 TotalStopMs;
    LIFECYCLE_POLICY_HEADER *Policy;
    uint32_t                 PolicyPages;
    LIFECYCLE_RUNTIME_NODE  *Nodes;
    uint32_t                 RuntimePages;
} LIFECYCLE_RUNTIME_STORE;

static LIFECYCLE_STAGE_STORE g_stage;
static LIFECYCLE_RUNTIME_STORE g_rt;
static LIFECYCLE_PROTECT_RO_FN g_protect_ro;
static LIFECYCLE_ALLOC_PAGES_FN g_alloc_pages;
static LIFECYCLE_FREE_PAGES_FN g_free_pages;
static void *g_alloc_ctx;

// Static fallback used only when no dynamic allocator is registered (legacy host tests).
_Alignas(4096) static unsigned char g_fallback_policy_page[LIFECYCLE_PAGE_BYTES];
static LIFECYCLE_POLICY_NODE g_fallback_stage_nodes[LIFECYCLE_MAX_NODES];
static LIFECYCLE_RUST_EDGE g_fallback_stage_edges[LIFECYCLE_MAX_NODES * 2U];
static LIFECYCLE_RUNTIME_NODE g_fallback_rt_nodes[LIFECYCLE_MAX_NODES];
static uint32_t g_fallback_scratch[LIFECYCLE_MAX_NODES * 16U];

// ====== align_up_u32_private ======

static uint32_t align_up_u32_private(uint32_t val, uint32_t align) {
    return (val + align - 1U) & ~(align - 1U);
}

// ====== pages_for_bytes_private ======

static uint32_t pages_for_bytes_private(uint32_t bytes) {
    return (bytes + LIFECYCLE_PAGE_BYTES - 1U) / LIFECYCLE_PAGE_BYTES;
}

// ====== zero_bytes_private ======

static void zero_bytes_private(void *ptr, size_t bytes) {
    unsigned char *dst = (unsigned char *)ptr;
    for (size_t i = 0; i < bytes; ++i) {
        dst[i] = 0U;
    }
}

// ====== copy_bytes_private ======

static void copy_bytes_private(void *dst, const void *src, size_t bytes) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    for (size_t i = 0; i < bytes; ++i) {
        d[i] = s[i];
    }
}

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

// ====== read_clock_private ======

static uint64_t read_clock_private(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx) {
    return clock_ms ? clock_ms(clock_ctx) : 0ULL;
}

// ====== free_stage_private ======

static void free_stage_private(void) {
    if (g_stage.Nodes &&
        g_stage.NodePages > 0U &&
        g_free_pages
    ) {
        g_free_pages(g_alloc_ctx, g_stage.Nodes, g_stage.NodePages);
    }
    if (g_stage.Edges &&
        g_stage.EdgePages > 0U &&
        g_free_pages
    ) {
        g_free_pages(g_alloc_ctx, g_stage.Edges, g_stage.EdgePages);
    }
    zero_bytes_private(&g_stage, sizeof(g_stage));
}

// ====== policy_nodes_private ======

static const LIFECYCLE_POLICY_NODE *policy_nodes_private(const LIFECYCLE_POLICY_HEADER *h) {
    return (const LIFECYCLE_POLICY_NODE *)((const unsigned char *)h + h->NodesOffset);
}

// ====== policy_edges_private ======

static const LIFECYCLE_RUST_EDGE *policy_edges_private(const LIFECYCLE_POLICY_HEADER *h) {
    return (const LIFECYCLE_RUST_EDGE *)((const unsigned char *)h + h->EdgesOffset);
}

// ====== policy_startup_private ======

static const uint32_t *policy_startup_private(const LIFECYCLE_POLICY_HEADER *h) {
    return (const uint32_t *)((const unsigned char *)h + h->StartupOffset);
}

// ====== policy_shutdown_private ======

static const uint32_t *policy_shutdown_private(const LIFECYCLE_POLICY_HEADER *h) {
    return (const uint32_t *)((const unsigned char *)h + h->ShutdownOffset);
}

// ====== policy_intact_private ======

static int policy_intact_private(void) {
    const LIFECYCLE_POLICY_HEADER *h = g_rt.Policy;
    if (!h) {
        return g_stage.Initialized && g_stage.ExpectedCanary != 0ULL;
    }
    uint64_t expected = h->ExpectedCanary;
    if (!h->Initialized ||
        !expected ||
        h->HeadCanary != expected ||
        h->NodeCount > LIFECYCLE_NODE_LIMIT ||
        h->EdgeCount > LIFECYCLE_EDGE_LIMIT ||
        h->PlannedCount > h->NodeCount ||
        h->TailOffset + sizeof(uint64_t) > h->PolicyBytes
    ) {
        return 0;
    }
    const uint64_t *tail = (const uint64_t *)((const unsigned char *)h + h->TailOffset);
    if (*tail != (expected ^ LIFECYCLE_TAIL_XOR)) {
        return 0;
    }
    return 1;
}

// ====== is_sealed_private ======

static int is_sealed_private(void) {
    return g_rt.Policy != NULL && g_rt.Policy->Sealed != 0;
}

// ====== ensure_stage_nodes_private ======

static int ensure_stage_nodes_private(uint32_t needed) {
    if (needed > LIFECYCLE_NODE_LIMIT) {
        return LIFECYCLE_ERR_FULL;
    }
    if (needed <= g_stage.NodeCap) {
        return LIFECYCLE_OK;
    }
    if (!g_alloc_pages || !g_free_pages) {
        if (needed > LIFECYCLE_MAX_NODES) {
            return LIFECYCLE_ERR_NOMEM;
        }
        g_stage.Nodes = g_fallback_stage_nodes;
        g_stage.NodeCap = LIFECYCLE_MAX_NODES;
        g_stage.NodePages = 0U;
        return LIFECYCLE_OK;
    }
    uint32_t next_cap = g_stage.NodeCap ? g_stage.NodeCap * 2U : 16U;
    while (next_cap < needed) {
        next_cap *= 2U;
    }
    if (next_cap > LIFECYCLE_NODE_LIMIT) {
        next_cap = LIFECYCLE_NODE_LIMIT;
    }
    uint32_t pages = pages_for_bytes_private(next_cap * (uint32_t)sizeof(LIFECYCLE_POLICY_NODE));
    LIFECYCLE_POLICY_NODE *buf = (LIFECYCLE_POLICY_NODE *)g_alloc_pages(g_alloc_ctx, pages);
    if (!buf) {
        return LIFECYCLE_ERR_NOMEM;
    }
    zero_bytes_private(buf, (size_t)pages * LIFECYCLE_PAGE_BYTES);
    if (g_stage.Nodes && g_stage.NodeCount > 0U) {
        copy_bytes_private(buf, g_stage.Nodes, (size_t)g_stage.NodeCount * sizeof(LIFECYCLE_POLICY_NODE));
    }
    if (g_stage.Nodes && g_stage.NodePages > 0U) {
        g_free_pages(g_alloc_ctx, g_stage.Nodes, g_stage.NodePages);
    }
    g_stage.Nodes = buf;
    g_stage.NodeCap = next_cap;
    g_stage.NodePages = pages;
    return LIFECYCLE_OK;
}

// ====== ensure_stage_edges_private ======

static int ensure_stage_edges_private(uint32_t needed) {
    if (needed > LIFECYCLE_EDGE_LIMIT) {
        return LIFECYCLE_ERR_FULL;
    }
    if (needed <= g_stage.EdgeCap) {
        return LIFECYCLE_OK;
    }
    if (!g_alloc_pages || !g_free_pages) {
        if (needed > LIFECYCLE_MAX_NODES * 2U) {
            return LIFECYCLE_ERR_NOMEM;
        }
        g_stage.Edges = g_fallback_stage_edges;
        g_stage.EdgeCap = LIFECYCLE_MAX_NODES * 2U;
        g_stage.EdgePages = 0U;
        return LIFECYCLE_OK;
    }
    uint32_t next_cap = g_stage.EdgeCap ? g_stage.EdgeCap * 2U : 32U;
    while (next_cap < needed) {
        next_cap *= 2U;
    }
    if (next_cap > LIFECYCLE_EDGE_LIMIT) {
        next_cap = LIFECYCLE_EDGE_LIMIT;
    }
    uint32_t pages = pages_for_bytes_private(next_cap * (uint32_t)sizeof(LIFECYCLE_RUST_EDGE));
    LIFECYCLE_RUST_EDGE *buf = (LIFECYCLE_RUST_EDGE *)g_alloc_pages(g_alloc_ctx, pages);
    if (!buf) {
        return LIFECYCLE_ERR_NOMEM;
    }
    zero_bytes_private(buf, (size_t)pages * LIFECYCLE_PAGE_BYTES);
    if (g_stage.Edges && g_stage.EdgeCount > 0U) {
        copy_bytes_private(buf, g_stage.Edges, (size_t)g_stage.EdgeCount * sizeof(LIFECYCLE_RUST_EDGE));
    }
    if (g_stage.Edges && g_stage.EdgePages > 0U) {
        g_free_pages(g_alloc_ctx, g_stage.Edges, g_stage.EdgePages);
    }
    g_stage.Edges = buf;
    g_stage.EdgeCap = next_cap;
    g_stage.EdgePages = pages;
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
    if (is_sealed_private()) {
        return;
    }
    g_alloc_pages = alloc_fn;
    g_free_pages = free_fn;
    g_alloc_ctx = ctx;
}

// ====== lifecycle_init ======

int lifecycle_init(const LIFECYCLE_BOOT_HANDOFF *handoff) {
    if (is_sealed_private()) {
        return LIFECYCLE_ERR_SEALED;
    }

    LIFECYCLE_BOOT_HANDOFF active;
    if (handoff) {
        if (!lifecycle_handoff_is_valid(handoff)) {
            return LIFECYCLE_ERR_INVALID;
        }
        active = *handoff;
    } else {
        lifecycle_handoff_init(&active, LIFECYCLE_PROFILE_ORDINARY, 4U, 0U);
    }

    free_stage_private();
    if (g_rt.Policy && g_rt.PolicyPages > 0U && g_free_pages && !g_rt.RoProtected) {
        g_free_pages(g_alloc_ctx, g_rt.Policy, g_rt.PolicyPages);
    }
    if (g_rt.Nodes && g_rt.RuntimePages > 0U && g_free_pages) {
        g_free_pages(g_alloc_ctx, g_rt.Nodes, g_rt.RuntimePages);
    }
    zero_bytes_private(&g_rt, sizeof(g_rt));

    g_stage.Initialized = 1;
    g_stage.ExpectedCanary = LIFECYCLE_DEFAULT_CANARY;
    g_stage.Handoff = active;
    g_rt.Phase = LC_CONFIGURING;
    return LIFECYCLE_OK;
}

// ====== lifecycle_set_canary ======

int lifecycle_set_canary(uint64_t canary) {
    if (!policy_intact_private()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (is_sealed_private()) {
        return LIFECYCLE_ERR_SEALED;
    }
    if (canary == 0ULL) {
        return LIFECYCLE_ERR_INVALID;
    }
    g_stage.ExpectedCanary = canary;
    return LIFECYCLE_OK;
}

// ====== lifecycle_set_protect_ro ======

void lifecycle_set_protect_ro(LIFECYCLE_PROTECT_RO_FN fn) {
    if (is_sealed_private()) {
        return;
    }
    g_protect_ro = fn;
}

// ====== lifecycle_is_ro_protected ======

int lifecycle_is_ro_protected(void) {
    return g_rt.RoProtected != 0U ? 1 : 0;
}

// ====== lifecycle_register ======

int lifecycle_register(const LIFECYCLE_NODE_DESC *desc) {
    if (!policy_intact_private()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (is_sealed_private()) {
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
        g_stage.EdgeCount > LIFECYCLE_EDGE_LIMIT - desc->DepCount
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

    int rc = ensure_stage_nodes_private(g_stage.NodeCount + 1U);
    if (rc != LIFECYCLE_OK) {
        return rc;
    }
    if (desc->DepCount > 0U) {
        rc = ensure_stage_edges_private(g_stage.EdgeCount + desc->DepCount);
        if (rc != LIFECYCLE_OK) {
            return rc;
        }
    }

    LIFECYCLE_POLICY_NODE *pn = &g_stage.Nodes[g_stage.NodeCount];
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
        LIFECYCLE_RUST_EDGE *edge = &g_stage.Edges[g_stage.EdgeCount + d];
        edge->FromId = desc->Id;
        edge->ToId = desc->Deps[d].TargetId;
        edge->Kind = desc->Deps[d].Kind;
    }

    g_stage.NodeCount++;
    g_stage.EdgeCount += desc->DepCount;
    return LIFECYCLE_OK;
}

// ====== lifecycle_seal ======

int lifecycle_seal(void) {
    if (g_rt.Phase == LC_SEALING ||
        g_rt.Phase == LC_SEAL_FAILED
    ) {
        return LIFECYCLE_ERR_INVALID;
    }
    if (!policy_intact_private()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (is_sealed_private()) {
        return LIFECYCLE_OK;
    }
    if (g_stage.NodeCount == 0U) {
        return LIFECYCLE_ERR_INVALID;
    }

    uint32_t n = g_stage.NodeCount;
    uint32_t m = g_stage.EdgeCount;
    uint32_t nodes_off = align_up_u32_private((uint32_t)sizeof(LIFECYCLE_POLICY_HEADER), 8U);
    uint32_t edges_off = align_up_u32_private(nodes_off + n * (uint32_t)sizeof(LIFECYCLE_POLICY_NODE), 8U);
    uint32_t startup_off = align_up_u32_private(edges_off + m * (uint32_t)sizeof(LIFECYCLE_RUST_EDGE), 4U);
    uint32_t shutdown_off = align_up_u32_private(startup_off + n * (uint32_t)sizeof(uint32_t), 4U);
    uint32_t tail_off = align_up_u32_private(shutdown_off + n * (uint32_t)sizeof(uint32_t), 8U);
    uint32_t policy_bytes = tail_off + (uint32_t)sizeof(uint64_t);
    uint32_t policy_pages = pages_for_bytes_private(policy_bytes);
    uint32_t rt_bytes = n * (uint32_t)sizeof(LIFECYCLE_RUNTIME_NODE);
    uint32_t rt_pages = pages_for_bytes_private(rt_bytes);

    uint32_t specs_bytes = align_up_u32_private(n * (uint32_t)sizeof(LIFECYCLE_RUST_SPEC), 8U);
    uint32_t plan_scratch = lifecycle_plan_scratch_bytes(n, m);
    if (!plan_scratch) {
        g_rt.Phase = LC_SEAL_FAILED;
        return LIFECYCLE_ERR_PLAN;
    }
    uint32_t total_scratch = specs_bytes + plan_scratch;
    uint32_t scratch_pages = pages_for_bytes_private(total_scratch);

    unsigned char *policy_mem = NULL;
    LIFECYCLE_RUNTIME_NODE *rt_mem = NULL;
    unsigned char *scratch_mem = NULL;
    int dynamic = (g_alloc_pages != NULL && g_free_pages != NULL);

    if (dynamic) {
        policy_mem = (unsigned char *)g_alloc_pages(g_alloc_ctx, policy_pages);
        rt_mem = (LIFECYCLE_RUNTIME_NODE *)g_alloc_pages(g_alloc_ctx, rt_pages);
        scratch_mem = (unsigned char *)g_alloc_pages(g_alloc_ctx, scratch_pages);
        if (!policy_mem || !rt_mem || !scratch_mem) {
            if (policy_mem) {
                g_free_pages(g_alloc_ctx, policy_mem, policy_pages);
            }
            if (rt_mem) {
                g_free_pages(g_alloc_ctx, rt_mem, rt_pages);
            }
            if (scratch_mem) {
                g_free_pages(g_alloc_ctx, scratch_mem, scratch_pages);
            }
            g_rt.Phase = LC_SEAL_FAILED;
            return LIFECYCLE_ERR_NOMEM;
        }
        zero_bytes_private(policy_mem, (size_t)policy_pages * LIFECYCLE_PAGE_BYTES);
        zero_bytes_private(rt_mem, (size_t)rt_pages * LIFECYCLE_PAGE_BYTES);
        zero_bytes_private(scratch_mem, (size_t)scratch_pages * LIFECYCLE_PAGE_BYTES);
    } else {
        if (policy_bytes > sizeof(g_fallback_policy_page) ||
            n > LIFECYCLE_MAX_NODES ||
            total_scratch > sizeof(g_fallback_scratch)
        ) {
            g_rt.Phase = LC_SEAL_FAILED;
            return LIFECYCLE_ERR_NOMEM;
        }
        policy_mem = g_fallback_policy_page;
        rt_mem = g_fallback_rt_nodes;
        scratch_mem = (unsigned char *)g_fallback_scratch;
        zero_bytes_private(policy_mem, sizeof(g_fallback_policy_page));
        zero_bytes_private(rt_mem, sizeof(g_fallback_rt_nodes));
        zero_bytes_private(scratch_mem, sizeof(g_fallback_scratch));
    }

    LIFECYCLE_RUST_SPEC *specs = (LIFECYCLE_RUST_SPEC *)scratch_mem;
    uint8_t *rust_scratch = (uint8_t *)(scratch_mem + specs_bytes);
    for (uint32_t i = 0U; i < n; ++i) {
        specs[i] = g_stage.Nodes[i].Spec;
    }

    uint32_t *startup_out = (uint32_t *)(policy_mem + startup_off);
    uint32_t *shutdown_out = (uint32_t *)(policy_mem + shutdown_off);
    uint32_t startup_count = 0U;
    uint32_t shutdown_count = 0U;

    int32_t rc = lifecycle_plan_build_dag(
        specs,
        n,
        g_stage.Edges,
        m,
        g_stage.Handoff.Profile,
        g_stage.Handoff.MaxWeight,
        rust_scratch,
        plan_scratch,
        startup_out,
        &startup_count,
        shutdown_out,
        &shutdown_count
    );

    if (dynamic) {
        g_free_pages(g_alloc_ctx, scratch_mem, scratch_pages);
    }

    if (rc != 0 ||
        startup_count != shutdown_count ||
        startup_count > n
    ) {
        if (dynamic) {
            g_free_pages(g_alloc_ctx, policy_mem, policy_pages);
            g_free_pages(g_alloc_ctx, rt_mem, rt_pages);
        }
        g_rt.Phase = LC_SEAL_FAILED;
        return LIFECYCLE_ERR_PLAN;
    }

    LIFECYCLE_POLICY_HEADER *hdr = (LIFECYCLE_POLICY_HEADER *)policy_mem;
    hdr->HeadCanary = g_stage.ExpectedCanary;
    hdr->ExpectedCanary = g_stage.ExpectedCanary;
    hdr->Initialized = 1;
    hdr->Sealed = 1;
    hdr->Handoff = g_stage.Handoff;
    hdr->NodeCount = n;
    hdr->EdgeCount = m;
    hdr->PlannedCount = startup_count;
    hdr->PolicyBytes = policy_bytes;
    hdr->NodesOffset = nodes_off;
    hdr->EdgesOffset = edges_off;
    hdr->StartupOffset = startup_off;
    hdr->ShutdownOffset = shutdown_off;
    hdr->TailOffset = tail_off;
    hdr->Reserved = 0U;

    copy_bytes_private(policy_mem + nodes_off, g_stage.Nodes, (size_t)n * sizeof(LIFECYCLE_POLICY_NODE));
    if (m > 0U) {
        copy_bytes_private(policy_mem + edges_off, g_stage.Edges, (size_t)m * sizeof(LIFECYCLE_RUST_EDGE));
    }
    *(uint64_t *)(policy_mem + tail_off) = g_stage.ExpectedCanary ^ LIFECYCLE_TAIL_XOR;

    g_rt.Phase = LC_SEALING;
    if (g_protect_ro) {
        uint64_t ro_bytes = dynamic ? (uint64_t)policy_pages * LIFECYCLE_PAGE_BYTES : (uint64_t)sizeof(g_fallback_policy_page);
        if (!g_protect_ro(policy_mem, ro_bytes)) {
            if (dynamic) {
                g_free_pages(g_alloc_ctx, policy_mem, policy_pages);
                g_free_pages(g_alloc_ctx, rt_mem, rt_pages);
            }
            g_rt.Phase = LC_SEAL_FAILED;
            return LIFECYCLE_ERR_INVALID;
        }
        g_rt.RoProtected = 1U;
    }

    free_stage_private();
    g_rt.Policy = hdr;
    g_rt.PolicyPages = dynamic ? policy_pages : 0U;
    g_rt.Nodes = rt_mem;
    g_rt.RuntimePages = dynamic ? rt_pages : 0U;
    g_rt.Phase = LC_READY;
    return LIFECYCLE_OK;
}

// ====== stop_started_private ======

static int stop_started_private(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx) {
    if (!policy_intact_private() || !g_rt.Policy) {
        return LIFECYCLE_ERR_CORRUPT;
    }

    const LIFECYCLE_POLICY_HEADER *h = g_rt.Policy;
    const LIFECYCLE_POLICY_NODE *nodes = policy_nodes_private(h);
    const uint32_t *shutdown_order = policy_shutdown_private(h);

    g_rt.Phase = LC_STOPPING;
    int any_stop_failed = 0;
    uint64_t total_t0 = read_clock_private(clock_ms, clock_ctx);
    for (uint32_t step = 0U; step < h->PlannedCount; ++step) {
        uint32_t idx = shutdown_order[step];
        const LIFECYCLE_POLICY_NODE *pn = &nodes[idx];
        LIFECYCLE_RUNTIME_NODE *rn = &g_rt.Nodes[idx];
        if (rn->State != LIFECYCLE_STATE_STARTED &&
            rn->State != LIFECYCLE_STATE_DEGRADED
        ) {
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
    g_rt.TotalStopMs = (total_t1 >= total_t0) ? (uint32_t)(total_t1 - total_t0) : 0U;
    if (any_stop_failed) {
        g_rt.Phase = LC_STOP_FAILED;
        return LIFECYCLE_ERR_STOP_FAILED;
    }

    g_rt.Phase = LC_STOPPED;
    return LIFECYCLE_OK;
}

// ====== rollback_private ======

static int rollback_private(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx, uint64_t start) {
    uint64_t end = read_clock_private(clock_ms, clock_ctx);
    g_rt.TotalStartMs = end >= start ? (uint32_t)(end - start) : 0U;

    int result = stop_started_private(clock_ms, clock_ctx);
    return result == LIFECYCLE_OK ? LIFECYCLE_ERR_START_FAILED : result;
}

// ====== node_state_by_id_private ======

static uint32_t node_state_by_id_private(const LIFECYCLE_POLICY_HEADER *h, uint32_t id) {
    const LIFECYCLE_POLICY_NODE *nodes = policy_nodes_private(h);
    for (uint32_t i = 0U; i < h->NodeCount; ++i) {
        if (nodes[i].Spec.Id == id) {
            return g_rt.Nodes[i].State;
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
    const LIFECYCLE_RUST_EDGE *edges = policy_edges_private(h);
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

// ====== step_to_state_private ======

static uint32_t step_to_state_private(int rc) {
    if (rc == LIFECYCLE_STEP_DEGRADED) {
        return LIFECYCLE_STATE_DEGRADED;
    }
    return rc == LIFECYCLE_STEP_OK ? LIFECYCLE_STATE_STARTED : LIFECYCLE_STATE_FAILED;
}

// ====== lifecycle_run_startup ======

int lifecycle_run_startup(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx) {
    if (!policy_intact_private()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (!is_sealed_private()) {
        return LIFECYCLE_ERR_NOT_SEALED;
    }
    if (g_rt.Phase == LC_STOP_FAILED) {
        return LIFECYCLE_ERR_STOP_FAILED;
    }
    if (g_rt.Phase == LC_RUNNING) {
        return LIFECYCLE_OK;
    }
    if (g_rt.Phase != LC_READY) {
        return LIFECYCLE_ERR_INVALID;
    }

    const LIFECYCLE_POLICY_HEADER *h = g_rt.Policy;
    const LIFECYCLE_POLICY_NODE *nodes = policy_nodes_private(h);
    const uint32_t *startup_order = policy_startup_private(h);

    g_rt.Phase = LC_STARTING;
    uint64_t total_t0 = read_clock_private(clock_ms, clock_ctx);
    for (uint32_t step = 0U; step < h->PlannedCount; ++step) {
        uint32_t idx = startup_order[step];
        const LIFECYCLE_POLICY_NODE *pn = &nodes[idx];
        LIFECYCLE_RUNTIME_NODE *rn = &g_rt.Nodes[idx];
        if (!deps_satisfied_private(h, pn)) {
            rn->State = LIFECYCLE_STATE_SKIPPED;
            if ((pn->Spec.Flags & LIFECYCLE_FLAG_ESSENTIAL) != 0U) {
                return rollback_private(clock_ms, clock_ctx, total_t0);
            }
            continue;
        }
        uint64_t t0 = read_clock_private(clock_ms, clock_ctx);
        int rc = pn->StartFn ? pn->StartFn(pn->Context) : LIFECYCLE_STEP_OK;
        uint32_t state = step_to_state_private(rc);

        while (state == LIFECYCLE_STATE_FAILED &&
               (pn->Spec.Flags & LIFECYCLE_FLAG_RECOVERABLE) != 0U &&
               rn->RetryCount < pn->MaxRetries
        ) {
            rn->State = LIFECYCLE_STATE_RECOVERING;
            rn->RetryCount++;
            rn->LastAttemptMs = read_clock_private(clock_ms, clock_ctx);
            g_rt.RecoveriesRun++;
            int clean = pn->StopFn ? pn->StopFn(pn->Context) : 1;
            if (!clean) {
                state = LIFECYCLE_STATE_FAILED;
                break;
            }
            rc = pn->StartFn ? pn->StartFn(pn->Context) : LIFECYCLE_STEP_OK;
            state = step_to_state_private(rc);
        }

        uint64_t t1 = read_clock_private(clock_ms, clock_ctx);
        rn->StartMs = (t1 >= t0) ? (uint32_t)(t1 - t0) : 0U;
        rn->State = state;

        if (state == LIFECYCLE_STATE_FAILED &&
            (pn->Spec.Flags & LIFECYCLE_FLAG_ESSENTIAL) != 0U
        ) {
            return rollback_private(clock_ms, clock_ctx, total_t0);
        }
    }

    uint64_t total_t1 = read_clock_private(clock_ms, clock_ctx);
    g_rt.TotalStartMs = (total_t1 >= total_t0) ? (uint32_t)(total_t1 - total_t0) : 0U;
    g_rt.Phase = LC_RUNNING;
    return LIFECYCLE_OK;
}

// ====== planned_index_by_id_private ======

static uint32_t planned_index_by_id_private(const LIFECYCLE_POLICY_HEADER *h, uint32_t id) {
    const LIFECYCLE_POLICY_NODE *nodes = policy_nodes_private(h);
    const uint32_t *startup = policy_startup_private(h);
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
    const LIFECYCLE_RUST_EDGE *edges = policy_edges_private(h);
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
    uint64_t t0 = read_clock_private(clock_ms, clock_ctx);

    while (state == LIFECYCLE_STATE_FAILED &&
           (pn->Spec.Flags & LIFECYCLE_FLAG_RECOVERABLE) != 0U &&
           rn->RetryCount < pn->MaxRetries
    ) {
        rn->State = LIFECYCLE_STATE_RECOVERING;
        rn->RetryCount++;
        rn->LastAttemptMs = read_clock_private(clock_ms, clock_ctx);
        g_rt.RecoveriesRun++;
        int clean = pn->StopFn ? pn->StopFn(pn->Context) : 1;
        if (!clean) {
            state = LIFECYCLE_STATE_FAILED;
            break;
        }
        int rc = pn->StartFn ? pn->StartFn(pn->Context) : LIFECYCLE_STEP_OK;
        state = step_to_state_private(rc);
    }

    uint64_t t1 = read_clock_private(clock_ms, clock_ctx);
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
    if (!policy_intact_private()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (!is_sealed_private()) {
        return LIFECYCLE_ERR_NOT_SEALED;
    }
    if (g_rt.Phase == LC_STOP_FAILED) {
        return LIFECYCLE_ERR_STOP_FAILED;
    }
    if (g_rt.Phase == LC_RUNNING) {
        return LIFECYCLE_OK;
    }
    if (g_rt.Phase != LC_READY) {
        return LIFECYCLE_ERR_INVALID;
    }

    const LIFECYCLE_POLICY_HEADER *h = g_rt.Policy;
    const LIFECYCLE_POLICY_NODE *nodes = policy_nodes_private(h);
    const uint32_t *startup_order = policy_startup_private(h);
    uint32_t n = h->NodeCount;
    uint32_t planned = h->PlannedCount;
    if (planned == 0U) {
        g_rt.Phase = LC_RUNNING;
        return LIFECYCLE_OK;
    }

    uint32_t items_bytes = align_up_u32_private(planned * (uint32_t)sizeof(LIFECYCLE_WORK_ITEM), 8U);
    uint32_t bsp_bytes = align_up_u32_private(planned * (uint32_t)sizeof(uint32_t), 4U);
    uint32_t total_ws = items_bytes + bsp_bytes + n;
    uint32_t ws_pages = pages_for_bytes_private(total_ws);

    unsigned char stack_ws[LIFECYCLE_MAX_NODES * (sizeof(LIFECYCLE_WORK_ITEM) + sizeof(uint32_t) + 1U) + 16U];
    unsigned char *ws = NULL;
    int ws_dynamic = 0;
    if (g_alloc_pages && g_free_pages) {
        ws = (unsigned char *)g_alloc_pages(g_alloc_ctx, ws_pages);
        if (!ws) {
            return LIFECYCLE_ERR_NOMEM;
        }
        zero_bytes_private(ws, (size_t)ws_pages * LIFECYCLE_PAGE_BYTES);
        ws_dynamic = 1;
    } else {
        if (total_ws > sizeof(stack_ws)) {
            return LIFECYCLE_ERR_NOMEM;
        }
        ws = stack_ws;
        zero_bytes_private(ws, total_ws);
    }

    LIFECYCLE_WORK_ITEM *par_items = (LIFECYCLE_WORK_ITEM *)ws;
    uint32_t *bsp_wave = (uint32_t *)(ws + items_bytes);
    uint8_t *done = ws + items_bytes + bsp_bytes;

    g_rt.Phase = LC_STARTING;
    uint64_t total_t0 = read_clock_private(clock_ms, clock_ctx);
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
            if (!deps_satisfied_private(h, pn)) {
                g_rt.Nodes[idx].State = LIFECYCLE_STATE_SKIPPED;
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
            } else {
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
                    g_rt.Nodes[idx].StartMs = par_items[p].ElapsedMs;
                    g_rt.Nodes[idx].State = rc == LIFECYCLE_STEP_NOT_RUN
                        ? LIFECYCLE_STATE_SKIPPED : step_to_state_private(rc);
                    continue;
                }
                uint32_t st = finalize_node_start_private(
                    pn, &g_rt.Nodes[idx], rc, par_items[p].ElapsedMs, clock_ms, clock_ctx);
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
            uint64_t t0 = read_clock_private(clock_ms, clock_ctx);
            int rc = pn->StartFn ? pn->StartFn(pn->Context) : LIFECYCLE_STEP_OK;
            uint64_t t1 = read_clock_private(clock_ms, clock_ctx);
            uint32_t elapsed = (t1 >= t0) ? (uint32_t)(t1 - t0) : 0U;
            uint32_t st = finalize_node_start_private(
                pn, &g_rt.Nodes[idx], rc, elapsed, clock_ms, clock_ctx);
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
        g_free_pages(g_alloc_ctx, ws, ws_pages);
    }
    if (essential_failed) {
        return rollback_private(clock_ms, clock_ctx, total_t0);
    }

    uint64_t total_t1 = read_clock_private(clock_ms, clock_ctx);
    g_rt.TotalStartMs = (total_t1 >= total_t0) ? (uint32_t)(total_t1 - total_t0) : 0U;
    g_rt.Phase = LC_RUNNING;
    return LIFECYCLE_OK;
}

// ====== lifecycle_recover_node ======

int lifecycle_recover_node(uint32_t id, LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx) {
    if (!policy_intact_private()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (!is_sealed_private()) {
        return LIFECYCLE_ERR_NOT_SEALED;
    }
    if (g_rt.Phase != LC_RUNNING) {
        return LIFECYCLE_ERR_INVALID;
    }

    const LIFECYCLE_POLICY_HEADER *h = g_rt.Policy;
    const LIFECYCLE_POLICY_NODE *nodes = policy_nodes_private(h);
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
    LIFECYCLE_RUNTIME_NODE *rn = &g_rt.Nodes[idx];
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

    uint64_t now = read_clock_private(clock_ms, clock_ctx);
    if (rn->RetryCount > 0U &&
        pn->RetryCooldownMs > 0U &&
        (now < rn->LastAttemptMs || now - rn->LastAttemptMs < (uint64_t)pn->RetryCooldownMs)
    ) {
        return LIFECYCLE_ERR_COOLDOWN;
    }

    g_rt.Phase = LC_STARTING;
    rn->State = LIFECYCLE_STATE_RECOVERING;
    rn->RetryCount++;
    rn->LastAttemptMs = now;
    g_rt.RecoveriesRun++;

    int clean = pn->StopFn ? pn->StopFn(pn->Context) : 1;
    if (!clean) {
        rn->State = LIFECYCLE_STATE_FAILED;
        g_rt.Phase = LC_RUNNING;
        return LIFECYCLE_ERR_STOP_FAILED;
    }

    int rc = pn->StartFn ? pn->StartFn(pn->Context) : LIFECYCLE_STEP_OK;
    rn->State = step_to_state_private(rc);
    g_rt.Phase = LC_RUNNING;
    return rn->State == LIFECYCLE_STATE_FAILED ? LIFECYCLE_ERR_START_FAILED : LIFECYCLE_OK;
}

// ====== lifecycle_run_shutdown ======

int lifecycle_run_shutdown(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx) {
    if (!policy_intact_private()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (!is_sealed_private()) {
        return LIFECYCLE_ERR_NOT_SEALED;
    }
    if (g_rt.Phase == LC_STOP_FAILED) {
        return LIFECYCLE_ERR_STOP_FAILED;
    }
    if (g_rt.Phase == LC_STOPPED) {
        return LIFECYCLE_OK;
    }
    if (g_rt.Phase != LC_RUNNING) {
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

// ====== lifecycle_query_node ======

int lifecycle_query_node(uint32_t index, LIFECYCLE_NODE_STATUS *out) {
    if (!policy_intact_private()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (!out) {
        return LIFECYCLE_ERR_INVALID;
    }

    if (g_rt.Policy) {
        const LIFECYCLE_POLICY_HEADER *h = g_rt.Policy;
        if (index >= h->NodeCount) {
            return LIFECYCLE_ERR_INVALID;
        }
        const LIFECYCLE_POLICY_NODE *pn = &policy_nodes_private(h)[index];
        const LIFECYCLE_RUNTIME_NODE *rn = &g_rt.Nodes[index];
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

    if (index >= g_stage.NodeCount) {
        return LIFECYCLE_ERR_INVALID;
    }
    const LIFECYCLE_POLICY_NODE *pn = &g_stage.Nodes[index];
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
    if (!policy_intact_private()) {
        return LIFECYCLE_ERR_CORRUPT;
    }
    if (!out) {
        return LIFECYCLE_ERR_INVALID;
    }

    if (!g_rt.Policy) {
        out->Profile = g_stage.Handoff.Profile;
        out->MaxWeight = g_stage.Handoff.MaxWeight;
        out->RegisteredNodes = g_stage.NodeCount;
        out->PlannedNodes = 0U;
        out->StartedNodes = 0U;
        out->DegradedNodes = 0U;
        out->FailedNodes = 0U;
        out->SkippedNodes = 0U;
        out->StoppedNodes = 0U;
        out->RecoveriesRun = 0U;
        out->TotalStartMs = 0U;
        out->TotalStopMs = 0U;
        out->Sealed = 0U;
        out->ShutdownDone = 0U;
        return LIFECYCLE_OK;
    }

    const LIFECYCLE_POLICY_HEADER *h = g_rt.Policy;
    out->Profile = h->Handoff.Profile;
    out->MaxWeight = h->Handoff.MaxWeight;
    out->RegisteredNodes = h->NodeCount;
    out->PlannedNodes = h->PlannedCount;
    out->StartedNodes = 0U;
    out->DegradedNodes = 0U;
    out->FailedNodes = 0U;
    out->SkippedNodes = 0U;
    out->StoppedNodes = 0U;
    out->RecoveriesRun = g_rt.RecoveriesRun;
    for (uint32_t i = 0U; i < h->NodeCount; ++i) {
        if (g_rt.Nodes[i].State == LIFECYCLE_STATE_STARTED) {
            out->StartedNodes++;
        }
        else if (g_rt.Nodes[i].State == LIFECYCLE_STATE_DEGRADED) {
            out->DegradedNodes++;
        }
        else if (g_rt.Nodes[i].State == LIFECYCLE_STATE_FAILED) {
            out->FailedNodes++;
        }
        else if (g_rt.Nodes[i].State == LIFECYCLE_STATE_SKIPPED) {
            out->SkippedNodes++;
        }
        else if (g_rt.Nodes[i].State == LIFECYCLE_STATE_STOPPED) {
            out->StoppedNodes++;
        }
    }
    out->TotalStartMs = g_rt.TotalStartMs;
    out->TotalStopMs = g_rt.TotalStopMs;
    out->Sealed = (h->Sealed &&
        g_rt.Phase != LC_SEALING &&
        g_rt.Phase != LC_SEAL_FAILED) ? 1U : 0U;
    out->ShutdownDone = g_rt.Phase == LC_STOPPED ? 1U : 0U;
    return LIFECYCLE_OK;
}
