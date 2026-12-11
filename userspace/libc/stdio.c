#ifdef VOIDC_HOST_TEST
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#define VOIDC_VSNPRINTF_FN voidc_vsnprintf
#define VOIDC_SNPRINTF_FN  voidc_snprintf
#else
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#define VOIDC_VSNPRINTF_FN vsnprintf
#define VOIDC_SNPRINTF_FN  snprintf
#endif

typedef struct {
    char  *Buf;
    size_t Cap;
    size_t Pos;
} FMT_SINK;

// ====== sink_put_private ======

static void sink_put_private(FMT_SINK *sink, char ch) {
    if (sink->Buf
        && sink->Cap > 0U
        && sink->Pos + 1U < sink->Cap
    ) {
        sink->Buf[sink->Pos] = ch;
    }
    ++sink->Pos;
}

// ====== sink_pad_private ======

static void sink_pad_private(FMT_SINK *sink, size_t count, char pad_ch) {
    for (size_t i = 0U; i < count; ++i) {
        sink_put_private(sink, pad_ch);
    }
}

// ====== sink_put_str_private ======

static void sink_put_str_private(FMT_SINK *sink, const char *s, size_t width) {
    if (!s) {
        s = "(null)";
    }
    size_t len = strlen(s);
    if (width > len) {
        sink_pad_private(sink, width - len, ' ');
    }
    for (size_t i = 0U; i < len; ++i) {
        sink_put_private(sink, s[i]);
    }
}

// ====== sink_put_uint_private ======

static void sink_put_uint_private(
    FMT_SINK *sink,
    uint64_t val,
    unsigned int base,
    int upper,
    int neg,
    size_t width,
    char pad_ch
) {
    static const char lower_digits[] = "0123456789abcdef";
    static const char upper_digits[] = "0123456789ABCDEF";
    const char *digits = upper ? upper_digits : lower_digits;

    char tmp[32];
    size_t n = 0U;
    if (val == 0ULL) {
        tmp[n++] = '0';
    } else {
        while (val > 0ULL
            && n < sizeof(tmp)
        ) {
            tmp[n++] = digits[val % (uint64_t)base];
            val /= (uint64_t)base;
        }
    }

    size_t total_len = n + (neg ? 1U : 0U);
    if (neg
        && pad_ch == '0'
    ) {
        sink_put_private(sink, '-');
    }
    if (width > total_len) {
        sink_pad_private(sink, width - total_len, pad_ch);
    }
    if (neg
        && pad_ch != '0'
    ) {
        sink_put_private(sink, '-');
    }
    while (n > 0U) {
        sink_put_private(sink, tmp[--n]);
    }
}

// ====== vsnprintf ======

int VOIDC_VSNPRINTF_FN(char *buf, size_t cap, const char *fmt, va_list args) {
    FMT_SINK sink = {
        .Buf = buf,
        .Cap = cap,
        .Pos = 0U,
    };
    if (!fmt) {
        if (buf
            && cap > 0U
        ) {
            buf[0] = '\0';
        }
        return 0;
    }

    for (size_t i = 0U; fmt[i] != '\0'; ++i) {
        if (fmt[i] != '%') {
            sink_put_private(&sink, fmt[i]);
            continue;
        }
        ++i;
        if (fmt[i] == '\0') {
            break;
        }
        if (fmt[i] == '%') {
            sink_put_private(&sink, '%');
            continue;
        }

        char pad_ch = ' ';
        if (fmt[i] == '0') {
            pad_ch = '0';
            ++i;
        }
        size_t width = 0U;
        while (fmt[i] >= '0'
            && fmt[i] <= '9'
        ) {
            if (width < 1024U) {
                width = width * 10U + (size_t)(fmt[i] - '0');
            }
            ++i;
        }

        int is_long = 0;
        if (fmt[i] == 'l') {
            is_long = 1;
            ++i;
            if (fmt[i] == 'l') {
                is_long = 2;
                ++i;
            }
        } else if (fmt[i] == 'z') {
            is_long = 2;
            ++i;
        }

        char spec = fmt[i];
        if (spec == '\0') {
            break;
        }
        if (spec == 's') {
            const char *s = va_arg(args, const char *);
            sink_put_str_private(&sink, s, width);
        } else if (spec == 'c') {
            int ch = va_arg(args, int);
            if (width > 1U) {
                sink_pad_private(&sink, width - 1U, ' ');
            }
            sink_put_private(&sink, (char)ch);
        } else if (spec == 'd'
            || spec == 'i'
        ) {
            int64_t sv = 0;
            if (is_long >= 2) {
                sv = (int64_t)va_arg(args, long long);
            } else if (is_long == 1) {
                sv = (int64_t)va_arg(args, long);
            } else {
                sv = (int64_t)va_arg(args, int);
            }
            uint64_t mag = (sv < 0) ? (0ULL - (uint64_t)sv) : (uint64_t)sv;
            sink_put_uint_private(&sink, mag, 10U, 0, sv < 0, width, pad_ch);
        } else if (spec == 'u'
            || spec == 'x'
            || spec == 'X'
        ) {
            uint64_t uv = 0ULL;
            if (is_long >= 2) {
                uv = (uint64_t)va_arg(args, unsigned long long);
            } else if (is_long == 1) {
                uv = (uint64_t)va_arg(args, unsigned long);
            } else {
                uv = (uint64_t)va_arg(args, unsigned int);
            }
            unsigned int base = (spec == 'u') ? 10U : 16U;
            sink_put_uint_private(&sink, uv, base, spec == 'X', 0, width, pad_ch);
        } else if (spec == 'p') {
            uintptr_t ptr = (uintptr_t)va_arg(args, const void *);
            sink_put_private(&sink, '0');
            sink_put_private(&sink, 'x');
            sink_put_uint_private(&sink, (uint64_t)ptr, 16U, 0, 0, width, '0');
        } else {
            sink_put_private(&sink, '%');
            sink_put_private(&sink, spec);
        }
    }

    if (buf
        && cap > 0U
    ) {
        size_t nul_pos = (sink.Pos < cap) ? sink.Pos : (cap - 1U);
        buf[nul_pos] = '\0';
    }
    return (sink.Pos > (size_t)INT32_MAX) ? INT32_MAX : (int)sink.Pos;
}

// ====== snprintf ======

int VOIDC_SNPRINTF_FN(char *buf, size_t cap, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int written = VOIDC_VSNPRINTF_FN(buf, cap, fmt, args);
    va_end(args);
    return written;
}

#ifndef VOIDC_HOST_TEST

// ====== printf ======

int printf(const char *fmt, ...) {
    char buf[512];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    if (n <= 0) {
        return n;
    }
    size_t to_write = ((size_t)n < sizeof(buf)) ? (size_t)n : (sizeof(buf) - 1U);
    (void)write(STDOUT_FILENO, buf, to_write);
    return n;
}

// ====== puts ======

int puts(const char *s) {
    if (!s) {
        s = "(null)";
    }
    size_t len = strlen(s);
    if (len > 0U) {
        (void)write(STDOUT_FILENO, s, len);
    }
    char nl = '\n';
    (void)write(STDOUT_FILENO, &nl, 1U);
    return (int)len + 1;
}

// ====== putchar ======

int putchar(int c) {
    char ch = (char)c;
    return (write(STDOUT_FILENO, &ch, 1U) == 1) ? (int)(unsigned char)ch : -1;
}

#endif
