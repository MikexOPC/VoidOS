#include <errno.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/futex.h>
#include <sys/mman.h>
#include <unistd.h>
#include <voidos/syscall.h>

#ifndef __ATOMIC_RELAXED
#define __ATOMIC_RELAXED 0
#define __ATOMIC_ACQUIRE 2
#define __ATOMIC_RELEASE 3
#endif

#define PTHREAD_STACK_BYTES      65536U
#define PTHREAD_INIT_SLOTS       16U
// Safety ceiling to avoid unbounded metadata allocation from a single process.
#define PTHREAD_MAX_SLOTS_CAP    1024U

typedef struct {
    uint64_t  TlsSelf;
    void     *EhStack;
    int       Errno;
    uint32_t  Reserved;
    void    *(*Start)(void *);
    void     *Arg;
    void     *RetVal;
    void     *StackBase;
    size_t    StackBytes;
} PTHREAD_CTX;

typedef struct {
    pthread_t    Tid;
    PTHREAD_CTX *Ctx;
    uint32_t     Active;
} PTHREAD_SLOT;

static PTHREAD_CTX main_tcb;
static PTHREAD_SLOT *thread_slots = NULL;
static size_t thread_slots_cap = 0U;
static pthread_mutex_t thread_slots_lock = PTHREAD_MUTEX_INITIALIZER;

extern const uint8_t __tdata_start[];
extern const uint8_t __tdata_end[];
extern const uint8_t __tbss_end[];

// ====== tls_sizes_private ======

// ELF TLS Spec §3.4.2 (x86-64 Variant II): static TLS lives at negative offsets below TP (FS base).
static void tls_sizes_private(size_t *filesz_out, size_t *alloc_out) {
    uintptr_t s = (uintptr_t)__tdata_start;
    uintptr_t e_data = (uintptr_t)__tdata_end;
    uintptr_t e_bss = (uintptr_t)__tbss_end;
    size_t filesz = (e_data > s) ? (size_t)(e_data - s) : 0U;
    size_t memsz = (e_bss > s) ? (size_t)(e_bss - s) : filesz;
    size_t aligned = (memsz + 15U) & ~(size_t)15U;
    *filesz_out = filesz;
    *alloc_out = aligned;
}

// ====== tls_populate_block_private ======

static void tls_populate_block_private(uintptr_t tcb_addr, size_t filesz, size_t alloc_bytes) {
    if (alloc_bytes == 0U) {
        return;
    }
    uint8_t *tls_base = (uint8_t *)(tcb_addr - alloc_bytes);
    if (filesz > 0U) {
        memcpy(tls_base, __tdata_start, filesz);
    }
    if (alloc_bytes > filesz) {
        memset(tls_base + filesz, 0, alloc_bytes - filesz);
    }
}

// ====== current_tcb_private ======

static PTHREAD_CTX *current_tcb_private(void) {
    uint64_t self = 0ULL;
    __asm__ volatile("mov %%fs:0, %0" : "=r"(self));
    if (self == 0ULL) {
        return &main_tcb;
    }
    return (PTHREAD_CTX *)(uintptr_t)self;
}

// ====== __voidc_tls_init_main ======

void __voidc_tls_init_main(void) {
    size_t filesz = 0U;
    size_t alloc_bytes = 0U;
    tls_sizes_private(&filesz, &alloc_bytes);
    if (alloc_bytes == 0U) {
        memset(&main_tcb, 0, sizeof(main_tcb));
        main_tcb.TlsSelf = (uint64_t)(uintptr_t)&main_tcb;
        (void)void_syscall(SYS_SET_FS_BASE, main_tcb.TlsSelf, 0UL, 0UL);
        return;
    }
    size_t map_bytes = (alloc_bytes + sizeof(PTHREAD_CTX) + 4095U) & ~(size_t)4095U;
    void *region = mmap(NULL, map_bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (region == MAP_FAILED) {
        memset(&main_tcb, 0, sizeof(main_tcb));
        main_tcb.TlsSelf = (uint64_t)(uintptr_t)&main_tcb;
        (void)void_syscall(SYS_SET_FS_BASE, main_tcb.TlsSelf, 0UL, 0UL);
        return;
    }
    uintptr_t tcb_addr = ((uintptr_t)region + alloc_bytes + 15U) & ~(uintptr_t)15U;
    tls_populate_block_private(tcb_addr, filesz, alloc_bytes);
    PTHREAD_CTX *tcb = (PTHREAD_CTX *)tcb_addr;
    memset(tcb, 0, sizeof(*tcb));
    tcb->TlsSelf = (uint64_t)tcb_addr;
    (void)void_syscall(SYS_SET_FS_BASE, tcb->TlsSelf, 0UL, 0UL);
}

// ====== __voidc_errno_location ======

int *__voidc_errno_location(void) {
    return &current_tcb_private()->Errno;
}

// ====== __voidc_eh_stack_slot ======

void **__voidc_eh_stack_slot(void) {
    return &current_tcb_private()->EhStack;
}

// ====== thread_slots_grow_locked_private ======

static int thread_slots_grow_locked_private(void) {
    if (thread_slots_cap >= PTHREAD_MAX_SLOTS_CAP) {
        return 0;
    }
    size_t next_cap = thread_slots_cap ? (thread_slots_cap * 2U) : PTHREAD_INIT_SLOTS;
    if (next_cap > PTHREAD_MAX_SLOTS_CAP) {
        next_cap = PTHREAD_MAX_SLOTS_CAP;
    }
    PTHREAD_SLOT *fresh = (PTHREAD_SLOT *)calloc(next_cap, sizeof(PTHREAD_SLOT));
    if (!fresh) {
        return 0;
    }
    if (thread_slots && thread_slots_cap > 0U) {
        memcpy(fresh, thread_slots, thread_slots_cap * sizeof(PTHREAD_SLOT));
        free(thread_slots);
    }
    thread_slots = fresh;
    thread_slots_cap = next_cap;
    return 1;
}

extern void __voidc_thread_entry(void);

// ====== __voidc_thread_trampoline ======

void __voidc_thread_trampoline(uint64_t ctx_addr) {
    PTHREAD_CTX *ctx = (PTHREAD_CTX *)(uintptr_t)ctx_addr;
    if (ctx
        && ctx->Start
    ) {
        ctx->RetVal = ctx->Start(ctx->Arg);
    }
    _exit(0);
}

// ====== pthread_create ======

int pthread_create(pthread_t *thread, const void *attr, void *(*start_routine)(void *), void *arg) {
    (void)attr;
    if (!thread
        || !start_routine
    ) {
        return EINVAL;
    }

    size_t tls_filesz = 0U;
    size_t tls_alloc = 0U;
    tls_sizes_private(&tls_filesz, &tls_alloc);
    size_t stack_bytes = (PTHREAD_STACK_BYTES + tls_alloc + 4095U) & ~(size_t)4095U;

    void *stack = mmap(NULL, stack_bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (stack == MAP_FAILED) {
        return ENOMEM;
    }

    uintptr_t raw_top = (uintptr_t)stack + stack_bytes;
    uintptr_t ctx_addr = (raw_top - sizeof(PTHREAD_CTX)) & ~(uintptr_t)15U;
    tls_populate_block_private(ctx_addr, tls_filesz, tls_alloc);
    PTHREAD_CTX *ctx = (PTHREAD_CTX *)ctx_addr;
    memset(ctx, 0, sizeof(*ctx));
    ctx->TlsSelf = (uint64_t)ctx_addr;
    ctx->Start = start_routine;
    ctx->Arg = arg;
    ctx->RetVal = NULL;
    ctx->StackBase = stack;
    ctx->StackBytes = stack_bytes;

    uintptr_t stack_top = (ctx_addr - tls_alloc - 16U) & ~(uintptr_t)15U;
    struct {
        uint64_t EntryRip;
        uint64_t StackTop;
        uint64_t Arg;
        uint64_t FsBase;
    } create_args = {
        .EntryRip = (uint64_t)(uintptr_t)__voidc_thread_entry,
        .StackTop = (uint64_t)stack_top,
        .Arg      = (uint64_t)ctx_addr,
        .FsBase   = (uint64_t)ctx_addr,
    };

    pthread_mutex_lock(&thread_slots_lock);
    size_t slot_idx = thread_slots_cap;
    for (size_t i = 0U; i < thread_slots_cap; ++i) {
        if (!thread_slots[i].Active) {
            slot_idx = i;
            break;
        }
    }
    if (slot_idx == thread_slots_cap) {
        if (!thread_slots_grow_locked_private()) {
            pthread_mutex_unlock(&thread_slots_lock);
            (void)munmap(stack, stack_bytes);
            return EAGAIN;
        }
        for (size_t i = 0U; i < thread_slots_cap; ++i) {
            if (!thread_slots[i].Active) {
                slot_idx = i;
                break;
            }
        }
    }

    int64_t tid = void_syscall(SYS_THREAD_CREATE, (uint64_t)(uintptr_t)&create_args, 0UL, 0UL);
    if (tid <= 0) {
        pthread_mutex_unlock(&thread_slots_lock);
        (void)munmap(stack, stack_bytes);
        return EAGAIN;
    }

    thread_slots[slot_idx].Tid = (pthread_t)tid;
    thread_slots[slot_idx].Ctx = ctx;
    thread_slots[slot_idx].Active = 1U;
    pthread_mutex_unlock(&thread_slots_lock);

    *thread = (pthread_t)tid;
    return 0;
}

// ====== pthread_join ======

int pthread_join(pthread_t thread, void **retval) {
    if (thread == 0ULL) {
        return EINVAL;
    }
    struct {
        uint32_t ExitKind;
        uint32_t Reserved;
        uint64_t ExitCode;
        uint64_t FaultVector;
    } status = {0, 0, 0, 0};

    for (;;) {
        int64_t res = void_syscall(SYS_WAIT_PID, (uint64_t)thread, (uint64_t)(uintptr_t)&status, 0UL);
        if (res == 0) {
            break;
        }
        if (res == -6) {
            (void)sched_yield();
            continue;
        }
        return EINVAL;
    }

    void *stack_to_free = NULL;
    size_t stack_bytes = 0U;
    void *ret = NULL;

    pthread_mutex_lock(&thread_slots_lock);
    for (size_t i = 0U; i < thread_slots_cap; ++i) {
        if (thread_slots[i].Active
            && thread_slots[i].Tid == thread
        ) {
            if (thread_slots[i].Ctx) {
                ret = thread_slots[i].Ctx->RetVal;
                stack_to_free = thread_slots[i].Ctx->StackBase;
                stack_bytes = thread_slots[i].Ctx->StackBytes;
            }
            thread_slots[i].Active = 0U;
            thread_slots[i].Tid = 0ULL;
            thread_slots[i].Ctx = NULL;
            break;
        }
    }
    pthread_mutex_unlock(&thread_slots_lock);

    if (retval) {
        *retval = ret;
    }
    if (stack_to_free
        && stack_bytes > 0U
    ) {
        (void)munmap(stack_to_free, stack_bytes);
    }
    return 0;
}

// ====== pthread_mutex ======

int pthread_mutex_init(pthread_mutex_t *mutex, const void *attr) {
    (void)attr;
    if (!mutex) {
        return EINVAL;
    }
    __atomic_store_n(&mutex->State, 0U, __ATOMIC_RELAXED);
    return 0;
}

int pthread_mutex_destroy(pthread_mutex_t *mutex) {
    if (!mutex) {
        return EINVAL;
    }
    return 0;
}

int pthread_mutex_trylock(pthread_mutex_t *mutex) {
    if (!mutex) {
        return EINVAL;
    }
    uint32_t expected = 0U;
    if (__atomic_compare_exchange_n(&mutex->State, &expected, 1U, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) {
        return 0;
    }
    return EAGAIN;
}

int pthread_mutex_lock(pthread_mutex_t *mutex) {
    if (!mutex) {
        return EINVAL;
    }
    uint32_t expected = 0U;
    if (__atomic_compare_exchange_n(&mutex->State, &expected, 1U, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) {
        return 0;
    }
    for (;;) {
        if (expected == 2U
            || __atomic_compare_exchange_n(&mutex->State, &expected, 2U, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)
        ) {
            (void)void_syscall(SYS_FUTEX_WAIT, (uint64_t)(uintptr_t)&mutex->State, 2ULL, 0ULL);
        }
        expected = 0U;
        if (__atomic_compare_exchange_n(&mutex->State, &expected, 2U, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) {
            return 0;
        }
    }
}

int pthread_mutex_unlock(pthread_mutex_t *mutex) {
    if (!mutex) {
        return EINVAL;
    }
    uint32_t prev = __atomic_exchange_n(&mutex->State, 0U, __ATOMIC_RELEASE);
    if (prev == 2U) {
        (void)void_syscall(SYS_FUTEX_WAKE, (uint64_t)(uintptr_t)&mutex->State, 1ULL, 0ULL);
    }
    return 0;
}

// ====== pthread_cond ======

int pthread_cond_init(pthread_cond_t *cond, const void *attr) {
    (void)attr;
    if (!cond) {
        return EINVAL;
    }
    __atomic_store_n(&cond->Seq, 0U, __ATOMIC_RELAXED);
    return 0;
}

int pthread_cond_destroy(pthread_cond_t *cond) {
    if (!cond) {
        return EINVAL;
    }
    return 0;
}

int pthread_cond_wait(pthread_cond_t *cond, pthread_mutex_t *mutex) {
    if (!cond
        || !mutex
    ) {
        return EINVAL;
    }
    uint32_t seq = __atomic_load_n(&cond->Seq, __ATOMIC_ACQUIRE);
    (void)pthread_mutex_unlock(mutex);
    (void)void_syscall(SYS_FUTEX_WAIT, (uint64_t)(uintptr_t)&cond->Seq, (uint64_t)seq, 0ULL);
    return pthread_mutex_lock(mutex);
}

int pthread_cond_signal(pthread_cond_t *cond) {
    if (!cond) {
        return EINVAL;
    }
    (void)__atomic_add_fetch(&cond->Seq, 1U, __ATOMIC_RELEASE);
    (void)void_syscall(SYS_FUTEX_WAKE, (uint64_t)(uintptr_t)&cond->Seq, 1ULL, 0ULL);
    return 0;
}

int pthread_cond_broadcast(pthread_cond_t *cond) {
    if (!cond) {
        return EINVAL;
    }
    (void)__atomic_add_fetch(&cond->Seq, 1U, __ATOMIC_RELEASE);
    (void)void_syscall(SYS_FUTEX_WAKE, (uint64_t)(uintptr_t)&cond->Seq, (uint64_t)UINT32_MAX, 0ULL);
    return 0;
}
