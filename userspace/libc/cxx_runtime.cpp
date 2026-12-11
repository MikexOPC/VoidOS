#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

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

// Itanium C++ ABI §3.3.2: low byte of 64-bit guard is 1 once initialized.
int __cxa_guard_acquire(uint64_t *guard) {
    return (*(volatile uint8_t *)guard == 0U) ? 1 : 0;
}

void __cxa_guard_release(uint64_t *guard) {
    *(volatile uint8_t *)guard = 1U;
}

void __cxa_guard_abort(uint64_t *guard) {
    (void)guard;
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
