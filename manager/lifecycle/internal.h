#ifndef MANAGER_LIFECYCLE_INTERNAL_H
#define MANAGER_LIFECYCLE_INTERNAL_H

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
extern int32_t lifecycle_plan_metrics(const LIFECYCLE_RUST_SPEC *specs,
                                      uint32_t count,
                                      const LIFECYCLE_RUST_EDGE *edges,
                                      uint32_t edge_count,
                                      const uint32_t *startup,
                                      uint32_t startup_count,
                                      uint8_t *scratch,
                                      uint32_t scratch_bytes,
                                      uint32_t *wave_count_out,
                                      uint32_t *critical_depth_out);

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
    uint32_t                WaveCount;
    uint32_t                CriticalDepth;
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

extern LIFECYCLE_STAGE_STORE    g_lifecycle_stage;
extern LIFECYCLE_RUNTIME_STORE  g_lifecycle_rt;
extern LIFECYCLE_ALLOC_PAGES_FN g_lifecycle_alloc_pages;
extern LIFECYCLE_FREE_PAGES_FN  g_lifecycle_free_pages;
extern void                    *g_lifecycle_alloc_ctx;

// ====== lifecycle_align_up_u32 ======

static inline uint32_t lifecycle_align_up_u32(uint32_t val, uint32_t align) {
    return (val + align - 1U) & ~(align - 1U);
}

// ====== lifecycle_pages_for_bytes ======

static inline uint32_t lifecycle_pages_for_bytes(uint32_t bytes) {
    return (bytes + LIFECYCLE_PAGE_BYTES - 1U) / LIFECYCLE_PAGE_BYTES;
}

// ====== lifecycle_zero_bytes ======

static inline void lifecycle_zero_bytes(void *ptr, size_t bytes) {
    unsigned char *dst = (unsigned char *)ptr;
    for (size_t i = 0; i < bytes; ++i) {
        dst[i] = 0U;
    }
}

// ====== lifecycle_copy_bytes ======

static inline void lifecycle_copy_bytes(void *dst, const void *src, size_t bytes) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    for (size_t i = 0; i < bytes; ++i) {
        d[i] = s[i];
    }
}

// ====== lifecycle_read_clock ======

static inline uint64_t lifecycle_read_clock(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx) {
    return clock_ms ? clock_ms(clock_ctx) : 0ULL;
}

// ====== lifecycle_policy_nodes ======

static inline const LIFECYCLE_POLICY_NODE *lifecycle_policy_nodes(const LIFECYCLE_POLICY_HEADER *h) {
    return (const LIFECYCLE_POLICY_NODE *)((const unsigned char *)h + h->NodesOffset);
}

// ====== lifecycle_policy_edges ======

static inline const LIFECYCLE_RUST_EDGE *lifecycle_policy_edges(const LIFECYCLE_POLICY_HEADER *h) {
    return (const LIFECYCLE_RUST_EDGE *)((const unsigned char *)h + h->EdgesOffset);
}

// ====== lifecycle_policy_startup ======

static inline const uint32_t *lifecycle_policy_startup(const LIFECYCLE_POLICY_HEADER *h) {
    return (const uint32_t *)((const unsigned char *)h + h->StartupOffset);
}

// ====== lifecycle_policy_shutdown ======

static inline const uint32_t *lifecycle_policy_shutdown(const LIFECYCLE_POLICY_HEADER *h) {
    return (const uint32_t *)((const unsigned char *)h + h->ShutdownOffset);
}

// ====== lifecycle_policy_intact ======

static inline int lifecycle_policy_intact(void) {
    const LIFECYCLE_POLICY_HEADER *h = g_lifecycle_rt.Policy;
    if (!h) {
        return g_lifecycle_stage.Initialized && g_lifecycle_stage.ExpectedCanary != 0ULL;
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

// ====== lifecycle_is_sealed ======

static inline int lifecycle_is_sealed(void) {
    return g_lifecycle_rt.Policy != NULL && g_lifecycle_rt.Policy->Sealed != 0;
}

#endif
