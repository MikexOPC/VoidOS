#ifndef VOIDC_POLL_H
#define VOIDC_POLL_H

#include <stdint.h>

#define POLLIN    0x0001
#define POLLOUT   0x0004
#define POLLERR   0x0008
#define POLLHUP   0x0010

typedef unsigned long nfds_t;

struct pollfd {
    int32_t fd;
    int16_t events;
    int16_t revents;
};

#ifdef __cplusplus
extern "C" {
#endif

int poll(struct pollfd *fds, nfds_t nfds, int timeout_ms);

#ifdef __cplusplus
}
#endif

#endif
