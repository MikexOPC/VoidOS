#ifndef VOIDC_SYS_FUTEX_H
#define VOIDC_SYS_FUTEX_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int futex_wait(const volatile uint32_t *uaddr, uint32_t expected, uint64_t timeout_ms);
int futex_wake(const volatile uint32_t *uaddr, uint32_t max_wake);

#ifdef __cplusplus
}
#endif

#endif
