#ifndef OS_KERNEL_PROCESS_FUTEX_H
#define OS_KERNEL_PROCESS_FUTEX_H

#include <stdint.h>
#include "kernel/mm/heap/heap.h"
#include "kernel/sync/lock.h"

// ====== futex_contract ======

// Lock order: process table (150) -> futex (155) -> heap (200).
#define KERNEL_FUTEX_LOCK_RANK      155U
#define KERNEL_FUTEX_INIT_CAPACITY  16U
#define KERNEL_FUTEX_MAX_WAITERS    1024U

typedef struct {
    uint64_t  Pid;
    uint64_t  SpaceId;
    uint64_t  UAddr;
    uint64_t  DeadlineMs;
    uint32_t  Active;
    uint32_t  Woken;
} KERNEL_FUTEX_WAITER;

typedef struct {
    KERNEL_HEAP          *Heap;
    KERNEL_FUTEX_WAITER  *Waiters;
    uint32_t              Capacity;
    uint32_t              ActiveCount;
    uint32_t              Ready;
    uint32_t              Reserved;
    KERNEL_LOCK           Gate;
} KERNEL_FUTEX_TABLE;

int kernel_futex_init(KERNEL_FUTEX_TABLE *table, KERNEL_HEAP *heap);
void kernel_futex_destroy(KERNEL_FUTEX_TABLE *table);
int kernel_futex_wait_enqueue(
    KERNEL_FUTEX_TABLE *table,
    uint64_t pid,
    uint64_t space_id,
    uint64_t uaddr,
    uint64_t deadline_ms
);
uint32_t kernel_futex_wake(
    KERNEL_FUTEX_TABLE *table,
    uint64_t space_id,
    uint64_t uaddr,
    uint32_t max_wake
);
int kernel_futex_poll_ready(
    KERNEL_FUTEX_TABLE *table,
    uint64_t pid,
    uint64_t now_ms,
    int *timed_out_out
);
void kernel_futex_cancel_pid(KERNEL_FUTEX_TABLE *table, uint64_t pid);

#endif
