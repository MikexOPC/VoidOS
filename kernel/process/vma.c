#include "vma.h"
#include "lib/memory/address_ranges.h"
#include "lib/memory/copy.h"

// ====== vma_pages_from_length_private ======

static int vma_pages_from_length_private(uint64_t length, uint64_t *pages_out) {
    if (length == 0ULL
        || !pages_out
    ) {
        return 0;
    }
    if (length > UINT64_MAX - (KERNEL_VMA_PAGE_BYTES - 1ULL)) {
        return 0;
    }
    uint64_t pages = (length + (KERNEL_VMA_PAGE_BYTES - 1ULL)) / KERNEL_VMA_PAGE_BYTES;
    if (pages == 0ULL
        || pages > (uint64_t)KERNEL_VMA_MAX_PAGES
    ) {
        return 0;
    }
    *pages_out = pages;
    return 1;
}

// ====== vma_overlaps_any_private ======

static int vma_overlaps_any_private(const KERNEL_VMA_TABLE *table, uint64_t start, uint64_t bytes) {
    for (uint32_t i = 0U; i < table->Count; ++i) {
        const KERNEL_VMA_REGION *r = &table->Regions[i];
        uint64_t rbytes = r->Pages * KERNEL_VMA_PAGE_BYTES;
        if (os_address_ranges_overlap(start, bytes, r->Start, rbytes)) {
            return 1;
        }
    }
    return 0;
}

// ====== vma_grow_private ======

static int vma_grow_private(KERNEL_VMA_TABLE *table, KERNEL_HEAP *heap) {
    if (table->Count < table->Capacity) {
        return 1;
    }
    if (!heap
        || table->Capacity >= KERNEL_VMA_MAX_REGIONS
    ) {
        return 0;
    }
    uint32_t next_cap = table->Capacity ? (table->Capacity * 2U) : KERNEL_VMA_INIT_CAPACITY;
    if (next_cap > KERNEL_VMA_MAX_REGIONS) {
        next_cap = KERNEL_VMA_MAX_REGIONS;
    }
    uint64_t bytes = (uint64_t)next_cap * (uint64_t)sizeof(KERNEL_VMA_REGION);
    KERNEL_VMA_REGION *fresh = (KERNEL_VMA_REGION *)kernel_heap_alloc(heap, bytes, 8ULL);
    if (!fresh) {
        return 0;
    }
    os_mem_zero(fresh, (size_t)bytes);
    if (table->Regions) {
        os_mem_copy(fresh, table->Regions, (size_t)table->Count * sizeof(KERNEL_VMA_REGION));
        (void)kernel_heap_free(heap, table->Regions);
    }
    table->Regions = fresh;
    table->Capacity = next_cap;
    return 1;
}

// ====== vma_find_free_range_private ======

static int vma_find_free_range_private(const KERNEL_VMA_TABLE *table, uint64_t start_hint, uint64_t bytes, uint64_t *addr_out) {
    uint64_t candidate = start_hint;
    if (candidate < KERNEL_VMA_BASE
        || candidate >= KERNEL_VMA_LIMIT
        || (candidate & (KERNEL_VMA_PAGE_BYTES - 1ULL)) != 0ULL
    ) {
        candidate = KERNEL_VMA_BASE;
    }

    for (uint32_t pass = 0U; pass < 2U; ++pass) {
        uint64_t limit = (pass == 0U) ? KERNEL_VMA_LIMIT : start_hint;
        if (limit > KERNEL_VMA_LIMIT) {
            limit = KERNEL_VMA_LIMIT;
        }
        while (candidate < limit
            && bytes <= limit - candidate
        ) {
            uint64_t bump = 0ULL;
            for (uint32_t i = 0U; i < table->Count; ++i) {
                const KERNEL_VMA_REGION *r = &table->Regions[i];
                uint64_t rbytes = r->Pages * KERNEL_VMA_PAGE_BYTES;
                if (os_address_ranges_overlap(candidate, bytes, r->Start, rbytes)) {
                    uint64_t rend = r->Start + rbytes;
                    if (rend > bump) {
                        bump = rend;
                    }
                }
            }
            if (bump == 0ULL) {
                *addr_out = candidate;
                return 1;
            }
            if (bump <= candidate) {
                break;
            }
            candidate = bump;
        }
        candidate = KERNEL_VMA_BASE;
    }
    return 0;
}

// ====== kernel_vma_init ======

void kernel_vma_init(KERNEL_VMA_TABLE *table) {
    if (!table) {
        return;
    }
    table->Regions = NULL;
    table->Count = 0U;
    table->Capacity = 0U;
    table->TotalPages = 0U;
    table->NextHint = KERNEL_VMA_BASE;
}

// ====== kernel_vma_destroy ======

void kernel_vma_destroy(KERNEL_VMA_TABLE *table, KERNEL_HEAP *heap) {
    if (!table) {
        return;
    }
    if (table->Regions
        && heap
    ) {
        (void)kernel_heap_free(heap, table->Regions);
    }
    kernel_vma_init(table);
}

// ====== kernel_vma_prot_valid ======

int kernel_vma_prot_valid(uint32_t prot) {
    if ((prot & ~KERNEL_VMA_PROT_MASK) != 0U) {
        return 0;
    }
    if ((prot & (KERNEL_VMA_PROT_WRITE | KERNEL_VMA_PROT_EXEC)) ==
        (KERNEL_VMA_PROT_WRITE | KERNEL_VMA_PROT_EXEC)
    ) {
        return 0;
    }
    return 1;
}

// ====== kernel_vma_reserve ======

int kernel_vma_reserve(
    KERNEL_VMA_TABLE *table,
    KERNEL_HEAP *heap,
    uint64_t hint,
    uint64_t length,
    uint32_t prot,
    uint32_t flags,
    uint64_t *addr_out,
    uint32_t *index_out
) {
    if (!table
        || !heap
        || !addr_out
        || !index_out
        || !kernel_vma_prot_valid(prot)
    ) {
        return 0;
    }
    uint32_t allowed_flags = KERNEL_VMA_MAP_PRIVATE | KERNEL_VMA_MAP_FIXED | KERNEL_VMA_MAP_ANONYMOUS;
    if ((flags & ~allowed_flags) != 0U
        || (flags & KERNEL_VMA_MAP_ANONYMOUS) == 0U
        || (flags & KERNEL_VMA_MAP_PRIVATE) == 0U
    ) {
        return 0;
    }

    uint64_t pages = 0ULL;
    if (!vma_pages_from_length_private(length, &pages)) {
        return 0;
    }
    if (table->TotalPages > KERNEL_VMA_MAX_PAGES
        || pages > (uint64_t)(KERNEL_VMA_MAX_PAGES - table->TotalPages)
    ) {
        return 0;
    }

    uint64_t bytes = pages * KERNEL_VMA_PAGE_BYTES;
    uint64_t chosen = 0ULL;
    if ((flags & KERNEL_VMA_MAP_FIXED) != 0U) {
        if ((hint & (KERNEL_VMA_PAGE_BYTES - 1ULL)) != 0ULL
            || hint < KERNEL_VMA_BASE
            || hint >= KERNEL_VMA_LIMIT
            || bytes > KERNEL_VMA_LIMIT - hint
            || vma_overlaps_any_private(table, hint, bytes)
        ) {
            return 0;
        }
        chosen = hint;
    } else {
        uint64_t start = (hint != 0ULL) ? (hint & ~(KERNEL_VMA_PAGE_BYTES - 1ULL)) : table->NextHint;
        if (!vma_find_free_range_private(table, start, bytes, &chosen)) {
            return 0;
        }
    }

    if (!vma_grow_private(table, heap)) {
        return 0;
    }

    uint32_t idx = table->Count++;
    table->Regions[idx] = (KERNEL_VMA_REGION){
        .Start       = chosen,
        .Pages       = pages,
        .BackingId   = 0ULL,
        .BackingBase = 0ULL,
        .Prot        = prot,
        .Flags       = flags,
    };
    table->TotalPages += (uint32_t)pages;
    table->NextHint = (chosen + bytes < KERNEL_VMA_LIMIT) ? (chosen + bytes) : KERNEL_VMA_BASE;
    *addr_out = chosen;
    *index_out = idx;
    return 1;
}

// ====== kernel_vma_find_exact ======

int kernel_vma_find_exact(
    const KERNEL_VMA_TABLE *table,
    uint64_t addr,
    uint64_t length,
    uint32_t *index_out
) {
    if (!table
        || !index_out
        || (addr & (KERNEL_VMA_PAGE_BYTES - 1ULL)) != 0ULL
    ) {
        return 0;
    }
    uint64_t pages = 0ULL;
    if (!vma_pages_from_length_private(length, &pages)) {
        return 0;
    }
    for (uint32_t i = 0U; i < table->Count; ++i) {
        if (table->Regions[i].Start == addr
            && table->Regions[i].Pages == pages
        ) {
            *index_out = i;
            return 1;
        }
    }
    return 0;
}

// ====== kernel_vma_set_prot ======

int kernel_vma_set_prot(
    KERNEL_VMA_TABLE *table,
    uint64_t addr,
    uint64_t length,
    uint32_t prot,
    uint32_t *index_out
) {
    if (!table
        || !index_out
        || !kernel_vma_prot_valid(prot)
    ) {
        return 0;
    }
    uint32_t idx = 0U;
    if (!kernel_vma_find_exact(table, addr, length, &idx)) {
        return 0;
    }
    table->Regions[idx].Prot = prot;
    *index_out = idx;
    return 1;
}

// ====== kernel_vma_remove ======

int kernel_vma_remove(
    KERNEL_VMA_TABLE *table,
    uint32_t index,
    KERNEL_VMA_REGION *removed_out
) {
    if (!table
        || index >= table->Count
    ) {
        return 0;
    }
    KERNEL_VMA_REGION removed = table->Regions[index];
    if (removed_out) {
        *removed_out = removed;
    }
    if (table->TotalPages >= (uint32_t)removed.Pages) {
        table->TotalPages -= (uint32_t)removed.Pages;
    } else {
        table->TotalPages = 0U;
    }
    uint32_t last = table->Count - 1U;
    if (index != last) {
        table->Regions[index] = table->Regions[last];
    }
    table->Regions[last] = (KERNEL_VMA_REGION){0};
    table->Count = last;
    return 1;
}
