#include <assert.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern void *voidc_memcpy(void *dst, const void *src, size_t n);
extern void *voidc_memmove(void *dst, const void *src, size_t n);
extern void *voidc_memset(void *dst, int c, size_t n);
extern int voidc_memcmp(const void *a, const void *b, size_t n);
extern void *voidc_memchr(const void *s, int c, size_t n);
extern size_t voidc_strlen(const char *s);
extern size_t voidc_strnlen(const char *s, size_t max_len);
extern int voidc_strcmp(const char *a, const char *b);
extern int voidc_strncmp(const char *a, const char *b, size_t n);
extern char *voidc_strcpy(char *dst, const char *src);
extern char *voidc_strncpy(char *dst, const char *src, size_t n);
extern char *voidc_strchr(const char *s, int c);
extern char *voidc_strrchr(const char *s, int c);
extern long voidc_strtol(const char *nptr, char **endptr, int base);
extern int voidc_atoi(const char *nptr);

// ====== main ======

int main(void) {
    // 1. Overlapping memmove (both forward and backward).
    char buf[32] = "0123456789ABCDEF";
    voidc_memmove(buf + 4, buf, 10U);
    assert(memcmp(buf, "01230123456789EF", 16U) == 0);
    voidc_memmove(buf, buf + 4, 10U);
    assert(memcmp(buf, "01234567896789EF", 16U) == 0);

    // 2. memcpy, memset, memcmp, memchr.
    uint8_t a[16];
    uint8_t b[16];
    voidc_memset(a, 0xAB, sizeof(a));
    voidc_memcpy(b, a, sizeof(a));
    assert(voidc_memcmp(a, b, sizeof(a)) == 0);
    b[7] = 0xAC;
    assert(voidc_memcmp(a, b, sizeof(a)) < 0);
    assert(voidc_memchr(b, 0xAC, sizeof(b)) == &b[7]);
    assert(voidc_memchr(b, 0x99, sizeof(b)) == NULL);

    // 3. strcmp unsigned high-bit bytes + strncmp + strlen/strnlen.
    const char hi[2] = {'\x80', '\0'};
    const char lo[2] = {'\x7F', '\0'};
    assert(voidc_strcmp(hi, lo) > 0);
    assert(voidc_strcmp(lo, hi) < 0);
    assert(voidc_strncmp("VoidOS", "VoidXX", 4U) == 0);
    assert(voidc_strncmp("VoidOS", "VoidXX", 5U) < 0);
    assert(voidc_strlen("VoidOS") == 6U);
    assert(voidc_strnlen("VoidOS", 3U) == 3U);
    assert(voidc_strnlen(NULL, 10U) == 0U);

    // 4. strcpy, strncpy NUL-padding, strchr, strrchr.
    char dst[12];
    voidc_memset(dst, 0x55, sizeof(dst));
    voidc_strncpy(dst, "abc", 8U);
    assert(memcmp(dst, "abc\0\0\0\0\0", 8U) == 0);
    assert(dst[8] == 0x55);
    const char *path = "/bin/cpp/probe.elf";
    assert(strcmp(voidc_strchr(path, '/'), "/bin/cpp/probe.elf") == 0);
    assert(strcmp(voidc_strrchr(path, '/'), "/probe.elf") == 0);
    assert(voidc_strchr(path, '\0') == path + strlen(path));
    assert(voidc_strrchr(path, 'z') == NULL);

    // 5. strtol (base 0/8/10/16, signs, endptr, overflow clamping) + atoi.
    char *end = NULL;
    assert(voidc_strtol("  -42xyz", &end, 10) == -42L);
    assert(strcmp(end, "xyz") == 0);
    assert(voidc_strtol("0x1aF", &end, 0) == 0x1aFL);
    assert(*end == '\0');
    assert(voidc_strtol("0755", &end, 0) == 0755L);
    assert(voidc_strtol("999999999999999999999999999999", &end, 10) == LONG_MAX);
    assert(voidc_strtol("-999999999999999999999999999999", &end, 10) == LONG_MIN);
    assert(voidc_strtol("notanumber", &end, 10) == 0L);
    assert(strcmp(end, "notanumber") == 0);
    assert(voidc_atoi(" +1234") == 1234);

    printf("PASS: userspace_libc_string_host (memmove overlap, high-bit strcmp, strncpy, strchr/rchr, strtol overflow)\n");
    return 0;
}
