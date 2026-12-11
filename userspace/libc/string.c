#include <stddef.h>
#include <stdint.h>
#include <string.h>

// ====== memcpy ======

void *memcpy(void *dst, const void *src, size_t n) {
    if (!dst
        || !src
        || n == 0U
    ) {
        return dst;
    }
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0U; i < n; ++i) {
        d[i] = s[i];
    }
    return dst;
}

// ====== memmove ======

void *memmove(void *dst, const void *src, size_t n) {
    if (!dst
        || !src
        || n == 0U
        || dst == src
    ) {
        return dst;
    }
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if ((uintptr_t)d < (uintptr_t)s) {
        for (size_t i = 0U; i < n; ++i) {
            d[i] = s[i];
        }
    } else {
        for (size_t i = n; i > 0U; --i) {
            d[i - 1U] = s[i - 1U];
        }
    }
    return dst;
}

// ====== memset ======

void *memset(void *dst, int c, size_t n) {
    if (!dst
        || n == 0U
    ) {
        return dst;
    }
    uint8_t *d = (uint8_t *)dst;
    uint8_t byte = (uint8_t)c;
    for (size_t i = 0U; i < n; ++i) {
        d[i] = byte;
    }
    return dst;
}

// ====== memcmp ======

int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *pa = (const uint8_t *)a;
    const uint8_t *pb = (const uint8_t *)b;
    for (size_t i = 0U; i < n; ++i) {
        if (pa[i] != pb[i]) {
            return (int)pa[i] - (int)pb[i];
        }
    }
    return 0;
}

// ====== strlen ======

size_t strlen(const char *s) {
    if (!s) {
        return 0U;
    }
    size_t len = 0U;
    while (s[len] != '\0') {
        ++len;
    }
    return len;
}

// ====== strnlen ======

size_t strnlen(const char *s, size_t max_len) {
    if (!s) {
        return 0U;
    }
    size_t len = 0U;
    while (len < max_len
        && s[len] != '\0'
    ) {
        ++len;
    }
    return len;
}

// ====== strcmp ======

int strcmp(const char *a, const char *b) {
    while (*a != '\0'
        && *a == *b
    ) {
        ++a;
        ++b;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

// ====== strncmp ======

int strncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0U; i < n; ++i) {
        if (a[i] != b[i]
            || a[i] == '\0'
        ) {
            return (int)(unsigned char)a[i] - (int)(unsigned char)b[i];
        }
    }
    return 0;
}

// ====== strcpy ======

char *strcpy(char *dst, const char *src) {
    char *out = dst;
    while ((*dst++ = *src++) != '\0') {
    }
    return out;
}
