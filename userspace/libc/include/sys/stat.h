#ifndef VOIDC_SYS_STAT_H
#define VOIDC_SYS_STAT_H

#include <stdint.h>

typedef uint32_t mode_t;

#ifdef __cplusplus
extern "C" {
#endif

int mkdir(const char *path, mode_t mode);

#ifdef __cplusplus
}
#endif

#endif
