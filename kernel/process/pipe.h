#ifndef OS_KERNEL_PROCESS_PIPE_H
#define OS_KERNEL_PROCESS_PIPE_H

#include <stdint.h>
#include "kernel/mm/heap/heap.h"
#include "kernel/sync/lock.h"

// ====== pipe_contract ======

// Lock order: process table (150) -> futex (155) -> pipe (156) -> heap (200).
#define KERNEL_PIPE_LOCK_RANK       156U
#define KERNEL_PIPE_FD_BASE         0x4000U
#define KERNEL_PIPE_INIT_CAPACITY   16U
#define KERNEL_PIPE_MAX_SLOTS       256U
#define KERNEL_PIPE_BUF_SIZE        4096U

#define KERNEL_PIPE_OK              0
#define KERNEL_PIPE_ERR_INVALID     (-1)
#define KERNEL_PIPE_ERR_NOMEM       (-2)
#define KERNEL_PIPE_ERR_AGAIN       (-3)
#define KERNEL_PIPE_ERR_BROKEN      (-4)

#define KERNEL_POLLIN               0x0001
#define KERNEL_POLLOUT              0x0004
#define KERNEL_POLLERR              0x0008
#define KERNEL_POLLHUP              0x0010
#define KERNEL_POLLNVAL             0x0020

typedef struct {
    uint64_t  OwnerPid;
    uint8_t  *Buffer;
    uint32_t  Head;
    uint32_t  Tail;
    uint32_t  Count;
    uint8_t   InUse;
    uint8_t   ReadOpen;
    uint8_t   WriteOpen;
    uint8_t   Reserved;
} KERNEL_PIPE_SLOT;

typedef struct {
    KERNEL_HEAP       *Heap;
    KERNEL_PIPE_SLOT  *Slots;
    uint32_t           Capacity;
    uint32_t           ActiveCount;
    uint32_t           Ready;
    uint32_t           Reserved;
    uint64_t           Generation;
    KERNEL_LOCK        Gate;
} KERNEL_PIPE_TABLE;

int kernel_pipe_init(KERNEL_PIPE_TABLE *table, KERNEL_HEAP *heap);
void kernel_pipe_destroy(KERNEL_PIPE_TABLE *table);
int kernel_pipe_is_fd(uint32_t fd);
int kernel_pipe_create(
    KERNEL_PIPE_TABLE *table,
    uint64_t owner_pid,
    uint32_t *read_fd_out,
    uint32_t *write_fd_out
);
int kernel_pipe_read(
    KERNEL_PIPE_TABLE *table,
    uint64_t owner_pid,
    uint32_t fd,
    uint8_t *buf,
    uint32_t len,
    uint32_t *bytes_read_out
);
int kernel_pipe_write(
    KERNEL_PIPE_TABLE *table,
    uint64_t owner_pid,
    uint32_t fd,
    const uint8_t *buf,
    uint32_t len,
    uint32_t *bytes_written_out
);
int kernel_pipe_close(
    KERNEL_PIPE_TABLE *table,
    uint64_t owner_pid,
    uint32_t fd
);
int16_t kernel_pipe_poll(
    KERNEL_PIPE_TABLE *table,
    uint64_t owner_pid,
    uint32_t fd,
    int16_t events
);
void kernel_pipe_close_owned(KERNEL_PIPE_TABLE *table, uint64_t owner_pid);
uint64_t kernel_pipe_generation(const KERNEL_PIPE_TABLE *table);

#endif
