#include "internal.h"

// ====== grow_open_files_private ======

static int grow_open_files_private(KERNEL_VFS *vfs) {
    if (vfs->OpenCapacity >= KERNEL_VFS_MAX_OPEN_FILES)
        return 0;

    uint32_t next_cap = vfs->OpenCapacity * 2U;
    if (next_cap > KERNEL_VFS_MAX_OPEN_FILES)
        next_cap = KERNEL_VFS_MAX_OPEN_FILES;

    KERNEL_VFS_OPEN_FILE *next = (KERNEL_VFS_OPEN_FILE *)kernel_heap_alloc(
        vfs->Heap,
        (uint64_t)next_cap * sizeof(KERNEL_VFS_OPEN_FILE),
        16
    );
    if (!next)
        return 0;

    vfs_copy_bytes_private(next, vfs->OpenFiles, (size_t)vfs->OpenCapacity * sizeof(KERNEL_VFS_OPEN_FILE));
    (void)kernel_heap_free(vfs->Heap, vfs->OpenFiles);
    vfs->OpenFiles = next;
    vfs->OpenCapacity = next_cap;
    return 1;
}

// ====== kernel_vfs_open_bounded ======

int kernel_vfs_open_bounded(
    KERNEL_VFS *vfs,
    uint64_t owner_pid,
    const char *path,
    uint32_t flags,
    uint32_t max_open_files,
    uint32_t *fd_out
) {
    if (!vfs ||
        !path ||
        !fd_out
    )
        return KERNEL_STORAGE_ERR_ARG;

    uint32_t plen = vfs_string_len_private(path, KERNEL_VFS_PATH_CAPACITY);
    if (!plen ||
        plen >= KERNEL_VFS_PATH_CAPACITY ||
        path[0] != '/'
    )
        return KERNEL_STORAGE_ERR_ARG;

    int create = (flags & KERNEL_VFS_O_CREAT) != 0U;
    int trunc = (flags & KERNEL_VFS_O_TRUNC) != 0U;
    uint32_t mode = flags & 3U;

    if (create ||
        trunc
    ) {
        if (mode == KERNEL_VFS_O_RDONLY)
            return KERNEL_STORAGE_ERR_ARG;
        uint32_t dummy = 0;
        int wstatus = kernel_vfs_write_file(vfs, path, 0U, NULL, 0U, create, trunc, &dummy);
        if (wstatus != KERNEL_STORAGE_OK)
            return wstatus;
    }
    else {
        KERNEL_VFS_STAT st;
        int sstatus = kernel_vfs_stat(vfs, path, &st);
        if (sstatus != KERNEL_STORAGE_OK)
            return sstatus;
        if (st.IsDirectory)
            return KERNEL_STORAGE_ERR_ARG;
    }

    VFS_ACCESS access;
    if (!vfs_enter_private(vfs, &access))
        return KERNEL_STORAGE_ERR_ARG;

    if (max_open_files > 0U &&
        owner_pid != 0ULL
    ) {
        uint32_t owned = 0U;
        for (uint32_t i = 0; i < vfs->OpenCapacity; ++i) {
            if (vfs->OpenFiles[i].InUse &&
                vfs->OpenFiles[i].OwnerPid == owner_pid
            )
                ++owned;
        }
        if (owned >= max_open_files) {
            vfs_leave_private(&access);
            return KERNEL_STORAGE_ERR_NOMEM;
        }
    }

    uint32_t slot = UINT32_MAX;
    for (uint32_t i = 0; i < vfs->OpenCapacity; ++i) {
        if (!vfs->OpenFiles[i].InUse) {
            slot = i;
            break;
        }
    }
    if (slot == UINT32_MAX) {
        uint32_t old_cap = vfs->OpenCapacity;
        if (!grow_open_files_private(vfs)) {
            vfs_leave_private(&access);
            return KERNEL_STORAGE_ERR_NOMEM;
        }
        slot = old_cap;
    }

    KERNEL_VFS_OPEN_FILE *f = &vfs->OpenFiles[slot];
    vfs_zero_bytes_private(f, sizeof(*f));
    f->InUse = 1U;
    f->Flags = flags;
    f->Position = 0U;
    f->OwnerPid = owner_pid;
    vfs_copy_bytes_private(f->Path, path, plen);
    f->Path[plen] = '\0';
    ++vfs->OpenCount;
    *fd_out = slot + 1U;

    vfs_leave_private(&access);
    return KERNEL_STORAGE_OK;
}

// ====== kernel_vfs_open ======

int kernel_vfs_open(
    KERNEL_VFS *vfs,
    uint64_t owner_pid,
    const char *path,
    uint32_t flags,
    uint32_t *fd_out
) {
    return kernel_vfs_open_bounded(vfs, owner_pid, path, flags, 0U, fd_out);
}

// ====== kernel_vfs_read ======

int kernel_vfs_read(
    KERNEL_VFS *vfs,
    uint64_t owner_pid,
    uint32_t fd,
    void *buffer,
    uint32_t length,
    uint32_t *bytes_read_out
) {
    if (!vfs ||
        !fd ||
        (!buffer && length) ||
        !bytes_read_out
    )
        return KERNEL_STORAGE_ERR_ARG;

    char path_copy[KERNEL_VFS_PATH_CAPACITY];
    uint32_t pos = 0;

    VFS_ACCESS access;
    if (!vfs_enter_private(vfs, &access))
        return KERNEL_STORAGE_ERR_ARG;

    uint32_t slot = fd - 1U;
    if (slot >= vfs->OpenCapacity ||
        !vfs->OpenFiles[slot].InUse ||
        vfs->OpenFiles[slot].OwnerPid != owner_pid ||
        (vfs->OpenFiles[slot].Flags & 3U) == KERNEL_VFS_O_WRONLY
    ) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }
    pos = vfs->OpenFiles[slot].Position;
    vfs_copy_bytes_private(path_copy, vfs->OpenFiles[slot].Path, KERNEL_VFS_PATH_CAPACITY);
    vfs_leave_private(&access);

    int status = kernel_vfs_read_file(vfs, path_copy, pos, buffer, length, bytes_read_out);
    if (status == KERNEL_STORAGE_OK &&
        *bytes_read_out > 0U
    ) {
        if (vfs_enter_private(vfs, &access)) {
            if (slot < vfs->OpenCapacity &&
                vfs->OpenFiles[slot].InUse &&
                vfs->OpenFiles[slot].OwnerPid == owner_pid
            )
                vfs->OpenFiles[slot].Position = pos + *bytes_read_out;
            vfs_leave_private(&access);
        }
    }
    return status;
}

// ====== vfs_quota_check_locked_private ======

static int vfs_quota_check_locked_private(const KERNEL_VFS *vfs, uint64_t owner_pid, uint32_t length)
{
    if (!owner_pid
        || !vfs->WriteQuotaBytes
        || !length
    ) {
        return 1;
    }
    uint64_t used = 0ULL;
    for (uint32_t i = 0U; i < vfs->PidQuotaCount; ++i) {
        if (vfs->PidQuotas[i].OwnerPid == owner_pid) {
            used = vfs->PidQuotas[i].BytesWritten;
            break;
        }
    }
    if ((uint64_t)length > vfs->WriteQuotaBytes
        || used > vfs->WriteQuotaBytes - (uint64_t)length
    ) {
        return 0;
    }
    return 1;
}

// ====== vfs_quota_charge_locked_private ======

static void vfs_quota_charge_locked_private(KERNEL_VFS *vfs, uint64_t owner_pid, uint32_t written)
{
    if (!owner_pid
        || !written
    ) {
        return;
    }
    for (uint32_t i = 0U; i < vfs->PidQuotaCount; ++i) {
        if (vfs->PidQuotas[i].OwnerPid == owner_pid) {
            vfs->PidQuotas[i].BytesWritten += (uint64_t)written;
            return;
        }
    }
    if (vfs->PidQuotaCount >= vfs->PidQuotaCapacity) {
        uint32_t next_cap = vfs->PidQuotaCapacity ? (vfs->PidQuotaCapacity * 2U) : 16U;
        if (!vfs->Heap
            || next_cap > 4096U
        ) {
            return;
        }
        KERNEL_VFS_PID_QUOTA *next = (KERNEL_VFS_PID_QUOTA *)kernel_heap_alloc(
            vfs->Heap, (uint64_t)next_cap * sizeof(KERNEL_VFS_PID_QUOTA), 16U);
        if (!next) {
            return;
        }
        vfs_zero_bytes_private(next, (uint64_t)next_cap * sizeof(KERNEL_VFS_PID_QUOTA));
        for (uint32_t i = 0U; i < vfs->PidQuotaCount; ++i) {
            next[i] = vfs->PidQuotas[i];
        }
        if (vfs->PidQuotas) {
            (void)kernel_heap_free(vfs->Heap, vfs->PidQuotas);
        }
        vfs->PidQuotas = next;
        vfs->PidQuotaCapacity = next_cap;
    }
    vfs->PidQuotas[vfs->PidQuotaCount].OwnerPid = owner_pid;
    vfs->PidQuotas[vfs->PidQuotaCount].BytesWritten = (uint64_t)written;
    ++vfs->PidQuotaCount;
}

// ====== kernel_vfs_set_write_quota ======

int kernel_vfs_set_write_quota(KERNEL_VFS *vfs, uint64_t max_bytes_per_pid)
{
    if (!vfs) {
        return KERNEL_STORAGE_ERR_ARG;
    }
    VFS_ACCESS access;
    if (!vfs_enter_private(vfs, &access)) {
        return KERNEL_STORAGE_ERR_ARG;
    }
    vfs->WriteQuotaBytes = max_bytes_per_pid;
    vfs_leave_private(&access);
    return KERNEL_STORAGE_OK;
}

// ====== kernel_vfs_write ======

int kernel_vfs_write(
    KERNEL_VFS *vfs,
    uint64_t owner_pid,
    uint32_t fd,
    const void *buffer,
    uint32_t length,
    uint32_t *bytes_written_out
) {
    if (!vfs ||
        !fd ||
        (!buffer && length) ||
        !bytes_written_out
    )
        return KERNEL_STORAGE_ERR_ARG;

    char path_copy[KERNEL_VFS_PATH_CAPACITY];
    uint32_t pos = 0;

    VFS_ACCESS access;
    if (!vfs_enter_private(vfs, &access))
        return KERNEL_STORAGE_ERR_ARG;

    uint32_t slot = fd - 1U;
    if (slot >= vfs->OpenCapacity ||
        !vfs->OpenFiles[slot].InUse ||
        vfs->OpenFiles[slot].OwnerPid != owner_pid ||
        (vfs->OpenFiles[slot].Flags & 3U) == KERNEL_VFS_O_RDONLY
    ) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }
    if (!vfs_quota_check_locked_private(vfs, owner_pid, length)) {
        vfs_leave_private(&access);
        *bytes_written_out = 0U;
        return KERNEL_STORAGE_ERR_NOSPC;
    }
    pos = vfs->OpenFiles[slot].Position;
    vfs_copy_bytes_private(path_copy, vfs->OpenFiles[slot].Path, KERNEL_VFS_PATH_CAPACITY);
    vfs_leave_private(&access);

    int status = kernel_vfs_write_file(vfs, path_copy, pos, buffer, length, 0, 0, bytes_written_out);
    if (status == KERNEL_STORAGE_OK &&
        *bytes_written_out > 0U
    ) {
        if (vfs_enter_private(vfs, &access)) {
            if (slot < vfs->OpenCapacity &&
                vfs->OpenFiles[slot].InUse &&
                vfs->OpenFiles[slot].OwnerPid == owner_pid
            ) {
                vfs->OpenFiles[slot].Position = pos + *bytes_written_out;
            }
            vfs_quota_charge_locked_private(vfs, owner_pid, *bytes_written_out);
            vfs_leave_private(&access);
        }
    }
    return status;
}

// ====== kernel_vfs_close ======

int kernel_vfs_close(KERNEL_VFS *vfs, uint64_t owner_pid, uint32_t fd) {
    if (!vfs ||
        !fd
    )
        return KERNEL_STORAGE_ERR_ARG;

    VFS_ACCESS access;
    if (!vfs_enter_private(vfs, &access))
        return KERNEL_STORAGE_ERR_ARG;

    uint32_t slot = fd - 1U;
    if (slot >= vfs->OpenCapacity ||
        !vfs->OpenFiles[slot].InUse ||
        vfs->OpenFiles[slot].OwnerPid != owner_pid
    ) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }

    vfs_zero_bytes_private(&vfs->OpenFiles[slot], sizeof(vfs->OpenFiles[slot]));
    --vfs->OpenCount;
    vfs_leave_private(&access);
    return KERNEL_STORAGE_OK;
}

// ====== kernel_vfs_close_owned ======

void kernel_vfs_close_owned(KERNEL_VFS *vfs, uint64_t owner_pid) {
    if (!vfs)
        return;

    VFS_ACCESS access;
    if (!vfs_enter_private(vfs, &access))
        return;

    for (uint32_t i = 0; i < vfs->OpenCapacity; ++i) {
        if (vfs->OpenFiles[i].InUse &&
            vfs->OpenFiles[i].OwnerPid == owner_pid
        ) {
            vfs_zero_bytes_private(&vfs->OpenFiles[i], sizeof(vfs->OpenFiles[i]));
            --vfs->OpenCount;
        }
    }
    for (uint32_t i = 0U; i < vfs->PidQuotaCount; ++i) {
        if (vfs->PidQuotas[i].OwnerPid == owner_pid) {
            vfs->PidQuotas[i] = vfs->PidQuotas[vfs->PidQuotaCount - 1U];
            --vfs->PidQuotaCount;
            break;
        }
    }
    vfs_leave_private(&access);
}

// ====== kernel_vfs_count_owned ======

uint32_t kernel_vfs_count_owned(KERNEL_VFS *vfs, uint64_t owner_pid) {
    if (!vfs ||
        !owner_pid
    )
        return 0U;

    VFS_ACCESS access;
    if (!vfs_enter_private(vfs, &access))
        return 0U;

    uint32_t count = 0U;
    for (uint32_t i = 0; i < vfs->OpenCapacity; ++i) {
        if (vfs->OpenFiles[i].InUse &&
            vfs->OpenFiles[i].OwnerPid == owner_pid
        ) {
            ++count;
        }
    }
    vfs_leave_private(&access);
    return count;
}

// ====== kernel_vfs_lseek ======

int kernel_vfs_lseek(
    KERNEL_VFS *vfs,
    uint64_t owner_pid,
    uint32_t fd,
    int64_t offset,
    uint32_t whence,
    uint64_t *pos_out
) {
    if (!vfs
        || !fd
        || !pos_out
    ) {
        return KERNEL_STORAGE_ERR_ARG;
    }

    char path_copy[KERNEL_VFS_PATH_CAPACITY];
    uint32_t cur_pos = 0U;

    VFS_ACCESS access;
    if (!vfs_enter_private(vfs, &access)) {
        return KERNEL_STORAGE_ERR_ARG;
    }

    uint32_t slot = fd - 1U;
    if (slot >= vfs->OpenCapacity
        || !vfs->OpenFiles[slot].InUse
        || vfs->OpenFiles[slot].OwnerPid != owner_pid
    ) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }
    cur_pos = vfs->OpenFiles[slot].Position;
    vfs_copy_bytes_private(path_copy, vfs->OpenFiles[slot].Path, KERNEL_VFS_PATH_CAPACITY);
    vfs_leave_private(&access);

    int64_t base = 0LL;
    if (whence == KERNEL_VFS_SEEK_SET) {
        base = 0LL;
    } else if (whence == KERNEL_VFS_SEEK_CUR) {
        base = (int64_t)cur_pos;
    } else if (whence == KERNEL_VFS_SEEK_END) {
        KERNEL_VFS_STAT st = {0};
        int sr = kernel_vfs_stat(vfs, path_copy, &st);
        if (sr != KERNEL_STORAGE_OK) {
            return sr;
        }
        base = (int64_t)st.Size;
    } else {
        return KERNEL_STORAGE_ERR_ARG;
    }

    int64_t target = base + offset;
    if (target < 0LL
        || target > (int64_t)UINT32_MAX
    ) {
        return KERNEL_STORAGE_ERR_ARG;
    }

    if (!vfs_enter_private(vfs, &access)) {
        return KERNEL_STORAGE_ERR_ARG;
    }
    if (slot >= vfs->OpenCapacity
        || !vfs->OpenFiles[slot].InUse
        || vfs->OpenFiles[slot].OwnerPid != owner_pid
    ) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }
    vfs->OpenFiles[slot].Position = (uint32_t)target;
    *pos_out = (uint64_t)target;
    vfs_leave_private(&access);
    return KERNEL_STORAGE_OK;
}

// ====== kernel_vfs_fstat ======

int kernel_vfs_fstat(
    KERNEL_VFS *vfs,
    uint64_t owner_pid,
    uint32_t fd,
    KERNEL_VFS_STAT *out
) {
    if (!vfs
        || !fd
        || !out
    ) {
        return KERNEL_STORAGE_ERR_ARG;
    }

    char path_copy[KERNEL_VFS_PATH_CAPACITY];
    VFS_ACCESS access;
    if (!vfs_enter_private(vfs, &access)) {
        return KERNEL_STORAGE_ERR_ARG;
    }
    uint32_t slot = fd - 1U;
    if (slot >= vfs->OpenCapacity
        || !vfs->OpenFiles[slot].InUse
        || vfs->OpenFiles[slot].OwnerPid != owner_pid
    ) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }
    vfs_copy_bytes_private(path_copy, vfs->OpenFiles[slot].Path, KERNEL_VFS_PATH_CAPACITY);
    vfs_leave_private(&access);

    return kernel_vfs_stat(vfs, path_copy, out);
}

// ====== kernel_vfs_dup ======

int kernel_vfs_dup(
    KERNEL_VFS *vfs,
    uint64_t owner_pid,
    uint32_t old_fd,
    uint32_t max_open_files,
    uint32_t *new_fd_out
) {
    if (!vfs
        || !old_fd
        || !new_fd_out
    ) {
        return KERNEL_STORAGE_ERR_ARG;
    }

    VFS_ACCESS access;
    if (!vfs_enter_private(vfs, &access)) {
        return KERNEL_STORAGE_ERR_ARG;
    }

    uint32_t old_slot = old_fd - 1U;
    if (old_slot >= vfs->OpenCapacity
        || !vfs->OpenFiles[old_slot].InUse
        || vfs->OpenFiles[old_slot].OwnerPid != owner_pid
    ) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }

    if (max_open_files > 0U
        && owner_pid != 0ULL
    ) {
        uint32_t owned = 0U;
        for (uint32_t i = 0U; i < vfs->OpenCapacity; ++i) {
            if (vfs->OpenFiles[i].InUse
                && vfs->OpenFiles[i].OwnerPid == owner_pid
            ) {
                ++owned;
            }
        }
        if (owned >= max_open_files) {
            vfs_leave_private(&access);
            return KERNEL_STORAGE_ERR_NOMEM;
        }
    }

    uint32_t new_slot = UINT32_MAX;
    for (uint32_t i = 0U; i < vfs->OpenCapacity; ++i) {
        if (!vfs->OpenFiles[i].InUse) {
            new_slot = i;
            break;
        }
    }
    if (new_slot == UINT32_MAX) {
        uint32_t old_cap = vfs->OpenCapacity;
        if (!grow_open_files_private(vfs)) {
            vfs_leave_private(&access);
            return KERNEL_STORAGE_ERR_NOMEM;
        }
        new_slot = old_cap;
    }

    vfs_copy_bytes_private(&vfs->OpenFiles[new_slot], &vfs->OpenFiles[old_slot], sizeof(KERNEL_VFS_OPEN_FILE));
    ++vfs->OpenCount;
    *new_fd_out = new_slot + 1U;
    vfs_leave_private(&access);
    return KERNEL_STORAGE_OK;
}

// ====== kernel_vfs_fcntl ======

int kernel_vfs_fcntl(
    KERNEL_VFS *vfs,
    uint64_t owner_pid,
    uint32_t fd,
    uint32_t cmd,
    uint32_t arg,
    uint32_t *result_out
) {
    if (!vfs
        || !fd
        || !result_out
    ) {
        return KERNEL_STORAGE_ERR_ARG;
    }

    VFS_ACCESS access;
    if (!vfs_enter_private(vfs, &access)) {
        return KERNEL_STORAGE_ERR_ARG;
    }

    uint32_t slot = fd - 1U;
    if (slot >= vfs->OpenCapacity
        || !vfs->OpenFiles[slot].InUse
        || vfs->OpenFiles[slot].OwnerPid != owner_pid
    ) {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }

    if (cmd == KERNEL_VFS_F_GETFL) {
        *result_out = vfs->OpenFiles[slot].Flags;
    } else if (cmd == KERNEL_VFS_F_SETFL) {
        uint32_t keep = vfs->OpenFiles[slot].Flags & ~KERNEL_VFS_O_NONBLOCK;
        vfs->OpenFiles[slot].Flags = keep | (arg & KERNEL_VFS_O_NONBLOCK);
        *result_out = 0U;
    } else if (cmd == KERNEL_VFS_F_GETFD
        || cmd == KERNEL_VFS_F_SETFD
    ) {
        *result_out = 0U;
    } else {
        vfs_leave_private(&access);
        return KERNEL_STORAGE_ERR_ARG;
    }

    vfs_leave_private(&access);
    return KERNEL_STORAGE_OK;
}
