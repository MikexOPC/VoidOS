#include "manager/lifecycle/lifecycle.h"
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    uint32_t  Log[16];
    uint32_t  Count;
    uint32_t  FailId;
    uint64_t  NowMs;
} TRACE_CTX;

// ====== fake_clock_private ======

static uint64_t fake_clock_private(void *ctx)
{
    TRACE_CTX *t = (TRACE_CTX *)ctx;
    t->NowMs += 5ULL;
    return t->NowMs;
}

// ====== step_start_private ======

static int step_start_private(void *ctx)
{
    uint32_t *pack = (uint32_t *)ctx;
    TRACE_CTX *t = *(TRACE_CTX **)(pack + 2);
    uint32_t id = pack[0];
    if (t->Count < 16U)
        t->Log[t->Count++] = id;
    return (t->FailId == id) ? 0 : 1;
}

// ====== step_stop_private ======

static int step_stop_private(void *ctx)
{
    uint32_t *pack = (uint32_t *)ctx;
    TRACE_CTX *t = *(TRACE_CTX **)(pack + 2);
    uint32_t id = pack[0];
    if (t->Count < 16U)
        t->Log[t->Count++] = 1000U + id;
    return 1;
}

typedef struct {
    uint32_t   Id;
    uint32_t   Pad;
    TRACE_CTX *Trace;
} NODE_BINDING;

// ====== check_private ======

static void check_private(int cond, const char *msg)
{
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", msg);
        exit(1);
    }
}

// ====== test_startup_and_reverse_shutdown ======

static void test_startup_and_reverse_shutdown(void)
{
    TRACE_CTX trace = {0};
    NODE_BINDING b[5] = {
        { 1, 0, &trace },
        { 2, 0, &trace },
        { 31, 0, &trace },
        { 30, 0, &trace },
        { 4, 0, &trace },
    };

    LIFECYCLE_BOOT_HANDOFF handoff;
    lifecycle_handoff_init(&handoff, LIFECYCLE_PROFILE_ORDINARY, 4U, 120U);
    check_private(lifecycle_handoff_is_valid(&handoff) == 1, "handoff valid");

    check_private(lifecycle_init(&handoff) == LIFECYCLE_OK, "init ok");
    check_private(lifecycle_set_canary(0ULL) == LIFECYCLE_ERR_INVALID, "zero canary rejected");
    check_private(lifecycle_set_canary(0xCAFEBABE12345678ULL) == LIFECYCLE_OK, "canary set");

    LIFECYCLE_NODE_DESC d[5] = {
        { 1, LIFECYCLE_PARENT_NONE, 1, 0, LIFECYCLE_FLAG_ESSENTIAL, "core", step_start_private, step_stop_private, &b[0] },
        { 2, 1, 2, 0, LIFECYCLE_FLAG_ESSENTIAL, "storage", step_start_private, step_stop_private, &b[1] },
        { 31, 2, 3, 1, LIFECYCLE_FLAG_PARALLEL | LIFECYCLE_FLAG_DEFER_OK, "net", step_start_private, step_stop_private, &b[2] },
        { 30, 2, 3, 0, LIFECYCLE_FLAG_ESSENTIAL | LIFECYCLE_FLAG_PARALLEL, "vfs", step_start_private, step_stop_private, &b[3] },
        { 4, 30, 4, 0, 0, "shell", step_start_private, step_stop_private, &b[4] },
    };
    for (uint32_t i = 0; i < 5U; ++i)
        check_private(lifecycle_register(&d[i]) == LIFECYCLE_OK, "register node");

    check_private(lifecycle_seal() == LIFECYCLE_OK, "seal ok");
    check_private(lifecycle_set_canary(0x1111222233334444ULL) == LIFECYCLE_ERR_SEALED, "canary locked after seal");
    check_private(lifecycle_register(&d[0]) == LIFECYCLE_ERR_SEALED, "register locked after seal");

    check_private(lifecycle_run_startup(fake_clock_private, &trace) == LIFECYCLE_OK, "startup ok");
    check_private(trace.Count == 5U, "5 startup steps");
    check_private(trace.Log[0] == 1U && trace.Log[1] == 2U && trace.Log[2] == 30U &&
                  trace.Log[3] == 31U && trace.Log[4] == 4U, "startup weight/subweight order");

    check_private(lifecycle_run_shutdown(fake_clock_private, &trace) == LIFECYCLE_OK, "shutdown ok");
    check_private(trace.Count == 10U, "5 shutdown steps");
    check_private(trace.Log[5] == 1004U && trace.Log[6] == 1031U && trace.Log[7] == 1030U &&
                  trace.Log[8] == 1002U && trace.Log[9] == 1001U, "reverse shutdown order");

    LIFECYCLE_STATS st = {0};
    check_private(lifecycle_stats(&st) == LIFECYCLE_OK, "stats ok");
    check_private(st.StoppedNodes == 5U && st.ShutdownDone == 1U && st.TotalStartMs > 0U, "stats values");
}

// ====== test_essential_failure_rollback ======

static void test_essential_failure_rollback(void)
{
    TRACE_CTX trace = {0};
    trace.FailId = 30U;
    NODE_BINDING b[3] = {
        { 1, 0, &trace },
        { 2, 0, &trace },
        { 30, 0, &trace },
    };

    check_private(lifecycle_init(NULL) == LIFECYCLE_OK, "default init");
    LIFECYCLE_NODE_DESC d[3] = {
        { 1, LIFECYCLE_PARENT_NONE, 1, 0, LIFECYCLE_FLAG_ESSENTIAL, "core", step_start_private, step_stop_private, &b[0] },
        { 2, 1, 2, 0, LIFECYCLE_FLAG_ESSENTIAL, "storage", step_start_private, step_stop_private, &b[1] },
        { 30, 2, 3, 0, LIFECYCLE_FLAG_ESSENTIAL, "vfs", step_start_private, step_stop_private, &b[2] },
    };
    for (uint32_t i = 0; i < 3U; ++i)
        check_private(lifecycle_register(&d[i]) == LIFECYCLE_OK, "reg rollback");
    check_private(lifecycle_seal() == LIFECYCLE_OK, "seal rollback");
    check_private(lifecycle_run_startup(fake_clock_private, &trace) == LIFECYCLE_ERR_START_FAILED, "essential fail");
    // Started 1, 2, failed 30 -> rolled back 2 then 1!
    check_private(trace.Count == 5U, "rollback trace len");
    check_private(trace.Log[0] == 1U && trace.Log[1] == 2U && trace.Log[2] == 30U &&
                  trace.Log[3] == 1002U && trace.Log[4] == 1001U, "rollback reverse order");
}

// ====== test_tampered_handoff_rejected ======

static void test_tampered_handoff_rejected(void)
{
    LIFECYCLE_BOOT_HANDOFF handoff;
    lifecycle_handoff_init(&handoff, LIFECYCLE_PROFILE_FAST, 4U, 50U);
    handoff.MaxWeight = 99U;
    check_private(lifecycle_handoff_is_valid(&handoff) == 0, "tampered handoff rejected");
    check_private(lifecycle_init(&handoff) == LIFECYCLE_ERR_INVALID, "init rejects tampered handoff");
}

// ====== main ======

int main(void)
{
    test_startup_and_reverse_shutdown();
    test_essential_failure_rollback();
    test_tampered_handoff_rejected();
    printf("PASS: lifecycle_host\n");
    return 0;
}
