#ifndef VOIDC_TIME_H
#define VOIDC_TIME_H

#include <stdint.h>

typedef int64_t time_t;
typedef int32_t clockid_t;

#define CLOCK_REALTIME   0
#define CLOCK_MONOTONIC  1

struct timespec {
    time_t  tv_sec;
    int64_t tv_nsec;
};

#ifdef __cplusplus
extern "C" {
#endif

int clock_gettime(clockid_t clk_id, struct timespec *tp);
int nanosleep(const struct timespec *req, struct timespec *rem);

#ifdef __cplusplus
}
#endif

#endif
