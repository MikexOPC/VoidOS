#ifndef VOIDC_FCNTL_H
#define VOIDC_FCNTL_H

#define O_RDONLY  0
#define O_WRONLY  1
#define O_RDWR    2
#define O_CREAT   (1 << 8)
#define O_TRUNC   (1 << 9)

#ifdef __cplusplus
extern "C" {
#endif

int open(const char *path, int flags, ...);

#ifdef __cplusplus
}
#endif

#endif
