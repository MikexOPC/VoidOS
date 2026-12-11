#ifndef VOIDC_SYS_MMAN_H
#define VOIDC_SYS_MMAN_H

#include <stddef.h>
#include <stdint.h>

#define PROT_NONE      0U
#define PROT_READ      1U
#define PROT_WRITE     2U
#define PROT_EXEC      4U

#define MAP_PRIVATE    0x02U
#define MAP_FIXED      0x10U
#define MAP_ANONYMOUS  0x20U

#define MAP_FAILED     ((void *)(-1L))

#ifdef __cplusplus
extern "C" {
#endif

void *mmap(void *addr, size_t length, int prot, int flags, int fd, int64_t offset);
int munmap(void *addr, size_t length);
int mprotect(void *addr, size_t length, int prot);

#ifdef __cplusplus
}
#endif

#endif
