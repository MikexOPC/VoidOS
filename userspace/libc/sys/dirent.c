#include <dirent.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <voidos/syscall.h>

#define VOIDC_DIR_BUF_CAP 4096U

struct voidc_dir {
    char          *Buf;
    size_t         Len;
    size_t         Pos;
    struct dirent  Current;
};

// ====== opendir ======

DIR *opendir(const char *path) {
    if (!path
        || path[0] == '\0'
    ) {
        errno = EINVAL;
        return NULL;
    }
    size_t path_len = strlen(path);
    if (path_len >= 255U) {
        errno = EINVAL;
        return NULL;
    }

    DIR *dir = (DIR *)calloc(1U, sizeof(DIR));
    if (!dir) {
        errno = ENOMEM;
        return NULL;
    }
    dir->Buf = (char *)malloc(VOIDC_DIR_BUF_CAP);
    if (!dir->Buf) {
        free(dir);
        errno = ENOMEM;
        return NULL;
    }

    uint64_t packed = (((uint64_t)path_len) << 32) | (uint64_t)VOIDC_DIR_BUF_CAP;
    int64_t res = void_syscall(
        SYS_LIST_DIR,
        (uint64_t)(uintptr_t)path,
        packed,
        (uint64_t)(uintptr_t)dir->Buf
    );
    if (res < 0) {
        free(dir->Buf);
        free(dir);
        errno = ENOENT;
        return NULL;
    }
    dir->Len = (size_t)res;
    dir->Pos = 0U;
    return dir;
}

// ====== readdir ======

struct dirent *readdir(DIR *dir) {
    if (!dir
        || !dir->Buf
        || dir->Pos >= dir->Len
    ) {
        return NULL;
    }

    size_t start = dir->Pos;
    size_t end = start;
    while (end < dir->Len && dir->Buf[end] != '\n') {
        ++end;
    }
    dir->Pos = (end < dir->Len) ? (end + 1U) : end;

    size_t name_len = end - start;
    uint8_t dtype = DT_REG;
    if (name_len > 0U
        && dir->Buf[start + name_len - 1U] == '/'
    ) {
        dtype = DT_DIR;
        --name_len;
    }
    if (name_len >= sizeof(dir->Current.d_name)) {
        name_len = sizeof(dir->Current.d_name) - 1U;
    }

    dir->Current.d_type = dtype;
    memcpy(dir->Current.d_name, dir->Buf + start, name_len);
    dir->Current.d_name[name_len] = '\0';
    return &dir->Current;
}

// ====== closedir ======

int closedir(DIR *dir) {
    if (!dir) {
        errno = EINVAL;
        return -1;
    }
    free(dir->Buf);
    free(dir);
    return 0;
}
