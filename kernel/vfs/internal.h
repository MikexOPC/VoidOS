#ifndef OS_KERNEL_VFS_INTERNAL_H
#define OS_KERNEL_VFS_INTERNAL_H

#include "vfs.h"
#include "kernel/sync/internal.h"

typedef struct {
    KERNEL_VFS  *Vfs;
} VFS_ACCESS;

#define FAT_MAX_LFN_SLOTS 20U

typedef struct {
    uint64_t  DirEntryLba;
    uint32_t  DirEntryByteOffset;
    uint32_t  FirstCluster;
    uint32_t  FileSize;
    uint32_t  Attr;
    char      Name[KERNEL_VFS_NAME_CAPACITY];
    uint32_t  NameLen;
    uint32_t  LfnCount;
    uint64_t  LfnLba[FAT_MAX_LFN_SLOTS];
    uint32_t  LfnByteOffset[FAT_MAX_LFN_SLOTS];
} FAT_NODE_LOC;

int  vfs_enter_private(KERNEL_VFS *vfs, VFS_ACCESS *access);
void vfs_leave_private(VFS_ACCESS *access);

const KERNEL_VFS_MOUNT *vfs_resolve_mount_private(
    const KERNEL_VFS *vfs,
    const char *path,
    const char **subpath_out
);

int vfs_read_next_cluster_private(
    const KERNEL_VFS_MOUNT *mount,
    uint32_t cluster,
    uint32_t *next_out
);

int vfs_resolve_path_private(
    const KERNEL_VFS_MOUNT *mount,
    const char *subpath,
    FAT_NODE_LOC *out_node
);

void vfs_zero_bytes_private(void *pointer, size_t bytes);
void vfs_copy_bytes_private(void *target_pointer, const void *source_pointer, size_t bytes);
uint32_t vfs_string_len_private(const char *text, uint32_t max_len);

void vfs_stamp_fat_entry_private(uint8_t entry[32], int set_create);

int vfs_allocate_cluster_private(
    const KERNEL_VFS_MOUNT *mount,
    uint32_t prev_cluster,
    uint32_t *out_cluster
);

int vfs_free_cluster_chain_private(
    const KERNEL_VFS_MOUNT *mount,
    uint32_t start_cluster
);

int vfs_split_parent_and_name_private(
    const char *subpath,
    char parent_out[KERNEL_VFS_PATH_CAPACITY],
    char name_out[KERNEL_VFS_NAME_CAPACITY],
    uint32_t *name_len_out
);

int vfs_create_dir_entry_private(
    const KERNEL_VFS_MOUNT *mount,
    uint32_t dir_cluster,
    const char *name,
    uint32_t name_len,
    uint8_t attr,
    uint32_t first_cluster,
    uint32_t file_size,
    FAT_NODE_LOC *out_node
);

int vfs_delete_dir_entry_private(
    const KERNEL_VFS_MOUNT *mount,
    const FAT_NODE_LOC *node
);

int vfs_dir_is_empty_private(
    const KERNEL_VFS_MOUNT *mount,
    uint32_t dir_cluster,
    int *empty_out
);

#endif
