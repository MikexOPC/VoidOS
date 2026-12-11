#include "integrity.h"
#include "kernel/sync/internal.h"
#include "lib/memory/copy.h"

typedef struct {
    uint32_t              Active;
    uint32_t              PhaseMask;
    INTEGRITY_CHECK_FN    Check;
    INTEGRITY_RECOVER_FN  Recover;
    void                 *Context;
    char                  Name[INTEGRITY_NAME_MAX];
} INTEGRITY_POLICY_ENTRY;

typedef struct {
    uint32_t  State;
    uint32_t  ErrorCode;
    uint32_t  RecoverCount;
    uint32_t  Ignored;
    uint32_t  InProgress;
    uint64_t  LastNotifyMs;
    uint64_t  LastRecoverMs;
} INTEGRITY_RUNTIME_ENTRY;

#define INTEGRITY_DEFAULT_CANARY 0x494E544547524954ULL
#define INTEGRITY_TAIL_XOR       0xA5A5A5A5A5A5A5A5ULL

typedef struct {
    uint64_t                HeadCanary;
    uint64_t                ExpectedCanary;
    uint32_t                Ready;
    uint32_t                Sealed;
    uint32_t                Count;
    INTEGRITY_POLICY_ENTRY  Entries[INTEGRITY_MAX_SUBSYSTEMS];
    uint64_t                TailCanary;
} INTEGRITY_POLICY_STORE;

typedef union {
    INTEGRITY_POLICY_STORE  Data;
    unsigned char           Page[4096];
} INTEGRITY_POLICY_PAGE;

_Static_assert(sizeof(INTEGRITY_POLICY_STORE) <= 4096, "INTEGRITY_POLICY_STORE must fit in one 4 KiB RO page");

typedef struct {
    KERNEL_LOCK              Lock;
    uint32_t                 BootPassed;
    uint32_t                 RecoveriesRun;
    uint32_t                 RoProtected;
    uint64_t                 LastBgPollMs;
    INTEGRITY_RUNTIME_ENTRY  Entries[INTEGRITY_MAX_SUBSYSTEMS];
    INTEGRITY_EVENT          Events[INTEGRITY_EVENT_QUEUE_CAP];
    uint32_t                 EventHead;
    uint32_t                 EventTail;
    uint32_t                 EventCount;
    uint32_t                 DroppedEvents;
} INTEGRITY_RUNTIME_STORE;

_Alignas(4096) static INTEGRITY_POLICY_PAGE g_integrity_policy_page;
#define g_integrity_policy (g_integrity_policy_page.Data)

static INTEGRITY_RUNTIME_STORE g_integrity_rt;
static INTEGRITY_PROTECT_RO_FN g_integrity_protect_ro;

typedef struct {
    KERNEL_LOCK_CONTEXT *Context;
    KERNEL_LOCK_GUARD    Guard;
    uint64_t             SavedIf;
} INTEGRITY_ACCESS;

// ====== store_intact_private ======

static int store_intact_private(void)
{
    uint64_t expected = g_integrity_policy.ExpectedCanary;
    if (!g_integrity_policy.Ready
        || !expected
    ) {
        return 0;
    }
    if (g_integrity_policy.HeadCanary != expected
        || g_integrity_policy.TailCanary != (expected ^ INTEGRITY_TAIL_XOR)
    ) {
        return 0;
    }
    if (g_integrity_policy.Count > INTEGRITY_MAX_SUBSYSTEMS
        || g_integrity_rt.EventCount > INTEGRITY_EVENT_QUEUE_CAP
        || g_integrity_rt.EventHead >= INTEGRITY_EVENT_QUEUE_CAP
        || g_integrity_rt.EventTail >= INTEGRITY_EVENT_QUEUE_CAP
    ) {
        return 0;
    }
    return 1;
}

// ====== enter_private ======

static int enter_private(INTEGRITY_ACCESS *access)
{
    if (!store_intact_private()) {
        return 0;
    }
    os_mem_zero(access, sizeof(*access));
    access->SavedIf = ks_irq_save();
    access->Context = kernel_lock_current_context();
    if (!access->Context
        || !kernel_lock_acquire(&g_integrity_rt.Lock, access->Context, &access->Guard)
    ) {
        ks_irq_restore(access->SavedIf);
        return 0;
    }
    if (!store_intact_private()) {
        (void)kernel_lock_release(access->Context, &access->Guard);
        ks_irq_restore(access->SavedIf);
        return 0;
    }
    return 1;
}

// ====== leave_private ======

static void leave_private(INTEGRITY_ACCESS *access)
{
    (void)kernel_lock_release(access->Context, &access->Guard);
    ks_irq_restore(access->SavedIf);
}

// ====== enqueue_event_locked_private ======

static void enqueue_event_locked_private(
    uint32_t id,
    const INTEGRITY_POLICY_ENTRY *pe,
    const INTEGRITY_RUNTIME_ENTRY *re
)
{
    if (g_integrity_rt.EventCount >= INTEGRITY_EVENT_QUEUE_CAP) {
        g_integrity_rt.EventHead = (g_integrity_rt.EventHead + 1U) % INTEGRITY_EVENT_QUEUE_CAP;
        --g_integrity_rt.EventCount;
        ++g_integrity_rt.DroppedEvents;
    }
    INTEGRITY_EVENT *ev = &g_integrity_rt.Events[g_integrity_rt.EventTail];
    ev->SubsystemId = id;
    ev->State = re->State;
    ev->ErrorCode = re->ErrorCode;
    ev->Recoverable = (pe->Recover != NULL && re->State != INTEGRITY_STATE_PERMANENTLY_FAILED) ? 1U : 0U;
    os_mem_copy(ev->Name, pe->Name, INTEGRITY_NAME_MAX);
    g_integrity_rt.EventTail = (g_integrity_rt.EventTail + 1U) % INTEGRITY_EVENT_QUEUE_CAP;
    ++g_integrity_rt.EventCount;
}

// ====== integrity_init ======

int integrity_init(void)
{
    if (g_integrity_policy.Ready
        && g_integrity_policy.Sealed
    ) {
        return INTEGRITY_ERR_SEALED;
    }
    os_mem_zero(&g_integrity_policy_page, sizeof(g_integrity_policy_page));
    os_mem_zero(&g_integrity_rt, sizeof(g_integrity_rt));
    if (!kernel_lock_initialize(&g_integrity_rt.Lock, INTEGRITY_LOCK_RANK)) {
        return INTEGRITY_ERR_FAILED;
    }
    g_integrity_policy.ExpectedCanary = INTEGRITY_DEFAULT_CANARY;
    g_integrity_policy.HeadCanary = INTEGRITY_DEFAULT_CANARY;
    g_integrity_policy.TailCanary = INTEGRITY_DEFAULT_CANARY ^ INTEGRITY_TAIL_XOR;
    g_integrity_policy.Ready = 1U;
    return INTEGRITY_OK;
}

// ====== integrity_set_canary ======

int integrity_set_canary(uint64_t canary)
{
    if (!canary) {
        return INTEGRITY_ERR_PARAM;
    }
    INTEGRITY_ACCESS access;
    if (!enter_private(&access)) {
        return INTEGRITY_ERR_FAILED;
    }
    if (g_integrity_policy.Sealed) {
        leave_private(&access);
        return INTEGRITY_ERR_SEALED;
    }
    g_integrity_policy.ExpectedCanary = canary;
    g_integrity_policy.HeadCanary = canary;
    g_integrity_policy.TailCanary = canary ^ INTEGRITY_TAIL_XOR;
    leave_private(&access);
    return INTEGRITY_OK;
}

// ====== integrity_set_protect_ro ======

void integrity_set_protect_ro(INTEGRITY_PROTECT_RO_FN fn)
{
    if (g_integrity_policy.Ready
        && g_integrity_policy.Sealed
    ) {
        return;
    }
    g_integrity_protect_ro = fn;
}

// ====== integrity_is_ro_protected ======

int integrity_is_ro_protected(void)
{
    return g_integrity_rt.RoProtected != 0U ? 1 : 0;
}

// ====== integrity_register ======

int integrity_register(
    const char *name,
    uint32_t phase_mask,
    INTEGRITY_CHECK_FN check_fn,
    INTEGRITY_RECOVER_FN recover_fn,
    void *context,
    uint32_t *id_out
)
{
    if (!name
        || !name[0]
        || !check_fn
        || (phase_mask & ~(INTEGRITY_PHASE_ESSENTIAL | INTEGRITY_PHASE_BACKGROUND)) != 0U
        || phase_mask == 0U
    ) {
        return INTEGRITY_ERR_PARAM;
    }

    INTEGRITY_ACCESS access;
    if (!enter_private(&access)) {
        return INTEGRITY_ERR_FAILED;
    }
    if (g_integrity_policy.Sealed) {
        leave_private(&access);
        return INTEGRITY_ERR_SEALED;
    }
    if (g_integrity_policy.Count >= INTEGRITY_MAX_SUBSYSTEMS) {
        leave_private(&access);
        return INTEGRITY_ERR_FULL;
    }
    uint32_t id = g_integrity_policy.Count++;
    INTEGRITY_POLICY_ENTRY *pe = &g_integrity_policy.Entries[id];
    INTEGRITY_RUNTIME_ENTRY *re = &g_integrity_rt.Entries[id];
    os_mem_zero(pe, sizeof(*pe));
    os_mem_zero(re, sizeof(*re));
    pe->Active = 1U;
    pe->PhaseMask = phase_mask;
    pe->Check = check_fn;
    pe->Recover = recover_fn;
    pe->Context = context;
    re->State = INTEGRITY_STATE_UNKNOWN;
    for (uint32_t i = 0U; i < INTEGRITY_NAME_MAX - 1U && name[i] != '\0'; ++i) {
        pe->Name[i] = name[i];
    }
    pe->Name[INTEGRITY_NAME_MAX - 1U] = '\0';
    leave_private(&access);
    if (id_out) {
        *id_out = id;
    }
    return INTEGRITY_OK;
}

// ====== integrity_seal ======

void integrity_seal(void)
{
    INTEGRITY_ACCESS access;
    if (!enter_private(&access)) {
        return;
    }
    if (g_integrity_policy.Sealed) {
        leave_private(&access);
        return;
    }
    g_integrity_policy.Sealed = 1U;
    INTEGRITY_PROTECT_RO_FN protect_fn = g_integrity_protect_ro;
    leave_private(&access);
    if (protect_fn
        && protect_fn(&g_integrity_policy_page, sizeof(g_integrity_policy_page))
    ) {
        g_integrity_rt.RoProtected = 1U;
    }
}

// ====== integrity_run_boot_checks ======

int integrity_run_boot_checks(uint64_t now_ms)
{
    INTEGRITY_ACCESS access;
    if (!enter_private(&access)) {
        return 0;
    }
    uint32_t count = g_integrity_policy.Count;
    leave_private(&access);

    int all_ok = 1;
    for (uint32_t id = 0U; id < count; ++id) {
        if (!enter_private(&access)) {
            return 0;
        }
        INTEGRITY_POLICY_ENTRY snap = g_integrity_policy.Entries[id];
        leave_private(&access);

        if (!snap.Active
            || (snap.PhaseMask & INTEGRITY_PHASE_ESSENTIAL) == 0U
        ) {
            continue;
        }

        uint32_t err_code = 0U;
        uint32_t res = snap.Check(snap.Context, &err_code);
        uint32_t attempts = 0U;

        while (res == INTEGRITY_STATE_FAILED
               && integrity_policy_boot_retry_allowed(attempts, snap.Recover != NULL ? 1U : 0U)
        ) {
            ++attempts;
            (void)snap.Recover(snap.Context);
            err_code = 0U;
            res = snap.Check(snap.Context, &err_code);
        }

        if (!enter_private(&access)) {
            return 0;
        }
        INTEGRITY_RUNTIME_ENTRY *re = &g_integrity_rt.Entries[id];
        re->RecoverCount += attempts;
        g_integrity_rt.RecoveriesRun += attempts;
        if (attempts > 0U) {
            re->LastRecoverMs = now_ms;
        }
        re->ErrorCode = err_code;
        re->State = integrity_policy_next_state(re->State, res, re->RecoverCount);
        if (re->State == INTEGRITY_STATE_FAILED
            || re->State == INTEGRITY_STATE_PERMANENTLY_FAILED
        ) {
            all_ok = 0;
        }
        leave_private(&access);
    }

    if (!enter_private(&access)) {
        return 0;
    }
    g_integrity_rt.BootPassed = all_ok ? 1U : 0U;
    leave_private(&access);
    return all_ok;
}

// ====== integrity_poll_background ======

void integrity_poll_background(uint64_t now_ms)
{
    INTEGRITY_ACCESS access;
    if (!enter_private(&access)) {
        return;
    }
    if (g_integrity_rt.LastBgPollMs != 0ULL
        && now_ms >= g_integrity_rt.LastBgPollMs
        && (now_ms - g_integrity_rt.LastBgPollMs) < INTEGRITY_BG_INTERVAL_MS
    ) {
        leave_private(&access);
        return;
    }
    g_integrity_rt.LastBgPollMs = now_ms;
    uint32_t count = g_integrity_policy.Count;
    leave_private(&access);

    for (uint32_t id = 0U; id < count; ++id) {
        if (!enter_private(&access)) {
            return;
        }
        const INTEGRITY_POLICY_ENTRY *pe = &g_integrity_policy.Entries[id];
        INTEGRITY_RUNTIME_ENTRY *re = &g_integrity_rt.Entries[id];
        if (!pe->Active
            || (pe->PhaseMask & INTEGRITY_PHASE_BACKGROUND) == 0U
            || re->InProgress
        ) {
            leave_private(&access);
            continue;
        }
        re->InProgress = 1U;
        INTEGRITY_CHECK_FN check_fn = pe->Check;
        void *ctx = pe->Context;
        leave_private(&access);

        uint32_t err_code = 0U;
        uint32_t res = check_fn(ctx, &err_code);

        if (!enter_private(&access)) {
            return;
        }
        pe = &g_integrity_policy.Entries[id];
        re = &g_integrity_rt.Entries[id];
        re->InProgress = 0U;
        uint32_t prev = re->State;
        uint32_t next = integrity_policy_next_state(prev, res, re->RecoverCount);
        re->State = next;
        re->ErrorCode = err_code;
        if (next == INTEGRITY_STATE_OK) {
            re->Ignored = 0U;
        }
        if (integrity_policy_should_notify(prev, next, now_ms, re->LastNotifyMs, re->Ignored)) {
            re->LastNotifyMs = now_ms;
            enqueue_event_locked_private(id, pe, re);
        }
        leave_private(&access);
    }
}

// ====== integrity_pop_event ======

int integrity_pop_event(INTEGRITY_EVENT *out)
{
    if (!out) {
        return INTEGRITY_ERR_PARAM;
    }
    INTEGRITY_ACCESS access;
    if (!enter_private(&access)) {
        return INTEGRITY_ERR_FAILED;
    }
    if (g_integrity_rt.EventCount == 0U) {
        leave_private(&access);
        return INTEGRITY_ERR_EMPTY;
    }
    *out = g_integrity_rt.Events[g_integrity_rt.EventHead];
    g_integrity_rt.EventHead = (g_integrity_rt.EventHead + 1U) % INTEGRITY_EVENT_QUEUE_CAP;
    --g_integrity_rt.EventCount;
    leave_private(&access);
    return INTEGRITY_OK;
}

// ====== integrity_apply_action ======

int integrity_apply_action(uint32_t subsystem_id, uint32_t action, uint64_t now_ms)
{
    INTEGRITY_ACCESS access;
    if (!enter_private(&access)) {
        return INTEGRITY_ERR_FAILED;
    }
    if (subsystem_id >= g_integrity_policy.Count
        || !g_integrity_policy.Entries[subsystem_id].Active
    ) {
        leave_private(&access);
        return INTEGRITY_ERR_PARAM;
    }
    const INTEGRITY_POLICY_ENTRY *pe = &g_integrity_policy.Entries[subsystem_id];
    INTEGRITY_RUNTIME_ENTRY *re = &g_integrity_rt.Entries[subsystem_id];
    if (re->InProgress) {
        leave_private(&access);
        return INTEGRITY_ERR_DENIED;
    }
    if (action == INTEGRITY_ACTION_IGNORE
        && (pe->PhaseMask & INTEGRITY_PHASE_ESSENTIAL) != 0U
    ) {
        leave_private(&access);
        return INTEGRITY_ERR_DENIED;
    }
    uint32_t allowed = integrity_policy_action_allowed(
        action,
        re->State,
        pe->Recover != NULL ? 1U : 0U,
        re->RecoverCount,
        now_ms,
        re->LastRecoverMs
    );
    if (!allowed) {
        leave_private(&access);
        return INTEGRITY_ERR_DENIED;
    }
    if (action == INTEGRITY_ACTION_IGNORE) {
        re->Ignored = 1U;
        leave_private(&access);
        return INTEGRITY_OK;
    }

    re->InProgress = 1U;
    INTEGRITY_RECOVER_FN recover_fn = pe->Recover;
    INTEGRITY_CHECK_FN check_fn = pe->Check;
    void *ctx = pe->Context;
    ++re->RecoverCount;
    ++g_integrity_rt.RecoveriesRun;
    re->LastRecoverMs = now_ms;
    leave_private(&access);

    int rec_ok = recover_fn(ctx);
    uint32_t err_code = 0U;
    uint32_t res = check_fn(ctx, &err_code);

    if (!enter_private(&access)) {
        return INTEGRITY_ERR_FAILED;
    }
    re = &g_integrity_rt.Entries[subsystem_id];
    re->InProgress = 0U;
    re->ErrorCode = err_code;
    re->State = integrity_policy_next_state(re->State, res, re->RecoverCount);
    if (re->State == INTEGRITY_STATE_OK) {
        re->Ignored = 0U;
        re->RecoverCount = 0U;
    }
    leave_private(&access);
    return (rec_ok && res == INTEGRITY_STATE_OK) ? INTEGRITY_OK : INTEGRITY_ERR_FAILED;
}

// ====== integrity_summary ======

int integrity_summary(INTEGRITY_SUMMARY *out)
{
    if (!out) {
        return INTEGRITY_ERR_PARAM;
    }
    INTEGRITY_ACCESS access;
    if (!enter_private(&access)) {
        return INTEGRITY_ERR_FAILED;
    }
    os_mem_zero(out, sizeof(*out));
    out->Registered = g_integrity_policy.Count;
    out->Sealed = g_integrity_policy.Sealed;
    out->BootPassed = g_integrity_rt.BootPassed;
    out->PendingEvents = g_integrity_rt.EventCount;
    out->RecoveriesRun = g_integrity_rt.RecoveriesRun;
    for (uint32_t i = 0U; i < g_integrity_policy.Count; ++i) {
        const INTEGRITY_POLICY_ENTRY *pe = &g_integrity_policy.Entries[i];
        const INTEGRITY_RUNTIME_ENTRY *re = &g_integrity_rt.Entries[i];
        if (!pe->Active) {
            continue;
        }
        if ((pe->PhaseMask & INTEGRITY_PHASE_ESSENTIAL) != 0U) {
            if (re->State == INTEGRITY_STATE_OK
                || re->State == INTEGRITY_STATE_DEGRADED
            ) {
                ++out->EssentialOk;
            }
            else if (re->State == INTEGRITY_STATE_FAILED
                || re->State == INTEGRITY_STATE_PERMANENTLY_FAILED
            ) {
                ++out->EssentialFailed;
            }
        }
        if ((pe->PhaseMask & INTEGRITY_PHASE_BACKGROUND) != 0U) {
            if (re->State == INTEGRITY_STATE_DEGRADED
                || re->State == INTEGRITY_STATE_FAILED
                || re->State == INTEGRITY_STATE_PERMANENTLY_FAILED
            ) {
                ++out->BackgroundDegraded;
            }
        }
    }
    leave_private(&access);
    return INTEGRITY_OK;
}
