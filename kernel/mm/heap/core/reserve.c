#include "../internal.h"
#include <intrin.h>

// ====== scan_run_private ======

static int scan_run_private(KERNEL_HEAP *heap, uint32_t begin, uint32_t end, uint32_t count, uint32_t *first) {
    uint32_t length = 0;
    uint32_t page = begin;
    while (page < end) {
        if (!length && (page & 63U) == 0U && page + 64U <= end) {
            uint64_t word = heap->UsedWords[page >> 6];
            if (word == UINT64_MAX) {
                page += 64U;
                continue;
            }
            if (count == 1U) {
                unsigned long bit = 0;
                if (_BitScanForward64(&bit, ~word)) {
                    uint32_t cand = page + (uint32_t)bit;
                    if (cand < end && heap->Kind[cand] == KERNEL_HEAP_PAGE_FREE &&
                        !heap->RunLength[cand] && !heap->SlabOf[cand]) {
                        *first = cand;
                        return 1;
                    }
                }
            }
        }
        if (!os_bitmap_test(&heap->Used, page) && heap->Kind[page] == KERNEL_HEAP_PAGE_FREE &&
            !heap->RunLength[page] && !heap->SlabOf[page]) {
            ++length;
            if (length == count) {
                *first = page + 1U - count;
                return 1;
            }
        } else {
            length = 0;
        }
        ++page;
    }
    return 0;
}

// ====== take_private ======

static int take_private(KERNEL_HEAP *heap, uint32_t count, uint32_t kind, uint32_t *first) {
    if (!count || count > heap->Pages || heap->Stats.FreePages < count) return 0;
    uint32_t start = heap->NextPage < heap->Pages ? heap->NextPage : 0U;
    int found = scan_run_private(heap, start, heap->Pages, count, first);
    if (!found && start > 0U) {
        uint32_t wrap_end = start + count - 1U;
        if (wrap_end > heap->Pages)
            wrap_end = heap->Pages;
        found = scan_run_private(heap, 0U, wrap_end, count, first);
    }
    if (!found) return 0;
    for (uint32_t index = 0; index < count; ++index) {
        (void)os_bitmap_set(&heap->Used, *first + index);
        heap->Kind[*first + index] = index ? KERNEL_HEAP_PAGE_TAIL : (uint8_t)kind;
    }
    heap->RunLength[*first] = count;
    heap->Stats.FreePages -= count;
    heap->NextPage = (*first + count < heap->Pages) ? (*first + count) : 0U;
    return 1;
}

// ====== slab_private ======

static int slab_private(KERNEL_HEAP *heap, uint32_t klass, uint32_t *slab) {
    uint32_t hint = heap->SlabHint[klass];
    if (hint < KERNEL_HEAP_SLAB_PAGES && heap->SlabClass[hint] == klass && heap->SlabFree[hint]) {
        if (!kh_slab_valid(heap, hint)) return 0;
        *slab = hint;
        return 1;
    }
    uint32_t unused = KERNEL_HEAP_SLAB_PAGES;
    for (uint32_t index = 0; index < KERNEL_HEAP_SLAB_PAGES; ++index) {
        if (heap->SlabClass[index] == klass && heap->SlabFree[index]) {
            if (!kh_slab_valid(heap, index)) return 0;
            heap->SlabHint[klass] = (uint16_t)index;
            *slab = index;
            return 1;
        }
        if (heap->SlabClass[index] == 0xff && unused == KERNEL_HEAP_SLAB_PAGES) unused = index;
    }
    if (unused == KERNEL_HEAP_SLAB_PAGES || heap->SlabPage[unused] || heap->SlabFree[unused]) return 0;
    for (uint32_t word = 0; word < 4; ++word)
        if (heap->SlotWords[unused][word] || heap->BusyWords[unused][word]) return 0;
    uint32_t page;
    if (!take_private(heap, 1, KERNEL_HEAP_PAGE_SLAB, &page)) return 0;
    heap->SlabPage[unused] = page;
    heap->SlabClass[unused] = (uint8_t)klass;
    heap->SlabFree[unused] = (uint16_t)(4096U >> (4 + klass));
    heap->SlabOf[page] = (uint16_t)(unused + 1);
    heap->SlabHint[klass] = (uint16_t)unused;
    ++heap->Stats.SlabPages;
    *slab = unused;
    return 1;
}

// ====== next_rng_private ======

static uint64_t next_rng_private(KERNEL_HEAP *heap) {
    uint64_t x = heap->RngState;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    heap->RngState = x;
    return x * UINT64_C(0x2545F4914F6CDD1D);
}

// ====== find_free_slot_private ======

static uint32_t find_free_slot_private(KERNEL_HEAP *heap, uint32_t slab, uint32_t slots) {
    uint32_t words = (slots + 63U) >> 6;
    if (!heap->Randomize || slots <= 1U) {
        for (uint32_t w = 0; w < words; ++w) {
            uint64_t free_bits = ~heap->SlotWords[slab][w];
            if (!free_bits) continue;
            unsigned long bit = 0;
            if (_BitScanForward64(&bit, free_bits)) {
                uint32_t slot = (w << 6) + (uint32_t)bit;
                if (slot < slots) return slot;
            }
        }
        return slots;
    }
    uint32_t start = (uint32_t)(next_rng_private(heap) % (uint64_t)slots);
    uint32_t start_word = start >> 6;
    uint32_t start_bit = start & 63U;
    for (uint32_t step = 0; step <= words; ++step) {
        uint32_t w = (start_word + step) % words;
        uint64_t free_bits = ~heap->SlotWords[slab][w];
        if (step == 0U && start_bit > 0U)
            free_bits &= ~((1ULL << start_bit) - 1ULL);
        if (!free_bits) continue;
        unsigned long bit = 0;
        if (_BitScanForward64(&bit, free_bits)) {
            uint32_t slot = (w << 6) + (uint32_t)bit;
            if (slot < slots) return slot;
        }
    }
    return slots;
}

// ====== kh_reserve ======

int kh_reserve(KERNEL_HEAP *heap, uint64_t bytes, uint64_t alignment, int pages, KH_TRANSFER *transfer) {
    if (!kh_shape(heap) || !bytes || bytes > (uint64_t)heap->Pages * 4096 ||
        alignment > 4096 || !alignment || (alignment & (alignment - 1))) return 0;
    uint32_t klass = 0;
    while (klass < KERNEL_HEAP_CLASSES && (bytes > (16ULL << klass) - 8 || alignment > (16ULL << klass))) ++klass;
    if (pages || klass == KERNEL_HEAP_CLASSES) {
        uint32_t count = (uint32_t)((bytes + 4095) / 4096), page;
        if (!take_private(heap, count, KH_INITIALIZING, &page)) return 0;
        heap->Stats.RunPages += count;
        *transfer = (KH_TRANSFER){heap->Base + (uintptr_t)page * 4096, (uint64_t)count * 4096, page, 0, 0, 0, 0};
    } else {
        uint32_t slab;
        if (!slab_private(heap, klass, &slab)) return 0;
        uint32_t slots = 4096U >> (4 + klass);
        OS_BITMAP used = {heap->SlotWords[slab], slots}, busy = {heap->BusyWords[slab], slots};
        uint32_t slot = find_free_slot_private(heap, slab, slots);
        if (slot == slots) ks_fail_stop("HEAP_SLAB_RESERVATION_FAILED");
        (void)os_bitmap_set(&used, slot);
        (void)os_bitmap_set(&busy, slot);
        --heap->SlabFree[slab];
        uint32_t page = heap->SlabPage[slab];
        uintptr_t address = heap->Base + (uintptr_t)page * 4096 + (uintptr_t)slot * (16ULL << klass);
        *transfer = (KH_TRANSFER){address, 16ULL << klass, page, slab, slot, 1, 0};
    }
    ++heap->Stats.Objects;
    ++heap->Stats.Pending;
    return 1;
}
