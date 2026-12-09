#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "integrity/integrity.h"
#include "kernel/sync/internal.h"

static KERNEL_LOCK_CONTEXT host_lock_ctx;
static uint64_t host_irq_flags = 0x200ULL;
static uint32_t host_ticks = 1U;

// ====== sync host stubs ======

static int host_clock_read(void *ctx, uint32_t *out)
{
    (void)ctx;
    *out = ++host_ticks;
    return 1;
}

uint64_t ks_irq_save(void)
{
    uint64_t prev = host_irq_flags;
    host_irq_flags = 0ULL;
    return prev;
}

void ks_irq_restore(uint64_t flags)
{
    host_irq_flags = flags;
}

uint64_t ks_irq_state(void)
{
    return host_irq_flags;
}

void ks_pause(void)
{
}

__declspec(noreturn) void ks_fail_stop(const char *reason)
{
    fprintf(stderr, "FATAL: %s\n", reason ? reason : "unknown");
    abort();
}

KERNEL_LOCK_CONTEXT *kernel_lock_current_context(void)
{
    return &host_lock_ctx;
}

// ====== mock subsystems ======

typedef struct {
    uint32_t  State;
    uint32_t  ErrorCode;
    uint32_t  Checks;
    uint32_t  Recovers;
    int       RecoverFixes;
} MOCK_SUBSYS;

static uint32_t mock_check(void *ctx, uint32_t *err_out)
{
    MOCK_SUBSYS *m = (MOCK_SUBSYS *)ctx;
    ++m->Checks;
    if (err_out)
        *err_out = m->ErrorCode;
    return m->State;
}

static int mock_recover(void *ctx)
{
    MOCK_SUBSYS *m = (MOCK_SUBSYS *)ctx;
    ++m->Recovers;
    if (m->RecoverFixes) {
        m->State = INTEGRITY_STATE_OK;
        m->ErrorCode = 0U;
        return 1;
    }
    return 0;
}

// ====== main ======

int main(void)
{
    KERNEL_LOCK_WAIT wait = { { host_clock_read, NULL, UINT32_MAX, 1000U }, 1000U, 10000U };
    assert(kernel_lock_context_initialize(&host_lock_ctx, &wait));

    // 0. Anti-boot-loop (before seal): unrecoverable essential subsystem fails after at most 1 retry.
    assert(integrity_init() == INTEGRITY_OK);
    MOCK_SUBSYS broken = { INTEGRITY_STATE_FAILED, 99U, 0U, 0U, 0 };
    assert(integrity_register("broken", INTEGRITY_PHASE_ESSENTIAL, mock_check, mock_recover, &broken, NULL) == INTEGRITY_OK);
    assert(integrity_run_boot_checks(100ULL) == 0);
    assert(broken.Recovers == 1U); // Strictly capped at 1 boot retry.

    // 1. Boot check: essential subsystem fails once, single boot retry recovers it, seal blocks runtime registration.
    assert(integrity_init() == INTEGRITY_OK);
    assert(integrity_set_canary(0ULL) == INTEGRITY_ERR_PARAM);
    assert(integrity_set_canary(0xCAFEBABE12345678ULL) == INTEGRITY_OK);
    MOCK_SUBSYS heap_ok = { INTEGRITY_STATE_OK, 0U, 0U, 0U, 1 };
    MOCK_SUBSYS vfs_flaky = { INTEGRITY_STATE_FAILED, 42U, 0U, 0U, 1 };
    MOCK_SUBSYS net_bg = { INTEGRITY_STATE_OK, 0U, 0U, 0U, 1 };

    uint32_t heap_id = 99U, vfs_id = 99U, net_id = 99U;
    assert(integrity_register("heap", INTEGRITY_PHASE_ESSENTIAL | INTEGRITY_PHASE_BACKGROUND, mock_check, NULL, &heap_ok, &heap_id) == INTEGRITY_OK);
    assert(integrity_register("vfs", INTEGRITY_PHASE_ESSENTIAL, mock_check, mock_recover, &vfs_flaky, &vfs_id) == INTEGRITY_OK);
    assert(integrity_register("net", INTEGRITY_PHASE_BACKGROUND, mock_check, mock_recover, &net_bg, &net_id) == INTEGRITY_OK);
    integrity_seal();

    // Sealed registry must reject re-init, late registrations and canary changes.
    assert(integrity_init() == INTEGRITY_ERR_SEALED);
    assert(integrity_register("late", INTEGRITY_PHASE_BACKGROUND, mock_check, NULL, &net_bg, NULL) == INTEGRITY_ERR_SEALED);
    assert(integrity_set_canary(0x1111222233334444ULL) == INTEGRITY_ERR_SEALED);

    assert(integrity_run_boot_checks(100ULL) == 1);
    assert(vfs_flaky.Recovers == 1U);
    assert(vfs_flaky.State == INTEGRITY_STATE_OK);
    assert(net_bg.Checks == 0U); // Background subsystem not run during boot phase.

    INTEGRITY_SUMMARY sum;
    assert(integrity_summary(&sum) == INTEGRITY_OK);
    assert(sum.BootPassed == 1U && sum.Sealed == 1U && sum.EssentialOk == 2U && sum.EssentialFailed == 0U);

    // Essential subsystem cannot be silenced with IGNORE.
    heap_ok.State = INTEGRITY_STATE_DEGRADED;
    integrity_poll_background(5500ULL);
    assert(integrity_apply_action(heap_id, INTEGRITY_ACTION_IGNORE, 5600ULL) == INTEGRITY_ERR_DENIED);
    heap_ok.State = INTEGRITY_STATE_OK;

    // 2. Background silent check: net degrades -> emits notification event -> user ignores -> stays quiet.
    net_bg.State = INTEGRITY_STATE_DEGRADED;
    net_bg.ErrorCode = 7U;
    integrity_poll_background(12000ULL);
    INTEGRITY_EVENT ev;
    // Drain heap event if queued before net event.
    assert(integrity_pop_event(&ev) == INTEGRITY_OK);
    if (ev.SubsystemId == heap_id)
        assert(integrity_pop_event(&ev) == INTEGRITY_OK);
    assert(ev.SubsystemId == net_id && ev.State == INTEGRITY_STATE_DEGRADED && ev.ErrorCode == 7U && ev.Recoverable == 1U);
    assert(strcmp(ev.Name, "net") == 0);
    assert(integrity_pop_event(&ev) == INTEGRITY_ERR_EMPTY);

    // User chooses IGNORE -> next background poll at same severity must not re-notify.
    assert(integrity_apply_action(net_id, INTEGRITY_ACTION_IGNORE, 12500ULL) == INTEGRITY_OK);
    integrity_poll_background(20000ULL);
    assert(integrity_pop_event(&ev) == INTEGRITY_ERR_EMPTY);

    // 3. Escalation to FAILED re-notifies even after IGNORE; user triggers RECOVER -> subsystem recovers and resets RecoverCount.
    net_bg.State = INTEGRITY_STATE_FAILED;
    net_bg.ErrorCode = 9U;
    integrity_poll_background(26000ULL);
    assert(integrity_pop_event(&ev) == INTEGRITY_OK);
    assert(ev.State == INTEGRITY_STATE_FAILED);
    assert(integrity_apply_action(net_id, INTEGRITY_ACTION_RECOVER, 27000ULL) == INTEGRITY_OK);
    assert(net_bg.Recovers == 1U && net_bg.State == INTEGRITY_STATE_OK);

    // 4. Anti-DoS cooldown: immediate second recover request within 5s is denied even if degraded again.
    net_bg.State = INTEGRITY_STATE_DEGRADED;
    net_bg.RecoverFixes = 0;
    integrity_poll_background(33000ULL);
    assert(integrity_apply_action(net_id, INTEGRITY_ACTION_RECOVER, 30000ULL) == INTEGRITY_ERR_DENIED);

    // After cooldown, 3 consecutive failed recoveries hit PERMANENTLY_FAILED, 4th is denied.
    assert(integrity_apply_action(net_id, INTEGRITY_ACTION_RECOVER, 35000ULL) == INTEGRITY_ERR_FAILED);
    assert(integrity_apply_action(net_id, INTEGRITY_ACTION_RECOVER, 41000ULL) == INTEGRITY_ERR_FAILED);
    assert(integrity_apply_action(net_id, INTEGRITY_ACTION_RECOVER, 47000ULL) == INTEGRITY_ERR_FAILED);
    assert(integrity_apply_action(net_id, INTEGRITY_ACTION_RECOVER, 53000ULL) == INTEGRITY_ERR_DENIED);

    printf("PASS: integrity_host\n");
    return 0;
}
