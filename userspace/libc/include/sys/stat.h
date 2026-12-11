#ifndef VOIDC_SYS_STAT_H
#define VOIDC_SYS_STAT_H

#include <stdint.h>

typedef uint32_t mode_t;
typedef uint32_t nlink_t;
typedef uint64_t ino_t;
typedef int64_t off_t;

#define S_IFMT   0170000U
#define S_IFDIR  0040000U
#define S_IFREG  0100000U

#define S_ISDIR(m)  (((m) & S_IFMT) == S_IFDIR)
#define S_ISREG(m)  (((m) & S_IFMT) == S_IFREG)

struct stat {
    uint64_t  st_size;
    mode_t    st_mode;
    nlink_t   st_nlink;
    ino_t     st_ino;
};

#ifdef __cplusplus
extern "C" {
#endif

int mkdir(const char *path, mode_t mode);
int stat(const char *path, struct stat *st);

#ifdef __cplusplus
}
#endif

#endif
