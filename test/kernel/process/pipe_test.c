#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kernel/mm/heap/heap.h"
#include "kernel/process/pipe.h"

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

    KERNEL_PIPE_TABLE table;
    assert(kernel_pipe_init(&table, heap) == 1);

    // 1. Reject invalid arguments and cross-PID access.
    uint32_t rfd = 0U;
    uint32_t wfd = 0U;
    assert(kernel_pipe_create(&table, 0ULL, &rfd, &wfd) == KERNEL_PIPE_ERR_INVALID);
    assert(kernel_pipe_create(&table, 10ULL, &rfd, &wfd) == KERNEL_PIPE_OK);
    assert(kernel_pipe_is_fd(rfd) == 1);
    assert(kernel_pipe_is_fd(wfd) == 1);
    assert(kernel_pipe_is_fd(0U) == 0);
    assert(kernel_pipe_is_fd(3U) == 0);

    uint8_t tmp[32] = {0};
    uint32_t n = 0U;
    assert(kernel_pipe_read(&table, 99ULL, rfd, tmp, sizeof(tmp), &n) == KERNEL_PIPE_ERR_INVALID);
    assert(kernel_pipe_write(&table, 99ULL, wfd, (const uint8_t *)"x", 1U, &n) == KERNEL_PIPE_ERR_INVALID);
    assert(kernel_pipe_poll(&table, 99ULL, rfd, KERNEL_POLLIN) == KERNEL_POLLNVAL);

    // 2. Empty pipe: EAGAIN on read, POLLOUT on write, 0 on read poll.
    assert(kernel_pipe_read(&table, 10ULL, rfd, tmp, sizeof(tmp), &n) == KERNEL_PIPE_ERR_AGAIN);
    assert(kernel_pipe_poll(&table, 10ULL, rfd, KERNEL_POLLIN) == 0);
    assert(kernel_pipe_poll(&table, 10ULL, wfd, KERNEL_POLLOUT) == KERNEL_POLLOUT);

    // 3. Write/read + ring buffer wraparound beyond 4096 bytes.
    uint8_t block[1024];
    uint8_t out[1024];
    for (int round = 0; round < 10; ++round) {
        memset(block, (int)(0x30 + round), sizeof(block));
        assert(kernel_pipe_write(&table, 10ULL, wfd, block, sizeof(block), &n) == KERNEL_PIPE_OK);
        assert(n == sizeof(block));
        assert(kernel_pipe_poll(&table, 10ULL, rfd, KERNEL_POLLIN) == KERNEL_POLLIN);
        assert(kernel_pipe_read(&table, 10ULL, rfd, out, sizeof(out), &n) == KERNEL_PIPE_OK);
        assert(n == sizeof(out));
        assert(memcmp(block, out, sizeof(block)) == 0);
    }

    // 4. Fill pipe completely -> EAGAIN on write and POLLOUT == 0.
    for (int i = 0; i < 4; ++i) {
        assert(kernel_pipe_write(&table, 10ULL, wfd, block, sizeof(block), &n) == KERNEL_PIPE_OK);
        assert(n == sizeof(block));
    }
    assert(kernel_pipe_write(&table, 10ULL, wfd, block, 1U, &n) == KERNEL_PIPE_ERR_AGAIN);
    assert(kernel_pipe_poll(&table, 10ULL, wfd, KERNEL_POLLOUT) == 0);
    for (int i = 0; i < 4; ++i) {
        assert(kernel_pipe_read(&table, 10ULL, rfd, out, sizeof(out), &n) == KERNEL_PIPE_OK);
        assert(n == sizeof(out));
    }

    // 5. Close write end -> POLLHUP + EOF (0 bytes).
    assert(kernel_pipe_close(&table, 10ULL, wfd) == KERNEL_PIPE_OK);
    assert(kernel_pipe_poll(&table, 10ULL, rfd, KERNEL_POLLIN) == KERNEL_POLLHUP);
    assert(kernel_pipe_read(&table, 10ULL, rfd, tmp, sizeof(tmp), &n) == KERNEL_PIPE_OK);
    assert(n == 0U);
    assert(kernel_pipe_close(&table, 10ULL, rfd) == KERNEL_PIPE_OK);
    assert(table.ActiveCount == 0U);

    // 6. Close read end -> EPIPE (KERNEL_PIPE_ERR_BROKEN) + POLLERR on write end.
    assert(kernel_pipe_create(&table, 10ULL, &rfd, &wfd) == KERNEL_PIPE_OK);
    assert(kernel_pipe_close(&table, 10ULL, rfd) == KERNEL_PIPE_OK);
    assert(kernel_pipe_poll(&table, 10ULL, wfd, KERNEL_POLLOUT) == KERNEL_POLLERR);
    assert(kernel_pipe_write(&table, 10ULL, wfd, block, 4U, &n) == KERNEL_PIPE_ERR_BROKEN);
    assert(kernel_pipe_close(&table, 10ULL, wfd) == KERNEL_PIPE_OK);
    assert(table.ActiveCount == 0U);

    // 7. Dynamic growth past 16 slots + close_owned cleanup.
    for (int i = 0; i < 24; ++i) {
        assert(kernel_pipe_create(&table, 20ULL, &rfd, &wfd) == KERNEL_PIPE_OK);
    }
    assert(table.ActiveCount == 24U);
    assert(table.Capacity >= 24U);
    kernel_pipe_close_owned(&table, 20ULL);
    assert(table.ActiveCount == 0U);

    kernel_pipe_destroy(&table);
    free(heap);
    _aligned_free(backing);
    puts("PROCESS_PIPE_HOST_OK");
    return 0;
}
