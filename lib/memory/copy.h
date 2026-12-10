#ifndef OS_LIB_MEMORY_COPY_H
#define OS_LIB_MEMORY_COPY_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// ====== os_mem_copy ======

static inline void os_mem_copy(void *dst, const void *src, size_t bytes)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (!d || !s || bytes == 0U) {
        return;
    }
    while (bytes >= sizeof(uint64_t)) {
        uint64_t word = 0ULL;
        const uint8_t *sp = s;
        word = (uint64_t)sp[0]
            | ((uint64_t)sp[1] << 8)
            | ((uint64_t)sp[2] << 16)
            | ((uint64_t)sp[3] << 24)
            | ((uint64_t)sp[4] << 32)
            | ((uint64_t)sp[5] << 40)
            | ((uint64_t)sp[6] << 48)
            | ((uint64_t)sp[7] << 56);
        d[0] = (uint8_t)(word);
        d[1] = (uint8_t)(word >> 8);
        d[2] = (uint8_t)(word >> 16);
        d[3] = (uint8_t)(word >> 24);
        d[4] = (uint8_t)(word >> 32);
        d[5] = (uint8_t)(word >> 40);
        d[6] = (uint8_t)(word >> 48);
        d[7] = (uint8_t)(word >> 56);
        d += sizeof(uint64_t);
        s += sizeof(uint64_t);
        bytes -= sizeof(uint64_t);
    }
    while (bytes > 0U) {
        *d++ = *s++;
        --bytes;
    }
}

// ====== os_mem_zero ======

static inline void os_mem_zero(void *dst, size_t bytes)
{
    uint8_t *d = (uint8_t *)dst;
    if (!d || bytes == 0U) {
        return;
    }
    while (bytes >= sizeof(uint64_t)) {
        d[0] = 0U;
        d[1] = 0U;
        d[2] = 0U;
        d[3] = 0U;
        d[4] = 0U;
        d[5] = 0U;
        d[6] = 0U;
        d[7] = 0U;
        d += sizeof(uint64_t);
        bytes -= sizeof(uint64_t);
    }
    while (bytes > 0U) {
        *d++ = 0U;
        --bytes;
    }
}

#ifdef __cplusplus
}
#endif

#endif
