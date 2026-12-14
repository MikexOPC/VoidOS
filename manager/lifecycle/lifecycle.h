#ifndef OS_LIFECYCLE_H
#define OS_LIFECYCLE_H

#include <stdint.h>

// ====== lifecycle constants ======

// Bounded by the OS boot/shutdown subsystem graph (zero heap allocations).
#define LIFECYCLE_MAX_NODES          32U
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
#define LIFECYCLE_FLAGS_MASK         (LIFECYCLE_FLAG_ESSENTIAL | LIFECYCLE_FLAG_PARALLEL | LIFECYCLE_FLAG_DEFER_OK)

#define LIFECYCLE_STATE_IDLE         0U
#define LIFECYCLE_STATE_STARTED      1U
#define LIFECYCLE_STATE_FAILED       2U
#define LIFECYCLE_STATE_STOPPED      3U
#define LIFECYCLE_STATE_SKIPPED      4U

#define LIFECYCLE_OK                 0
#define LIFECYCLE_ERR_INVALID        (-1)
#define LIFECYCLE_ERR_FULL           (-2)
#define LIFECYCLE_ERR_SEALED         (-3)
#define LIFECYCLE_ERR_NOT_SEALED     (-4)
#define LIFECYCLE_ERR_PLAN           (-5)
#define LIFECYCLE_ERR_CORRUPT        (-6)
#define LIFECYCLE_ERR_START_FAILED   (-7)
#define LIFECYCLE_ERR_STOP_FAILED    (-8)

// ====== lifecycle ABI structs ======

typedef int (*LIFECYCLE_STEP_FN)(void *ctx);
typedef uint64_t (*LIFECYCLE_CLOCK_FN)(void *ctx);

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
    uint32_t           Id;
    uint32_t           ParentId;
    uint16_t           Weight;
    uint16_t           Subweight;
    uint32_t           Flags;
    const char        *Name;
    LIFECYCLE_STEP_FN  StartFn;
    LIFECYCLE_STEP_FN  StopFn;
    void              *Context;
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
    char      Name[LIFECYCLE_NAME_BYTES];
} LIFECYCLE_NODE_STATUS;

typedef struct {
    uint16_t  Profile;
    uint16_t  MaxWeight;
    uint32_t  RegisteredNodes;
    uint32_t  PlannedNodes;
    uint32_t  StartedNodes;
    uint32_t  FailedNodes;
    uint32_t  StoppedNodes;
    uint32_t  TotalStartMs;
    uint32_t  TotalStopMs;
    uint32_t  Sealed;
    uint32_t  ShutdownDone;
} LIFECYCLE_STATS;

// ====== lifecycle public API ======

void lifecycle_handoff_init(LIFECYCLE_BOOT_HANDOFF *out,
                            uint16_t profile,
                            uint16_t max_weight,
                            uint32_t loader_boot_ms);
int lifecycle_handoff_is_valid(const LIFECYCLE_BOOT_HANDOFF *in);

typedef int (*LIFECYCLE_PROTECT_RO_FN)(const void *base, uint64_t bytes);

typedef struct {
    const LIFECYCLE_BOOT_HANDOFF  *Handoff;
    const LIFECYCLE_NODE_DESC     *Nodes;
    uint32_t                       Count;
    uint64_t                       Canary;
    LIFECYCLE_PROTECT_RO_FN        Protect;
    LIFECYCLE_CLOCK_FN             Clock;
    void                          *ClockContext;
} LIFECYCLE_BOOT;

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
int lifecycle_run_shutdown(LIFECYCLE_CLOCK_FN clock_ms, void *clock_ctx);
int lifecycle_query_node(uint32_t index, LIFECYCLE_NODE_STATUS *out);
int lifecycle_stats(LIFECYCLE_STATS *out);

#endif
