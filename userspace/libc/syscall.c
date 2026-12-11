#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <voidos/syscall.h>

#define VOIDC_MAX_ATEXIT 32U

static void (*atexit_handlers[VOIDC_MAX_ATEXIT])(void);
static size_t atexit_count = 0U;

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
        return MAP_FAILED;
    }
    uint64_t packed = ((uint64_t)(uint32_t)prot) | (((uint64_t)(uint32_t)flags) << 32);
    int64_t res = void_syscall(SYS_MMAP, (uint64_t)(uintptr_t)addr, (uint64_t)length, packed);
    if (res < 0) {
        return MAP_FAILED;
    }
    return (void *)(uintptr_t)res;
}

// ====== munmap ======

int munmap(void *addr, size_t length) {
    int64_t res = void_syscall(SYS_MUNMAP, (uint64_t)(uintptr_t)addr, (uint64_t)length, 0UL);
    return (res < 0) ? -1 : 0;
}

// ====== mprotect ======

int mprotect(void *addr, size_t length, int prot) {
    int64_t res = void_syscall(SYS_MPROTECT, (uint64_t)(uintptr_t)addr, (uint64_t)length, (uint64_t)(uint32_t)prot);
    return (res < 0) ? -1 : 0;
}

// ====== open ======

int open(const char *path, int flags, ...) {
    if (!path) {
        return -1;
    }
    size_t len = strlen(path);
    int64_t res = void_syscall(SYS_OPEN, (uint64_t)(uintptr_t)path, (uint64_t)len, (uint64_t)(uint32_t)flags);
    return (res < 0) ? -1 : (int)res;
}

// ====== read ======

ssize_t read(int fd, void *buf, size_t count) {
    if (fd < 0
        || (!buf && count > 0U)
    ) {
        return -1;
    }
    int64_t res = void_syscall(SYS_READ, (uint64_t)(uint32_t)fd, (uint64_t)(uintptr_t)buf, (uint64_t)count);
    return (res < 0) ? -1 : (ssize_t)res;
}

// ====== write ======

ssize_t write(int fd, const void *buf, size_t count) {
    if (fd < 0
        || (!buf && count > 0U)
    ) {
        return -1;
    }
    if (fd == STDOUT_FILENO
        || fd == STDERR_FILENO
    ) {
        int64_t res = void_syscall(SYS_WRITE, (uint64_t)(uintptr_t)buf, (uint64_t)count, 0UL);
        return (res < 0) ? -1 : (ssize_t)res;
    }
    int64_t res = void_syscall(SYS_WRITE_FILE, (uint64_t)(uint32_t)fd, (uint64_t)(uintptr_t)buf, (uint64_t)count);
    return (res < 0) ? -1 : (ssize_t)res;
}

// ====== close ======

int close(int fd) {
    if (fd < 0) {
        return -1;
    }
    int64_t res = void_syscall(SYS_CLOSE, (uint64_t)(uint32_t)fd, 0UL, 0UL);
    return (res < 0) ? -1 : 0;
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
