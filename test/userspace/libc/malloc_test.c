#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void *voidc_malloc(size_t size);
extern void *voidc_calloc(size_t nmemb, size_t size);
extern void *voidc_realloc(void *ptr, size_t size);
extern void voidc_free(void *ptr);
extern void voidc_host_reset_heap(void);

#define MAX_MAPPINGS 64U

typedef struct {
    void   *Ptr;
    size_t  Len;
} HOST_MAPPING;

static HOST_MAPPING mappings[MAX_MAPPINGS];
static size_t active_mappings = 0U;

// ====== voidc_host_mmap ======

void *voidc_host_mmap(size_t length) {
    if (length == 0U
        || (length & 4095U) != 0U
    ) {
        return NULL;
    }
    void *ptr = _aligned_malloc(length, 4096U);
    if (!ptr) {
        return NULL;
    }
    memset(ptr, 0, length);
    for (size_t i = 0U; i < MAX_MAPPINGS; ++i) {
        if (!mappings[i].Ptr) {
            mappings[i].Ptr = ptr;
            mappings[i].Len = length;
            ++active_mappings;
            return ptr;
        }
    }
    _aligned_free(ptr);
    return NULL;
}

// ====== voidc_host_munmap ======

int voidc_host_munmap(void *addr, size_t length) {
    for (size_t i = 0U; i < MAX_MAPPINGS; ++i) {
        if (mappings[i].Ptr == addr
            && mappings[i].Len == length
        ) {
            _aligned_free(mappings[i].Ptr);
            mappings[i].Ptr = NULL;
            mappings[i].Len = 0U;
            --active_mappings;
            return 0;
        }
    }
    assert(0 && "munmap called on unknown mapping");
    return -1;
}

// ====== cleanup_all_mappings ======

static void cleanup_all_mappings(void) {
    for (size_t i = 0U; i < MAX_MAPPINGS; ++i) {
        if (mappings[i].Ptr) {
            _aligned_free(mappings[i].Ptr);
            mappings[i].Ptr = NULL;
            mappings[i].Len = 0U;
        }
    }
    active_mappings = 0U;
    voidc_host_reset_heap();
}

// ====== main ======

int main(void) {
    // 1. Small allocations, 16-byte alignment, splitting & coalescing.
    void *ptrs[64];
    for (size_t i = 0U; i < 64U; ++i) {
        ptrs[i] = voidc_malloc(32U + i * 17U);
        assert(ptrs[i] != NULL);
        assert(((uintptr_t)ptrs[i] & 15U) == 0U);
        memset(ptrs[i], (int)(0xA0U + (i & 0x1FU)), 32U + i * 17U);
    }
    for (size_t i = 0U; i < 64U; i += 2U) {
        voidc_free(ptrs[i]);
    }
    // Double free must be ignored safely.
    voidc_free(ptrs[0]);
    for (size_t i = 1U; i < 64U; i += 2U) {
        voidc_free(ptrs[i]);
    }

    // 2. Calloc zeroing and overflow rejection.
    assert(voidc_calloc(SIZE_MAX / 2U + 2U, 2U) == NULL);
    assert(voidc_malloc(SIZE_MAX) == NULL);
    uint8_t *zeroed = (uint8_t *)voidc_calloc(128U, 8U);
    assert(zeroed != NULL);
    for (size_t i = 0U; i < 1024U; ++i) {
        assert(zeroed[i] == 0U);
    }

    // 3. Realloc growth preserves data.
    for (size_t i = 0U; i < 1024U; ++i) {
        zeroed[i] = (uint8_t)(i & 0xFFU);
    }
    uint8_t *grown = (uint8_t *)voidc_realloc(zeroed, 4096U);
    assert(grown != NULL);
    for (size_t i = 0U; i < 1024U; ++i) {
        assert(grown[i] == (uint8_t)(i & 0xFFU));
    }
    voidc_free(grown);

    // 4. Large allocations (>= 32 KiB) go straight to mmap and munmap on free.
    size_t before = active_mappings;
    void *big = voidc_malloc(64U * 1024U);
    assert(big != NULL);
    assert(((uintptr_t)big & 15U) == 0U);
    assert(active_mappings == before + 1U);
    memset(big, 0x5A, 64U * 1024U);
    voidc_free(big);
    assert(active_mappings == before);

    void *slab_fillers[16];
    for (size_t i = 0U; i < 16U; ++i) {
        slab_fillers[i] = voidc_malloc(16U * 1024U);
        assert(slab_fillers[i] != NULL);
    }
    size_t peak_mappings = active_mappings;
    assert(peak_mappings >= 4U);
    for (size_t i = 0U; i < 16U; ++i) {
        voidc_free(slab_fillers[i]);
    }
    assert(active_mappings == 1U);

    void *slots[32];
    size_t sizes[32];
    memset(slots, 0, sizeof(slots));
    memset(sizes, 0, sizeof(sizes));
    uint64_t rng = 0x123456789ABCDEF0ULL;
    for (size_t iter = 0U; iter < 200000U; ++iter) {
        rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
        size_t idx = (size_t)((rng >> 32) % 32U);
        if (slots[idx]) {
            uint8_t tag = (uint8_t)(idx + 1U);
            uint8_t *p = (uint8_t *)slots[idx];
            assert(p[0] == tag && p[sizes[idx] - 1U] == tag);
            if ((rng & 3U) == 0U) {
                size_t next_sz = (size_t)(((rng >> 16) % 2048U) + 16U);
                uint8_t *grown_p = (uint8_t *)voidc_realloc(slots[idx], next_sz);
                assert(grown_p != NULL);
                size_t kept = sizes[idx] < next_sz ? sizes[idx] : next_sz;
                for (size_t byte = 0; byte < kept; ++byte) {
                    assert(grown_p[byte] == tag);
                }
                memset(grown_p, tag, next_sz);
                slots[idx] = grown_p;
                sizes[idx] = next_sz;
            } else {
                voidc_free(slots[idx]);
                slots[idx] = NULL;
                sizes[idx] = 0U;
            }
        } else {
            size_t sz = (size_t)(((rng >> 16) % 4096U) + 1U);
            uint8_t *p = (uint8_t *)voidc_malloc(sz);
            assert(p != NULL);
            assert(((uintptr_t)p & 15U) == 0U);
            memset(p, (uint8_t)(idx + 1U), sz);
            slots[idx] = p;
            sizes[idx] = sz;
        }
    }
    for (size_t i = 0U; i < 32U; ++i) {
        if (slots[i]) {
            voidc_free(slots[i]);
        }
    }

    assert(active_mappings == 1U);

    uint8_t *block = voidc_malloc(32768U);
    assert(block != NULL);
    memset(block, 0x5a, 32768U);
    assert(voidc_realloc(block, SIZE_MAX) == NULL);
    assert(block[0] == 0x5a && block[32767] == 0x5a);
    uint8_t *small = voidc_realloc(block, 17U);
    assert(small != NULL);
    uint8_t *large = voidc_realloc(small, 65537U);
    assert(large != NULL);
    for (size_t byte = 0; byte < 17U; ++byte) {
        assert(large[byte] == 0x5a);
    }
    voidc_free(large);
    assert(active_mappings == 1U);
    cleanup_all_mappings();
    printf("PASS: userspace_libc_malloc_host (align16, split/coalesce, double-free, calloc overflow, realloc, large munmap, empty slab release, 200000-op fuzz)\n");
    return 0;
}
