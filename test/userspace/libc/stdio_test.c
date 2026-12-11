#include <assert.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern int voidc_snprintf(char *buf, size_t cap, const char *fmt, ...);

// ====== main ======

int main(void) {
    char buf[64];

    // 1. Basic format specifiers.
    int n = voidc_snprintf(buf, sizeof(buf), "VoidOS %d %u %x %X %s %c %%", -42, 1234U, 0xbeefU, 0xCAFEU, "ok", 'Z');
    assert(strcmp(buf, "VoidOS -42 1234 beef CAFE ok Z %") == 0);
    assert(n == (int)strlen(buf));

    // 2. 64-bit extremes (INT64_MIN, UINT64_MAX) and zero-padding.
    n = voidc_snprintf(buf, sizeof(buf), "%lld", (long long)INT64_MIN);
    assert(strcmp(buf, "-9223372036854775808") == 0);
    assert(n == 20);

    n = voidc_snprintf(buf, sizeof(buf), "%llu", (unsigned long long)UINT64_MAX);
    assert(strcmp(buf, "18446744073709551615") == 0);
    assert(n == 20);

    n = voidc_snprintf(buf, sizeof(buf), "%08x %04d", 0x1aU, -7);
    assert(strcmp(buf, "0000001a -007") == 0);
    assert(n == 13);

    // 3. Pointer and NULL string safety.
    n = voidc_snprintf(buf, sizeof(buf), "%s %p", (const char *)NULL, (const void *)(uintptr_t)0x401000ULL);
    assert(strcmp(buf, "(null) 0x401000") == 0);
    assert(n == 15);

    // 4. Truncation and zero-capacity buffer (must never overflow, must NUL-terminate).
    char tiny[5];
    memset(tiny, 0x55, sizeof(tiny));
    n = voidc_snprintf(tiny, sizeof(tiny), "hello_world");
    assert(n == 11);
    assert(strcmp(tiny, "hell") == 0);

    n = voidc_snprintf(tiny, 1U, "hello_world");
    assert(n == 11);
    assert(tiny[0] == '\0');

    n = voidc_snprintf(NULL, 0U, "hello_world");
    assert(n == 11);

    printf("PASS: userspace_libc_stdio_host (specifiers, INT64_MIN, padding, NULL, truncation, cap=0/1)\n");
    return 0;
}
