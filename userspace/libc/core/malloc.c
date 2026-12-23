#ifdef VOIDC_HOST_TEST
#include <stddef.h>
#include <stdint.h>
#include <string.h>
extern void *voidc_host_mmap(size_t length);
extern int voidc_host_munmap(void *addr, size_t length);
#define VOIDC_MALLOC_FN   voidc_malloc
#define VOIDC_CALLOC_FN   voidc_calloc
#define VOIDC_REALLOC_FN  voidc_realloc
#define VOIDC_FREE_FN     voidc_free
#else
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#define VOIDC_MALLOC_FN   malloc
#define VOIDC_CALLOC_FN   calloc
#define VOIDC_REALLOC_FN  realloc
#define VOIDC_FREE_FN     free
#define VOIDC_HEAP_LOCK()   pthread_mutex_lock(&heap_mutex)
#define VOIDC_HEAP_UNLOCK() pthread_mutex_unlock(&heap_mutex)
#endif

#ifdef VOIDC_HOST_TEST
#define VOIDC_HEAP_LOCK()   ((void)0)
#define VOIDC_HEAP_UNLOCK() ((void)0)
#endif

#define VOIDC_ALIGN          16U
#define VOIDC_PAGE_BYTES     4096U
#define VOIDC_SLAB_BYTES     65536U
#define VOIDC_LARGE_THRESH   32768U
#define VOIDC_MAGIC_LIVE     0x564F49444D414C4CULL
#define VOIDC_MAGIC_FREE     0x564F494446524545ULL

typedef struct VOIDC_BLOCK {
    uint64_t            Magic;
    size_t              Size;
    uint32_t            IsLarge;
    uint32_t            IsFree;
    struct VOIDC_BLOCK *Next;
    struct VOIDC_BLOCK *Prev;
    uint64_t            Requested;
} VOIDC_BLOCK;

_Static_assert((sizeof(VOIDC_BLOCK) % VOIDC_ALIGN) == 0U, "VOIDC_BLOCK 16-byte aligned");

static VOIDC_BLOCK *heap_head = NULL;
#ifndef VOIDC_HOST_TEST
static pthread_mutex_t heap_mutex = PTHREAD_MUTEX_INITIALIZER;
static VOIDC_HEAP_STATS stats;

// ====== voidc_heap_stats ======

void voidc_heap_stats(VOIDC_HEAP_STATS *out) {
    if (!out) {
        return;
    }
    VOIDC_HEAP_LOCK();
    *out = stats;
    VOIDC_HEAP_UNLOCK();
}
#else
static struct {
    size_t Allocations;
    size_t Releases;
    size_t LiveBytes;
    size_t PeakBytes;
    size_t MappedBytes;
    size_t UnmapErrors;
} stats;
#endif

// ====== record_size_private ======

static void record_size_private(VOIDC_BLOCK *blk, size_t size) {
    stats.LiveBytes += size;
    if (stats.LiveBytes > stats.PeakBytes) {
        stats.PeakBytes = stats.LiveBytes;
    }
    blk->Requested = size;
}

// ====== align_up_private ======

static int align_up_private(size_t value, size_t align, size_t *out) {
    if (value > SIZE_MAX - (align - 1U)) {
        return 0;
    }
    *out = (value + (align - 1U)) & ~(align - 1U);
    return 1;
}

// ====== os_map_private ======

static void *os_map_private(size_t bytes) {
#ifdef VOIDC_HOST_TEST
    return voidc_host_mmap(bytes);
#else
    void *p = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return (p == MAP_FAILED) ? NULL : p;
#endif
}

// ====== os_unmap_private ======

static void os_unmap_private(void *addr, size_t bytes) {
#ifdef VOIDC_HOST_TEST
    int result = voidc_host_munmap(addr, bytes);
#else
    int result = munmap(addr, bytes);
#endif
    if (result != 0) {
        ++stats.UnmapErrors;
        return;
    }
    stats.MappedBytes -= bytes;
}

// ====== add_slab_private ======

static VOIDC_BLOCK *add_slab_private(void) {
    void *mem = os_map_private(VOIDC_SLAB_BYTES);
    if (!mem) {
        return NULL;
    }
    VOIDC_BLOCK *blk = (VOIDC_BLOCK *)mem;
    blk->Magic = VOIDC_MAGIC_FREE;
    blk->Size = VOIDC_SLAB_BYTES - sizeof(VOIDC_BLOCK);
    blk->IsLarge = 0U;
    blk->IsFree = 1U;
    blk->Prev = NULL;
    blk->Next = heap_head;
    if (heap_head) {
        heap_head->Prev = blk;
    }
    stats.MappedBytes += VOIDC_SLAB_BYTES;
    heap_head = blk;
    return blk;
}

// ====== split_block_private ======

static void split_block_private(VOIDC_BLOCK *blk, size_t wanted) {
    if (blk->Size < wanted + sizeof(VOIDC_BLOCK) + VOIDC_ALIGN) {
        return;
    }
    uint8_t *raw = (uint8_t *)(blk + 1) + wanted;
    VOIDC_BLOCK *tail = (VOIDC_BLOCK *)raw;
    tail->Magic = VOIDC_MAGIC_FREE;
    tail->Size = blk->Size - wanted - sizeof(VOIDC_BLOCK);
    tail->IsLarge = 0U;
    tail->IsFree = 1U;
    tail->Prev = blk;
    tail->Next = blk->Next;
    if (blk->Next) {
        blk->Next->Prev = tail;
    }
    blk->Next = tail;
    blk->Size = wanted;
}

// ====== coalesce_adjacent_private ======

static VOIDC_BLOCK *coalesce_adjacent_private(VOIDC_BLOCK *blk) {
    if (blk->Next
        && blk->Next->IsFree
        && blk->Next->Magic == VOIDC_MAGIC_FREE
        && (uint8_t *)(blk + 1) + blk->Size == (uint8_t *)blk->Next
    ) {
        VOIDC_BLOCK *nxt = blk->Next;
        blk->Size += sizeof(VOIDC_BLOCK) + nxt->Size;
        blk->Next = nxt->Next;
        if (nxt->Next) {
            nxt->Next->Prev = blk;
        }
        nxt->Magic = 0ULL;
    }
    if (blk->Prev
        && blk->Prev->IsFree
        && blk->Prev->Magic == VOIDC_MAGIC_FREE
        && (uint8_t *)(blk->Prev + 1) + blk->Prev->Size == (uint8_t *)blk
    ) {
        VOIDC_BLOCK *prv = blk->Prev;
        prv->Size += sizeof(VOIDC_BLOCK) + blk->Size;
        prv->Next = blk->Next;
        if (blk->Next) {
            blk->Next->Prev = prv;
        }
        blk->Magic = 0ULL;
        blk = prv;
    }
    return blk;
}

// ====== release_extra_empty_slab_private ======

static void release_extra_empty_slab_private(VOIDC_BLOCK *blk) {
    if (!blk
        || !blk->IsFree
        || blk->IsLarge
        || blk->Size != VOIDC_SLAB_BYTES - sizeof(VOIDC_BLOCK)
    ) {
        return;
    }
    // Keep at least one hot slab to avoid mmap/munmap thrashing on tiny loops.
    if (!blk->Prev
        && !blk->Next
    ) {
        return;
    }
    if (blk->Prev) {
        blk->Prev->Next = blk->Next;
    } else {
        heap_head = blk->Next;
    }
    if (blk->Next) {
        blk->Next->Prev = blk->Prev;
    }
    blk->Magic = 0ULL;
    os_unmap_private(blk, VOIDC_SLAB_BYTES);
}

// ====== malloc ======

void *VOIDC_MALLOC_FN(size_t size) {
    if (size == 0U) {
        size = VOIDC_ALIGN;
    }
    size_t aligned = 0U;
    if (!align_up_private(size, VOIDC_ALIGN, &aligned)) {
        return NULL;
    }

    if (aligned >= VOIDC_LARGE_THRESH) {
        if (aligned > SIZE_MAX - sizeof(VOIDC_BLOCK)) {
            return NULL;
        }
        size_t total = 0U;
        if (!align_up_private(aligned + sizeof(VOIDC_BLOCK), VOIDC_PAGE_BYTES, &total)) {
            return NULL;
        }
        void *mem = os_map_private(total);
        if (!mem) {
            return NULL;
        }
        VOIDC_BLOCK *blk = (VOIDC_BLOCK *)mem;
        blk->Magic = VOIDC_MAGIC_LIVE;
        blk->Size = total - sizeof(VOIDC_BLOCK);
        blk->IsLarge = 1U;
        blk->IsFree = 0U;
        blk->Next = NULL;
        blk->Prev = NULL;
        VOIDC_HEAP_LOCK();
        stats.MappedBytes += total;
        ++stats.Allocations;
        record_size_private(blk, size);
        VOIDC_HEAP_UNLOCK();
        return (void *)(blk + 1);
    }

    VOIDC_HEAP_LOCK();
    for (VOIDC_BLOCK *cur = heap_head; cur; cur = cur->Next) {
        if (cur->IsFree
            && cur->Magic == VOIDC_MAGIC_FREE
            && cur->Size >= aligned
        ) {
            split_block_private(cur, aligned);
            cur->IsFree = 0U;
            cur->Magic = VOIDC_MAGIC_LIVE;
            ++stats.Allocations;
            record_size_private(cur, size);
            VOIDC_HEAP_UNLOCK();
            return (void *)(cur + 1);
        }
    }

    VOIDC_BLOCK *slab = add_slab_private();
    if (!slab) {
        VOIDC_HEAP_UNLOCK();
        return NULL;
    }
    split_block_private(slab, aligned);
    slab->IsFree = 0U;
    slab->Magic = VOIDC_MAGIC_LIVE;
    ++stats.Allocations;
    record_size_private(slab, size);
    VOIDC_HEAP_UNLOCK();
    return (void *)(slab + 1);
}

// ====== calloc ======

void *VOIDC_CALLOC_FN(size_t nmemb, size_t size) {
    if (nmemb != 0U
        && size > SIZE_MAX / nmemb
    ) {
        return NULL;
    }
    size_t total = nmemb * size;
    void *ptr = VOIDC_MALLOC_FN(total);
    if (ptr
        && total > 0U
    ) {
        memset(ptr, 0, total);
    }
    return ptr;
}

// ====== free ======

void VOIDC_FREE_FN(void *ptr) {
    if (!ptr) {
        return;
    }
    VOIDC_BLOCK *blk = ((VOIDC_BLOCK *)ptr) - 1;
    if (blk->Magic != VOIDC_MAGIC_LIVE
        || blk->IsFree != 0U
    ) {
        return;
    }
    VOIDC_HEAP_LOCK();
    ++stats.Releases;
    stats.LiveBytes -= blk->Requested;
    if (blk->IsLarge) {
        size_t total = blk->Size + sizeof(VOIDC_BLOCK);
        blk->Magic = 0ULL;
        os_unmap_private(blk, total);
        VOIDC_HEAP_UNLOCK();
        return;
    }
    blk->IsFree = 1U;
    blk->Magic = VOIDC_MAGIC_FREE;
    blk = coalesce_adjacent_private(blk);
    release_extra_empty_slab_private(blk);
    VOIDC_HEAP_UNLOCK();
}

// ====== realloc ======

void *VOIDC_REALLOC_FN(void *ptr, size_t size) {
    if (!ptr) {
        return VOIDC_MALLOC_FN(size);
    }
    if (size == 0U) {
        VOIDC_FREE_FN(ptr);
        return NULL;
    }
    VOIDC_BLOCK *blk = ((VOIDC_BLOCK *)ptr) - 1;
    if (blk->Magic != VOIDC_MAGIC_LIVE
        || blk->IsFree != 0U
    ) {
        return NULL;
    }
    if (blk->Size >= size) {
        VOIDC_HEAP_LOCK();
        stats.LiveBytes -= blk->Requested;
        record_size_private(blk, size);
        VOIDC_HEAP_UNLOCK();
        return ptr;
    }
    void *fresh = VOIDC_MALLOC_FN(size);
    if (!fresh) {
        return NULL;
    }
    memcpy(fresh, ptr, blk->Requested);
    VOIDC_FREE_FN(ptr);
    return fresh;
}

#ifdef VOIDC_HOST_TEST
void voidc_host_reset_heap(void) {
    heap_head = NULL;
    memset(&stats, 0, sizeof(stats));
}
#endif
