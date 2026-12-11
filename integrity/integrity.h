#ifndef OS_INTEGRITY_INTEGRITY_H
#define OS_INTEGRITY_INTEGRITY_H

#include <stdint.h>

// ====== integrity_contract ======

// Lock rank sits below net (110), process table (150), and heap (200); callbacks run unlocked.
#define INTEGRITY_LOCK_RANK         105U
#define INTEGRITY_MAX_SUBSYSTEMS    16U
#define INTEGRITY_EVENT_QUEUE_CAP   16U
#define INTEGRITY_NAME_MAX          16U
#define INTEGRITY_BG_INTERVAL_MS    5000ULL

#define INTEGRITY_PHASE_ESSENTIAL   1U
#define INTEGRITY_PHASE_BACKGROUND  2U

#define INTEGRITY_STATE_UNKNOWN            0U
#define INTEGRITY_STATE_OK                 1U
#define INTEGRITY_STATE_DEGRADED           2U
#define INTEGRITY_STATE_FAILED             3U
#define INTEGRITY_STATE_PERMANENTLY_FAILED 4U

#define INTEGRITY_ACTION_IGNORE     0U
#define INTEGRITY_ACTION_RECOVER    1U

#define INTEGRITY_OK                0
#define INTEGRITY_ERR_PARAM         (-1)
#define INTEGRITY_ERR_SEALED        (-2)
#define INTEGRITY_ERR_FULL          (-3)
#define INTEGRITY_ERR_EMPTY         (-4)
#define INTEGRITY_ERR_DENIED        (-5)
#define INTEGRITY_ERR_FAILED        (-6)

typedef uint32_t (*INTEGRITY_CHECK_FN)(void *context, uint32_t *error_code_out);
typedef int      (*INTEGRITY_RECOVER_FN)(void *context);

// Flat 32-byte Ring-3-safe event (zero kernel pointers).
typedef struct {
    uint32_t  SubsystemId;
    uint32_t  State;
    uint32_t  ErrorCode;
    uint32_t  Recoverable;
    char      Name[INTEGRITY_NAME_MAX];
} INTEGRITY_EVENT;

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(INTEGRITY_EVENT) == 32U, "INTEGRITY_EVENT ABI size");
#endif

typedef struct {
    uint32_t  Registered;
    uint32_t  Sealed;
    uint32_t  BootPassed;
    uint32_t  EssentialOk;
    uint32_t  EssentialFailed;
    uint32_t  BackgroundDegraded;
    uint32_t  PendingEvents;
    uint32_t  RecoveriesRun;
} INTEGRITY_SUMMARY;

// Rust security policy FFI (integrity/security/rust/policy.rs).
uint32_t integrity_policy_boot_retry_allowed(uint32_t recover_attempts, uint32_t has_recover);
uint32_t integrity_policy_next_state(uint32_t prev_state, uint32_t check_result, uint32_t recover_count);
uint32_t integrity_policy_should_notify(
    uint32_t prev_state,
    uint32_t next_state,
    uint64_t now_ms,
    uint64_t last_notify_ms,
    uint32_t ignored
);
uint32_t integrity_policy_action_allowed(
    uint32_t action,
    uint32_t state,
    uint32_t has_recover,
    uint32_t recover_count,
    uint64_t now_ms,
    uint64_t last_recover_ms
);

typedef int (*INTEGRITY_PROTECT_RO_FN)(const void *base, uint64_t bytes);

int  integrity_init(void);
int  integrity_set_canary(uint64_t canary);
void integrity_set_protect_ro(INTEGRITY_PROTECT_RO_FN fn);
int  integrity_is_ro_protected(void);
int  integrity_register(
    const char *name,
    uint32_t phase_mask,
    INTEGRITY_CHECK_FN check_fn,
    INTEGRITY_RECOVER_FN recover_fn,
    void *context,
    uint32_t *id_out
);
void integrity_seal(void);
int  integrity_run_boot_checks(uint64_t now_ms);
void integrity_poll_background(uint64_t now_ms);
int  integrity_pop_event(INTEGRITY_EVENT *out);
int  integrity_apply_action(uint32_t subsystem_id, uint32_t action, uint64_t now_ms);
int  integrity_summary(INTEGRITY_SUMMARY *out);

#endif
