#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>

// Itanium C++ ABI §3.3.5: DSO handle and global destructor registration.
extern "C" {

void *__dso_handle = nullptr;

struct CxaAtExitEntry {
    void (*Destructor)(void *);
    void  *Arg;
    void  *Dso;
};

static constexpr size_t MAX_CXA_ATEXIT = 64U;
static CxaAtExitEntry cxa_entries[MAX_CXA_ATEXIT];
static size_t cxa_count = 0U;
static bool cxa_registered = false;

static void cxa_run_all(void) {
    while (cxa_count > 0U) {
        --cxa_count;
        if (cxa_entries[cxa_count].Destructor != nullptr) {
            cxa_entries[cxa_count].Destructor(cxa_entries[cxa_count].Arg);
        }
    }
}

// ====== __cxa_atexit ======

int __cxa_atexit(void (*destructor)(void *), void *arg, void *dso) {
    if (destructor == nullptr
        || cxa_count >= MAX_CXA_ATEXIT
    ) {
        return -1;
    }
    if (!cxa_registered) {
        cxa_registered = true;
        (void)atexit(cxa_run_all);
    }
    cxa_entries[cxa_count].Destructor = destructor;
    cxa_entries[cxa_count].Arg = arg;
    cxa_entries[cxa_count].Dso = dso;
    ++cxa_count;
    return 0;
}

// ====== __cxa_pure_virtual ======

void __cxa_pure_virtual(void) {
    abort();
}

// ====== __cxa_guard_acquire / release / abort ======

// Itanium C++ ABI §3.3.2: low byte = 1 once initialized, byte 1 = in-progress lock.
int __cxa_guard_acquire(uint64_t *guard) {
    uint8_t *bytes = reinterpret_cast<uint8_t *>(guard);
    for (;;) {
        if (__atomic_load_n(&bytes[0], __ATOMIC_ACQUIRE) != 0U) {
            return 0;
        }
        uint8_t expected = 0U;
        if (__atomic_compare_exchange_n(&bytes[1], &expected, 1U, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) {
            if (__atomic_load_n(&bytes[0], __ATOMIC_ACQUIRE) != 0U) {
                __atomic_store_n(&bytes[1], 0U, __ATOMIC_RELEASE);
                return 0;
            }
            return 1;
        }
        (void)sched_yield();
    }
}

void __cxa_guard_release(uint64_t *guard) {
    uint8_t *bytes = reinterpret_cast<uint8_t *>(guard);
    __atomic_store_n(&bytes[0], 1U, __ATOMIC_RELEASE);
    __atomic_store_n(&bytes[1], 0U, __ATOMIC_RELEASE);
}

void __cxa_guard_abort(uint64_t *guard) {
    uint8_t *bytes = reinterpret_cast<uint8_t *>(guard);
    __atomic_store_n(&bytes[1], 0U, __ATOMIC_RELEASE);
}

} // extern "C"

// ====== operator new / delete ======

void *operator new(size_t size) {
    void *ptr = malloc(size);
    if (ptr == nullptr) {
        abort();
    }
    return ptr;
}

void *operator new[](size_t size) {
    void *ptr = malloc(size);
    if (ptr == nullptr) {
        abort();
    }
    return ptr;
}

void operator delete(void *ptr) noexcept {
    free(ptr);
}

void operator delete[](void *ptr) noexcept {
    free(ptr);
}

void operator delete(void *ptr, size_t) noexcept {
    free(ptr);
}

void operator delete[](void *ptr, size_t) noexcept {
    free(ptr);
}
