#include <errno.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/futex.h>
#include <sys/mman.h>
#include <unistd.h>
#include <voidos/syscall.h>

#ifndef __ATOMIC_RELAXED
#define __ATOMIC_RELAXED 0
#define __ATOMIC_ACQUIRE 2
#define __ATOMIC_RELEASE 3
#endif

#define PTHREAD_STACK_BYTES  65536U
#define PTHREAD_MAX_SLOTS    16U

typedef struct {
    uint64_t  TlsSelf;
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

static PTHREAD_SLOT thread_slots[PTHREAD_MAX_SLOTS];
static pthread_mutex_t thread_slots_lock = PTHREAD_MUTEX_INITIALIZER;

// ====== thread_trampoline_private ======

static void thread_trampoline_private(uint64_t ctx_addr) {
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

    void *stack = mmap(NULL, PTHREAD_STACK_BYTES, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (stack == MAP_FAILED) {
        return ENOMEM;
    }

    uintptr_t raw_top = (uintptr_t)stack + PTHREAD_STACK_BYTES;
    uintptr_t ctx_addr = (raw_top - sizeof(PTHREAD_CTX)) & ~(uintptr_t)15U;
    PTHREAD_CTX *ctx = (PTHREAD_CTX *)ctx_addr;
    ctx->TlsSelf = (uint64_t)ctx_addr;
    ctx->Start = start_routine;
    ctx->Arg = arg;
    ctx->RetVal = NULL;
    ctx->StackBase = stack;
    ctx->StackBytes = PTHREAD_STACK_BYTES;

    uintptr_t stack_top = (ctx_addr - 16U) & ~(uintptr_t)15U;
    struct {
        uint64_t EntryRip;
        uint64_t StackTop;
        uint64_t Arg;
        uint64_t FsBase;
    } create_args = {
        .EntryRip = (uint64_t)(uintptr_t)thread_trampoline_private,
        .StackTop = (uint64_t)stack_top,
        .Arg      = (uint64_t)ctx_addr,
        .FsBase   = (uint64_t)ctx_addr,
    };

    pthread_mutex_lock(&thread_slots_lock);
    size_t slot_idx = PTHREAD_MAX_SLOTS;
    for (size_t i = 0U; i < PTHREAD_MAX_SLOTS; ++i) {
        if (!thread_slots[i].Active) {
            slot_idx = i;
            break;
        }
    }
    if (slot_idx == PTHREAD_MAX_SLOTS) {
        pthread_mutex_unlock(&thread_slots_lock);
        (void)munmap(stack, PTHREAD_STACK_BYTES);
        return EAGAIN;
    }

    int64_t tid = void_syscall(SYS_THREAD_CREATE, (uint64_t)(uintptr_t)&create_args, 0UL, 0UL);
    if (tid <= 0) {
        pthread_mutex_unlock(&thread_slots_lock);
        (void)munmap(stack, PTHREAD_STACK_BYTES);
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
    for (size_t i = 0U; i < PTHREAD_MAX_SLOTS; ++i) {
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
            (void)futex_wait(&mutex->State, 2U, 0ULL);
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
        (void)futex_wake(&mutex->State, 1U);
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
    (void)futex_wait(&cond->Seq, seq, 0ULL);
    return pthread_mutex_lock(mutex);
}

int pthread_cond_signal(pthread_cond_t *cond) {
    if (!cond) {
        return EINVAL;
    }
    (void)__atomic_add_fetch(&cond->Seq, 1U, __ATOMIC_RELEASE);
    (void)futex_wake(&cond->Seq, 1U);
    return 0;
}

int pthread_cond_broadcast(pthread_cond_t *cond) {
    if (!cond) {
        return EINVAL;
    }
    (void)__atomic_add_fetch(&cond->Seq, 1U, __ATOMIC_RELEASE);
    (void)futex_wake(&cond->Seq, UINT32_MAX);
    return 0;
}
