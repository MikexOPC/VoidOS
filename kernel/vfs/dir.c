#include "internal.h"

// ====== ascii_lower_private ======

static char ascii_lower_private(char c) {
    if (c >= 'A' &&
        c <= 'Z'
    )
        return (char)(c + ('a' - 'A'));
    return c;
}

// ====== path_is_same_or_child_private ======

static int path_is_same_or_child_private(const char *parent, const char *candidate) {
    uint32_t plen = vfs_string_len_private(parent, KERNEL_VFS_PATH_CAPACITY);
    uint32_t clen = vfs_string_len_private(candidate, KERNEL_VFS_PATH_CAPACITY);

    while (plen > 1U && parent[plen - 1U] == '/')
        --plen;
    while (clen > 1U && candidate[clen - 1U] == '/')
        --clen;

    if (clen < plen)
        return 0;

    for (uint32_t i = 0; i < plen; ++i) {
        if (ascii_lower_private(parent[i]) != ascii_lower_private(candidate[i]))
            return 0;
    }

    return clen == plen || candidate[plen] == '/';
}

// ====== kernel_vfs_mkdir ======

// Microsoft FAT32 File System Specification v1.03, §6.5: "." points to self, ".." points to parent (0 if root).
int kernel_vfs_mkdir(KERNEL_VFS *vfs, const char *path) {
    if (!vfs ||
        !path
    )
        return KERNEL_STORAGE_ERR_ARG;

    VFS_ACCESS access;
    if (!vfs_enter_private(vfs, &access))
        return KERNEL_STORAGE_ERR_ARG;

    const char *subpath = NULL;
    const KERNEL_VFS_MOUNT *mount = vfs_resolve_mount_private(vfs, path, &subpath);
    if (!mount) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_NOT_FOUND;
    }
    if (mount->Cache->Device->ReadOnly) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_READ_ONLY;
    }

    FAT_NODE_LOC existing;
    int status = vfs_resolve_path_private(mount, subpath, &existing);
    if (status == KERNEL_STORAGE_OK) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }
    if (status != KERNEL_STORAGE_ERR_NOT_FOUND) {
        vfs_leave_private(&access);
        return status;
    }

    char parent_path[KERNEL_VFS_PATH_CAPACITY];
    char dir_name[KERNEL_VFS_NAME_CAPACITY];
    uint32_t name_len = 0;
    if (!vfs_split_parent_and_name_private(subpath, parent_path, dir_name, &name_len)) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }

    FAT_NODE_LOC parent_node;
    status = vfs_resolve_path_private(mount, parent_path, &parent_node);
    if (status != KERNEL_STORAGE_OK) {
        vfs_leave_private(&access);
        return status;
    }
    if (!(parent_node.Attr & FAT_ATTR_DIRECTORY)) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }

    uint32_t new_cluster = 0U;
    status = vfs_allocate_cluster_private(mount, 0U, &new_cluster);
    if (status != KERNEL_STORAGE_OK) {
        vfs_leave_private(&access);
        return status;
    }

    uint64_t new_lba = kfat_cluster_to_lba(&mount->Geometry, new_cluster);
    if (!new_lba) {
        (void)vfs_free_cluster_chain_private(mount, new_cluster);
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_CORRUPT;
    }

    uint8_t sector[512];
    vfs_zero_bytes_private(sector, sizeof(sector));

    for (uint32_t k = 0; k < 11U; ++k)
        sector[k] = ' ';
    sector[0] = '.';
    sector[11] = FAT_ATTR_DIRECTORY;
    sector[20] = (uint8_t)((new_cluster >> 16) & 0xFFU);
    sector[21] = (uint8_t)((new_cluster >> 24) & 0xFFU);
    sector[26] = (uint8_t)(new_cluster & 0xFFU);
    sector[27] = (uint8_t)((new_cluster >> 8) & 0xFFU);
    vfs_stamp_fat_entry_private(sector, 1);

    uint32_t dotdot_cluster = parent_node.DirEntryLba == 0ULL ? 0U : parent_node.FirstCluster;
    for (uint32_t k = 0; k < 11U; ++k)
        sector[32U + k] = ' ';
    sector[32] = '.';
    sector[33] = '.';
    sector[32 + 11] = FAT_ATTR_DIRECTORY;
    sector[32 + 20] = (uint8_t)((dotdot_cluster >> 16) & 0xFFU);
    sector[32 + 21] = (uint8_t)((dotdot_cluster >> 24) & 0xFFU);
    sector[32 + 26] = (uint8_t)(dotdot_cluster & 0xFFU);
    sector[32 + 27] = (uint8_t)((dotdot_cluster >> 8) & 0xFFU);
    vfs_stamp_fat_entry_private(sector + 32U, 1);

    status = kernel_block_cache_write_sectors(mount->Cache, new_lba, 1U, sector);
    if (status != KERNEL_STORAGE_OK) {
        (void)vfs_free_cluster_chain_private(mount, new_cluster);
        vfs_leave_private(&access);
        return status;
    }

    FAT_NODE_LOC created;
    status = vfs_create_dir_entry_private(
        mount,
        parent_node.FirstCluster,
        dir_name,
        name_len,
        FAT_ATTR_DIRECTORY,
        new_cluster,
        0U,
        &created
    );
    if (status != KERNEL_STORAGE_OK)
        (void)vfs_free_cluster_chain_private(mount, new_cluster);

    vfs_leave_private(&access);
    return status;
}

// ====== kernel_vfs_rmdir ======

int kernel_vfs_rmdir(KERNEL_VFS *vfs, const char *path) {
    if (!vfs ||
        !path
    )
        return KERNEL_STORAGE_ERR_ARG;

    VFS_ACCESS access;
    if (!vfs_enter_private(vfs, &access))
        return KERNEL_STORAGE_ERR_ARG;

    const char *subpath = NULL;
    const KERNEL_VFS_MOUNT *mount = vfs_resolve_mount_private(vfs, path, &subpath);
    if (!mount) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_NOT_FOUND;
    }
    if (mount->Cache->Device->ReadOnly) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_READ_ONLY;
    }

    FAT_NODE_LOC node;
    int status = vfs_resolve_path_private(mount, subpath, &node);
    if (status != KERNEL_STORAGE_OK) {
        vfs_leave_private(&access);
        return status;
    }
    if (!(node.Attr & FAT_ATTR_DIRECTORY) ||
        !node.DirEntryLba
    ) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }

    int is_empty = 0;
    status = vfs_dir_is_empty_private(mount, node.FirstCluster, &is_empty);
    if (status != KERNEL_STORAGE_OK) {
        vfs_leave_private(&access);
        return status;
    }
    if (!is_empty) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }

    uint32_t old_first = node.FirstCluster;
    status = vfs_delete_dir_entry_private(mount, &node);
    if (status == KERNEL_STORAGE_OK &&
        old_first >= 2U
    )
        status = vfs_free_cluster_chain_private(mount, old_first);

    vfs_leave_private(&access);
    return status;
}

// ====== kernel_vfs_rename ======

int kernel_vfs_rename(KERNEL_VFS *vfs, const char *old_path, const char *new_path) {
    if (!vfs ||
        !old_path ||
        !new_path
    )
        return KERNEL_STORAGE_ERR_ARG;

    VFS_ACCESS access;
    if (!vfs_enter_private(vfs, &access))
        return KERNEL_STORAGE_ERR_ARG;

    const char *old_sub = NULL;
    const char *new_sub = NULL;
    const KERNEL_VFS_MOUNT *old_mount = vfs_resolve_mount_private(vfs, old_path, &old_sub);
    const KERNEL_VFS_MOUNT *new_mount = vfs_resolve_mount_private(vfs, new_path, &new_sub);
    if (!old_mount ||
        !new_mount
    ) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_NOT_FOUND;
    }
    if (old_mount != new_mount) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }
    if (old_mount->Cache->Device->ReadOnly) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_READ_ONLY;
    }

    FAT_NODE_LOC old_node;
    int status = vfs_resolve_path_private(old_mount, old_sub, &old_node);
    if (status != KERNEL_STORAGE_OK) {
        vfs_leave_private(&access);
        return status;
    }
    if (!old_node.DirEntryLba) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }

    FAT_NODE_LOC existing;
    status = vfs_resolve_path_private(new_mount, new_sub, &existing);
    if (status == KERNEL_STORAGE_OK) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }
    if (status != KERNEL_STORAGE_ERR_NOT_FOUND) {
        vfs_leave_private(&access);
        return status;
    }

    char new_parent_path[KERNEL_VFS_PATH_CAPACITY];
    char new_name[KERNEL_VFS_NAME_CAPACITY];
    uint32_t new_name_len = 0U;
    if (!vfs_split_parent_and_name_private(new_sub, new_parent_path, new_name, &new_name_len)) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }

    if ((old_node.Attr & FAT_ATTR_DIRECTORY) &&
        path_is_same_or_child_private(old_sub, new_parent_path)
    ) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }

    FAT_NODE_LOC new_parent;
    status = vfs_resolve_path_private(new_mount, new_parent_path, &new_parent);
    if (status != KERNEL_STORAGE_OK) {
        vfs_leave_private(&access);
        return status;
    }
    if (!(new_parent.Attr & FAT_ATTR_DIRECTORY)) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }

    FAT_NODE_LOC created;
    status = vfs_create_dir_entry_private(
        new_mount,
        new_parent.FirstCluster,
        new_name,
        new_name_len,
        (uint8_t)(old_node.Attr & 0xFFU),
        old_node.FirstCluster,
        old_node.FileSize,
        &created
    );
    if (status != KERNEL_STORAGE_OK) {
        vfs_leave_private(&access);
        return status;
    }

    if ((old_node.Attr & FAT_ATTR_DIRECTORY) &&
        old_node.FirstCluster >= 2U
    ) {
        uint64_t dir_lba = kfat_cluster_to_lba(&old_mount->Geometry, old_node.FirstCluster);
        if (dir_lba) {
            uint8_t sector[512];
            if (kernel_block_cache_read_sectors(old_mount->Cache, dir_lba, 1U, sector) == KERNEL_STORAGE_OK &&
                sector[32] == '.' &&
                sector[33] == '.'
            ) {
                uint32_t dotdot_cluster = new_parent.DirEntryLba == 0ULL ? 0U : new_parent.FirstCluster;
                sector[32 + 20] = (uint8_t)((dotdot_cluster >> 16) & 0xFFU);
                sector[32 + 21] = (uint8_t)((dotdot_cluster >> 24) & 0xFFU);
                sector[32 + 26] = (uint8_t)(dotdot_cluster & 0xFFU);
                sector[32 + 27] = (uint8_t)((dotdot_cluster >> 8) & 0xFFU);
                vfs_stamp_fat_entry_private(sector + 32U, 0);
                (void)kernel_block_cache_write_sectors(old_mount->Cache, dir_lba, 1U, sector);
            }
        }
    }

    status = vfs_delete_dir_entry_private(old_mount, &old_node);
    vfs_leave_private(&access);
    return status;
}
