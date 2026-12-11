#ifdef VOIDC_HOST_TEST
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#define VOIDC_MEMCPY_FN   voidc_memcpy
#define VOIDC_MEMMOVE_FN  voidc_memmove
#define VOIDC_MEMSET_FN   voidc_memset
#define VOIDC_MEMCMP_FN   voidc_memcmp
#define VOIDC_MEMCHR_FN   voidc_memchr
#define VOIDC_STRLEN_FN   voidc_strlen
#define VOIDC_STRNLEN_FN  voidc_strnlen
#define VOIDC_STRCMP_FN   voidc_strcmp
#define VOIDC_STRNCMP_FN  voidc_strncmp
#define VOIDC_STRCPY_FN   voidc_strcpy
#define VOIDC_STRNCPY_FN  voidc_strncpy
#define VOIDC_STRCHR_FN   voidc_strchr
#define VOIDC_STRRCHR_FN  voidc_strrchr
#define VOIDC_STRTOL_FN   voidc_strtol
#define VOIDC_ATOI_FN     voidc_atoi
#else
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define LONG_MAX          INT64_MAX
#define LONG_MIN          (-INT64_MAX - 1L)
#define VOIDC_MEMCPY_FN   memcpy
#define VOIDC_MEMMOVE_FN  memmove
#define VOIDC_MEMSET_FN   memset
#define VOIDC_MEMCMP_FN   memcmp
#define VOIDC_MEMCHR_FN   memchr
#define VOIDC_STRLEN_FN   strlen
#define VOIDC_STRNLEN_FN  strnlen
#define VOIDC_STRCMP_FN   strcmp
#define VOIDC_STRNCMP_FN  strncmp
#define VOIDC_STRCPY_FN   strcpy
#define VOIDC_STRNCPY_FN  strncpy
#define VOIDC_STRCHR_FN   strchr
#define VOIDC_STRRCHR_FN  strrchr
#define VOIDC_STRTOL_FN   strtol
#define VOIDC_ATOI_FN     atoi
#endif

// ====== memcpy ======

void *VOIDC_MEMCPY_FN(void *dst, const void *src, size_t n) {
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

void *VOIDC_MEMMOVE_FN(void *dst, const void *src, size_t n) {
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

void *VOIDC_MEMSET_FN(void *dst, int c, size_t n) {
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

int VOIDC_MEMCMP_FN(const void *a, const void *b, size_t n) {
    const uint8_t *pa = (const uint8_t *)a;
    const uint8_t *pb = (const uint8_t *)b;
    for (size_t i = 0U; i < n; ++i) {
        if (pa[i] != pb[i]) {
            return (int)pa[i] - (int)pb[i];
        }
    }
    return 0;
}

// ====== memchr ======

void *VOIDC_MEMCHR_FN(const void *s, int c, size_t n) {
    if (!s) {
        return NULL;
    }
    const uint8_t *p = (const uint8_t *)s;
    uint8_t target = (uint8_t)c;
    for (size_t i = 0U; i < n; ++i) {
        if (p[i] == target) {
            return (void *)(p + i);
        }
    }
    return NULL;
}

// ====== strlen ======

size_t VOIDC_STRLEN_FN(const char *s) {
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

size_t VOIDC_STRNLEN_FN(const char *s, size_t max_len) {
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

int VOIDC_STRCMP_FN(const char *a, const char *b) {
    while (*a != '\0'
        && *a == *b
    ) {
        ++a;
        ++b;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

// ====== strncmp ======

int VOIDC_STRNCMP_FN(const char *a, const char *b, size_t n) {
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

char *VOIDC_STRCPY_FN(char *dst, const char *src) {
    char *out = dst;
    while ((*dst++ = *src++) != '\0') {
    }
    return out;
}

// ====== strncpy ======

char *VOIDC_STRNCPY_FN(char *dst, const char *src, size_t n) {
    size_t i = 0U;
    for (; i < n && src[i] != '\0'; ++i) {
        dst[i] = src[i];
    }
    for (; i < n; ++i) {
        dst[i] = '\0';
    }
    return dst;
}

// ====== strchr ======

char *VOIDC_STRCHR_FN(const char *s, int c) {
    if (!s) {
        return NULL;
    }
    char target = (char)c;
    for (;; ++s) {
        if (*s == target) {
            return (char *)s;
        }
        if (*s == '\0') {
            return NULL;
        }
    }
}

// ====== strrchr ======

char *VOIDC_STRRCHR_FN(const char *s, int c) {
    if (!s) {
        return NULL;
    }
    char target = (char)c;
    const char *found = NULL;
    for (;; ++s) {
        if (*s == target) {
            found = s;
        }
        if (*s == '\0') {
            return (char *)found;
        }
    }
}

// ====== strtol ======

long VOIDC_STRTOL_FN(const char *nptr, char **endptr, int base) {
    if (!nptr) {
        if (endptr) {
            *endptr = NULL;
        }
        return 0L;
    }
    const char *p = nptr;
    while (*p == ' '
        || *p == '\t'
        || *p == '\n'
        || *p == '\r'
        || *p == '\v'
        || *p == '\f'
    ) {
        ++p;
    }
    int neg = 0;
    if (*p == '-') {
        neg = 1;
        ++p;
    } else if (*p == '+') {
        ++p;
    }
    if (base == 0) {
        if (p[0] == '0'
            && (p[1] == 'x' || p[1] == 'X')
        ) {
            base = 16;
            p += 2;
        } else if (p[0] == '0') {
            base = 8;
        } else {
            base = 10;
        }
    } else if (base == 16
        && p[0] == '0'
        && (p[1] == 'x' || p[1] == 'X')
    ) {
        p += 2;
    }
    if (base < 2
        || base > 36
    ) {
        if (endptr) {
            *endptr = (char *)nptr;
        }
        return 0L;
    }

    uint64_t limit = neg ? ((uint64_t)LONG_MAX + 1ULL) : (uint64_t)LONG_MAX;
    uint64_t acc = 0ULL;
    int overflow = 0;
    const char *digits_start = p;
    for (; *p != '\0'; ++p) {
        unsigned int d = 0U;
        if (*p >= '0' && *p <= '9') {
            d = (unsigned int)(*p - '0');
        } else if (*p >= 'a' && *p <= 'z') {
            d = (unsigned int)(*p - 'a') + 10U;
        } else if (*p >= 'A' && *p <= 'Z') {
            d = (unsigned int)(*p - 'A') + 10U;
        } else {
            break;
        }
        if (d >= (unsigned int)base) {
            break;
        }
        if (!overflow) {
            if (acc > (limit - (uint64_t)d) / (uint64_t)base) {
                overflow = 1;
            } else {
                acc = acc * (uint64_t)base + (uint64_t)d;
            }
        }
    }

    if (endptr) {
        *endptr = (p == digits_start) ? (char *)nptr : (char *)p;
    }
    if (overflow) {
        return neg ? LONG_MIN : LONG_MAX;
    }
    if (neg) {
        return (acc == (uint64_t)LONG_MAX + 1ULL) ? LONG_MIN : -(long)acc;
    }
    return (long)acc;
}

// ====== atoi ======

int VOIDC_ATOI_FN(const char *nptr) {
    return (int)VOIDC_STRTOL_FN(nptr, NULL, 10);
}
