#include "manager/lifecycle/lifecycle.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t  Log[16];
    uint32_t  Count;
    uint32_t  FailId;
    uint32_t  StopFailId;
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
    return t->StopFailId != id;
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
    check_private(lifecycle_init(NULL) == LIFECYCLE_ERR_SEALED, "re-init locked after seal");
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

// ====== test_tampered_handoff_rejected ======

static void test_tampered_handoff_rejected(void)
{
    LIFECYCLE_BOOT_HANDOFF handoff;
    lifecycle_handoff_init(&handoff, LIFECYCLE_PROFILE_FAST, 4U, 50U);
    handoff.MaxWeight = 99U;
    check_private(lifecycle_handoff_is_valid(&handoff) == 0, "tampered handoff rejected");
    check_private(lifecycle_init(&handoff) == LIFECYCLE_ERR_INVALID, "init rejects tampered handoff");
}

// ====== test_stop_failure ======

static void test_stop_failure(int rollback) {
    TRACE_CTX trace = {0};
    NODE_BINDING bindings[] = {
        { 1U, 0U, &trace },
        { 2U, 0U, &trace },
        { 3U, 0U, &trace },
    };
    LIFECYCLE_NODE_DESC nodes[] = {
        { 1U, LIFECYCLE_PARENT_NONE, 1U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
          "core", step_start_private, step_stop_private, &bindings[0] },
        { 2U, 1U, 2U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
          "storage", step_start_private, step_stop_private, &bindings[1] },
        { 3U, 2U, 3U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
          "vfs", step_start_private, step_stop_private, &bindings[2] },
    };

    trace.FailId = rollback ? 3U : 0U;
    trace.StopFailId = 2U;
    check_private(lifecycle_init(NULL) == LIFECYCLE_OK, "init");

    for (uint32_t i = 0U; i < 3U; ++i) {
        check_private(lifecycle_register(&nodes[i]) == LIFECYCLE_OK, "register");
    }

    check_private(lifecycle_seal() == LIFECYCLE_OK, "seal");
    int result = lifecycle_run_startup(fake_clock_private, &trace);

    if (!rollback) {
        check_private(result == LIFECYCLE_OK, "startup");
        result = lifecycle_run_shutdown(fake_clock_private, &trace);
    }

    check_private(result == LIFECYCLE_ERR_STOP_FAILED, "stop failure reported");
    check_private(trace.Count == (rollback ? 5U : 6U), "only started nodes stopped");
    check_private(trace.Log[trace.Count - 1U] == 1001U, "remaining cleanup executed");

    LIFECYCLE_NODE_STATUS node = {0};
    check_private(lifecycle_query_node(1U, &node) == LIFECYCLE_OK, "storage status");
    check_private(node.State == LIFECYCLE_STATE_FAILED, "storage stop failed");

    LIFECYCLE_STATS stats = {0};
    check_private(lifecycle_stats(&stats) == LIFECYCLE_OK, "stats");
    check_private(stats.ShutdownDone == 0U, "incomplete shutdown");
    check_private(stats.FailedNodes == (rollback ? 2U : 1U), "failed nodes");

    uint32_t count = trace.Count;
    check_private(lifecycle_run_shutdown(NULL, NULL) == LIFECYCLE_ERR_STOP_FAILED, "sticky stop error");
    check_private(lifecycle_run_startup(NULL, NULL) == LIFECYCLE_ERR_STOP_FAILED, "unsafe restart refused");
    check_private(trace.Count == count, "callbacks not repeated");
}

// ====== reject_protection_private ======

static int reject_protection_private(const void *base, uint64_t bytes) {
    (void)base;
    (void)bytes;
    return 0;
}

// ====== nested_transition_private ======

static int nested_transition_private(void *ctx) {
    TRACE_CTX *trace = ctx;
    ++trace->Count;
    if (trace->Count == 1U) {
        check_private(lifecycle_run_shutdown(NULL, NULL) != LIFECYCLE_OK, "nested shutdown");
        check_private(lifecycle_run_startup(NULL, NULL) != LIFECYCLE_OK, "nested startup");
    }
    return 1;
}

// ====== test_transitions ======

static void test_transitions(const char *scenario) {
    TRACE_CTX trace = {0};
    NODE_BINDING parent = { 1U, 0U, &trace };
    NODE_BINDING child = { 2U, 0U, &trace };
    LIFECYCLE_NODE_DESC first = {
        1U, LIFECYCLE_PARENT_NONE, 1U, 0U, 0U,
        "parent", step_start_private, step_stop_private, &parent
    };
    LIFECYCLE_NODE_DESC second = {
        2U, 1U, 2U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
        "child", step_start_private, step_stop_private, &child
    };

    if (!strcmp(scenario, "seal")) {
        LIFECYCLE_BOOT boot = {
            .Nodes = &first,
            .Count = 1U,
            .Canary = 0xCAFEBABE12345678ULL,
            .Protect = reject_protection_private
        };
        LIFECYCLE_STATS stats = {0};
        check_private(lifecycle_boot(&boot) != LIFECYCLE_OK, "protection failed");
        check_private(lifecycle_seal() != LIFECYCLE_OK, "failed seal retained");
        check_private(lifecycle_run_startup(NULL, NULL) != LIFECYCLE_OK, "unprotected plan");
        check_private(lifecycle_stats(&stats) == LIFECYCLE_OK && !stats.Sealed, "seal status");
        check_private(!trace.Count, "no callback");
        return;
    }

    check_private(lifecycle_init(NULL) == LIFECYCLE_OK, "init");
    if (!strcmp(scenario, "reentry")) {
        first.StartFn = nested_transition_private;
        first.StopFn = nested_transition_private;
        first.Context = &trace;
    }
    check_private(lifecycle_register(&first) == LIFECYCLE_OK, "parent");
    if (!strcmp(scenario, "parent")) {
        trace.FailId = 1U;
        check_private(lifecycle_register(&second) == LIFECYCLE_OK, "child");
        check_private(lifecycle_seal() == LIFECYCLE_OK, "seal");
        check_private(lifecycle_run_startup(NULL, NULL) == LIFECYCLE_ERR_START_FAILED, "missing parent");
        check_private(trace.Count == 1U, "child skipped");
        check_private(lifecycle_run_shutdown(NULL, NULL) == LIFECYCLE_OK, "rollback complete");
        check_private(lifecycle_run_startup(NULL, NULL) != LIFECYCLE_OK, "restart refused");
        return;
    }

    check_private(lifecycle_seal() == LIFECYCLE_OK, "seal");
    check_private(lifecycle_run_startup(NULL, NULL) == LIFECYCLE_OK, "startup");
    check_private(lifecycle_run_startup(NULL, NULL) == LIFECYCLE_OK, "repeat startup");
    check_private(trace.Count == 1U, "started once");
    trace.Count = 0U;
    check_private(lifecycle_run_shutdown(NULL, NULL) == LIFECYCLE_OK, "shutdown");
    check_private(lifecycle_run_shutdown(NULL, NULL) == LIFECYCLE_OK, "repeat shutdown");
    check_private(trace.Count == 1U, "stopped once");
}

// ====== test_registry ======

static void test_registry(void) {
    TRACE_CTX trace = {0};
    NODE_BINDING parent = { 1U, 0U, &trace };
    NODE_BINDING child = { 2U, 0U, &trace };
    const LIFECYCLE_NODE_DESC first = {
        1U, LIFECYCLE_PARENT_NONE, 1U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
        "parent", step_start_private, step_stop_private, NULL
    };
    LIFECYCLE_NODE_DESC second = {
        2U, 1U, 2U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
        "child", step_start_private, step_stop_private, &child
    };
    const LIFECYCLE_NODE_DESC *entries[] = { &second, &first };
    const uint32_t required[] = { 1U, 2U };
    LIFECYCLE_NODE_DESC nodes[2];

    check_private(lifecycle_collect(entries, 2U, required, 2U, nodes, 1U, &parent)
        == LIFECYCLE_ERR_INVALID, "short output");
    second.Id = 1U;
    check_private(lifecycle_collect(entries, 2U, required, 2U, nodes, 2U, &parent)
        == LIFECYCLE_ERR_INVALID, "duplicate service");
    second.Id = 3U;
    check_private(lifecycle_collect(entries, 2U, required, 2U, nodes, 2U, &parent)
        == LIFECYCLE_ERR_PLAN, "missing service");
    second.Id = 2U;
    entries[0] = NULL;
    check_private(lifecycle_collect(entries, 2U, required, 2U, nodes, 2U, &parent)
        == LIFECYCLE_ERR_INVALID, "empty entry");
    entries[0] = &second;

    check_private(lifecycle_collect(entries, 2U, required, 2U, nodes, 2U, &parent)
        == LIFECYCLE_OK, "collect");
    check_private(nodes[0].Id == 1U && nodes[1].Id == 2U, "stable order");
    check_private(lifecycle_init(NULL) == LIFECYCLE_OK, "init registry");
    check_private(lifecycle_register(&nodes[0]) == LIFECYCLE_OK, "register parent");
    check_private(lifecycle_register(&nodes[1]) == LIFECYCLE_OK, "register child");
    check_private(lifecycle_seal() == LIFECYCLE_OK, "seal registry");
    check_private(lifecycle_run_startup(NULL, NULL) == LIFECYCLE_OK, "start registry");
    check_private(lifecycle_run_shutdown(NULL, NULL) == LIFECYCLE_OK, "stop registry");
    check_private(trace.Count == 4U && trace.Log[0] == 1U && trace.Log[1] == 2U &&
        trace.Log[2] == 1002U && trace.Log[3] == 1001U, "registry callbacks");
}

// ====== main ======

int main(int argc, char **argv) {
    if (argc == 2) {
        if (!strcmp(argv[1], "registry")) {
            test_registry();
            return 0;
        }
        if (!strcmp(argv[1], "seal") ||
            !strcmp(argv[1], "parent") ||
            !strcmp(argv[1], "reentry")
        ) {
            test_transitions(argv[1]);
            return 0;
        }
        int rollback = strcmp(argv[1], "rollback") == 0;
        check_private(rollback || strcmp(argv[1], "shutdown") == 0, "scenario");
        test_stop_failure(rollback);
        return 0;
    }

    test_tampered_handoff_rejected();
    // Unknown node flags must be rejected before seal.
    check_private(lifecycle_init(NULL) == LIFECYCLE_OK, "init before flag check");
    LIFECYCLE_NODE_DESC bad_flag = { 9, LIFECYCLE_PARENT_NONE, 1, 0, 0x8000U, "bad", NULL, NULL, NULL };
    check_private(lifecycle_register(&bad_flag) == LIFECYCLE_ERR_INVALID, "unknown flag rejected");
    test_startup_and_reverse_shutdown();
    printf("PASS: lifecycle_host\n");
    return 0;
}
