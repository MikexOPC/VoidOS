#ifndef VOIDC_STDLIB_H
#define VOIDC_STDLIB_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    size_t Allocations;
    size_t Releases;
    size_t LiveBytes;
    size_t PeakBytes;
    size_t MappedBytes;
    size_t UnmapErrors;
} VOIDC_HEAP_STATS;

void voidc_heap_stats(VOIDC_HEAP_STATS *out);

void *malloc(size_t size);
void *calloc(size_t nmemb, size_t size);
void *realloc(void *ptr, size_t size);
void free(void *ptr);

long strtol(const char *nptr, char **endptr, int base);
int atoi(const char *nptr);

int atexit(void (*func)(void));
void exit(int status) __attribute__((noreturn));
void abort(void) __attribute__((noreturn));

char *getenv(const char *name);
int setenv(const char *name, const char *value, int overwrite);
int unsetenv(const char *name);

#ifdef __cplusplus
}
#endif

#endif
