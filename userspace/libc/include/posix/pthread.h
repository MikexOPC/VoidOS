#ifndef VOIDC_PTHREAD_H
#define VOIDC_PTHREAD_H

#include <stdint.h>

typedef uint64_t pthread_t;

typedef struct {
    volatile uint32_t State;
} pthread_mutex_t;

typedef struct {
    volatile uint32_t Seq;
} pthread_cond_t;

#define PTHREAD_MUTEX_INITIALIZER { 0U }
#define PTHREAD_COND_INITIALIZER  { 0U }

#ifdef __cplusplus
extern "C" {
#endif

int pthread_create(pthread_t *thread, const void *attr, void *(*start_routine)(void *), void *arg);
int pthread_join(pthread_t thread, void **retval);

int pthread_mutex_init(pthread_mutex_t *mutex, const void *attr);
int pthread_mutex_destroy(pthread_mutex_t *mutex);
int pthread_mutex_lock(pthread_mutex_t *mutex);
int pthread_mutex_trylock(pthread_mutex_t *mutex);
int pthread_mutex_unlock(pthread_mutex_t *mutex);

int pthread_cond_init(pthread_cond_t *cond, const void *attr);
int pthread_cond_destroy(pthread_cond_t *cond);
int pthread_cond_wait(pthread_cond_t *cond, pthread_mutex_t *mutex);
int pthread_cond_signal(pthread_cond_t *cond);
int pthread_cond_broadcast(pthread_cond_t *cond);

#ifdef __cplusplus
}
#endif

#endif
