#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/futex.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <voidos/syscall.h>

#define VOIDC_MAX_ATEXIT 32U

static void (*atexit_handlers[VOIDC_MAX_ATEXIT])(void);
static size_t atexit_count = 0U;

extern int voidc_sock_is_fd(int fd);
extern int voidc_sock_close(int fd);
extern ssize_t recv(int sockfd, void *buf, size_t len, int flags);
extern ssize_t send(int sockfd, const void *buf, size_t len, int flags);

// ====== void_syscall ======

// Intel SDM Vol. 2B, SYSCALL: rax=number, rdi/rsi/rdx=args, rcx/r11 clobbered.
int64_t void_syscall(uint64_t number, uint64_t arg1, uint64_t arg2, uint64_t arg3) {
    int64_t result;
    __asm__ volatile(
        "syscall"
        : "=a"(result)
        : "a"(number), "D"(arg1), "S"(arg2), "d"(arg3)
        : "rcx", "r11", "memory"
    );
    return result;
}

// ====== mmap ======

void *mmap(void *addr, size_t length, int prot, int flags, int fd, int64_t offset) {
    if (length == 0U
        || fd != -1
        || offset != 0
    ) {
        errno = EINVAL;
        return MAP_FAILED;
    }
    uint64_t packed = ((uint64_t)(uint32_t)prot) | (((uint64_t)(uint32_t)flags) << 32);
    int64_t res = void_syscall(SYS_MMAP, (uint64_t)(uintptr_t)addr, (uint64_t)length, packed);
    if (res < 0) {
        errno = ENOMEM;
        return MAP_FAILED;
    }
    return (void *)(uintptr_t)res;
}

// ====== munmap ======

int munmap(void *addr, size_t length) {
    int64_t res = void_syscall(SYS_MUNMAP, (uint64_t)(uintptr_t)addr, (uint64_t)length, 0UL);
    if (res < 0) {
        errno = EINVAL;
        return -1;
    }
    return 0;
}

// ====== mprotect ======

int mprotect(void *addr, size_t length, int prot) {
    int64_t res = void_syscall(SYS_MPROTECT, (uint64_t)(uintptr_t)addr, (uint64_t)length, (uint64_t)(uint32_t)prot);
    if (res < 0) {
        errno = EACCES;
        return -1;
    }
    return 0;
}

// ====== open ======

int open(const char *path, int flags, ...) {
    if (!path) {
        errno = EINVAL;
        return -1;
    }
    size_t len = strlen(path);
    int64_t res = void_syscall(SYS_OPEN, (uint64_t)(uintptr_t)path, (uint64_t)len, (uint64_t)(uint32_t)flags);
    if (res < 0) {
        errno = ((flags & (O_CREAT | O_WRONLY | O_RDWR)) != 0) ? EACCES : ENOENT;
        return -1;
    }
    return (int)res;
}

// ====== read ======

ssize_t read(int fd, void *buf, size_t count) {
    if (fd < 0
        || (!buf && count > 0U)
    ) {
        errno = (fd < 0) ? EBADF : EINVAL;
        return -1;
    }
    if (voidc_sock_is_fd(fd)) {
        return recv(fd, buf, count, 0);
    }
    int64_t res = void_syscall(SYS_READ, (uint64_t)(uint32_t)fd, (uint64_t)(uintptr_t)buf, (uint64_t)count);
    if (res < 0) {
        errno = (res == -6) ? EAGAIN : EIO;
        return -1;
    }
    return (ssize_t)res;
}

// ====== write ======

ssize_t write(int fd, const void *buf, size_t count) {
    if (fd < 0
        || (!buf && count > 0U)
    ) {
        errno = (fd < 0) ? EBADF : EINVAL;
        return -1;
    }
    if (voidc_sock_is_fd(fd)) {
        return send(fd, buf, count, 0);
    }
    int64_t res = 0;
    if (fd == STDOUT_FILENO
        || fd == STDERR_FILENO
    ) {
        res = void_syscall(SYS_WRITE, (uint64_t)(uintptr_t)buf, (uint64_t)count, 0UL);
    } else {
        res = void_syscall(SYS_WRITE_FILE, (uint64_t)(uint32_t)fd, (uint64_t)(uintptr_t)buf, (uint64_t)count);
    }
    if (res < 0) {
        errno = (res == -6) ? EAGAIN : EIO;
        return -1;
    }
    return (ssize_t)res;
}

// ====== pipe ======

int pipe(int fds[2]) {
    if (!fds) {
        errno = EINVAL;
        return -1;
    }
    int32_t raw[2] = { -1, -1 };
    int64_t res = void_syscall(SYS_PIPE, (uint64_t)(uintptr_t)raw, 0UL, 0UL);
    if (res < 0) {
        errno = EMFILE;
        return -1;
    }
    fds[0] = (int)raw[0];
    fds[1] = (int)raw[1];
    return 0;
}

// ====== getpid ======

pid_t getpid(void) {
    int64_t res = void_syscall(SYS_GETPID, 0UL, 0UL, 0UL);
    if (res < 0) {
        errno = EINVAL;
        return -1;
    }
    return (pid_t)res;
}

// ====== stat ======

int stat(const char *path, struct stat *st) {
    if (!path
        || !st
    ) {
        errno = EINVAL;
        return -1;
    }
    size_t len = strlen(path);
    int64_t res = void_syscall(SYS_STAT, (uint64_t)(uintptr_t)path, (uint64_t)len, (uint64_t)(uintptr_t)st);
    if (res < 0) {
        errno = ENOENT;
        return -1;
    }
    return 0;
}

// ====== fstat ======

int fstat(int fd, struct stat *st) {
    if (fd < 0
        || !st
    ) {
        errno = (fd < 0) ? EBADF : EINVAL;
        return -1;
    }
    int64_t res = void_syscall(SYS_FSTAT, (uint64_t)(uint32_t)fd, (uint64_t)(uintptr_t)st, 0UL);
    if (res < 0) {
        errno = EBADF;
        return -1;
    }
    return 0;
}

// ====== lseek ======

off_t lseek(int fd, off_t offset, int whence) {
    if (fd < 0) {
        errno = EBADF;
        return (off_t)-1;
    }
    int64_t res = void_syscall(SYS_LSEEK, (uint64_t)(uint32_t)fd, (uint64_t)offset, (uint64_t)(uint32_t)whence);
    if (res < 0) {
        errno = EINVAL;
        return (off_t)-1;
    }
    return (off_t)res;
}

// ====== dup / dup2 ======

int dup(int oldfd) {
    if (oldfd < 0) {
        errno = EBADF;
        return -1;
    }
    int64_t res = void_syscall(SYS_DUP, (uint64_t)(uint32_t)oldfd, 0UL, 0UL);
    if (res < 0) {
        errno = EBADF;
        return -1;
    }
    return (int)res;
}

int dup2(int oldfd, int newfd) {
    if (oldfd < 0
        || newfd < 0
    ) {
        errno = EBADF;
        return -1;
    }
    int64_t res = void_syscall(SYS_DUP, (uint64_t)(uint32_t)oldfd, (uint64_t)(uint32_t)newfd, 0UL);
    if (res < 0) {
        errno = EBADF;
        return -1;
    }
    return (int)res;
}

// ====== fcntl ======

int fcntl(int fd, int cmd, ...) {
    if (fd < 0) {
        errno = EBADF;
        return -1;
    }
    uint64_t arg = 0ULL;
    if (cmd == F_SETFL
        || cmd == F_SETFD
        || cmd == F_DUPFD
    ) {
        va_list ap;
        va_start(ap, cmd);
        arg = (uint64_t)(uint32_t)va_arg(ap, int);
        va_end(ap);
    }
    int64_t res = void_syscall(SYS_FCNTL, (uint64_t)(uint32_t)fd, (uint64_t)(uint32_t)cmd, arg);
    if (res < 0) {
        errno = EINVAL;
        return -1;
    }
    return (int)res;
}

// ====== close ======

int close(int fd) {
    if (fd < 0) {
        errno = EBADF;
        return -1;
    }
    if (voidc_sock_is_fd(fd)) {
        return voidc_sock_close(fd);
    }
    int64_t res = void_syscall(SYS_CLOSE, (uint64_t)(uint32_t)fd, 0UL, 0UL);
    if (res < 0) {
        errno = EIO;
        return -1;
    }
    return 0;
}

// ====== unlink ======

int unlink(const char *path) {
    if (!path) {
        errno = EINVAL;
        return -1;
    }
    int64_t res = void_syscall(SYS_UNLINK, (uint64_t)(uintptr_t)path, (uint64_t)strlen(path), 0UL);
    if (res < 0) {
        errno = ENOENT;
        return -1;
    }
    return 0;
}

// ====== mkdir ======

int mkdir(const char *path, mode_t mode) {
    (void)mode;
    if (!path) {
        errno = EINVAL;
        return -1;
    }
    int64_t res = void_syscall(SYS_MKDIR, (uint64_t)(uintptr_t)path, (uint64_t)strlen(path), 0UL);
    if (res < 0) {
        errno = EIO;
        return -1;
    }
    return 0;
}

// ====== rmdir ======

int rmdir(const char *path) {
    if (!path) {
        errno = EINVAL;
        return -1;
    }
    int64_t res = void_syscall(SYS_RMDIR, (uint64_t)(uintptr_t)path, (uint64_t)strlen(path), 0UL);
    if (res < 0) {
        errno = ENOENT;
        return -1;
    }
    return 0;
}

// ====== rename ======

int rename(const char *old_path, const char *new_path) {
    if (!old_path
        || !new_path
    ) {
        errno = EINVAL;
        return -1;
    }
    struct {
        uint64_t OldPtr;
        uint64_t OldLen;
        uint64_t NewPtr;
        uint64_t NewLen;
    } args = {
        .OldPtr = (uint64_t)(uintptr_t)old_path,
        .OldLen = (uint64_t)strlen(old_path),
        .NewPtr = (uint64_t)(uintptr_t)new_path,
        .NewLen = (uint64_t)strlen(new_path),
    };
    int64_t res = void_syscall(SYS_RENAME, (uint64_t)(uintptr_t)&args, 0UL, 0UL);
    if (res < 0) {
        errno = EIO;
        return -1;
    }
    return 0;
}

// ====== clock_gettime ======

int clock_gettime(clockid_t clk_id, struct timespec *tp) {
    if (!tp
        || (clk_id != CLOCK_MONOTONIC && clk_id != CLOCK_REALTIME)
    ) {
        errno = EINVAL;
        return -1;
    }
    if (clk_id == CLOCK_REALTIME) {
        int64_t rt_ms = void_syscall(SYS_CLOCK_REALTIME, 0UL, 0UL, 0UL);
        if (rt_ms < 0) {
            errno = EIO;
            return -1;
        }
        tp->tv_sec = (time_t)((uint64_t)rt_ms / 1000ULL);
        tp->tv_nsec = (int64_t)(((uint64_t)rt_ms % 1000ULL) * 1000000ULL);
        return 0;
    }
    uint64_t sys_info_words[8] = {0};
    int64_t res = void_syscall(SYS_SYS_INFO, (uint64_t)(uintptr_t)sys_info_words, 0UL, 0UL);
    if (res < 0) {
        errno = EIO;
        return -1;
    }
    // X86_SYS_INFO layout: [4] = UptimeMs.
    uint64_t uptime_ms = sys_info_words[4];
    tp->tv_sec = (time_t)(uptime_ms / 1000ULL);
    tp->tv_nsec = (int64_t)((uptime_ms % 1000ULL) * 1000000ULL);
    return 0;
}

// ====== nanosleep / usleep / sleep ======

int nanosleep(const struct timespec *req, struct timespec *rem) {
    if (!req
        || req->tv_sec < 0
        || req->tv_nsec < 0
        || req->tv_nsec >= 1000000000LL
    ) {
        errno = EINVAL;
        return -1;
    }
    uint64_t total_ms = (uint64_t)req->tv_sec * 1000ULL + (uint64_t)((req->tv_nsec + 999999LL) / 1000000LL);
    while (total_ms > 0ULL) {
        uint64_t chunk = total_ms > 60000ULL ? 60000ULL : total_ms;
        (void)void_syscall(SYS_SLEEP_MS, chunk, 0UL, 0UL);
        total_ms -= chunk;
    }
    if (rem) {
        rem->tv_sec = 0;
        rem->tv_nsec = 0;
    }
    return 0;
}

int usleep(useconds_t usec) {
    struct timespec req = {
        .tv_sec = (time_t)(usec / 1000000U),
        .tv_nsec = (int64_t)((usec % 1000000U) * 1000U),
    };
    return nanosleep(&req, NULL);
}

unsigned int sleep(unsigned int seconds) {
    struct timespec req = { (time_t)seconds, 0 };
    (void)nanosleep(&req, NULL);
    return 0U;
}

// ====== futex_wait ======

int futex_wait(const volatile uint32_t *uaddr, uint32_t expected, uint64_t timeout_ms) {
    if (!uaddr
        || (((uintptr_t)uaddr) & 3U) != 0U
    ) {
        errno = EINVAL;
        return -1;
    }
    int64_t res = void_syscall(SYS_FUTEX_WAIT, (uint64_t)(uintptr_t)uaddr, (uint64_t)expected, timeout_ms);
    if (res == 0) {
        return 0;
    }
    if (res == -6) {
        errno = EAGAIN;
    } else if (res == -9) {
        errno = ETIMEDOUT;
    } else {
        errno = EINVAL;
    }
    return -1;
}

// ====== futex_wake ======

int futex_wake(const volatile uint32_t *uaddr, uint32_t max_wake) {
    if (!uaddr
        || (((uintptr_t)uaddr) & 3U) != 0U
    ) {
        errno = EINVAL;
        return -1;
    }
    int64_t res = void_syscall(SYS_FUTEX_WAKE, (uint64_t)(uintptr_t)uaddr, (uint64_t)max_wake, 0UL);
    if (res < 0) {
        errno = EINVAL;
        return -1;
    }
    return (int)res;
}

// ====== poll ======

int poll(struct pollfd *fds, nfds_t nfds, int timeout_ms) {
    if (nfds > 0U
        && !fds
    ) {
        errno = EINVAL;
        return -1;
    }
    uint64_t start_ms = 0ULL;
    if (timeout_ms > 0) {
        struct timespec ts = {0, 0};
        if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
            start_ms = (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000LL);
        }
    }
    for (;;) {
        int64_t rem_ms = -1;
        if (timeout_ms == 0) {
            rem_ms = 0;
        } else if (timeout_ms > 0) {
            struct timespec now = {0, 0};
            uint64_t now_ms = start_ms;
            if (clock_gettime(CLOCK_MONOTONIC, &now) == 0) {
                now_ms = (uint64_t)now.tv_sec * 1000ULL + (uint64_t)(now.tv_nsec / 1000000LL);
            }
            if (now_ms >= start_ms + (uint64_t)timeout_ms) {
                rem_ms = 0;
            } else {
                rem_ms = (int64_t)((start_ms + (uint64_t)timeout_ms) - now_ms);
            }
        }
        int64_t ready = void_syscall(SYS_POLL, (uint64_t)(uintptr_t)fds, (uint64_t)nfds, (uint64_t)rem_ms);
        if (ready < 0) {
            errno = EINVAL;
            return -1;
        }
        if (ready > 0
            || rem_ms == 0
        ) {
            return (int)ready;
        }
    }
}

// ====== sched_yield ======

int sched_yield(void) {
    (void)void_syscall(SYS_YIELD, 0UL, 0UL, 0UL);
    return 0;
}

// ====== atexit ======

int atexit(void (*func)(void)) {
    if (!func
        || atexit_count >= VOIDC_MAX_ATEXIT
    ) {
        return -1;
    }
    atexit_handlers[atexit_count++] = func;
    return 0;
}

// ====== _exit ======

void _exit(int status) {
    (void)void_syscall(SYS_EXIT, (uint64_t)(int64_t)status, 0UL, 0UL);
    for (;;) {
        __asm__ volatile("ud2");
    }
}

// ====== exit ======

void exit(int status) {
    while (atexit_count > 0U) {
        --atexit_count;
        if (atexit_handlers[atexit_count]) {
            atexit_handlers[atexit_count]();
        }
    }
    _exit(status);
}

// ====== abort ======

void abort(void) {
    _exit(134);
}
