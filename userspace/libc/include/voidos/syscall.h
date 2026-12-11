#ifndef VOIDC_VOIDOS_SYSCALL_H
#define VOIDC_VOIDOS_SYSCALL_H

#include <stdint.h>

#define SYS_EXIT           0UL
#define SYS_WRITE          1UL
#define SYS_YIELD          2UL
#define SYS_OPEN           6UL
#define SYS_READ           7UL
#define SYS_WRITE_FILE     8UL
#define SYS_CLOSE          9UL
#define SYS_UNLINK         10UL
#define SYS_WAIT_PID       12UL
#define SYS_LIST_DIR       13UL
#define SYS_SYNC           14UL
#define SYS_DISPLAY_INFO   16UL
#define SYS_INPUT_POLL     19UL
#define SYS_SHM_CREATE     20UL
#define SYS_SHM_MAP        21UL
#define SYS_SHM_UNMAP      22UL
#define SYS_SHM_PUBLISH    23UL
#define SYS_SHM_VIEW       24UL
#define SYS_GUI_WAIT       27UL
#define SYS_SYS_INFO       28UL
#define SYS_NET_RESOLVE    32UL
#define SYS_NET_TCP_OPEN   33UL
#define SYS_NET_TCP_SEND   34UL
#define SYS_NET_TCP_RECV   35UL
#define SYS_NET_TCP_CLOSE  36UL
#define SYS_MKDIR          37UL
#define SYS_RMDIR          38UL
#define SYS_RENAME         39UL
#define SYS_NET_TCP_LISTEN 40UL
#define SYS_NET_TCP_ACCEPT 41UL
#define SYS_MMAP           44UL
#define SYS_MUNMAP         45UL
#define SYS_MPROTECT       46UL
#define SYS_FUTEX_WAIT     47UL
#define SYS_FUTEX_WAKE     48UL
#define SYS_POLL           49UL
#define SYS_THREAD_CREATE  50UL
#define SYS_SET_FS_BASE    51UL
#define SYS_PIPE           52UL
#define SYS_STAT           53UL
#define SYS_GETPID         54UL
#define SYS_SLEEP_MS       55UL
#define SYS_CLOCK_REALTIME 56UL
#define SYS_LSEEK          57UL
#define SYS_FSTAT          58UL
#define SYS_DUP            59UL
#define SYS_FCNTL          60UL

#ifdef __cplusplus
extern "C" {
#endif

int64_t void_syscall(uint64_t number, uint64_t arg1, uint64_t arg2, uint64_t arg3);

#ifdef __cplusplus
}
#endif

#endif
