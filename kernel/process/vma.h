#ifndef OS_KERNEL_PROCESS_VMA_H
#define OS_KERNEL_PROCESS_VMA_H

#include <stdint.h>
#include "kernel/mm/heap/heap.h"

// ====== vma_contract ======

// Dedicated 1 GiB anonymous mmap window (PDPT[1]: 0x40000000..0x80000000).
#define KERNEL_VMA_BASE           0x40000000ULL
#define KERNEL_VMA_LIMIT          0x80000000ULL
#define KERNEL_VMA_PAGE_BYTES     4096ULL

// Generous per-process ceilings to prevent single-process OOM DoS.
#define KERNEL_VMA_INIT_CAPACITY  8U
#define KERNEL_VMA_MAX_REGIONS    1024U
#define KERNEL_VMA_MAX_PAGES      4096U

#define KERNEL_VMA_PROT_NONE      0U
#define KERNEL_VMA_PROT_READ      1U
#define KERNEL_VMA_PROT_WRITE     2U
#define KERNEL_VMA_PROT_EXEC      4U
#define KERNEL_VMA_PROT_MASK      7U

#define KERNEL_VMA_MAP_PRIVATE    0x02U
#define KERNEL_VMA_MAP_FIXED      0x10U
#define KERNEL_VMA_MAP_ANONYMOUS  0x20U

typedef struct {
    uint64_t  Start;
    uint64_t  Pages;
    uint64_t  BackingId;
    uint64_t  BackingBase;
    uint64_t  BackingOwner;
    uint32_t  Prot;
    uint32_t  Flags;
} KERNEL_VMA_REGION;

typedef struct {
    KERNEL_VMA_REGION  *Regions;
    uint32_t            Count;
    uint32_t            Capacity;
    uint32_t            TotalPages;
    uint64_t            NextHint;
} KERNEL_VMA_TABLE;

void kernel_vma_init(KERNEL_VMA_TABLE *table);
void kernel_vma_destroy(KERNEL_VMA_TABLE *table, KERNEL_HEAP *heap);
int kernel_vma_prot_valid(uint32_t prot);
int kernel_vma_reserve(
    KERNEL_VMA_TABLE *table,
    KERNEL_HEAP *heap,
    uint64_t hint,
    uint64_t length,
    uint32_t prot,
    uint32_t flags,
    uint64_t *addr_out,
    uint32_t *index_out
);
int kernel_vma_find_exact(
    const KERNEL_VMA_TABLE *table,
    uint64_t addr,
    uint64_t length,
    uint32_t *index_out
);
int kernel_vma_set_prot(
    KERNEL_VMA_TABLE *table,
    uint64_t addr,
    uint64_t length,
    uint32_t prot,
    uint32_t *index_out
);
int kernel_vma_remove(
    KERNEL_VMA_TABLE *table,
    uint32_t index,
    KERNEL_VMA_REGION *removed_out
);

#endif
