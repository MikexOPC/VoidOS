#include "manager/lifecycle/lifecycle.h"
#include "arch/x86/kernel/startup/batch.h"
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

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
    check_private(st.StoppedNodes == 5U && st.ShutdownDone == 1U && st.TotalStartMs > 0U &&
                  st.WaveCount == 4U && st.CriticalDepth == 4U, "stats values");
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

typedef struct {
    uint32_t  AllocCalls;
    uint32_t  FailOnCall;
    uint32_t  ActivePages;
    uint64_t  LastRoBytes;
} HOST_ALLOC_CTX;

// ====== host_alloc_pages_private ======

static void *host_alloc_pages_private(void *ctx, uint32_t pages) {
    HOST_ALLOC_CTX *a = (HOST_ALLOC_CTX *)ctx;
    ++a->AllocCalls;
    if (a->FailOnCall && a->AllocCalls == a->FailOnCall) {
        return NULL;
    }
    void *ptr = _aligned_malloc((size_t)pages * 4096U, 4096U);
    if (ptr) {
        a->ActivePages += pages;
    }
    return ptr;
}

// ====== host_free_pages_private ======

static void host_free_pages_private(void *ctx, void *ptr, uint32_t pages) {
    HOST_ALLOC_CTX *a = (HOST_ALLOC_CTX *)ctx;
    if (ptr) {
        check_private(a->ActivePages >= pages, "free underflow");
        a->ActivePages -= pages;
        _aligned_free(ptr);
    }
}

// ====== accept_ro_private ======

static int accept_ro_private(const void *base, uint64_t bytes) {
    check_private(base != NULL && (bytes & 4095ULL) == 0ULL && bytes > 0ULL, "ro alignment");
    return 1;
}

// ====== test_dag_and_any_of ======

static void test_dag_and_any_of(void) {
    HOST_ALLOC_CTX alloc = {0};
    TRACE_CTX trace = {0};
    NODE_BINDING b[5] = {
        { 1U, 0U, &trace },
        { 20U, 0U, &trace },
        { 21U, 0U, &trace },
        { 30U, 0U, &trace },
        { 40U, 0U, &trace },
    };
    const LIFECYCLE_DEP vfs_deps[] = {
        { 20U, LIFECYCLE_DEP_ANY_OF },
        { 21U, LIFECYCLE_DEP_ANY_OF }
    };
    const LIFECYCLE_DEP sec_deps[] = {
        { 30U, LIFECYCLE_DEP_REQUIRED },
        { 21U, LIFECYCLE_DEP_OPTIONAL }
    };
    const LIFECYCLE_NODE_DESC nodes[5] = {
        { 1U, LIFECYCLE_PARENT_NONE, 1U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
          "iommu", step_start_private, step_stop_private, &b[0], NULL, 0U },
        { 20U, 1U, 2U, 0U, 0U,
          "vblk", step_start_private, step_stop_private, &b[1], NULL, 0U },
        { 21U, 1U, 2U, 1U, 0U,
          "ahci", step_start_private, step_stop_private, &b[2], NULL, 0U },
        { 30U, LIFECYCLE_PARENT_NONE, 3U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
          "vfs", step_start_private, step_stop_private, &b[3], vfs_deps, 2U },
        { 40U, LIFECYCLE_PARENT_NONE, 4U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
          "sec", step_start_private, step_stop_private, &b[4], sec_deps, 2U },
    };

    // vblk (20) fails at runtime, but ahci (21) succeeds -> ANY_OF satisfied, vfs and sec still start.
    trace.FailId = 20U;
    LIFECYCLE_BOOT boot = {
        .Handoff = NULL,
        .Nodes = nodes,
        .Count = 5U,
        .Canary = 0x1122334455667788ULL,
        .Protect = accept_ro_private,
        .Clock = fake_clock_private,
        .ClockContext = &trace,
        .AllocPages = host_alloc_pages_private,
        .FreePages = host_free_pages_private,
        .AllocContext = &alloc
    };
    check_private(lifecycle_boot(&boot) == LIFECYCLE_OK, "any_of fallback startup");
    check_private(lifecycle_is_ro_protected() == 1, "ro protected");
    check_private(trace.Count == 5U && trace.Log[0] == 1U && trace.Log[1] == 20U &&
        trace.Log[2] == 21U && trace.Log[3] == 30U && trace.Log[4] == 40U, "dag order");
    check_private(lifecycle_run_shutdown(fake_clock_private, &trace) == LIFECYCLE_OK, "dag shutdown");
    check_private(trace.Count == 9U && trace.Log[5] == 1040U && trace.Log[6] == 1030U &&
        trace.Log[7] == 1021U && trace.Log[8] == 1001U, "reverse shutdown skips failed vblk");
}

// ====== test_oom_handling ======

static void test_oom_handling(void) {
    TRACE_CTX trace = {0};
    NODE_BINDING b = { 1U, 0U, &trace };
    LIFECYCLE_NODE_DESC node = {
        1U, LIFECYCLE_PARENT_NONE, 1U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
        "core", step_start_private, step_stop_private, &b, NULL, 0U
    };

    // Inject OOM at call 1 (stage nodes), call 2 (policy), call 3 (runtime), call 4 (scratch).
    for (uint32_t fail_at = 1U; fail_at <= 4U; ++fail_at) {
        HOST_ALLOC_CTX alloc = { .FailOnCall = fail_at };
        lifecycle_set_allocator(host_alloc_pages_private, host_free_pages_private, &alloc);
        check_private(lifecycle_init(NULL) == LIFECYCLE_OK, "oom init");
        int rc = lifecycle_register(&node);
        if (fail_at == 1U) {
            check_private(rc == LIFECYCLE_ERR_NOMEM, "oom on register");
            check_private(alloc.ActivePages == 0U, "no leak on register oom");
            continue;
        }
        check_private(rc == LIFECYCLE_OK, "register before seal oom");
        check_private(lifecycle_seal() == LIFECYCLE_ERR_NOMEM, "oom on seal");
        // Free staging on next init and verify zero leaked pages.
        check_private(lifecycle_init(NULL) == LIFECYCLE_OK, "cleanup after seal oom");
        check_private(alloc.ActivePages == 0U, "no leak after seal oom");
    }
}

// ====== test_dynamic_over_32 ======

static void test_dynamic_over_32(void) {
    HOST_ALLOC_CTX alloc = {0};
    TRACE_CTX trace = {0};
    NODE_BINDING bindings[48];
    LIFECYCLE_NODE_DESC nodes[48] = {0};
    for (uint32_t i = 0U; i < 48U; ++i) {
        bindings[i].Id = i + 1U;
        bindings[i].Pad = 0U;
        bindings[i].Trace = &trace;
        nodes[i].Id = i + 1U;
        nodes[i].ParentId = i == 0U ? LIFECYCLE_PARENT_NONE : i;
        nodes[i].Weight = 1U;
        nodes[i].Subweight = (uint16_t)i;
        nodes[i].Flags = LIFECYCLE_FLAG_ESSENTIAL;
        nodes[i].Name = "svc";
        nodes[i].StartFn = step_start_private;
        nodes[i].StopFn = step_stop_private;
        nodes[i].Context = &bindings[i];
        nodes[i].Deps = NULL;
        nodes[i].DepCount = 0U;
    }

    LIFECYCLE_BOOT boot = {
        .Handoff = NULL,
        .Nodes = nodes,
        .Count = 48U,
        .Canary = 0xAABBCCDDEEFF0011ULL,
        .Protect = accept_ro_private,
        .Clock = fake_clock_private,
        .ClockContext = &trace,
        .AllocPages = host_alloc_pages_private,
        .FreePages = host_free_pages_private,
        .AllocContext = &alloc
    };
    check_private(lifecycle_boot(&boot) == LIFECYCLE_OK, "48-node dynamic boot");
    check_private(lifecycle_is_ro_protected() == 1, "48-node ro protected");

    LIFECYCLE_STATS st = {0};
    check_private(lifecycle_stats(&st) == LIFECYCLE_OK, "48-node stats");
    check_private(st.RegisteredNodes == 48U && st.PlannedNodes == 48U && st.StartedNodes == 48U, "48 started");
    check_private(lifecycle_run_shutdown(fake_clock_private, &trace) == LIFECYCLE_OK, "48-node shutdown");
    check_private(lifecycle_stats(&st) == LIFECYCLE_OK && st.StoppedNodes == 48U && st.ShutdownDone == 1U, "48 stopped");
}

typedef struct {
    uint32_t  StartCalls;
    uint32_t  StopCalls;
    uint32_t  FailUntil;
    int       ReturnDegraded;
    int       StopFail;
} RECOVERY_CTX;

// ====== rec_start_private ======

static int rec_start_private(void *ctx) {
    RECOVERY_CTX *r = (RECOVERY_CTX *)ctx;
    ++r->StartCalls;
    if (r->StartCalls <= r->FailUntil) {
        return LIFECYCLE_STEP_FAILED;
    }
    return r->ReturnDegraded ? LIFECYCLE_STEP_DEGRADED : LIFECYCLE_STEP_OK;
}

// ====== rec_stop_private ======

static int rec_stop_private(void *ctx) {
    RECOVERY_CTX *r = (RECOVERY_CTX *)ctx;
    ++r->StopCalls;
    return r->StopFail ? 0 : 1;
}

// ====== test_degraded_and_any_of_rollback ======

static void test_degraded_and_any_of_rollback(void) {
    HOST_ALLOC_CTX alloc = {0};
    RECOVERY_CTX iommu = {0};
    RECOVERY_CTX vblk = { .ReturnDegraded = 1 };
    RECOVERY_CTX ahci = { .FailUntil = 1U };
    RECOVERY_CTX vfs = {0};
    const LIFECYCLE_DEP vfs_deps[] = {
        { 20U, LIFECYCLE_DEP_ANY_OF },
        { 21U, LIFECYCLE_DEP_ANY_OF }
    };
    const LIFECYCLE_NODE_DESC nodes[4] = {
        { 1U, LIFECYCLE_PARENT_NONE, 1U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
          "iommu", rec_start_private, rec_stop_private, &iommu, NULL, 0U, 0U, 0U },
        { 20U, 1U, 2U, 0U, 0U,
          "vblk", rec_start_private, rec_stop_private, &vblk, NULL, 0U, 0U, 0U },
        { 21U, 1U, 2U, 1U, 0U,
          "ahci", rec_start_private, rec_stop_private, &ahci, NULL, 0U, 0U, 0U },
        { 30U, LIFECYCLE_PARENT_NONE, 3U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
          "vfs", rec_start_private, rec_stop_private, &vfs, vfs_deps, 2U, 0U, 0U },
    };

    // vblk is DEGRADED (absent) and ahci FAILED -> no STARTED ANY_OF provider -> vfs skipped -> rollback stops vblk and iommu.
    LIFECYCLE_BOOT boot = {
        .Handoff = NULL,
        .Nodes = nodes,
        .Count = 4U,
        .Canary = 0x2233445566778899ULL,
        .Protect = accept_ro_private,
        .Clock = NULL,
        .ClockContext = NULL,
        .AllocPages = host_alloc_pages_private,
        .FreePages = host_free_pages_private,
        .AllocContext = &alloc
    };
    check_private(lifecycle_boot(&boot) == LIFECYCLE_ERR_START_FAILED, "rollback when no any_of started");
    check_private(vfs.StartCalls == 0U, "vfs not started");
    check_private(vblk.StopCalls == 1U && iommu.StopCalls == 1U, "degraded and started nodes stopped in rollback");
    LIFECYCLE_STATS st = {0};
    check_private(lifecycle_stats(&st) == LIFECYCLE_OK && st.SkippedNodes == 1U && st.FailedNodes == 1U, "degraded rollback stats");
}

// ====== test_recovery_policy ======

static void test_recovery_policy(void) {
    HOST_ALLOC_CTX alloc = {0};
    TRACE_CTX clock = { .NowMs = 1000ULL };
    RECOVERY_CTX core = {0};
    RECOVERY_CTX flaky = { .FailUntil = 1U };
    RECOVERY_CTX net = { .ReturnDegraded = 1 };

    const LIFECYCLE_NODE_DESC nodes[3] = {
        { 1U, LIFECYCLE_PARENT_NONE, 1U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
          "core", rec_start_private, rec_stop_private, &core, NULL, 0U, 0U, 0U },
        { 2U, 1U, 2U, 0U, LIFECYCLE_FLAG_RECOVERABLE,
          "flaky", rec_start_private, rec_stop_private, &flaky, NULL, 0U, 2U, 100U },
        { 3U, 1U, 3U, 0U, LIFECYCLE_FLAG_RECOVERABLE,
          "net", rec_start_private, rec_stop_private, &net, NULL, 0U, 2U, 100U },
    };

    LIFECYCLE_BOOT boot = {
        .Handoff = NULL,
        .Nodes = nodes,
        .Count = 3U,
        .Canary = 0x33445566778899AAULL,
        .Protect = accept_ro_private,
        .Clock = fake_clock_private,
        .ClockContext = &clock,
        .AllocPages = host_alloc_pages_private,
        .FreePages = host_free_pages_private,
        .AllocContext = &alloc
    };
    check_private(lifecycle_boot(&boot) == LIFECYCLE_OK, "boot with startup retry");
    check_private(flaky.StartCalls == 2U && flaky.StopCalls == 1U, "flaky cleaned up and recovered on retry");

    // net started DEGRADED; recover once (still degraded), immediate second attempt hits cooldown, after cooldown succeeds.
    check_private(lifecycle_recover_node(3U, fake_clock_private, &clock) == LIFECYCLE_OK, "first runtime recover");
    check_private(net.StopCalls == 1U && net.StartCalls == 2U, "runtime recover ran stop then start");
    check_private(lifecycle_recover_node(3U, fake_clock_private, &clock) == LIFECYCLE_ERR_COOLDOWN, "cooldown enforced");

    clock.NowMs += 200ULL;
    net.ReturnDegraded = 0;
    check_private(lifecycle_recover_node(3U, fake_clock_private, &clock) == LIFECYCLE_OK, "recover after cooldown");
    LIFECYCLE_NODE_STATUS ns = {0};
    check_private(lifecycle_query_node(2U, &ns) == LIFECYCLE_OK &&
        ns.State == LIFECYCLE_STATE_STARTED && ns.RetryCount == 2U, "net now started");
    check_private(lifecycle_recover_node(3U, fake_clock_private, &clock) == LIFECYCLE_ERR_INVALID, "started node not recovered");

    LIFECYCLE_STATS st = {0};
    check_private(lifecycle_stats(&st) == LIFECYCLE_OK && st.RecoveriesRun == 3U && st.DegradedNodes == 0U, "recovery stats");
    check_private(lifecycle_run_shutdown(fake_clock_private, &clock) == LIFECYCLE_OK, "clean shutdown");
}

// ====== win32_worker_private ======

static DWORD WINAPI win32_worker_private(LPVOID param) {
    LIFECYCLE_WORK_ITEM *item = (LIFECYCLE_WORK_ITEM *)param;
    item->Result = item->StartFn ? item->StartFn(item->Context) : LIFECYCLE_STEP_OK;
    item->ElapsedMs = 1U;
    return 0;
}

// ====== win32_run_batch_private ======

static int win32_run_batch_private(void *exec_ctx, LIFECYCLE_WORK_ITEM *items,
    uint32_t count, uint32_t max_workers) {
    uint32_t *batches = (uint32_t *)exec_ctx;
    if (batches) {
        ++(*batches);
    }
    uint32_t offset = 0U;
    while (offset < count) {
        uint32_t chunk = count - offset;
        if (chunk > max_workers) {
            chunk = max_workers;
        }
        HANDLE threads[8];
        if (chunk > 8U) {
            chunk = 8U;
        }
        for (uint32_t i = 0U; i < chunk; ++i) {
            threads[i] = CreateThread(NULL, 0, win32_worker_private, &items[offset + i], 0, NULL);
            if (!threads[i]) {
                WaitForMultipleObjects(i, threads, TRUE, INFINITE);
                for (uint32_t j = 0U; j < i; ++j) {
                    CloseHandle(threads[j]);
                }
                return 0;
            }
        }
        WaitForMultipleObjects(chunk, threads, TRUE, INFINITE);
        for (uint32_t i = 0U; i < chunk; ++i) {
            CloseHandle(threads[i]);
        }
        offset += chunk;
    }
    return 1;
}

typedef struct {
    volatile LONG *InFlight;
    volatile LONG *MaxInFlight;
    volatile LONG *StopCount;
    DWORD          MainThreadId;
    int            ExpectBsp;
    int            Fail;
} PAR_NODE_CTX;

// ====== par_start_private ======

static int par_start_private(void *ctx) {
    PAR_NODE_CTX *p = (PAR_NODE_CTX *)ctx;
    if (p->ExpectBsp) {
        check_private(GetCurrentThreadId() == p->MainThreadId, "bsp_only ran on worker");
    }
    LONG cur = InterlockedIncrement(p->InFlight);
    for (;;) {
        LONG prev = InterlockedCompareExchange(p->MaxInFlight, 0, 0);
        if (cur <= prev || InterlockedCompareExchange(p->MaxInFlight, cur, prev) == prev) {
            break;
        }
    }
    if (!p->ExpectBsp) {
        ULONGLONG start = GetTickCount64();
        while (InterlockedCompareExchange(p->MaxInFlight, 0, 0) < 2 &&
            GetTickCount64() - start < 5000ULL
        ) {
            Sleep(1);
        }
    }
    InterlockedDecrement(p->InFlight);
    return p->Fail ? LIFECYCLE_STEP_FAILED : LIFECYCLE_STEP_OK;
}

// ====== par_stop_private ======

static int par_stop_private(void *ctx) {
    PAR_NODE_CTX *p = (PAR_NODE_CTX *)ctx;
    if (p->StopCount) {
        InterlockedIncrement(p->StopCount);
    }
    return 1;
}

// ====== test_parallel_waves ======

static void test_parallel_waves(int fail_essential) {
    HOST_ALLOC_CTX alloc = {0};
    volatile LONG in_flight = 0;
    volatile LONG max_in_flight = 0;
    volatile LONG stop_count = 0;
    DWORD main_tid = GetCurrentThreadId();
    uint32_t batches = 0U;

    PAR_NODE_CTX c_root = { &in_flight, &max_in_flight, &stop_count, main_tid, 1, 0 };
    PAR_NODE_CTX c_a    = { &in_flight, &max_in_flight, &stop_count, main_tid, 0, 0 };
    PAR_NODE_CTX c_b    = { &in_flight, &max_in_flight, &stop_count, main_tid, 0, fail_essential };
    PAR_NODE_CTX c_c    = { &in_flight, &max_in_flight, &stop_count, main_tid, 0, 0 };
    PAR_NODE_CTX c_bsp  = { &in_flight, &max_in_flight, &stop_count, main_tid, 1, 0 };
    PAR_NODE_CTX c_tail = { &in_flight, &max_in_flight, &stop_count, main_tid, 1, 0 };

    const LIFECYCLE_DEP tail_deps[] = {
        { 20U, LIFECYCLE_DEP_ANY_OF },
        { 21U, LIFECYCLE_DEP_ANY_OF },
        { 22U, LIFECYCLE_DEP_ANY_OF }
    };
    const LIFECYCLE_NODE_DESC nodes[6] = {
        { 1U, LIFECYCLE_PARENT_NONE, 1U, 0U, LIFECYCLE_FLAG_ESSENTIAL | LIFECYCLE_FLAG_BSP_ONLY,
          "iommu", par_start_private, par_stop_private, &c_root, NULL, 0U, 0U, 0U },
        { 20U, 1U, 2U, 0U, LIFECYCLE_FLAG_PARALLEL,
          "ahci", par_start_private, par_stop_private, &c_a, NULL, 0U, 0U, 0U },
        { 21U, 1U, 2U, 1U, LIFECYCLE_FLAG_PARALLEL | (fail_essential ? LIFECYCLE_FLAG_ESSENTIAL : 0U),
          "nvme", par_start_private, par_stop_private, &c_b, NULL, 0U, 0U, 0U },
        { 22U, 1U, 2U, 2U, LIFECYCLE_FLAG_PARALLEL,
          "xhci", par_start_private, par_stop_private, &c_c, NULL, 0U, 0U, 0U },
        { 23U, 1U, 2U, 3U, LIFECYCLE_FLAG_PARALLEL | LIFECYCLE_FLAG_BSP_ONLY,
          "bsp_drv", par_start_private, par_stop_private, &c_bsp, NULL, 0U, 0U, 0U },
        { 30U, LIFECYCLE_PARENT_NONE, 3U, 0U, LIFECYCLE_FLAG_ESSENTIAL | LIFECYCLE_FLAG_BSP_ONLY,
          "vfs", par_start_private, par_stop_private, &c_tail, tail_deps, 3U, 0U, 0U },
    };

    const LIFECYCLE_PARALLEL_EXEC exec = {
        .RunBatch = win32_run_batch_private,
        .Context = &batches,
        .MaxWorkers = 3U
    };
    LIFECYCLE_BOOT boot = {
        .Handoff = NULL,
        .Nodes = nodes,
        .Count = 6U,
        .Canary = 0x445566778899AABBULL,
        .Protect = accept_ro_private,
        .Clock = NULL,
        .ClockContext = NULL,
        .AllocPages = host_alloc_pages_private,
        .FreePages = host_free_pages_private,
        .AllocContext = &alloc,
        .Parallel = &exec
    };

    int rc = lifecycle_boot(&boot);
    check_private(batches == 1U, "one parallel wave dispatched");
    check_private(max_in_flight >= 2, "real concurrent execution observed");

    if (fail_essential) {
        check_private(rc == LIFECYCLE_ERR_START_FAILED, "concurrent essential failure rolled back");
        // root + ahci + xhci started before rollback; bsp_drv and vfs cancelled.
        check_private(stop_count == 3, "started nodes rolled back cleanly");
    } else {
        check_private(rc == LIFECYCLE_OK, "parallel wave boot ok");
        LIFECYCLE_STATS st = {0};
        check_private(lifecycle_stats(&st) == LIFECYCLE_OK && st.StartedNodes == 6U, "all 6 started");
        check_private(lifecycle_run_shutdown(NULL, NULL) == LIFECYCLE_OK, "parallel shutdown ok");
        check_private(stop_count == 6, "all 6 stopped");
    }
}

typedef struct {
    HOST_ALLOC_CTX        Alloc;
    LIFECYCLE_WORK_ITEM  *Workspace;
    uint32_t              PagesDuringBatch;
    uint32_t              ReleasedPages;
    int                   Incomplete;
} PARTIAL_BATCH;

// ====== partial_free_private ======

static void partial_free_private(void *ctx, void *ptr, uint32_t pages) {
    PARTIAL_BATCH *batch = ctx;
    if (ptr && ptr == batch->Workspace) {
        batch->ReleasedPages += pages;
        batch->Workspace = NULL;
    }
    host_free_pages_private(&batch->Alloc, ptr, pages);
}

// ====== partial_batch_private ======

static int partial_batch_private(void *ctx, LIFECYCLE_WORK_ITEM *items,
    uint32_t count, uint32_t max_workers) {
    PARTIAL_BATCH *batch = ctx;
    batch->Workspace = items;
    batch->PagesDuringBatch = batch->Alloc.ActivePages;
    check_private(count == 3U && max_workers == 2U, "two groups expected");
    for (uint32_t i = 0U; i < max_workers; ++i) {
        items[i].Result = items[i].StartFn(items[i].Context);
    }
    items[1].Result = LIFECYCLE_STEP_DEGRADED;
    return batch->Incomplete;
}

// ====== test_partial_batch ======

static void test_partial_batch(int fail_stop, int incomplete) {
    TRACE_CTX trace = {0};
    trace.StopFailId = fail_stop ? 3U : 0U;
    NODE_BINDING binds[4] = {0};
    LIFECYCLE_NODE_DESC nodes[4] = {0};
    const char *names[] = { "root", "first", "second", "third" };
    for (uint32_t i = 0U; i < 4U; ++i) {
        binds[i].Trace = &trace;
        binds[i].Id = i + 1U;
        nodes[i] = (LIFECYCLE_NODE_DESC){
            i + 1U, i ? 1U : LIFECYCLE_PARENT_NONE, i ? 2U : 1U, (uint16_t)i,
            i ? LIFECYCLE_FLAG_PARALLEL : LIFECYCLE_FLAG_ESSENTIAL,
            names[i], step_start_private, step_stop_private, &binds[i]
        };
    }
    nodes[3].Flags |= LIFECYCLE_FLAG_RECOVERABLE;
    nodes[3].MaxRetries = 1U;
    PARTIAL_BATCH batch = {0};
    batch.Incomplete = incomplete;
    const LIFECYCLE_PARALLEL_EXEC exec = { partial_batch_private, &batch, 2U };
    LIFECYCLE_BOOT boot = {
        .Nodes = nodes,
        .Count = 4U,
        .Canary = 0x445566778899AABBULL,
        .Protect = accept_ro_private,
        .AllocPages = host_alloc_pages_private,
        .FreePages = partial_free_private,
        .AllocContext = &batch,
        .Parallel = &exec
    };
    int rc = lifecycle_boot(&boot);
    int expected = fail_stop ? LIFECYCLE_ERR_STOP_FAILED : LIFECYCLE_ERR_START_FAILED;
    check_private(rc == expected, "partial dispatch must abort boot");
    check_private(!batch.Workspace &&
        batch.ReleasedPages > 0U &&
        batch.Alloc.ActivePages + batch.ReleasedPages == batch.PagesDuringBatch,
        "workspace returned after partial dispatch");
    const uint32_t log[] = { 1U, 2U, 3U, 1003U, 1002U, 1001U };
    check_private(trace.Count == 6U && !memcmp(log, trace.Log, sizeof(log)), "exact reverse cleanup");
    LIFECYCLE_STATS stats = {0};
    check_private(lifecycle_stats(&stats) == LIFECYCLE_OK &&
        stats.SkippedNodes == 1U &&
        stats.RecoveriesRun == 0U, "unstarted node never retried");
}

typedef struct {
    X86_AP_BOOT_SLOT *Slot;
    HANDLE            Claimed;
    HANDLE            Resume;
} DELAYED_AP;

// ====== delayed_ap_private ======

static DWORD WINAPI delayed_ap_private(void *ctx) {
    DELAYED_AP *ap = ctx;
    LIFECYCLE_WORK_ITEM *item = x86_boot_claim(ap->Slot);
    check_private(item != NULL, "worker owns slot");
    SetEvent(ap->Claimed);
    check_private(WaitForSingleObject(ap->Resume, 5000) == WAIT_OBJECT_0, "resume worker");
    item->Result = LIFECYCLE_STEP_OK;
    x86_boot_finish(ap->Slot);
    return 0;
}

// ====== read_batch_clock_private ======

static int read_batch_clock_private(void *ctx, uint32_t *value) {
    *value = *(uint32_t *)ctx;
    return 1;
}

// ====== test_batch_slot ======

static void test_batch_slot(void) {
    X86_AP_BOOT_SLOT slot = {0};
    LIFECYCLE_WORK_ITEM item = {0};
    check_private(x86_boot_publish(&slot, &item), "publish pending work");
    check_private(x86_boot_reclaim(&slot, 1), "withdraw unclaimed item");
    check_private(!x86_boot_claim(&slot), "late delivery after cancellation");
    check_private(x86_boot_publish(&slot, &item), "publish again");
    DELAYED_AP ap = { &slot, CreateEvent(NULL, TRUE, FALSE, NULL), CreateEvent(NULL, TRUE, FALSE, NULL) };
    HANDLE worker = CreateThread(NULL, 0, delayed_ap_private, &ap, 0, NULL);
    check_private(worker && WaitForSingleObject(ap.Claimed, 5000) == WAIT_OBJECT_0, "wait for claim");
    uint32_t now = 0x00ffff00U;
    KERNEL_LOCK_WAIT source = { { read_batch_clock_private, &now, 0x00ffffffU, KERNEL_PM_TIMER_HZ }, 0U, 3U };
    X86_BOOT_WAIT wait = {0};
    check_private(x86_boot_wait_begin(&wait, &source), "clock starts");
    for (uint32_t second = 1U; second <= 10U; ++second) {
        now = (now + KERNEL_PM_TIMER_HZ) & source.Clock.Mask;
        check_private(x86_boot_wait_expired(&wait) == (second == 10U), "deadline across counter wraps");
    }
    check_private(!x86_boot_reclaim(&slot, 1), "cannot cancel running worker");
    check_private(!x86_boot_publish(&slot, &item), "no reuse before completion");
    check_private(!x86_boot_claim(&slot), "no duplicate execution");
    SetEvent(ap.Resume);
    check_private(WaitForSingleObject(worker, 5000) == WAIT_OBJECT_0, "worker terminated");
    check_private(x86_boot_reclaim(&slot, 1) && item.Result == LIFECYCLE_STEP_OK, "late result preserved");
    check_private(!x86_boot_reclaim(&slot, 1), "no double reclaim");
    CloseHandle(worker);
    CloseHandle(ap.Resume);
    CloseHandle(ap.Claimed);
    check_private(x86_boot_wait_begin(&wait, &source), "restart timer");
    check_private(!x86_boot_wait_expired(&wait) &&
        !x86_boot_wait_expired(&wait) &&
        x86_boot_wait_expired(&wait), "stalled clock bounded");
}

// ====== test_deferred ======

static void test_deferred(int parallel) {
    TRACE_CTX trace = {0};
    NODE_BINDING b[5] = {
        { 1, 0, &trace },
        { 2, 0, &trace },
        { 3, 0, &trace },
        { 4, 0, &trace },
        { 5, 0, &trace },
    };
    volatile LONG in_flight = 0;
    volatile LONG max_in_flight = 0;
    volatile LONG stop_count = 0;
    DWORD main_tid = GetCurrentThreadId();
    uint32_t batches = 0U;
    PAR_NODE_CTX pc[5] = {
        { &in_flight, &max_in_flight, &stop_count, main_tid, 1, 0 },
        { &in_flight, &max_in_flight, &stop_count, main_tid, 0, 0 },
        { &in_flight, &max_in_flight, &stop_count, main_tid, 0, 0 },
        { &in_flight, &max_in_flight, &stop_count, main_tid, 1, 0 },
        { &in_flight, &max_in_flight, &stop_count, main_tid, 1, 0 },
    };
    LIFECYCLE_BOOT_HANDOFF handoff;
    lifecycle_handoff_init(&handoff, LIFECYCLE_PROFILE_FAST, 4U, 10U);
    check_private(lifecycle_init(&handoff) == LIFECYCLE_OK, "deferred init");
    LIFECYCLE_STEP_FN sfn = parallel ? par_start_private : step_start_private;
    LIFECYCLE_STEP_FN efn = parallel ? par_stop_private : step_stop_private;
    LIFECYCLE_NODE_DESC nodes[5] = {
        { 1, LIFECYCLE_PARENT_NONE, 1, 0, LIFECYCLE_FLAG_ESSENTIAL | LIFECYCLE_FLAG_DEFER_OK, "core", sfn, efn, parallel ? (void *)&pc[0] : (void *)&b[0] },
        { 2, 1, 2, 0, LIFECYCLE_FLAG_PARALLEL | LIFECYCLE_FLAG_DEFER_OK, "net", sfn, efn, parallel ? (void *)&pc[1] : (void *)&b[1] },
        { 3, 1, 2, 1, LIFECYCLE_FLAG_PARALLEL | LIFECYCLE_FLAG_DEFER_OK, "diag", sfn, efn, parallel ? (void *)&pc[2] : (void *)&b[2] },
        { 4, 2, 3, 0, LIFECYCLE_FLAG_BSP_ONLY, "net_child", sfn, efn, parallel ? (void *)&pc[3] : (void *)&b[3] },
        { 5, 1, 2, 0, LIFECYCLE_FLAG_BSP_ONLY, "shell", sfn, efn, parallel ? (void *)&pc[4] : (void *)&b[4] },
    };
    for (uint32_t i = 0U; i < 5U; ++i) {
        check_private(lifecycle_register(&nodes[i]) == LIFECYCLE_OK, "deferred register");
    }
    check_private(lifecycle_seal() == LIFECYCLE_OK, "deferred seal");
    check_private(lifecycle_run_deferred(fake_clock_private, &trace) == LIFECYCLE_ERR_INVALID, "deferred before startup rejected");

    const LIFECYCLE_PARALLEL_EXEC exec = { win32_run_batch_private, &batches, 2U };
    if (parallel) {
        check_private(lifecycle_run_startup_parallel(&exec, fake_clock_private, &trace) == LIFECYCLE_OK, "deferred parallel startup");
    }
    else {
        check_private(lifecycle_run_startup(fake_clock_private, &trace) == LIFECYCLE_OK, "deferred seq startup");
    }
    LIFECYCLE_STATS st = {0};
    check_private(lifecycle_stats(&st) == LIFECYCLE_OK && st.StartedNodes == 2U && st.DeferredNodes == 3U, "essential not deferred, 3 deferred");
    if (!parallel) {
        check_private(trace.Count == 2U && trace.Log[0] == 1U && trace.Log[1] == 5U, "only core and shell started");
    }

    if (parallel) {
        check_private(lifecycle_run_deferred_parallel(&exec, fake_clock_private, &trace) == LIFECYCLE_OK, "run deferred parallel");
        check_private(batches == 1U && max_in_flight >= 2, "deferred wave ran in parallel");
    }
    else {
        check_private(lifecycle_run_deferred(fake_clock_private, &trace) == LIFECYCLE_OK, "run deferred seq");
        check_private(trace.Count == 5U && trace.Log[2] == 2U && trace.Log[3] == 4U && trace.Log[4] == 3U, "child started after deferred parent");
    }
    check_private(lifecycle_stats(&st) == LIFECYCLE_OK && st.StartedNodes == 5U && st.DeferredNodes == 0U, "all deferred started");
    check_private(lifecycle_run_deferred(fake_clock_private, &trace) == LIFECYCLE_OK, "deferred idempotent");

    check_private(lifecycle_run_shutdown(fake_clock_private, &trace) == LIFECYCLE_OK, "deferred shutdown");
    if (parallel) {
        check_private(stop_count == 5, "all 5 nodes stopped");
    }
    else {
        check_private(trace.Count == 10U && trace.Log[5] == 1003U && trace.Log[6] == 1004U &&
                      trace.Log[7] == 1002U && trace.Log[8] == 1005U && trace.Log[9] == 1001U,
                      "reverse shutdown includes deferred");
    }
    check_private(lifecycle_run_deferred(fake_clock_private, &trace) == LIFECYCLE_ERR_INVALID, "deferred after shutdown rejected");
}

// ====== main ======

int main(int argc, char **argv) {
    if (argc == 2) {
        if (!strcmp(argv[1], "deferred") || !strcmp(argv[1], "deferred_parallel")) {
            test_deferred(!strcmp(argv[1], "deferred_parallel"));
            return 0;
        }
        if (!strcmp(argv[1], "batch_slot")) {
            test_batch_slot();
            return 0;
        }
        if (!strcmp(argv[1], "batch_partial") ||
            !strcmp(argv[1], "batch_stop_failure") ||
            !strcmp(argv[1], "batch_incomplete")
        ) {
            test_partial_batch(!strcmp(argv[1], "batch_stop_failure"), !strcmp(argv[1], "batch_incomplete"));
            return 0;
        }
        if (!strcmp(argv[1], "parallel")) {
            test_parallel_waves(0);
            return 0;
        }
        if (!strcmp(argv[1], "parallel_rollback")) {
            test_parallel_waves(1);
            return 0;
        }
        if (!strcmp(argv[1], "degraded")) {
            test_degraded_and_any_of_rollback();
            return 0;
        }
        if (!strcmp(argv[1], "recovery")) {
            test_recovery_policy();
            return 0;
        }
        if (!strcmp(argv[1], "dag")) {
            test_dag_and_any_of();
            return 0;
        }
        if (!strcmp(argv[1], "oom")) {
            test_oom_handling();
            return 0;
        }
        if (!strcmp(argv[1], "dynamic")) {
            test_dynamic_over_32();
            return 0;
        }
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
