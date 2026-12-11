#ifndef VOIDC_STDIO_H
#define VOIDC_STDIO_H

#include <stdarg.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

int vsnprintf(char *buf, size_t cap, const char *fmt, va_list args);
int snprintf(char *buf, size_t cap, const char *fmt, ...);
int printf(const char *fmt, ...);
int puts(const char *s);
int putchar(int c);
int rename(const char *old_path, const char *new_path);

#ifdef __cplusplus
}
#endif

#endif
