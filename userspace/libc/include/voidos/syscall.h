#ifndef VOIDC_VOIDOS_SYSCALL_H
#define VOIDC_VOIDOS_SYSCALL_H

#include <stdint.h>

#define SYS_EXIT        0UL
#define SYS_WRITE       1UL
#define SYS_YIELD       2UL
#define SYS_OPEN        6UL
#define SYS_READ        7UL
#define SYS_WRITE_FILE  8UL
#define SYS_CLOSE       9UL
#define SYS_MMAP        44UL
#define SYS_MUNMAP      45UL
#define SYS_MPROTECT    46UL

#ifdef __cplusplus
extern "C" {
#endif

int64_t void_syscall(uint64_t number, uint64_t arg1, uint64_t arg2, uint64_t arg3);

#ifdef __cplusplus
}
#endif

#endif
