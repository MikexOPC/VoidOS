#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kernel/mm/heap/heap.h"
#include "kernel/process/vma.h"

#define TEST_HEAP_PAGES 512U

// ====== test_wx_and_flags_rejected ======

static void test_wx_and_flags_rejected(KERNEL_HEAP *heap) {
    KERNEL_VMA_TABLE table;
    kernel_vma_init(&table);

    assert(kernel_vma_prot_valid(KERNEL_VMA_PROT_NONE) == 1);
    assert(kernel_vma_prot_valid(KERNEL_VMA_PROT_READ) == 1);
    assert(kernel_vma_prot_valid(KERNEL_VMA_PROT_READ | KERNEL_VMA_PROT_WRITE) == 1);
    assert(kernel_vma_prot_valid(KERNEL_VMA_PROT_READ | KERNEL_VMA_PROT_EXEC) == 1);
    assert(kernel_vma_prot_valid(KERNEL_VMA_PROT_WRITE | KERNEL_VMA_PROT_EXEC) == 0);
    assert(kernel_vma_prot_valid(KERNEL_VMA_PROT_READ | KERNEL_VMA_PROT_WRITE | KERNEL_VMA_PROT_EXEC) == 0);
    assert(kernel_vma_prot_valid(8U) == 0);

    uint64_t addr = 0ULL;
    uint32_t idx = 0U;
    uint32_t anon = KERNEL_VMA_MAP_PRIVATE | KERNEL_VMA_MAP_ANONYMOUS;

    // W^X must fail closed.
    assert(kernel_vma_reserve(&table, heap, 0ULL, 4096ULL,
        KERNEL_VMA_PROT_READ | KERNEL_VMA_PROT_WRITE | KERNEL_VMA_PROT_EXEC, anon, &addr, &idx) == 0);
    // Missing MAP_ANONYMOUS or MAP_PRIVATE must fail.
    assert(kernel_vma_reserve(&table, heap, 0ULL, 4096ULL,
        KERNEL_VMA_PROT_READ | KERNEL_VMA_PROT_WRITE, KERNEL_VMA_MAP_PRIVATE, &addr, &idx) == 0);
    assert(kernel_vma_reserve(&table, heap, 0ULL, 4096ULL,
        KERNEL_VMA_PROT_READ | KERNEL_VMA_PROT_WRITE, KERNEL_VMA_MAP_ANONYMOUS, &addr, &idx) == 0);
    // Zero / overflow / over-max lengths must fail.
    assert(kernel_vma_reserve(&table, heap, 0ULL, 0ULL,
        KERNEL_VMA_PROT_READ | KERNEL_VMA_PROT_WRITE, anon, &addr, &idx) == 0);
    assert(kernel_vma_reserve(&table, heap, 0ULL, UINT64_MAX,
        KERNEL_VMA_PROT_READ | KERNEL_VMA_PROT_WRITE, anon, &addr, &idx) == 0);
    assert(kernel_vma_reserve(&table, heap, 0ULL, ((uint64_t)KERNEL_VMA_MAX_PAGES + 1ULL) * 4096ULL,
        KERNEL_VMA_PROT_READ | KERNEL_VMA_PROT_WRITE, anon, &addr, &idx) == 0);

    assert(table.Count == 0U);
    assert(table.TotalPages == 0U);
    kernel_vma_destroy(&table, heap);
}

// ====== test_dynamic_growth_mprotect_and_reuse ======

static void test_dynamic_growth_mprotect_and_reuse(KERNEL_HEAP *heap) {
    KERNEL_VMA_TABLE table;
    kernel_vma_init(&table);
    uint32_t anon = KERNEL_VMA_MAP_PRIVATE | KERNEL_VMA_MAP_ANONYMOUS;
    uint32_t rw = KERNEL_VMA_PROT_READ | KERNEL_VMA_PROT_WRITE;

    uint64_t addrs[40];
    for (uint32_t i = 0U; i < 40U; ++i) {
        uint32_t idx = 0U;
        assert(kernel_vma_reserve(&table, heap, 0ULL, 4096ULL * 2ULL, rw, anon, &addrs[i], &idx) == 1);
        assert(addrs[i] >= KERNEL_VMA_BASE && addrs[i] + 8192ULL <= KERNEL_VMA_LIMIT);
        assert((addrs[i] & 4095ULL) == 0ULL);
    }
    assert(table.Count == 40U);
    assert(table.Capacity >= 40U);
    assert(table.TotalPages == 80U);

    // mprotect transitions: RW -> RO -> NONE -> RX, and reject RWX.
    uint32_t midx = 0U;
    assert(kernel_vma_set_prot(&table, addrs[5], 8192ULL, KERNEL_VMA_PROT_READ, &midx) == 1);
    assert(table.Regions[midx].Prot == KERNEL_VMA_PROT_READ);
    assert(kernel_vma_set_prot(&table, addrs[5], 8192ULL, KERNEL_VMA_PROT_NONE, &midx) == 1);
    assert(table.Regions[midx].Prot == KERNEL_VMA_PROT_NONE);
    assert(kernel_vma_set_prot(&table, addrs[5], 8192ULL, KERNEL_VMA_PROT_READ | KERNEL_VMA_PROT_EXEC, &midx) == 1);
    assert(table.Regions[midx].Prot == (KERNEL_VMA_PROT_READ | KERNEL_VMA_PROT_EXEC));
    assert(kernel_vma_set_prot(&table, addrs[5], 8192ULL, KERNEL_VMA_PROT_WRITE | KERNEL_VMA_PROT_EXEC, &midx) == 0);
    assert(table.Regions[midx].Prot == (KERNEL_VMA_PROT_READ | KERNEL_VMA_PROT_EXEC));

    // MAP_FIXED collision must fail; after munmap, MAP_FIXED at that address succeeds.
    uint64_t fixed = 0ULL;
    uint32_t fidx = 0U;
    assert(kernel_vma_reserve(&table, heap, addrs[10], 8192ULL, rw, anon | KERNEL_VMA_MAP_FIXED, &fixed, &fidx) == 0);
    assert(kernel_vma_find_exact(&table, addrs[10], 8192ULL, &fidx) == 1);
    KERNEL_VMA_REGION removed = {0};
    assert(kernel_vma_remove(&table, fidx, &removed) == 1);
    assert(removed.Start == addrs[10]);
    assert(table.TotalPages == 78U);

    assert(kernel_vma_reserve(&table, heap, addrs[10], 8192ULL, rw, anon | KERNEL_VMA_MAP_FIXED, &fixed, &fidx) == 1);
    assert(fixed == addrs[10]);
    assert(table.TotalPages == 80U);

    // MAP_FIXED outside window or unaligned must fail.
    assert(kernel_vma_reserve(&table, heap, 0x400000ULL, 4096ULL, rw, anon | KERNEL_VMA_MAP_FIXED, &fixed, &fidx) == 0);
    assert(kernel_vma_reserve(&table, heap, KERNEL_VMA_BASE + 123ULL, 4096ULL, rw, anon | KERNEL_VMA_MAP_FIXED, &fixed, &fidx) == 0);

    kernel_vma_destroy(&table, heap);
}

// ====== test_quota_limit ======

static void test_quota_limit(KERNEL_HEAP *heap) {
    KERNEL_VMA_TABLE table;
    kernel_vma_init(&table);
    uint32_t anon = KERNEL_VMA_MAP_PRIVATE | KERNEL_VMA_MAP_ANONYMOUS;
    uint32_t rw = KERNEL_VMA_PROT_READ | KERNEL_VMA_PROT_WRITE;

    uint64_t a1 = 0ULL;
    uint64_t a2 = 0ULL;
    uint32_t idx = 0U;
    assert(kernel_vma_reserve(&table, heap, 0ULL, (uint64_t)KERNEL_VMA_MAX_PAGES * 4096ULL, rw, anon, &a1, &idx) == 1);
    assert(table.TotalPages == KERNEL_VMA_MAX_PAGES);
    // Next page exceeds quota -> rejected.
    assert(kernel_vma_reserve(&table, heap, 0ULL, 4096ULL, rw, anon, &a2, &idx) == 0);
    // Remove frees quota.
    assert(kernel_vma_find_exact(&table, a1, (uint64_t)KERNEL_VMA_MAX_PAGES * 4096ULL, &idx) == 1);
    assert(kernel_vma_remove(&table, idx, NULL) == 1);
    assert(table.TotalPages == 0U);
    assert(kernel_vma_reserve(&table, heap, 0ULL, 4096ULL, rw, anon, &a2, &idx) == 1);

    kernel_vma_destroy(&table, heap);
}

// ====== main ======

int main(void) {
    size_t backing_bytes = (size_t)TEST_HEAP_PAGES * 4096U;
    void *backing = _aligned_malloc(backing_bytes, 4096U);
    assert(backing != NULL);
    memset(backing, 0, backing_bytes);

    KERNEL_HEAP *heap = (KERNEL_HEAP *)calloc(1U, sizeof(KERNEL_HEAP));
    assert(heap != NULL);
    assert(kernel_heap_init(heap, backing, TEST_HEAP_PAGES) == 1);

    test_wx_and_flags_rejected(heap);
    test_dynamic_growth_mprotect_and_reuse(heap);
    test_quota_limit(heap);

    KERNEL_HEAP_STATS stats = kernel_heap_stats(heap);
    assert(stats.Objects == 0ULL);
    assert(stats.RunPages == 0ULL);
    assert(stats.Rejected == 0ULL);

    free(heap);
    _aligned_free(backing);
    printf("PASS: process_vma_host (W^X, quota, dynamic growth, mprotect, MAP_FIXED, munmap, zero leaks)\n");
    return 0;
}
