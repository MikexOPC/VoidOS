#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kernel/mm/heap/heap.h"
#include "kernel/process/futex.h"

#define TEST_HEAP_PAGES 512U

// ====== main ======

int main(void) {
    size_t backing_bytes = (size_t)TEST_HEAP_PAGES * 4096U;
    void *backing = _aligned_malloc(backing_bytes, 4096U);
    assert(backing != NULL);
    memset(backing, 0, backing_bytes);

    KERNEL_HEAP *heap = (KERNEL_HEAP *)calloc(1U, sizeof(KERNEL_HEAP));
    assert(heap != NULL);
    assert(kernel_heap_init(heap, backing, TEST_HEAP_PAGES) == 1);

    KERNEL_FUTEX_TABLE table;
    assert(kernel_futex_init(&table, heap) == 1);

    // 1. Reject invalid alignment / zero PID / zero SpaceId.
    assert(kernel_futex_wait_enqueue(&table, 0ULL, 0x1000ULL, 0x40000000ULL, 0ULL) == 0);
    assert(kernel_futex_wait_enqueue(&table, 1ULL, 0ULL, 0x40000000ULL, 0ULL) == 0);
    assert(kernel_futex_wait_enqueue(&table, 1ULL, 0x1000ULL, 0x40000001ULL, 0ULL) == 0);

    // 2. Dynamic growth past initial capacity (24 waiters) + space isolation.
    for (uint64_t pid = 1ULL; pid <= 24ULL; ++pid) {
        assert(kernel_futex_wait_enqueue(&table, pid, 0x1000ULL, 0x40000000ULL, 0ULL) == 1);
    }
    assert(table.ActiveCount == 24U);
    assert(table.Capacity >= 24U);

    // Different SpaceId with same uaddr must wake 0.
    assert(kernel_futex_wake(&table, 0x2000ULL, 0x40000000ULL, 100U) == 0U);

    // Wake 1 waiter.
    assert(kernel_futex_wake(&table, 0x1000ULL, 0x40000000ULL, 1U) == 1U);
    int timed_out = 0;
    assert(kernel_futex_poll_ready(&table, 1ULL, 100ULL, &timed_out) == 1);
    assert(timed_out == 0);
    assert(kernel_futex_poll_ready(&table, 2ULL, 100ULL, &timed_out) == 0);

    // Wake remaining 23.
    assert(kernel_futex_wake(&table, 0x1000ULL, 0x40000000ULL, 100U) == 23U);
    for (uint64_t pid = 2ULL; pid <= 24ULL; ++pid) {
        assert(kernel_futex_poll_ready(&table, pid, 100ULL, &timed_out) == 1);
        assert(timed_out == 0);
    }
    assert(table.ActiveCount == 0U);

    // 3. Timeout expiry and cancel_pid.
    assert(kernel_futex_wait_enqueue(&table, 50ULL, 0x1000ULL, 0x40000004ULL, 500ULL) == 1);
    assert(kernel_futex_poll_ready(&table, 50ULL, 499ULL, &timed_out) == 0);
    assert(kernel_futex_poll_ready(&table, 50ULL, 500ULL, &timed_out) == 1);
    assert(timed_out == 1);

    assert(kernel_futex_wait_enqueue(&table, 51ULL, 0x1000ULL, 0x40000008ULL, 0ULL) == 1);
    kernel_futex_cancel_pid(&table, 51ULL);
    assert(table.ActiveCount == 0U);

    kernel_futex_destroy(&table);
    KERNEL_HEAP_STATS stats = kernel_heap_stats(heap);
    assert(stats.Objects == 0ULL);
    assert(stats.RunPages == 0ULL);
    assert(stats.Rejected == 0ULL);

    free(heap);
    _aligned_free(backing);
    printf("PASS: process_futex_host (validation, growth, space isolation, wake-1/all, timeout, cancel, zero leaks)\n");
    return 0;
}
