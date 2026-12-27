#ifndef OS_LIFECYCLE_H
#define OS_LIFECYCLE_H

#include <stdint.h>

// ====== lifecycle constants ======

// Anti-overflow safety ceilings; runtime storage is dynamically allocated in 4 KiB pages.
#define LIFECYCLE_MAX_NODES          32U
#define LIFECYCLE_NODE_LIMIT         1024U
#define LIFECYCLE_EDGE_LIMIT         4096U
#define LIFECYCLE_NAME_BYTES         24U
#define LIFECYCLE_PARENT_NONE        0xFFFFFFFFU

#define LIFECYCLE_HANDOFF_MAGIC      0x4C434631U
#define LIFECYCLE_HANDOFF_VERSION    1U

#define LIFECYCLE_PROFILE_ORDINARY   1U
#define LIFECYCLE_PROFILE_FAST       2U
#define LIFECYCLE_PROFILE_SAFE       3U

#define LIFECYCLE_FLAG_ESSENTIAL     1U
#define LIFECYCLE_FLAG_PARALLEL      2U
#define LIFECYCLE_FLAG_DEFER_OK      4U
#define LIFECYCLE_FLAG_RECOVERABLE   8U
#define LIFECYCLE_FLAG_BSP_ONLY      16U
#define LIFECYCLE_FLAGS_MASK         (LIFECYCLE_FLAG_ESSENTIAL | LIFECYCLE_FLAG_PARALLEL | LIFECYCLE_FLAG_DEFER_OK | LIFECYCLE_FLAG_RECOVERABLE | LIFECYCLE_FLAG_BSP_ONLY)

#define LIFECYCLE_MAX_RETRIES        3U

#define LIFECYCLE_STEP_NOT_RUN       (-1)
#define LIFECYCLE_STEP_FAILED        0
#define LIFECYCLE_STEP_OK            1
#define LIFECYCLE_STEP_DEGRADED      2

#define LIFECYCLE_DEP_REQUIRED       1U
#define LIFECYCLE_DEP_OPTIONAL       2U
#define LIFECYCLE_DEP_ANY_OF         3U

#define LIFECYCLE_STATE_IDLE         0U
#define LIFECYCLE_STATE_STARTED      1U
#define LIFECYCLE_STATE_FAILED       2U
#define LIFECYCLE_STATE_STOPPED      3U
#define LIFECYCLE_STATE_SKIPPED      4U
#define LIFECYCLE_STATE_DEGRADED     5U
#define LIFECYCLE_STATE_RECOVERING   6U
#define LIFECYCLE_STATE_DEFERRED     7U

#define LIFECYCLE_OK                 0
#define LIFECYCLE_ERR_INVALID        (-1)
#define LIFECYCLE_ERR_FULL           (-2)
#define LIFECYCLE_ERR_SEALED         (-3)
#define LIFECYCLE_ERR_NOT_SEALED     (-4)
#define LIFECYCLE_ERR_PLAN           (-5)
#define LIFECYCLE_ERR_CORRUPT        (-6)
#define LIFECYCLE_ERR_START_FAILED   (-7)
#define LIFECYCLE_ERR_STOP_FAILED    (-8)
#define LIFECYCLE_ERR_NOMEM          (-9)
#define LIFECYCLE_ERR_COOLDOWN       (-10)
#define LIFECYCLE_ERR_EXHAUSTED      (-11)

// ====== lifecycle ABI structs ======

typedef int (*LIFECYCLE_STEP_FN)(void *ctx);
typedef uint64_t (*LIFECYCLE_CLOCK_FN)(void *ctx);
typedef int (*LIFECYCLE_PROTECT_RO_FN)(const void *base, uint64_t bytes);
typedef void *(*LIFECYCLE_ALLOC_PAGES_FN)(void *ctx, uint32_t page_count);
typedef void (*LIFECYCLE_FREE_PAGES_FN)(void *ctx, void *ptr, uint32_t page_count);

typedef struct {
    uint32_t  Magic;
    uint16_t  Version;
    uint16_t  Profile;
    uint16_t  MaxWeight;
    uint16_t  Flags;
    uint32_t  LoaderBootMs;
    uint32_t  Checksum;
    uint32_t  Reserved;
} LIFECYCLE_BOOT_HANDOFF;

_Static_assert(sizeof(LIFECYCLE_BOOT_HANDOFF) == 24U, "LifecycleBootHandoff ABI size");

typedef struct {
    uint32_t  TargetId;
    uint32_t  Kind;
} LIFECYCLE_DEP;

typedef struct {
    uint32_t              Id;
    uint32_t              ParentId;
    uint16_t              Weight;
    uint16_t              Subweight;
    uint32_t              Flags;
    const char           *Name;
    LIFECYCLE_STEP_FN     StartFn;
    LIFECYCLE_STEP_FN     StopFn;
    void                 *Context;
    const LIFECYCLE_DEP  *Deps;
    uint32_t              DepCount;
    uint32_t              MaxRetries;
    uint32_t              RetryCooldownMs;
} LIFECYCLE_NODE_DESC;

typedef struct {
    uint32_t  Id;
    uint32_t  ParentId;
    uint16_t  Weight;
    uint16_t  Subweight;
    uint32_t  Flags;
    uint32_t  State;
    uint32_t  StartMs;
    uint32_t  StopMs;
    uint32_t  RetryCount;
    char      Name[LIFECYCLE_NAME_BYTES];
} LIFECYCLE_NODE_STATUS;

typedef struct {
    uint16_t  Profile;
    uint16_t  MaxWeight;
    uint32_t  RegisteredNodes;
    uint32_t  PlannedNodes;
    uint32_t  StartedNodes;
    uint32_t  DegradedNodes;
    uint32_t  FailedNodes;
    uint32_t  SkippedNodes;
    uint32_t  DeferredNodes;
    uint32_t  StoppedNodes;
    uint32_t  RecoveriesRun;
    uint32_t  TotalStartMs;
    uint32_t  TotalStopMs;
    uint32_t  WaveCount;
    uint32_t  CriticalDepth;
    uint32_t  Sealed;
    uint32_t  ShutdownDone;
} LIFECYCLE_STATS;

typedef struct {
    uint32_t           NodeIndex;
    LIFECYCLE_STEP_FN  StartFn;
    void              *Context;
    int                Result;
    uint32_t           ElapsedMs;
} LIFECYCLE_WORK_ITEM;

typedef int (*LIFECYCLE_PARALLEL_BATCH_FN)(
    void *exec_ctx,
    LIFECYCLE_WORK_ITEM *items,
    uint32_t count,
    uint32_t max_workers
);

typedef struct {
    LIFECYCLE_PARALLEL_BATCH_FN  RunBatch;
    void                        *Context;
    uint32_t                     MaxWorkers;
} LIFECYCLE_PARALLEL_EXEC;

typedef struct {
    const LIFECYCLE_BOOT_HANDOFF  *Handoff;
    const LIFECYCLE_NODE_DESC     *Nodes;
    uint32_t                       Count;
    uint64_t                       Canary;
    LIFECYCLE_PROTECT_RO_FN        Protect;
    LIFECYCLE_CLOCK_FN             Clock;
    void                          *ClockContext;
    LIFECYCLE_ALLOC_PAGES_FN       AllocPages;
    LIFECYCLE_FREE_PAGES_FN        FreePages;
    void                          *AllocContext;
    const LIFECYCLE_PARALLEL_EXEC *Parallel;
} LIFECYCLE_BOOT;

// ====== lifecycle public API ======

void lifecycle_handoff_init(LIFECYCLE_BOOT_HANDOFF *out,
                            uint16_t profile,
                            uint16_t max_weight,
                            uint32_t loader_boot_ms);
int lifecycle_handoff_is_valid(const LIFECYCLE_BOOT_HANDOFF *in);

void lifecycle_set_allocator(LIFECYCLE_ALLOC_PAGES_FN alloc_fn,
                             LIFECYCLE_FREE_PAGES_FN free_fn,
                             void *ctx);
int lifecycle_collect(const LIFECYCLE_NODE_DESC *const *entries, uint32_t count,
    const uint32_t *required, uint32_t required_count, LIFECYCLE_NODE_DESC *nodes,
    uint32_t capacity, void *context);
int lifecycle_boot(const LIFECYCLE_BOOT *boot);
int lifecycle_init(const LIFECYCLE_BOOT_HANDOFF *handoff);
int lifecycle_set_canary(uint64_t canary);
void lifecycle_set_protect_ro(LIFECYCLE_PROTECT_RO_FN fn);
int lifecycle_is_ro_protected(void);
int lifecycle_register(const LIFECYCLE_NODE_DESC *desc);
int lifecycle_seal(void);
int lifecycle_run_startup(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx);
int lifecycle_run_startup_parallel(const LIFECYCLE_PARALLEL_EXEC *exec,
                                   LIFECYCLE_CLOCK_FN clock_ms,
                                   void *clock_ctx);
int lifecycle_run_deferred(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx);
int lifecycle_run_deferred_parallel(const LIFECYCLE_PARALLEL_EXEC *exec,
                                    LIFECYCLE_CLOCK_FN clock_ms,
                                    void *clock_ctx);
int lifecycle_recover_node(uint32_t id, LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx);
int lifecycle_run_shutdown(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx);
int lifecycle_query_node(uint32_t index, LIFECYCLE_NODE_STATUS *out);
int lifecycle_stats(LIFECYCLE_STATS *out);

#endif
