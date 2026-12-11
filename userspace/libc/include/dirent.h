#ifndef VOIDC_DIRENT_H
#define VOIDC_DIRENT_H

#include <stdint.h>

#define DT_UNKNOWN  0U
#define DT_DIR      4U
#define DT_REG      8U

struct dirent {
    uint8_t  d_type;
    char     d_name[256];
};

typedef struct voidc_dir DIR;

#ifdef __cplusplus
extern "C" {
#endif

DIR *opendir(const char *path);
struct dirent *readdir(DIR *dir);
int closedir(DIR *dir);

#ifdef __cplusplus
}
#endif

#endif
