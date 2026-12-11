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

    cleanup_all_mappings();
    printf("PASS: userspace_libc_malloc_host (align16, split/coalesce, double-free, calloc overflow, realloc, large munmap)\n");
    return 0;
}
