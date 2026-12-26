#include "internal.h"
#include "manager.h"
#include "kernel/vfs/vfs.h"

// ====== x86_sys_open ======

BOOT_U64 x86_sys_open(X86_PROCESS_CPU *cpu, BOOT_U64 path_ptr, BOOT_U64 path_len, BOOT_U64 flags) {
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs || !cpu->Pid) {
        return RESULT_UNKNOWN;
    }
    if ((flags & (KERNEL_VFS_O_WRONLY | KERNEL_VFS_O_RDWR | KERNEL_VFS_O_CREAT | KERNEL_VFS_O_TRUNC)) != 0ULL &&
        !x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_FS_WRITE)
    ) {
        return RESULT_QUOTA;
    }
    uint32_t max_open = KERNEL_PROCESS_DEFAULT_OPEN_FILES;
    if (cpu->Table) {
        KERNEL_PROCESS_BUDGET budget = {0};
        if (kernel_process_get_budget(cpu->Table, cpu->Pid, &budget)) {
            max_open = budget.MaxOpenFiles;
        }
    }
    char path[KERNEL_VFS_PATH_CAPACITY] = {0};
    BOOT_U64 err = x86_syscall_copy_user_path(cpu, path_ptr, path_len, path);
    if (err) {
        return err;
    }
    uint32_t fd = 0;
    ++cpu->SyscallNoSuspend;
    int status = kernel_vfs_open_bounded(vfs, cpu->Pid, path, (uint32_t)flags, max_open, &fd);
    --cpu->SyscallNoSuspend;
    if (status == KERNEL_STORAGE_ERR_NOMEM) {
        return RESULT_QUOTA;
    }
    if (status != KERNEL_STORAGE_OK) {
        return RESULT_UNKNOWN;
    }
    return (BOOT_U64)fd;
}

// ====== x86_sys_read ======

BOOT_U64 x86_sys_read(X86_PROCESS_CPU *cpu, BOOT_U64 fd, BOOT_U64 buf_ptr, BOOT_U64 length) {
    if (!cpu || !cpu->Pid) {
        return RESULT_UNKNOWN;
    }
    if (!length) {
        return 0;
    }
    BOOT_U64 want = length > SYS_IO_CHUNK ? SYS_IO_CHUNK : length;
    BOOT_U32 range = x86_syscall_copy_range_chunked(buf_ptr, want, SYS_IO_CHUNK);
    if (range == 3) {
        return RESULT_LENGTH;
    }
    if (range != 1) {
        return RESULT_RANGE;
    }
    unsigned char data[SYS_IO_CHUNK];
    uint32_t bytes_read = 0;
    if (kernel_pipe_is_fd((uint32_t)fd)) {
        KERNEL_PIPE_TABLE *pipes = x86_process_manager_pipe();
        uint64_t owner = x86_syscall_owner_pid(cpu);
        int rc = kernel_pipe_read(pipes, owner, (uint32_t)fd, data, (uint32_t)want, &bytes_read);
        if (rc == KERNEL_PIPE_ERR_AGAIN) {
            return KERNEL_IPC_WOULD_BLOCK;
        }
        if (rc != KERNEL_PIPE_OK) {
            return RESULT_UNKNOWN;
        }
    }
    else {
        KERNEL_VFS *vfs = kernel_vfs();
        if (!vfs) {
            return RESULT_UNKNOWN;
        }
        ++cpu->SyscallNoSuspend;
        int status = kernel_vfs_read(vfs, cpu->Pid, (uint32_t)fd, data, (uint32_t)want, &bytes_read);
        --cpu->SyscallNoSuspend;
        if (status != KERNEL_STORAGE_OK) {
            return RESULT_UNKNOWN;
        }
    }
    if (bytes_read && x86_process_copy_user(cpu, (void *)buf_ptr, data, buf_ptr, bytes_read, 1)) {
        return RESULT_RANGE;
    }
    return (BOOT_U64)bytes_read;
}

// ====== x86_sys_write_file ======

BOOT_U64 x86_sys_write_file(X86_PROCESS_CPU *cpu, BOOT_U64 fd, BOOT_U64 buf_ptr, BOOT_U64 length) {
    if (!cpu || !cpu->Pid) {
        return RESULT_UNKNOWN;
    }
    if (!length) {
        return 0;
    }
    BOOT_U64 chunk = length > SYS_IO_CHUNK ? SYS_IO_CHUNK : length;
    BOOT_U32 range = x86_syscall_copy_range_chunked(buf_ptr, chunk, SYS_IO_CHUNK);
    if (range == 3) {
        return RESULT_LENGTH;
    }
    if (range != 1) {
        return RESULT_RANGE;
    }
    unsigned char data[SYS_IO_CHUNK];
    if (x86_process_copy_user(cpu, data, (const void *)buf_ptr, buf_ptr, chunk, 0)) {
        return RESULT_RANGE;
    }
    uint32_t written = 0;
    if (kernel_pipe_is_fd((uint32_t)fd)) {
        KERNEL_PIPE_TABLE *pipes = x86_process_manager_pipe();
        uint64_t owner = x86_syscall_owner_pid(cpu);
        int rc = kernel_pipe_write(pipes, owner, (uint32_t)fd, data, (uint32_t)chunk, &written);
        if (rc == KERNEL_PIPE_ERR_AGAIN) {
            return KERNEL_IPC_WOULD_BLOCK;
        }
        if (rc != KERNEL_PIPE_OK) {
            return RESULT_UNKNOWN;
        }
        return (BOOT_U64)written;
    }
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs) {
        return RESULT_UNKNOWN;
    }
    if (!x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_FS_WRITE)) {
        return RESULT_QUOTA;
    }
    ++cpu->SyscallNoSuspend;
    int status = kernel_vfs_write(vfs, cpu->Pid, (uint32_t)fd, data, (uint32_t)chunk, &written);
    --cpu->SyscallNoSuspend;
    if (status != KERNEL_STORAGE_OK) {
        return RESULT_UNKNOWN;
    }
    return (BOOT_U64)written;
}

// ====== x86_sys_close ======

BOOT_U64 x86_sys_close(X86_PROCESS_CPU *cpu, BOOT_U64 fd) {
    if (!cpu || !cpu->Pid) {
        return RESULT_UNKNOWN;
    }
    if (kernel_pipe_is_fd((uint32_t)fd)) {
        KERNEL_PIPE_TABLE *pipes = x86_process_manager_pipe();
        uint64_t owner = x86_syscall_owner_pid(cpu);
        return kernel_pipe_close(pipes, owner, (uint32_t)fd) == KERNEL_PIPE_OK ? 0ULL : RESULT_UNKNOWN;
    }
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs) {
        return RESULT_UNKNOWN;
    }
    ++cpu->SyscallNoSuspend;
    int status = kernel_vfs_close(vfs, cpu->Pid, (uint32_t)fd);
    --cpu->SyscallNoSuspend;
    return status == KERNEL_STORAGE_OK ? 0ULL : RESULT_UNKNOWN;
}

// ====== x86_sys_unlink ======

BOOT_U64 x86_sys_unlink(X86_PROCESS_CPU *cpu, BOOT_U64 path_ptr, BOOT_U64 path_len) {
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs || !cpu->Pid) {
        return RESULT_UNKNOWN;
    }
    if (!x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_FS_WRITE)) {
        return RESULT_QUOTA;
    }
    char path[KERNEL_VFS_PATH_CAPACITY] = {0};
    BOOT_U64 err = x86_syscall_copy_user_path(cpu, path_ptr, path_len, path);
    if (err) {
        return err;
    }
    ++cpu->SyscallNoSuspend;
    int status = kernel_vfs_unlink(vfs, path);
    --cpu->SyscallNoSuspend;
    return status == KERNEL_STORAGE_OK ? 0ULL : RESULT_UNKNOWN;
}

// ====== x86_sys_mkdir ======

BOOT_U64 x86_sys_mkdir(X86_PROCESS_CPU *cpu, BOOT_U64 path_ptr, BOOT_U64 path_len) {
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs || !cpu->Pid) {
        return RESULT_UNKNOWN;
    }
    if (!x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_FS_WRITE)) {
        return RESULT_QUOTA;
    }
    char path[KERNEL_VFS_PATH_CAPACITY] = {0};
    BOOT_U64 err = x86_syscall_copy_user_path(cpu, path_ptr, path_len, path);
    if (err) {
        return err;
    }
    ++cpu->SyscallNoSuspend;
    int status = kernel_vfs_mkdir(vfs, path);
    --cpu->SyscallNoSuspend;
    return status == KERNEL_STORAGE_OK ? 0ULL : RESULT_UNKNOWN;
}

// ====== x86_sys_rmdir ======

BOOT_U64 x86_sys_rmdir(X86_PROCESS_CPU *cpu, BOOT_U64 path_ptr, BOOT_U64 path_len) {
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs || !cpu->Pid) {
        return RESULT_UNKNOWN;
    }
    if (!x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_FS_WRITE)) {
        return RESULT_QUOTA;
    }
    char path[KERNEL_VFS_PATH_CAPACITY] = {0};
    BOOT_U64 err = x86_syscall_copy_user_path(cpu, path_ptr, path_len, path);
    if (err) {
        return err;
    }
    ++cpu->SyscallNoSuspend;
    int status = kernel_vfs_rmdir(vfs, path);
    --cpu->SyscallNoSuspend;
    return status == KERNEL_STORAGE_OK ? 0ULL : RESULT_UNKNOWN;
}

// ====== x86_sys_rename ======

typedef struct {
    BOOT_U64  OldPtr;
    BOOT_U64  OldLen;
    BOOT_U64  NewPtr;
    BOOT_U64  NewLen;
} X86_RENAME_ARGS;

BOOT_U64 x86_sys_rename(X86_PROCESS_CPU *cpu, BOOT_U64 args_ptr) {
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs || !cpu->Pid) {
        return RESULT_UNKNOWN;
    }
    if (!x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_FS_WRITE)) {
        return RESULT_QUOTA;
    }
    X86_RENAME_ARGS args = {0};
    if (x86_process_copy_range(args_ptr, sizeof(args)) != 1 ||
        x86_process_copy_user(cpu, &args, (const void *)args_ptr, args_ptr, sizeof(args), 0)
    ) {
        return RESULT_RANGE;
    }
    char old_path[KERNEL_VFS_PATH_CAPACITY] = {0};
    char new_path[KERNEL_VFS_PATH_CAPACITY] = {0};
    BOOT_U64 err = x86_syscall_copy_user_path(cpu, args.OldPtr, args.OldLen, old_path);
    if (err) {
        return err;
    }
    err = x86_syscall_copy_user_path(cpu, args.NewPtr, args.NewLen, new_path);
    if (err) {
        return err;
    }
    ++cpu->SyscallNoSuspend;
    int status = kernel_vfs_rename(vfs, old_path, new_path);
    --cpu->SyscallNoSuspend;
    return status == KERNEL_STORAGE_OK ? 0ULL : RESULT_UNKNOWN;
}

// ====== x86_sys_list_dir ======

BOOT_U64 x86_sys_list_dir(X86_PROCESS_CPU *cpu, BOOT_U64 path_ptr, BOOT_U64 packed_lens, BOOT_U64 buf_ptr) {
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs || !cpu->Pid) {
        return RESULT_UNKNOWN;
    }
    BOOT_U64 path_len = packed_lens >> 32;
    BOOT_U64 buf_len = packed_lens & 0xFFFFFFFFULL;
    if (!buf_len) {
        return 0ULL;
    }
    if (buf_len > 4096ULL) {
        return RESULT_LENGTH;
    }
    BOOT_U32 range = x86_syscall_copy_range_chunked(buf_ptr, buf_len, 4096ULL);
    if (range == 3) {
        return RESULT_LENGTH;
    }
    if (range != 1) {
        return RESULT_RANGE;
    }
    char path[KERNEL_VFS_PATH_CAPACITY] = {0};
    BOOT_U64 err = x86_syscall_copy_user_path(cpu, path_ptr, path_len, path);
    if (err) {
        return err;
    }
    unsigned char stage[MAX_COPY] = {0};
    uint32_t stage_len = 0U;
    uint32_t total = 0U;
    for (uint32_t idx = 0U; idx < 256U; ++idx) {
        KERNEL_VFS_STAT st = {0};
        ++cpu->SyscallNoSuspend;
        int r = kernel_vfs_readdir(vfs, path, idx, &st);
        --cpu->SyscallNoSuspend;
        if (r == KERNEL_STORAGE_ERR_NOT_FOUND) {
            break;
        }
        if (r != KERNEL_STORAGE_OK) {
            return RESULT_UNKNOWN;
        }
        uint32_t needed = st.NameLen + (st.IsDirectory ? 2U : 1U);
        if (needed > MAX_COPY) {
            continue;
        }
        if (total + stage_len + needed > (uint32_t)buf_len) {
            break;
        }
        if (stage_len + needed > MAX_COPY) {
            if (x86_process_copy_user(cpu, (void *)(buf_ptr + total), stage, buf_ptr + total, stage_len, 1)) {
                return RESULT_RANGE;
            }
            total += stage_len;
            stage_len = 0U;
        }
        for (uint32_t c = 0U; c < st.NameLen; ++c) {
            stage[stage_len++] = (unsigned char)st.Name[c];
        }
        if (st.IsDirectory) {
            stage[stage_len++] = '/';
        }
        stage[stage_len++] = '\n';
    }
    if (stage_len) {
        if (x86_process_copy_user(cpu, (void *)(buf_ptr + total), stage, buf_ptr + total, stage_len, 1)) {
            return RESULT_RANGE;
        }
        total += stage_len;
    }
    return (BOOT_U64)total;
}

// ====== x86_sys_sync ======

BOOT_U64 x86_sys_sync(X86_PROCESS_CPU *cpu) {
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs || !cpu->Pid) {
        return RESULT_UNKNOWN;
    }
    if (!x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_FS_WRITE)) {
        return RESULT_QUOTA;
    }
    ++cpu->SyscallNoSuspend;
    int status = kernel_vfs_sync(vfs);
    --cpu->SyscallNoSuspend;
    if (status != KERNEL_STORAGE_OK) {
        kernel_text("SYS_SYNC_ERROR: pid ");
        kernel_number(cpu->Pid);
        kernel_text(" status ");
        kernel_number((BOOT_U64)(int64_t)status);
        kernel_text("\n");
        return RESULT_UNKNOWN;
    }
    return 0ULL;
}

// ====== x86_sys_pipe ======

BOOT_U64 x86_sys_pipe(X86_PROCESS_CPU *cpu, BOOT_U64 fds_ptr) {
    if (!cpu ||
        !cpu->Pid ||
        !fds_ptr ||
        x86_process_copy_range(fds_ptr, sizeof(int32_t) * 2U) != 1U
    ) {
        return RESULT_RANGE;
    }
    KERNEL_PIPE_TABLE *pipes = x86_process_manager_pipe();
    uint64_t owner = x86_syscall_owner_pid(cpu);
    uint32_t rfd = 0U;
    uint32_t wfd = 0U;
    int rc = kernel_pipe_create(pipes, owner, &rfd, &wfd);
    if (rc == KERNEL_PIPE_ERR_NOMEM) {
        return RESULT_QUOTA;
    }
    if (rc != KERNEL_PIPE_OK) {
        return RESULT_UNKNOWN;
    }
    int32_t pair[2] = { (int32_t)rfd, (int32_t)wfd };
    if (x86_process_copy_user(cpu, (void *)(uintptr_t)fds_ptr, pair, fds_ptr, sizeof(pair), 1ULL)) {
        (void)kernel_pipe_close(pipes, owner, rfd);
        (void)kernel_pipe_close(pipes, owner, wfd);
        return RESULT_RANGE;
    }
    return 0ULL;
}

// ====== x86_sys_stat ======

BOOT_U64 x86_sys_stat(X86_PROCESS_CPU *cpu, BOOT_U64 path_ptr, BOOT_U64 path_len, BOOT_U64 stat_ptr) {
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs || !cpu || !cpu->Pid) {
        return RESULT_UNKNOWN;
    }
    if (!stat_ptr ||
        x86_process_copy_range(stat_ptr, sizeof(X86_STAT)) != 1U
    ) {
        return RESULT_RANGE;
    }
    char path[KERNEL_VFS_PATH_CAPACITY] = {0};
    BOOT_U64 err = x86_syscall_copy_user_path(cpu, path_ptr, path_len, path);
    if (err) {
        return err;
    }
    KERNEL_VFS_STAT st = {0};
    ++cpu->SyscallNoSuspend;
    int status = kernel_vfs_stat(vfs, path, &st);
    --cpu->SyscallNoSuspend;
    if (status != KERNEL_STORAGE_OK) {
        return RESULT_UNKNOWN;
    }
    X86_STAT out = {0};
    out.Size = st.Size;
    out.Mode = st.IsDirectory ? (0040000U | 0755U) : (0100000U | 0644U);
    out.Nlink = 1U;
    out.Ino = st.FirstCluster;
    if (x86_process_copy_user(cpu, (void *)(uintptr_t)stat_ptr, &out, stat_ptr, sizeof(out), 1ULL)) {
        return RESULT_RANGE;
    }
    return 0ULL;
}

// ====== x86_sys_lseek ======

BOOT_U64 x86_sys_lseek(X86_PROCESS_CPU *cpu, BOOT_U64 fd, BOOT_U64 offset_raw, BOOT_U64 whence) {
    KERNEL_VFS *vfs = kernel_vfs();
    uint64_t owner = x86_syscall_owner_pid(cpu);
    if (!vfs || !owner) {
        return RESULT_UNKNOWN;
    }
    uint64_t pos = 0ULL;
    ++cpu->SyscallNoSuspend;
    int status = kernel_vfs_lseek(vfs, owner, (uint32_t)fd, (int64_t)offset_raw, (uint32_t)whence, &pos);
    --cpu->SyscallNoSuspend;
    if (status != KERNEL_STORAGE_OK) {
        return RESULT_UNKNOWN;
    }
    return (BOOT_U64)pos;
}

// ====== x86_sys_fstat ======

BOOT_U64 x86_sys_fstat(X86_PROCESS_CPU *cpu, BOOT_U64 fd, BOOT_U64 stat_ptr) {
    uint64_t owner = x86_syscall_owner_pid(cpu);
    if (!owner ||
        !stat_ptr ||
        x86_process_copy_range(stat_ptr, sizeof(X86_STAT)) != 1U
    ) {
        return RESULT_RANGE;
    }
    X86_STAT out = {0};
    if (kernel_pipe_is_fd((uint32_t)fd)) {
        KERNEL_PIPE_TABLE *pipes = x86_process_manager_pipe();
        if (kernel_pipe_poll(pipes, owner, (uint32_t)fd, 0) == KERNEL_POLLNVAL) {
            return RESULT_UNKNOWN;
        }
        out.Size = 0ULL;
        out.Mode = 0010000U | 0600U;
        out.Nlink = 1U;
        out.Ino = (BOOT_U64)fd;
    }
    else {
        KERNEL_VFS *vfs = kernel_vfs();
        KERNEL_VFS_STAT st = {0};
        if (!vfs) {
            return RESULT_UNKNOWN;
        }
        ++cpu->SyscallNoSuspend;
        int status = kernel_vfs_fstat(vfs, owner, (uint32_t)fd, &st);
        --cpu->SyscallNoSuspend;
        if (status != KERNEL_STORAGE_OK) {
            return RESULT_UNKNOWN;
        }
        out.Size = st.Size;
        out.Mode = st.IsDirectory ? (0040000U | 0755U) : (0100000U | 0644U);
        out.Nlink = 1U;
        out.Ino = st.FirstCluster;
    }
    if (x86_process_copy_user(cpu, (void *)(uintptr_t)stat_ptr, &out, stat_ptr, sizeof(out), 1ULL)) {
        return RESULT_RANGE;
    }
    return 0ULL;
}

// ====== x86_sys_dup ======

BOOT_U64 x86_sys_dup(X86_PROCESS_CPU *cpu, BOOT_U64 old_fd, BOOT_U64 target_fd) {
    KERNEL_VFS *vfs = kernel_vfs();
    uint64_t owner = x86_syscall_owner_pid(cpu);
    if (!vfs || !owner) {
        return RESULT_UNKNOWN;
    }
    if (target_fd != 0ULL && target_fd == old_fd) {
        return old_fd;
    }
    uint32_t max_open = KERNEL_PROCESS_DEFAULT_OPEN_FILES;
    if (cpu->Table) {
        KERNEL_PROCESS_BUDGET budget = {0};
        if (kernel_process_get_budget(cpu->Table, cpu->Pid, &budget)) {
            max_open = budget.MaxOpenFiles;
        }
    }
    uint32_t new_fd = 0U;
    ++cpu->SyscallNoSuspend;
    int rc = kernel_vfs_dup(vfs, owner, (uint32_t)old_fd, max_open, &new_fd);
    --cpu->SyscallNoSuspend;
    if (rc == KERNEL_STORAGE_ERR_NOMEM) {
        return RESULT_QUOTA;
    }
    if (rc != KERNEL_STORAGE_OK) {
        return RESULT_UNKNOWN;
    }
    return (BOOT_U64)new_fd;
}

// ====== x86_sys_fcntl ======

BOOT_U64 x86_sys_fcntl(X86_PROCESS_CPU *cpu, BOOT_U64 fd, BOOT_U64 cmd, BOOT_U64 arg) {
    uint64_t owner = x86_syscall_owner_pid(cpu);
    if (!owner) {
        return RESULT_UNKNOWN;
    }
    if (kernel_pipe_is_fd((uint32_t)fd)) {
        KERNEL_PIPE_TABLE *pipes = x86_process_manager_pipe();
        if (kernel_pipe_poll(pipes, owner, (uint32_t)fd, 0) == KERNEL_POLLNVAL) {
            return RESULT_UNKNOWN;
        }
        if (cmd == KERNEL_VFS_F_GETFL) {
            return (BOOT_U64)KERNEL_VFS_O_NONBLOCK;
        }
        if (cmd == KERNEL_VFS_F_SETFL ||
            cmd == KERNEL_VFS_F_GETFD ||
            cmd == KERNEL_VFS_F_SETFD
        ) {
            return 0ULL;
        }
        return RESULT_UNKNOWN;
    }
    if (cmd == KERNEL_VFS_F_DUPFD) {
        return x86_sys_dup(cpu, fd, 0ULL);
    }
    KERNEL_VFS *vfs = kernel_vfs();
    uint32_t res = 0U;
    if (!vfs) {
        return RESULT_UNKNOWN;
    }
    ++cpu->SyscallNoSuspend;
    int status = kernel_vfs_fcntl(vfs, owner, (uint32_t)fd, (uint32_t)cmd, (uint32_t)arg, &res);
    --cpu->SyscallNoSuspend;
    if (status != KERNEL_STORAGE_OK) {
        return RESULT_UNKNOWN;
    }
    return (BOOT_U64)res;
}
