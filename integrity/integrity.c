#include "integrity.h"
#include "kernel/sync/internal.h"
#include "lib/memory/copy.h"

typedef struct {
    uint32_t              Active;
    uint32_t              PhaseMask;
    uint32_t              State;
    uint32_t              ErrorCode;
    uint32_t              RecoverCount;
    uint32_t              Ignored;
    uint32_t              InProgress;
    uint64_t              LastNotifyMs;
    uint64_t              LastRecoverMs;
    INTEGRITY_CHECK_FN    Check;
    INTEGRITY_RECOVER_FN  Recover;
    void                 *Context;
    char                  Name[INTEGRITY_NAME_MAX];
} INTEGRITY_ENTRY;

#define INTEGRITY_DEFAULT_CANARY 0x494E544547524954ULL
#define INTEGRITY_TAIL_XOR       0xA5A5A5A5A5A5A5A5ULL

typedef struct {
    uint64_t         HeadCanary;
    KERNEL_LOCK      Lock;
    uint32_t         Ready;
    uint32_t         Sealed;
    uint32_t         BootPassed;
    uint32_t         Count;
    uint32_t         RecoveriesRun;
    uint64_t         LastBgPollMs;
    INTEGRITY_ENTRY  Entries[INTEGRITY_MAX_SUBSYSTEMS];
    INTEGRITY_EVENT  Events[INTEGRITY_EVENT_QUEUE_CAP];
    uint32_t         EventHead;
    uint32_t         EventTail;
    uint32_t         EventCount;
    uint32_t         DroppedEvents;
    uint64_t         TailCanary;
} INTEGRITY_STATE_STORE;

static INTEGRITY_STATE_STORE g_integrity;
static uint64_t g_integrity_expected_canary;

typedef struct {
    KERNEL_LOCK_CONTEXT *Context;
    KERNEL_LOCK_GUARD    Guard;
    uint64_t             SavedIf;
} INTEGRITY_ACCESS;

// ====== store_intact_private ======

static int store_intact_private(void)
{
    uint64_t expected = g_integrity_expected_canary;
    if (!g_integrity.Ready || !expected)
        return 0;
    if (g_integrity.HeadCanary != expected ||
        g_integrity.TailCanary != (expected ^ INTEGRITY_TAIL_XOR))
        return 0;
    if (g_integrity.Count > INTEGRITY_MAX_SUBSYSTEMS ||
        g_integrity.EventCount > INTEGRITY_EVENT_QUEUE_CAP ||
        g_integrity.EventHead >= INTEGRITY_EVENT_QUEUE_CAP ||
        g_integrity.EventTail >= INTEGRITY_EVENT_QUEUE_CAP)
        return 0;
    return 1;
}

// ====== enter_private ======

static int enter_private(INTEGRITY_ACCESS *access)
{
    if (!store_intact_private())
        return 0;
    os_mem_zero(access, sizeof(*access));
    access->SavedIf = ks_irq_save();
    access->Context = kernel_lock_current_context();
    if (!access->Context || !kernel_lock_acquire(&g_integrity.Lock, access->Context, &access->Guard)) {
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

static void enqueue_event_locked_private(uint32_t id, const INTEGRITY_ENTRY *e)
{
    if (g_integrity.EventCount >= INTEGRITY_EVENT_QUEUE_CAP) {
        // Drop oldest event to keep the latest state visible without heap allocation.
        g_integrity.EventHead = (g_integrity.EventHead + 1U) % INTEGRITY_EVENT_QUEUE_CAP;
        --g_integrity.EventCount;
        ++g_integrity.DroppedEvents;
    }
    INTEGRITY_EVENT *ev = &g_integrity.Events[g_integrity.EventTail];
    ev->SubsystemId = id;
    ev->State = e->State;
    ev->ErrorCode = e->ErrorCode;
    ev->Recoverable = (e->Recover != NULL && e->State != INTEGRITY_STATE_PERMANENTLY_FAILED) ? 1U : 0U;
    os_mem_copy(ev->Name, e->Name, INTEGRITY_NAME_MAX);
    g_integrity.EventTail = (g_integrity.EventTail + 1U) % INTEGRITY_EVENT_QUEUE_CAP;
    ++g_integrity.EventCount;
}

// ====== integrity_init ======

int integrity_init(void)
{
    if (g_integrity.Ready && g_integrity.Sealed)
        return INTEGRITY_ERR_SEALED;
    os_mem_zero(&g_integrity, sizeof(g_integrity));
    if (!kernel_lock_initialize(&g_integrity.Lock, INTEGRITY_LOCK_RANK))
        return INTEGRITY_ERR_FAILED;
    g_integrity_expected_canary = INTEGRITY_DEFAULT_CANARY;
    g_integrity.HeadCanary = INTEGRITY_DEFAULT_CANARY;
    g_integrity.TailCanary = INTEGRITY_DEFAULT_CANARY ^ INTEGRITY_TAIL_XOR;
    g_integrity.Ready = 1U;
    return INTEGRITY_OK;
}

// ====== integrity_set_canary ======

int integrity_set_canary(uint64_t canary)
{
    if (!canary)
        return INTEGRITY_ERR_PARAM;
    INTEGRITY_ACCESS access;
    if (!enter_private(&access))
        return INTEGRITY_ERR_FAILED;
    if (g_integrity.Sealed) {
        leave_private(&access);
        return INTEGRITY_ERR_SEALED;
    }
    g_integrity_expected_canary = canary;
    g_integrity.HeadCanary = canary;
    g_integrity.TailCanary = canary ^ INTEGRITY_TAIL_XOR;
    leave_private(&access);
    return INTEGRITY_OK;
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
    if (!name || !name[0] || !check_fn || (phase_mask & ~(INTEGRITY_PHASE_ESSENTIAL | INTEGRITY_PHASE_BACKGROUND)) != 0U ||
        phase_mask == 0U)
        return INTEGRITY_ERR_PARAM;

    INTEGRITY_ACCESS access;
    if (!enter_private(&access))
        return INTEGRITY_ERR_FAILED;
    if (g_integrity.Sealed) {
        leave_private(&access);
        return INTEGRITY_ERR_SEALED;
    }
    if (g_integrity.Count >= INTEGRITY_MAX_SUBSYSTEMS) {
        leave_private(&access);
        return INTEGRITY_ERR_FULL;
    }
    uint32_t id = g_integrity.Count++;
    INTEGRITY_ENTRY *e = &g_integrity.Entries[id];
    os_mem_zero(e, sizeof(*e));
    e->Active = 1U;
    e->PhaseMask = phase_mask;
    e->State = INTEGRITY_STATE_UNKNOWN;
    e->Check = check_fn;
    e->Recover = recover_fn;
    e->Context = context;
    for (uint32_t i = 0U; i < INTEGRITY_NAME_MAX - 1U && name[i] != '\0'; ++i)
        e->Name[i] = name[i];
    e->Name[INTEGRITY_NAME_MAX - 1U] = '\0';
    leave_private(&access);
    if (id_out)
        *id_out = id;
    return INTEGRITY_OK;
}

// ====== integrity_seal ======

void integrity_seal(void)
{
    INTEGRITY_ACCESS access;
    if (!enter_private(&access))
        return;
    g_integrity.Sealed = 1U;
    leave_private(&access);
}

// ====== integrity_run_boot_checks ======

int integrity_run_boot_checks(uint64_t now_ms)
{
    INTEGRITY_ACCESS access;
    if (!enter_private(&access))
        return 0;
    uint32_t count = g_integrity.Count;
    leave_private(&access);

    int all_ok = 1;
    for (uint32_t id = 0U; id < count; ++id) {
        if (!enter_private(&access))
            return 0;
        INTEGRITY_ENTRY snap = g_integrity.Entries[id];
        leave_private(&access);

        if (!snap.Active || (snap.PhaseMask & INTEGRITY_PHASE_ESSENTIAL) == 0U)
            continue;

        uint32_t err_code = 0U;
        uint32_t res = snap.Check(snap.Context, &err_code);
        uint32_t attempts = 0U;

        while (res == INTEGRITY_STATE_FAILED &&
               integrity_policy_boot_retry_allowed(attempts, snap.Recover != NULL ? 1U : 0U)) {
            ++attempts;
            (void)snap.Recover(snap.Context);
            err_code = 0U;
            res = snap.Check(snap.Context, &err_code);
        }

        if (!enter_private(&access))
            return 0;
        INTEGRITY_ENTRY *e = &g_integrity.Entries[id];
        e->RecoverCount += attempts;
        g_integrity.RecoveriesRun += attempts;
        if (attempts > 0U)
            e->LastRecoverMs = now_ms;
        e->ErrorCode = err_code;
        e->State = integrity_policy_next_state(e->State, res, e->RecoverCount);
        if (e->State == INTEGRITY_STATE_FAILED || e->State == INTEGRITY_STATE_PERMANENTLY_FAILED)
            all_ok = 0;
        leave_private(&access);
    }

    if (!enter_private(&access))
        return 0;
    g_integrity.BootPassed = all_ok ? 1U : 0U;
    leave_private(&access);
    return all_ok;
}

// ====== integrity_poll_background ======

void integrity_poll_background(uint64_t now_ms)
{
    INTEGRITY_ACCESS access;
    if (!enter_private(&access))
        return;
    if (g_integrity.LastBgPollMs != 0ULL &&
        now_ms >= g_integrity.LastBgPollMs &&
        (now_ms - g_integrity.LastBgPollMs) < INTEGRITY_BG_INTERVAL_MS) {
        leave_private(&access);
        return;
    }
    g_integrity.LastBgPollMs = now_ms;
    uint32_t count = g_integrity.Count;
    leave_private(&access);

    for (uint32_t id = 0U; id < count; ++id) {
        if (!enter_private(&access))
            return;
        INTEGRITY_ENTRY *slot = &g_integrity.Entries[id];
        if (!slot->Active || (slot->PhaseMask & INTEGRITY_PHASE_BACKGROUND) == 0U || slot->InProgress) {
            leave_private(&access);
            continue;
        }
        slot->InProgress = 1U;
        INTEGRITY_CHECK_FN check_fn = slot->Check;
        void *ctx = slot->Context;
        leave_private(&access);

        uint32_t err_code = 0U;
        uint32_t res = check_fn(ctx, &err_code);

        if (!enter_private(&access))
            return;
        INTEGRITY_ENTRY *e = &g_integrity.Entries[id];
        e->InProgress = 0U;
        uint32_t prev = e->State;
        uint32_t next = integrity_policy_next_state(prev, res, e->RecoverCount);
        e->State = next;
        e->ErrorCode = err_code;
        if (next == INTEGRITY_STATE_OK)
            e->Ignored = 0U;
        if (integrity_policy_should_notify(prev, next, now_ms, e->LastNotifyMs, e->Ignored)) {
            e->LastNotifyMs = now_ms;
            enqueue_event_locked_private(id, e);
        }
        leave_private(&access);
    }
}

// ====== integrity_pop_event ======

int integrity_pop_event(INTEGRITY_EVENT *out)
{
    if (!out)
        return INTEGRITY_ERR_PARAM;
    INTEGRITY_ACCESS access;
    if (!enter_private(&access))
        return INTEGRITY_ERR_FAILED;
    if (g_integrity.EventCount == 0U) {
        leave_private(&access);
        return INTEGRITY_ERR_EMPTY;
    }
    *out = g_integrity.Events[g_integrity.EventHead];
    g_integrity.EventHead = (g_integrity.EventHead + 1U) % INTEGRITY_EVENT_QUEUE_CAP;
    --g_integrity.EventCount;
    leave_private(&access);
    return INTEGRITY_OK;
}

// ====== integrity_apply_action ======

int integrity_apply_action(uint32_t subsystem_id, uint32_t action, uint64_t now_ms)
{
    INTEGRITY_ACCESS access;
    if (!enter_private(&access))
        return INTEGRITY_ERR_FAILED;
    if (subsystem_id >= g_integrity.Count || !g_integrity.Entries[subsystem_id].Active) {
        leave_private(&access);
        return INTEGRITY_ERR_PARAM;
    }
    INTEGRITY_ENTRY *e = &g_integrity.Entries[subsystem_id];
    if (e->InProgress) {
        leave_private(&access);
        return INTEGRITY_ERR_DENIED;
    }
    // Essential subsystems cannot be silenced with IGNORE from Ring 3.
    if (action == INTEGRITY_ACTION_IGNORE && (e->PhaseMask & INTEGRITY_PHASE_ESSENTIAL) != 0U) {
        leave_private(&access);
        return INTEGRITY_ERR_DENIED;
    }
    uint32_t allowed = integrity_policy_action_allowed(
        action,
        e->State,
        e->Recover != NULL ? 1U : 0U,
        e->RecoverCount,
        now_ms,
        e->LastRecoverMs
    );
    if (!allowed) {
        leave_private(&access);
        return INTEGRITY_ERR_DENIED;
    }
    if (action == INTEGRITY_ACTION_IGNORE) {
        e->Ignored = 1U;
        leave_private(&access);
        return INTEGRITY_OK;
    }

    e->InProgress = 1U;
    INTEGRITY_RECOVER_FN recover_fn = e->Recover;
    INTEGRITY_CHECK_FN check_fn = e->Check;
    void *ctx = e->Context;
    ++e->RecoverCount;
    ++g_integrity.RecoveriesRun;
    e->LastRecoverMs = now_ms;
    leave_private(&access);

    int rec_ok = recover_fn(ctx);
    uint32_t err_code = 0U;
    uint32_t res = check_fn(ctx, &err_code);

    if (!enter_private(&access))
        return INTEGRITY_ERR_FAILED;
    e = &g_integrity.Entries[subsystem_id];
    e->InProgress = 0U;
    e->ErrorCode = err_code;
    e->State = integrity_policy_next_state(e->State, res, e->RecoverCount);
    if (e->State == INTEGRITY_STATE_OK) {
        e->Ignored = 0U;
        e->RecoverCount = 0U;
    }
    leave_private(&access);
    return (rec_ok && res == INTEGRITY_STATE_OK) ? INTEGRITY_OK : INTEGRITY_ERR_FAILED;
}

// ====== integrity_summary ======

int integrity_summary(INTEGRITY_SUMMARY *out)
{
    if (!out)
        return INTEGRITY_ERR_PARAM;
    INTEGRITY_ACCESS access;
    if (!enter_private(&access))
        return INTEGRITY_ERR_FAILED;
    os_mem_zero(out, sizeof(*out));
    out->Registered = g_integrity.Count;
    out->Sealed = g_integrity.Sealed;
    out->BootPassed = g_integrity.BootPassed;
    out->PendingEvents = g_integrity.EventCount;
    out->RecoveriesRun = g_integrity.RecoveriesRun;
    for (uint32_t i = 0U; i < g_integrity.Count; ++i) {
        const INTEGRITY_ENTRY *e = &g_integrity.Entries[i];
        if (!e->Active)
            continue;
        if ((e->PhaseMask & INTEGRITY_PHASE_ESSENTIAL) != 0U) {
            if (e->State == INTEGRITY_STATE_OK || e->State == INTEGRITY_STATE_DEGRADED)
                ++out->EssentialOk;
            else if (e->State == INTEGRITY_STATE_FAILED || e->State == INTEGRITY_STATE_PERMANENTLY_FAILED)
                ++out->EssentialFailed;
        }
        if ((e->PhaseMask & INTEGRITY_PHASE_BACKGROUND) != 0U) {
            if (e->State == INTEGRITY_STATE_DEGRADED || e->State == INTEGRITY_STATE_FAILED ||
                e->State == INTEGRITY_STATE_PERMANENTLY_FAILED)
                ++out->BackgroundDegraded;
        }
    }
    leave_private(&access);
    return INTEGRITY_OK;
}
