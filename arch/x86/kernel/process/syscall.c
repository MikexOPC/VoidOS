#include "internal.h"
#include "gui.h"
#include "kernel/net/net.h"
#include "manager.h"
#include "kernel/mm/heap/heap.h"
#include "kernel/vfs/vfs.h"
#include "integrity/integrity.h"
#include "lib/memory/copy.h"
#include "arch/x86/kernel/cpu/percpu/internal.h"
#ifdef KERNEL_PS2_INPUT
#include "arch/x86/kernel/scheduler/irq/preempt.h"
#endif

extern KERNEL_HEAP *kernel_heap(void);

#define CONSOLE_RING_CAPACITY 512U

static unsigned char console_ring[CONSOLE_RING_CAPACITY];
static uint32_t console_ring_head;
static uint32_t console_ring_tail;
static uint32_t console_ring_count;

// ====== x86_process_console_push ======

int x86_process_console_push(const unsigned char *bytes, uint32_t length)
{
    if (!bytes || !length)
        return 0;
    uint64_t saved_if = ks_irq_save();
    uint32_t pushed = 0U;
    for (uint32_t idx = 0; idx < length && console_ring_count < CONSOLE_RING_CAPACITY; ++idx) {
        console_ring[console_ring_tail] = bytes[idx];
        console_ring_tail = (console_ring_tail + 1U) % CONSOLE_RING_CAPACITY;
        ++console_ring_count;
        ++pushed;
    }
    ks_irq_restore(saved_if);
    return pushed == length;
}

// ====== copy_checked ======

static BOOT_U64 copy_checked(X86_PROCESS_CPU *cpu, void *target, const void *source,
    BOOT_U64 pointer, BOOT_U64 length, BOOT_U64 write)
{
    if (!length)
        return 0;
    // Stage through cpu->CopyScratch (in kernel .bss, mapped in both KernelRoot and UserRoot)
    // so kernel buffers on heap-backed per-process syscall stacks stay KPTI-isolated from UserRoot.
    unsigned char *dst_bytes = (unsigned char *)target;
    const unsigned char *src_bytes = (const unsigned char *)source;
    BOOT_U64 offset = 0;
    ++cpu->SyscallNoSuspend;
    while (offset < length) {
        BOOT_U64 chunk = length - offset;
        if (chunk > sizeof(cpu->CopyScratch))
            chunk = sizeof(cpu->CopyScratch);
        // Critical section: UserRoot CR3, STAC/CLAC, and per-CPU CopyScratch must stay atomic.
        uint64_t saved_if = ks_irq_save();
        if (write)
            os_mem_copy(cpu->CopyScratch, src_bytes + offset, (size_t)chunk);
        cpu->CopyPointer = pointer + offset;
        cpu->CopyLength = chunk;
        cpu->CopyWrite = write;
        BOOT_U64 failed = write
            ? x86_process_copy(dst_bytes + offset, cpu->CopyScratch, chunk)
            : x86_process_copy(cpu->CopyScratch, src_bytes + offset, chunk);
        cpu->CopyPointer = 0;
        cpu->CopyLength = 0;
        if (__readeflags() & FLAG_AC) process_die("PROCESS_AC_RETAINED");
        if (!failed && !write)
            os_mem_copy(dst_bytes + offset, cpu->CopyScratch, (size_t)chunk);
        ks_irq_restore(saved_if);
        if (failed) {
            --cpu->SyscallNoSuspend;
            return failed;
        }
        offset += chunk;
    }
    --cpu->SyscallNoSuspend;
    return 0;
}

// ====== copy_range_chunked_private ======

static BOOT_U32 copy_range_chunked_private(BOOT_U64 pointer, BOOT_U64 length, BOOT_U64 max_len)
{
    if (length > max_len)
        return 3U;
    if (!length)
        return x86_process_copy_range(pointer, 0ULL);
    for (BOOT_U64 off = 0ULL; off < length; ) {
        BOOT_U64 chunk = length - off;
        if (chunk > MAX_COPY)
            chunk = MAX_COPY;
        if (pointer > ~0ULL - off)
            return 2U;
        BOOT_U32 range = x86_process_copy_range(pointer + off, chunk);
        if (range != 1U)
            return range;
        off += chunk;
    }
    return 1U;
}

// ====== x86_process_copy_user ======

BOOT_U64 x86_process_copy_user(X86_PROCESS_CPU *cpu, void *target, const void *source,
    BOOT_U64 pointer, BOOT_U64 length, BOOT_U64 write)
{
    return copy_checked(cpu, target, source, pointer, length, write);
}

// ====== sys_write ======

static BOOT_U64 sys_write(X86_PROCESS_CPU *cpu, BOOT_U64 pointer, BOOT_U64 length)
{
    BOOT_U32 range = x86_process_copy_range(pointer, length);
    if (range == 3) return RESULT_LENGTH;
    if (range != 1) return RESULT_RANGE;
    if (!length) return 0;
    if (!x86_process_write_allowed(cpu->WrittenBytes, length)) return RESULT_QUOTA;
    if (copy_checked(cpu, cpu->Buffer, (const void *)pointer, pointer, length, 0)) {
        for (BOOT_U32 index = 0; index <= MAX_COPY; ++index) ((volatile unsigned char *)cpu->Buffer)[index] = 0;
        return RESULT_RANGE;
    }
    x86_process_console_filter(cpu->Buffer, length);
    if (!kernel_text("USER: ")) return RESULT_UNKNOWN;
    for (BOOT_U64 offset = 0; offset < length; offset += TEXT_BLOCK) {
        BOOT_U64 end = offset + TEXT_BLOCK < length ? offset + TEXT_BLOCK : length;
        unsigned char saved = cpu->Buffer[end];
        cpu->Buffer[end] = 0;
        if (!kernel_text((const char *)cpu->Buffer + offset)) {
            cpu->Buffer[end] = saved;
            return RESULT_UNKNOWN;
        }
        cpu->Buffer[end] = saved;
    }
    if (cpu->Buffer[length - 1] != '\n') {
        if (!kernel_text("\n")) return RESULT_UNKNOWN;
    }
    cpu->WrittenBytes += length;
    ++cpu->Current->Writes;
    if (cpu->Table && cpu->Pid)
        (void)kernel_process_record_write(cpu->Table, cpu->Pid, length);
    return length;
}

// ====== sys_send ======

static BOOT_U64 sys_send(X86_PROCESS_CPU *cpu, BOOT_U64 handle, BOOT_U64 pointer, BOOT_U64 len)
{
    BOOT_U64 status = cpu->Table
        ? kernel_ipc_send_check(cpu->Table, cpu->Pid, handle, len)
        : x86_ipc_send_check(cpu->IpcChannel, cpu->IpcEndpoint, handle, len);
    if (status) return status;
    unsigned char data[IPC_MESSAGE_BYTES];
    if (x86_process_copy_range(pointer, len) != 1 ||
        copy_checked(cpu, data, (const void *)pointer, pointer, len, 0)) return RESULT_RANGE;
    if (len < IPC_MESSAGE_BYTES)
        os_mem_zero(data + len, (size_t)(IPC_MESSAGE_BYTES - len));
    if (cpu->Table) {
        uint32_t wake_task = KERNEL_TASK_NONE;
        return kernel_ipc_send(cpu->Table, cpu->Pid, handle, data, len, &wake_task);
    }
    return x86_ipc_send(cpu->IpcChannel, cpu->IpcEndpoint, handle, data, len);
}

// ====== sys_recv ======

static BOOT_U64 sys_recv(X86_PROCESS_CPU *cpu, BOOT_U64 handle, BOOT_U64 pointer, BOOT_U64 capacity)
{
    unsigned char data[IPC_MESSAGE_BYTES];
    BOOT_U64 cap_eff = capacity > IPC_MESSAGE_BYTES ? IPC_MESSAGE_BYTES : capacity;
    BOOT_U64 len = cpu->Table
        ? kernel_ipc_peek(cpu->Table, cpu->Pid, handle, data, cap_eff)
        : x86_ipc_peek(cpu->IpcChannel, cpu->IpcEndpoint, handle, data, cap_eff);
    if (len > sizeof(data)) return len;
    if (!len || x86_process_copy_range(pointer, len) != 1 ||
        copy_checked(cpu, (void *)pointer, data, pointer, len, 1)) return RESULT_RANGE;
    BOOT_U64 consumed = cpu->Table
        ? kernel_ipc_consume(cpu->Table, cpu->Pid, handle)
        : x86_ipc_consume(cpu->IpcChannel, cpu->IpcEndpoint, handle);
    if (consumed) return RESULT_UNKNOWN;
    return len;
}

// ====== copy_user_path_private ======

static BOOT_U64 copy_user_path_private(
    X86_PROCESS_CPU *cpu,
    BOOT_U64 pointer,
    BOOT_U64 length,
    char *path_out
)
{
    if (!length || length >= KERNEL_VFS_PATH_CAPACITY - 1U) return RESULT_LENGTH;
    BOOT_U32 range = x86_process_copy_range(pointer, length);
    if (range == 3) return RESULT_LENGTH;
    if (range != 1) return RESULT_RANGE;
    unsigned char raw[KERNEL_VFS_PATH_CAPACITY] = {0};
    if (copy_checked(cpu, raw, (const void *)pointer, pointer, length, 0))
        return RESULT_RANGE;
    uint32_t out_idx = 0;
    if (raw[0] != '/') path_out[out_idx++] = '/';
    for (BOOT_U64 idx = 0; idx < length; ++idx) {
        if (!raw[idx] || raw[idx] < 32 || raw[idx] >= 127)
            return RESULT_RANGE;
        path_out[out_idx++] = (char)raw[idx];
    }
    path_out[out_idx] = 0;
    return 0;
}

// ====== syscall_owner_pid_private ======

static uint64_t syscall_owner_pid_private(X86_PROCESS_CPU *cpu) {
    if (!cpu
        || !cpu->Pid
    ) {
        return 0ULL;
    }
    X86_PROCESS_SLOT *slot = x86_process_slot_for_pid(cpu->Pid);
    if (slot
        && slot->SharedAddressSpace
        && slot->OwnerPid
    ) {
        return slot->OwnerPid;
    }
    return cpu->Pid;
}

// ====== syscall_has_cap_private ======

static int syscall_has_cap_private(X86_PROCESS_CPU *cpu, uint32_t flag)
{
    if (!cpu || !cpu->Pid || !cpu->Table)
        return 0;
    KERNEL_PROCESS_BUDGET budget = {0};
    if (!kernel_process_get_budget(cpu->Table, cpu->Pid, &budget))
        return 0;
    return (budget.Flags & flag) != 0U;
}

// ====== sys_open ======

static BOOT_U64 sys_open(X86_PROCESS_CPU *cpu, BOOT_U64 path_ptr, BOOT_U64 path_len, BOOT_U64 flags)
{
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs || !cpu->Pid) return RESULT_UNKNOWN;
    if ((flags & (KERNEL_VFS_O_WRONLY | KERNEL_VFS_O_RDWR | KERNEL_VFS_O_CREAT | KERNEL_VFS_O_TRUNC)) != 0ULL &&
        !syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_FS_WRITE))
        return RESULT_QUOTA;
    uint32_t max_open = KERNEL_PROCESS_DEFAULT_OPEN_FILES;
    if (cpu->Table) {
        KERNEL_PROCESS_BUDGET budget = {0};
        if (kernel_process_get_budget(cpu->Table, cpu->Pid, &budget))
            max_open = budget.MaxOpenFiles;
    }
    char path[KERNEL_VFS_PATH_CAPACITY] = {0};
    BOOT_U64 err = copy_user_path_private(cpu, path_ptr, path_len, path);
    if (err) return err;
    uint32_t fd = 0;
    ++cpu->SyscallNoSuspend;
    int status = kernel_vfs_open_bounded(vfs, cpu->Pid, path, (uint32_t)flags, max_open, &fd);
    --cpu->SyscallNoSuspend;
    if (status == KERNEL_STORAGE_ERR_NOMEM)
        return RESULT_QUOTA;
    if (status != KERNEL_STORAGE_OK)
        return RESULT_UNKNOWN;
    return (BOOT_U64)fd;
}

// ====== sys_read ======

static BOOT_U64 sys_read(X86_PROCESS_CPU *cpu, BOOT_U64 fd, BOOT_U64 buf_ptr, BOOT_U64 length)
{
    if (!cpu || !cpu->Pid) return RESULT_UNKNOWN;
    if (!length) return 0;
    BOOT_U64 want = length > SYS_IO_CHUNK ? SYS_IO_CHUNK : length;
    BOOT_U32 range = copy_range_chunked_private(buf_ptr, want, SYS_IO_CHUNK);
    if (range == 3) return RESULT_LENGTH;
    if (range != 1) return RESULT_RANGE;
    unsigned char data[SYS_IO_CHUNK];
    uint32_t bytes_read = 0;
    if (kernel_pipe_is_fd((uint32_t)fd)) {
        KERNEL_PIPE_TABLE *pipes = x86_process_manager_pipe();
        uint64_t owner = syscall_owner_pid_private(cpu);
        int rc = kernel_pipe_read(pipes, owner, (uint32_t)fd, data, (uint32_t)want, &bytes_read);
        if (rc == KERNEL_PIPE_ERR_AGAIN)
            return KERNEL_IPC_WOULD_BLOCK;
        if (rc != KERNEL_PIPE_OK)
            return RESULT_UNKNOWN;
    } else {
        KERNEL_VFS *vfs = kernel_vfs();
        if (!vfs) return RESULT_UNKNOWN;
        ++cpu->SyscallNoSuspend;
        int status = kernel_vfs_read(vfs, cpu->Pid, (uint32_t)fd, data, (uint32_t)want, &bytes_read);
        --cpu->SyscallNoSuspend;
        if (status != KERNEL_STORAGE_OK)
            return RESULT_UNKNOWN;
    }
    if (bytes_read && copy_checked(cpu, (void *)buf_ptr, data, buf_ptr, bytes_read, 1))
        return RESULT_RANGE;
    return (BOOT_U64)bytes_read;
}

// ====== sys_write_file ======

static BOOT_U64 sys_write_file(X86_PROCESS_CPU *cpu, BOOT_U64 fd, BOOT_U64 buf_ptr, BOOT_U64 length)
{
    if (!cpu || !cpu->Pid) return RESULT_UNKNOWN;
    if (!length) return 0;
    BOOT_U64 chunk = length > SYS_IO_CHUNK ? SYS_IO_CHUNK : length;
    BOOT_U32 range = copy_range_chunked_private(buf_ptr, chunk, SYS_IO_CHUNK);
    if (range == 3) return RESULT_LENGTH;
    if (range != 1) return RESULT_RANGE;
    unsigned char data[SYS_IO_CHUNK];
    if (copy_checked(cpu, data, (const void *)buf_ptr, buf_ptr, chunk, 0))
        return RESULT_RANGE;
    uint32_t written = 0;
    if (kernel_pipe_is_fd((uint32_t)fd)) {
        KERNEL_PIPE_TABLE *pipes = x86_process_manager_pipe();
        uint64_t owner = syscall_owner_pid_private(cpu);
        int rc = kernel_pipe_write(pipes, owner, (uint32_t)fd, data, (uint32_t)chunk, &written);
        if (rc == KERNEL_PIPE_ERR_AGAIN)
            return KERNEL_IPC_WOULD_BLOCK;
        if (rc != KERNEL_PIPE_OK)
            return RESULT_UNKNOWN;
        return (BOOT_U64)written;
    }
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs) return RESULT_UNKNOWN;
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_FS_WRITE)) return RESULT_QUOTA;
    ++cpu->SyscallNoSuspend;
    int status = kernel_vfs_write(vfs, cpu->Pid, (uint32_t)fd, data, (uint32_t)chunk, &written);
    --cpu->SyscallNoSuspend;
    if (status != KERNEL_STORAGE_OK)
        return RESULT_UNKNOWN;
    return (BOOT_U64)written;
}

// ====== sys_close ======

static BOOT_U64 sys_close(X86_PROCESS_CPU *cpu, BOOT_U64 fd)
{
    if (!cpu || !cpu->Pid) return RESULT_UNKNOWN;
    if (kernel_pipe_is_fd((uint32_t)fd)) {
        KERNEL_PIPE_TABLE *pipes = x86_process_manager_pipe();
        uint64_t owner = syscall_owner_pid_private(cpu);
        return kernel_pipe_close(pipes, owner, (uint32_t)fd) == KERNEL_PIPE_OK ? 0ULL : RESULT_UNKNOWN;
    }
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs) return RESULT_UNKNOWN;
    ++cpu->SyscallNoSuspend;
    int status = kernel_vfs_close(vfs, cpu->Pid, (uint32_t)fd);
    --cpu->SyscallNoSuspend;
    return status == KERNEL_STORAGE_OK ? 0ULL : RESULT_UNKNOWN;
}

// ====== sys_unlink ======

static BOOT_U64 sys_unlink(X86_PROCESS_CPU *cpu, BOOT_U64 path_ptr, BOOT_U64 path_len)
{
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs || !cpu->Pid) return RESULT_UNKNOWN;
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_FS_WRITE)) return RESULT_QUOTA;
    char path[KERNEL_VFS_PATH_CAPACITY] = {0};
    BOOT_U64 err = copy_user_path_private(cpu, path_ptr, path_len, path);
    if (err) return err;
    ++cpu->SyscallNoSuspend;
    int status = kernel_vfs_unlink(vfs, path);
    --cpu->SyscallNoSuspend;
    return status == KERNEL_STORAGE_OK ? 0ULL : RESULT_UNKNOWN;
}

// ====== sys_mkdir ======

static BOOT_U64 sys_mkdir(X86_PROCESS_CPU *cpu, BOOT_U64 path_ptr, BOOT_U64 path_len)
{
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs || !cpu->Pid) return RESULT_UNKNOWN;
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_FS_WRITE)) return RESULT_QUOTA;
    char path[KERNEL_VFS_PATH_CAPACITY] = {0};
    BOOT_U64 err = copy_user_path_private(cpu, path_ptr, path_len, path);
    if (err) return err;
    ++cpu->SyscallNoSuspend;
    int status = kernel_vfs_mkdir(vfs, path);
    --cpu->SyscallNoSuspend;
    return status == KERNEL_STORAGE_OK ? 0ULL : RESULT_UNKNOWN;
}

// ====== sys_rmdir ======

static BOOT_U64 sys_rmdir(X86_PROCESS_CPU *cpu, BOOT_U64 path_ptr, BOOT_U64 path_len)
{
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs || !cpu->Pid) return RESULT_UNKNOWN;
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_FS_WRITE)) return RESULT_QUOTA;
    char path[KERNEL_VFS_PATH_CAPACITY] = {0};
    BOOT_U64 err = copy_user_path_private(cpu, path_ptr, path_len, path);
    if (err) return err;
    ++cpu->SyscallNoSuspend;
    int status = kernel_vfs_rmdir(vfs, path);
    --cpu->SyscallNoSuspend;
    return status == KERNEL_STORAGE_OK ? 0ULL : RESULT_UNKNOWN;
}

// ====== sys_rename ======

typedef struct {
    BOOT_U64  OldPtr;
    BOOT_U64  OldLen;
    BOOT_U64  NewPtr;
    BOOT_U64  NewLen;
} X86_RENAME_ARGS;

static BOOT_U64 sys_rename(X86_PROCESS_CPU *cpu, BOOT_U64 args_ptr)
{
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs || !cpu->Pid) return RESULT_UNKNOWN;
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_FS_WRITE)) return RESULT_QUOTA;
    X86_RENAME_ARGS args = {0};
    if (x86_process_copy_range(args_ptr, sizeof(args)) != 1 ||
        copy_checked(cpu, &args, (const void *)args_ptr, args_ptr, sizeof(args), 0))
        return RESULT_RANGE;
    char old_path[KERNEL_VFS_PATH_CAPACITY] = {0};
    char new_path[KERNEL_VFS_PATH_CAPACITY] = {0};
    BOOT_U64 err = copy_user_path_private(cpu, args.OldPtr, args.OldLen, old_path);
    if (err) return err;
    err = copy_user_path_private(cpu, args.NewPtr, args.NewLen, new_path);
    if (err) return err;
    ++cpu->SyscallNoSuspend;
    int status = kernel_vfs_rename(vfs, old_path, new_path);
    --cpu->SyscallNoSuspend;
    return status == KERNEL_STORAGE_OK ? 0ULL : RESULT_UNKNOWN;
}

// ====== sys_spawn ======

static BOOT_U64 sys_spawn(X86_PROCESS_CPU *cpu, BOOT_U64 path_ptr, BOOT_U64 path_len, BOOT_U64 args_ptr)
{
    if (cpu != &x86_process_cpus[0])
        return RESULT_QUOTA;
    if (!cpu->Table || !cpu->Pid || !x86_process_manager_ready())
        return RESULT_UNKNOWN;
    // Per-PID direct child cap (16) to block fork-bombs from Ring 3.
    uint64_t existing_children[16];
    if (kernel_process_list_children(cpu->Table, cpu->Pid, existing_children, 16U) >= 16U)
        return RESULT_QUOTA;
    char path[KERNEL_VFS_PATH_CAPACITY] = {0};
    BOOT_U64 err = copy_user_path_private(cpu, path_ptr, path_len, path);
    if (err) return err;
    X86_SPAWN_ARGS args = {0};
    const KERNEL_PROCESS_BUDGET *budget_ptr = NULL;
    if (args_ptr) {
        if (x86_process_copy_range(args_ptr, sizeof(args)) != 1 ||
            copy_checked(cpu, &args, (const void *)args_ptr, args_ptr, sizeof(args), 0))
            return RESULT_RANGE;
        if (args.UseBudget)
            budget_ptr = &args.Budget;
    }
    if (args.Flags & ~1U)
        return RESULT_RANGE;
    if (args.Flags == 1U) {
        if (x86_process_copy_range(args.InitialArg, 16U) != 1)
            return RESULT_RANGE;
        uint64_t result[2] = {0};
        if (!x86_process_spawn_connected(path, cpu->Pid, budget_ptr, &result[0], &result[1]))
            return RESULT_UNKNOWN;
        if (copy_checked(cpu, (void *)args.InitialArg, result, args.InitialArg, sizeof(result), 1)) {
            uint32_t wake = KERNEL_TASK_NONE;
            (void)kernel_ipc_close_handle(cpu->Table, cpu->Pid, result[1], &wake);
            (void)x86_process_kill(result[0]);
            (void)x86_process_reap(result[0], NULL);
            return RESULT_RANGE;
        }
        return result[0];
    }
    uint64_t child_pid = 0;
    if (!x86_process_spawn_vfs(path, cpu->Pid, 0, budget_ptr, &child_pid))
        return RESULT_UNKNOWN;
    if (args_ptr && args.InitialArg) {
        if (!x86_process_set_arg(child_pid, args.InitialArg)) {
            (void)x86_process_kill(child_pid);
            (void)x86_process_reap(child_pid, NULL);
            return RESULT_UNKNOWN;
        }
    }
    return child_pid;
}

// ====== sys_process_stop ======

static BOOT_U64 sys_process_stop(X86_PROCESS_CPU *cpu, BOOT_U64 pid)
{
    KERNEL_PROCESS_INFO info = {0};
    if (!cpu->Pid ||
        !x86_process_query(pid, &info) ||
        info.ParentPid != cpu->Pid
    )
        return RESULT_RANGE;
    if (info.State == KERNEL_PROC_ZOMBIE)
        return 0;
    return x86_process_kill(pid) ? 0 : RESULT_UNKNOWN;
}

// ====== sys_ipc_close ======

static BOOT_U64 sys_ipc_close(X86_PROCESS_CPU *cpu, BOOT_U64 handle)
{
    uint32_t wake = KERNEL_TASK_NONE;
    return kernel_ipc_close_handle(cpu->Table, cpu->Pid, handle, &wake) ? 0 : RESULT_RANGE;
}

// ====== sys_wait_pid ======

static BOOT_U64 sys_wait_pid(X86_PROCESS_CPU *cpu, BOOT_U64 child_pid, BOOT_U64 status_ptr)
{
    if (!cpu->Table || !cpu->Pid || !child_pid || child_pid == cpu->Pid)
        return RESULT_UNKNOWN;
    KERNEL_PROCESS_INFO info = {0};
    if (!x86_process_query(child_pid, &info) || info.ParentPid != cpu->Pid)
        return RESULT_UNKNOWN;
    if (info.State != KERNEL_PROC_ZOMBIE)
        return KERNEL_IPC_WOULD_BLOCK;
    if (status_ptr && x86_process_copy_range(status_ptr, sizeof(X86_WAIT_STATUS)) != 1)
        return RESULT_RANGE;
    KERNEL_PROCESS_INFO reaped = {0};
    if (!x86_process_reap(child_pid, &reaped))
        return RESULT_UNKNOWN;
    if (status_ptr) {
        X86_WAIT_STATUS out = {0};
        out.ExitKind = reaped.ExitKind;
        out.ExitCode = reaped.ExitCode;
        out.FaultVector = reaped.FaultVector;
        if (copy_checked(cpu, (void *)status_ptr, &out, status_ptr, sizeof(out), 1))
            return RESULT_RANGE;
    }
    return 0ULL;
}

// ====== sys_list_dir ======

static BOOT_U64 sys_list_dir(X86_PROCESS_CPU *cpu, BOOT_U64 path_ptr, BOOT_U64 packed_lens, BOOT_U64 buf_ptr)
{
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs || !cpu->Pid) return RESULT_UNKNOWN;
    BOOT_U64 path_len = packed_lens >> 32;
    BOOT_U64 buf_len = packed_lens & 0xFFFFFFFFULL;
    if (!buf_len) return 0ULL;
    if (buf_len > 4096ULL) return RESULT_LENGTH;
    BOOT_U32 range = copy_range_chunked_private(buf_ptr, buf_len, 4096ULL);
    if (range == 3) return RESULT_LENGTH;
    if (range != 1) return RESULT_RANGE;
    char path[KERNEL_VFS_PATH_CAPACITY] = {0};
    BOOT_U64 err = copy_user_path_private(cpu, path_ptr, path_len, path);
    if (err) return err;
    unsigned char stage[MAX_COPY] = {0};
    uint32_t stage_len = 0U;
    uint32_t total = 0U;
    for (uint32_t idx = 0U; idx < 256U; ++idx) {
        KERNEL_VFS_STAT st = {0};
        ++cpu->SyscallNoSuspend;
        int r = kernel_vfs_readdir(vfs, path, idx, &st);
        --cpu->SyscallNoSuspend;
        if (r == KERNEL_STORAGE_ERR_NOT_FOUND)
            break;
        if (r != KERNEL_STORAGE_OK)
            return RESULT_UNKNOWN;
        uint32_t needed = st.NameLen + (st.IsDirectory ? 2U : 1U);
        if (needed > MAX_COPY)
            continue;
        if (total + stage_len + needed > (uint32_t)buf_len)
            break;
        if (stage_len + needed > MAX_COPY) {
            if (copy_checked(cpu, (void *)(buf_ptr + total), stage, buf_ptr + total, stage_len, 1))
                return RESULT_RANGE;
            total += stage_len;
            stage_len = 0U;
        }
        for (uint32_t c = 0U; c < st.NameLen; ++c)
            stage[stage_len++] = (unsigned char)st.Name[c];
        if (st.IsDirectory)
            stage[stage_len++] = '/';
        stage[stage_len++] = '\n';
    }
    if (stage_len) {
        if (copy_checked(cpu, (void *)(buf_ptr + total), stage, buf_ptr + total, stage_len, 1))
            return RESULT_RANGE;
        total += stage_len;
    }
    return (BOOT_U64)total;
}

// ====== sys_sync ======

static BOOT_U64 sys_sync(X86_PROCESS_CPU *cpu)
{
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs || !cpu->Pid) return RESULT_UNKNOWN;
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_FS_WRITE)) return RESULT_QUOTA;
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

// ====== sys_console_read ======

static BOOT_U64 sys_console_read(X86_PROCESS_CPU *cpu, BOOT_U64 buf_ptr, BOOT_U64 buf_len)
{
    if (!cpu->Pid) return RESULT_UNKNOWN;
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_CONSOLE)) return RESULT_QUOTA;
    if (!buf_len) return 0ULL;
    if (buf_len > MAX_COPY) return RESULT_LENGTH;
    BOOT_U32 range = x86_process_copy_range(buf_ptr, buf_len);
    if (range == 3) return RESULT_LENGTH;
    if (range != 1) return RESULT_RANGE;
    unsigned char data[MAX_COPY] = {0};
    uint32_t taken = 0U;
    uint64_t saved_if = ks_irq_save();
    while (taken < (uint32_t)buf_len && console_ring_count > 0U) {
        data[taken++] = console_ring[console_ring_head];
        console_ring_head = (console_ring_head + 1U) % CONSOLE_RING_CAPACITY;
        --console_ring_count;
    }
    ks_irq_restore(saved_if);
    if (!taken)
        return KERNEL_IPC_WOULD_BLOCK;
    if (copy_checked(cpu, (void *)buf_ptr, data, buf_ptr, taken, 1))
        return RESULT_RANGE;
    return (BOOT_U64)taken;
}

// ====== sys_sys_info ======

static BOOT_U64 sys_sys_info(X86_PROCESS_CPU *cpu, BOOT_U64 out_ptr)
{
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_SYSINFO)) {
        return RESULT_QUOTA;
    }
    if (!out_ptr || x86_process_copy_range(out_ptr, sizeof(X86_SYS_INFO)) != 1)
        return RESULT_RANGE;
    X86_SYS_INFO info = {0};
    if (process_rt.Window && process_rt.Window->Pool) {
        KERNEL_PHYSICAL_STATUS pstat = {0};
        if (kernel_physical_status(process_rt.Window->Pool, &pstat)) {
            info.TotalPhysPages = pstat.TotalPages;
            info.FreePhysPages = pstat.FreePages;
        }
    }
    KERNEL_HEAP *heap = kernel_heap();
    if (heap) {
        KERNEL_HEAP_STATS hstat = kernel_heap_stats(heap);
        info.HeapTotalPages = (BOOT_U64)heap->Pages;
        info.HeapFreePages = hstat.FreePages;
    }
    info.UptimeMs = x86_gui_uptime_now_ms();
#ifdef KERNEL_PS2_INPUT
    info.PreemptTicks = x86_preempt_ticks();
#endif
    if (cpu->Table) {
        KERNEL_PROCESS_STATS proc_stats = {0};
        if (kernel_process_table_stats(cpu->Table, &proc_stats)) {
            info.ActiveProcesses = proc_stats.ActiveProcesses;
            info.ChannelCount = proc_stats.ChannelCount;
        }
    }
    info.OnlineCpus = x86_percpu_online_count();
    if (copy_checked(cpu, (void *)out_ptr, &info, out_ptr, sizeof(info), 1))
        return RESULT_RANGE;
    return 0ULL;
}

// ====== process_budget_expired ======

int process_budget_expired(BOOT_U64 rip)
{
    X86_PROCESS_CPU *cpu = x86_process_cpu_current();
    if (!cpu || !cpu->Current) return 1;
    if (cpu->RenewBudget) return 0;
    if (cpu->BudgetLeft && !kernel_deadline_expired(cpu->BudgetClock, &cpu->BudgetDeadline)) return 0;
    cpu->Current->Kind = X86_PROCESS_BUDGET;
    cpu->Current->Rip = rip;
    return 1;
}

// ====== sys_net_info ======

static BOOT_U64 sys_net_info(X86_PROCESS_CPU *cpu, BOOT_U64 out_ptr)
{
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_SYSINFO)) {
        return RESULT_QUOTA;
    }
    if (!out_ptr || x86_process_copy_range(out_ptr, sizeof(KERNEL_NET_INFO)) != 1)
        return RESULT_RANGE;
    KERNEL_NET_INFO info;
    if (!kernel_net_info(&info))
        return RESULT_UNKNOWN;
    if (x86_process_copy_user(cpu, (void *)out_ptr, &info, out_ptr, sizeof(info), 1))
        return RESULT_RANGE;
    return 0;
}

// ====== sys_net_ping ======

static BOOT_U64 sys_net_ping(X86_PROCESS_CPU *cpu, BOOT_U64 ip, BOOT_U64 timeout_ms)
{
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_NET))
        return RESULT_QUOTA;
    uint32_t rtt = 0U;
    uint32_t tmo = (timeout_ms > 0 && timeout_ms <= 5000ULL) ? (uint32_t)timeout_ms : 2000U;
    int rc = kernel_net_ping((uint32_t)ip, tmo, &rtt);
    return (rc == KERNEL_NET_OK) ? (BOOT_U64)rtt : (BOOT_U64)(int64_t)rc;
}

// ====== sys_net_resolve ======

static BOOT_U64 sys_net_resolve(X86_PROCESS_CPU *cpu, BOOT_U64 host_ptr, BOOT_U64 host_len, BOOT_U64 ip_out_ptr)
{
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_NET))
        return RESULT_QUOTA;
    if (!host_ptr || !host_len || host_len > 253ULL || !ip_out_ptr ||
        x86_process_copy_range(host_ptr, host_len) != 1 ||
        x86_process_copy_range(ip_out_ptr, sizeof(uint32_t)) != 1)
        return RESULT_RANGE;
    char host[256];
    if (x86_process_copy_user(cpu, host, (const void *)host_ptr, host_ptr, host_len, 0))
        return RESULT_RANGE;
    uint32_t ip = 0U;
    int rc = kernel_net_dns_resolve(host, (uint32_t)host_len, &ip, 2500U);
    if (rc != KERNEL_NET_OK)
        return (BOOT_U64)(int64_t)rc;
    if (x86_process_copy_user(cpu, (void *)ip_out_ptr, &ip, ip_out_ptr, sizeof(ip), 1))
        return RESULT_RANGE;
    return 0;
}

// ====== sys_net_tcp_open ======

static BOOT_U64 sys_net_tcp_open(X86_PROCESS_CPU *cpu, BOOT_U64 ip, BOOT_U64 port, BOOT_U64 timeout_ms)
{
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_NET))
        return RESULT_QUOTA;
    if (!cpu || !cpu->Pid || !ip || !port || port > 65535ULL)
        return RESULT_RANGE;
    uint32_t tmo = (timeout_ms > 0 && timeout_ms <= 5000ULL) ? (uint32_t)timeout_ms : 3000U;
    int rc = kernel_net_tcp_open(cpu->Pid, (uint32_t)ip, (uint16_t)port, tmo);
    return (BOOT_U64)(int64_t)rc;
}

// ====== sys_net_tcp_send ======

static BOOT_U64 sys_net_tcp_send(X86_PROCESS_CPU *cpu, BOOT_U64 handle, BOOT_U64 data_ptr, BOOT_U64 len)
{
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_NET))
        return RESULT_QUOTA;
    if (!cpu || !cpu->Pid || !data_ptr || !len)
        return RESULT_RANGE;
    uint32_t chunk = len > SYS_IO_CHUNK ? SYS_IO_CHUNK : (uint32_t)len;
    if (copy_range_chunked_private(data_ptr, chunk, SYS_IO_CHUNK) != 1U)
        return RESULT_RANGE;
    uint8_t buf[SYS_IO_CHUNK];
    if (x86_process_copy_user(cpu, buf, (const void *)data_ptr, data_ptr, chunk, 0))
        return RESULT_RANGE;
    int rc = kernel_net_tcp_send(cpu->Pid, (int)handle, buf, chunk, 3000U);
    return (BOOT_U64)(int64_t)rc;
}

// ====== sys_net_tcp_recv ======

static BOOT_U64 sys_net_tcp_recv(X86_PROCESS_CPU *cpu, BOOT_U64 handle, BOOT_U64 out_ptr, BOOT_U64 cap)
{
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_NET))
        return RESULT_QUOTA;
    if (!cpu || !cpu->Pid || !out_ptr || !cap)
        return RESULT_RANGE;
    uint32_t want = cap > SYS_IO_CHUNK ? SYS_IO_CHUNK : (uint32_t)cap;
    if (copy_range_chunked_private(out_ptr, want, SYS_IO_CHUNK) != 1U)
        return RESULT_RANGE;
    uint8_t buf[SYS_IO_CHUNK];
    int rc = kernel_net_tcp_recv(cpu->Pid, (int)handle, buf, want, 2500U);
    if (rc > 0) {
        if (x86_process_copy_user(cpu, (void *)out_ptr, buf, out_ptr, (BOOT_U64)rc, 1))
            return RESULT_RANGE;
    }
    return (BOOT_U64)(int64_t)rc;
}

// ====== sys_net_tcp_close ======

static BOOT_U64 sys_net_tcp_close(X86_PROCESS_CPU *cpu, BOOT_U64 handle)
{
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_NET))
        return RESULT_QUOTA;
    if (!cpu || !cpu->Pid)
        return RESULT_RANGE;
    return (BOOT_U64)(int64_t)kernel_net_tcp_close(cpu->Pid, (int)handle);
}

// ====== sys_net_tcp_listen ======

static BOOT_U64 sys_net_tcp_listen(X86_PROCESS_CPU *cpu, BOOT_U64 port)
{
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_NET))
        return RESULT_QUOTA;
    if (!cpu || !cpu->Pid || port == 0ULL || port > 65535ULL)
        return RESULT_RANGE;
    return (BOOT_U64)(int64_t)kernel_net_tcp_listen(cpu->Pid, (uint16_t)port);
}

// ====== sys_net_tcp_accept ======

static BOOT_U64 sys_net_tcp_accept(X86_PROCESS_CPU *cpu, BOOT_U64 listen_handle, BOOT_U64 timeout_ms, BOOT_U64 peer_out_ptr)
{
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_NET))
        return RESULT_QUOTA;
    if (!cpu || !cpu->Pid)
        return RESULT_RANGE;
    struct {
        uint32_t  Ip;
        uint16_t  Port;
        uint16_t  Reserved;
    } peer;
    if (peer_out_ptr != 0ULL && x86_process_copy_range(peer_out_ptr, (BOOT_U64)sizeof(peer)) != 1)
        return RESULT_RANGE;
    uint32_t timeout = timeout_ms > 15000ULL ? 15000U : (uint32_t)timeout_ms;
    peer.Ip = 0U;
    peer.Port = 0U;
    peer.Reserved = 0U;
    int rc = kernel_net_tcp_accept(cpu->Pid, (int)listen_handle, timeout, &peer.Ip, &peer.Port);
    if (rc > 0 && peer_out_ptr != 0ULL) {
        if (x86_process_copy_user(cpu, (void *)peer_out_ptr, &peer, peer_out_ptr, (BOOT_U64)sizeof(peer), 1)) {
            (void)kernel_net_tcp_close(cpu->Pid, rc);
            return RESULT_RANGE;
        }
    }
    return (BOOT_U64)(int64_t)rc;
}

// ====== sys_integrity_poll ======

static BOOT_U64 sys_integrity_poll(X86_PROCESS_CPU *cpu, BOOT_U64 out_ptr)
{
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_INTEGRITY))
        return RESULT_QUOTA;
    if (!out_ptr || x86_process_copy_range(out_ptr, (BOOT_U64)sizeof(INTEGRITY_EVENT)) != 1)
        return RESULT_RANGE;
    INTEGRITY_EVENT ev = {0};
    int rc = integrity_pop_event(&ev);
    if (rc != INTEGRITY_OK)
        return (BOOT_U64)(int64_t)rc;
    if (x86_process_copy_user(cpu, (void *)out_ptr, &ev, out_ptr, (BOOT_U64)sizeof(ev), 1))
        return RESULT_RANGE;
    return 0ULL;
}

// ====== sys_integrity_action ======

static BOOT_U64 sys_integrity_action(X86_PROCESS_CPU *cpu, BOOT_U64 subsystem_id, BOOT_U64 action)
{
    if (!syscall_has_cap_private(cpu, KERNEL_BUDGET_FLAG_INTEGRITY))
        return RESULT_QUOTA;
    if (subsystem_id >= INTEGRITY_MAX_SUBSYSTEMS || action > INTEGRITY_ACTION_RECOVER)
        return RESULT_RANGE;
    int rc = integrity_apply_action((uint32_t)subsystem_id, (uint32_t)action, x86_gui_uptime_now_ms());
    return (BOOT_U64)(int64_t)rc;
}

// ====== sys_futex_wake ======

static BOOT_U64 sys_futex_wake(X86_PROCESS_CPU *cpu, BOOT_U64 uaddr, BOOT_U64 max_wake) {
    KERNEL_FUTEX_TABLE *futex = x86_process_manager_futex();
    if (!futex
        || !cpu
        || !cpu->Pid
        || (uaddr & 3ULL) != 0ULL
        || x86_process_copy_range(uaddr, 4ULL) != 1U
    ) {
        return RESULT_RANGE;
    }
    uint64_t space_id = cpu->UserRoot & X86_CR3_ADDR_MASK;
    uint32_t limit = (max_wake > UINT32_MAX) ? UINT32_MAX : (uint32_t)max_wake;
    return (BOOT_U64)kernel_futex_wake(futex, space_id, uaddr, limit);
}

// ====== sys_poll ======

typedef struct {
    int32_t  Fd;
    int16_t  Events;
    int16_t  Revents;
} X86_POLLFD;

_Static_assert(sizeof(X86_POLLFD) == 8U, "X86_POLLFD ABI size");

static BOOT_U64 sys_poll(X86_PROCESS_CPU *cpu, BOOT_U64 fds_ptr, BOOT_U64 nfds) {
    if (!cpu
        || !cpu->Pid
    ) {
        return RESULT_UNKNOWN;
    }
    if (nfds == 0ULL) {
        return 0ULL;
    }
    if (nfds > 32ULL
        || !fds_ptr
        || copy_range_chunked_private(fds_ptr, nfds * sizeof(X86_POLLFD), 32ULL * sizeof(X86_POLLFD)) != 1U
    ) {
        return RESULT_RANGE;
    }

    X86_POLLFD fds[32];
    if (x86_process_copy_user(cpu, fds, (const void *)(uintptr_t)fds_ptr, fds_ptr, nfds * sizeof(X86_POLLFD), 0ULL)) {
        return RESULT_RANGE;
    }

    BOOT_U64 ready_count = 0ULL;
    for (BOOT_U64 i = 0ULL; i < nfds; ++i) {
        int16_t revents = 0;
        int32_t fd = fds[i].Fd;
        int16_t ev = fds[i].Events;
        if (fd == 0) {
            if ((ev & 0x0001) != 0
                && console_ring_count > 0U
            ) {
                revents |= 0x0001;
            }
        } else if (fd == 1
            || fd == 2
        ) {
            if ((ev & 0x0004) != 0) {
                revents |= 0x0004;
            }
        } else if (fd >= (int32_t)KERNEL_PIPE_FD_BASE
            && kernel_pipe_is_fd((uint32_t)fd)
        ) {
            KERNEL_PIPE_TABLE *pipes = x86_process_manager_pipe();
            uint64_t owner = syscall_owner_pid_private(cpu);
            revents = kernel_pipe_poll(pipes, owner, (uint32_t)fd, ev);
        } else if (fd > 2) {
            if ((ev & 0x0001) != 0) {
                revents |= 0x0001;
            }
            if ((ev & 0x0004) != 0) {
                revents |= 0x0004;
            }
        }
        fds[i].Revents = revents;
        if (revents != 0) {
            ++ready_count;
        }
    }

    if (x86_process_copy_user(cpu, (void *)(uintptr_t)fds_ptr, fds, fds_ptr, nfds * sizeof(X86_POLLFD), 1ULL)) {
        return RESULT_RANGE;
    }
    return ready_count;
}

// ====== sys_thread_create ======

static BOOT_U64 sys_thread_create(X86_PROCESS_CPU *cpu, BOOT_U64 args_ptr) {
    if (!cpu
        || !cpu->Pid
        || !args_ptr
        || x86_process_copy_range(args_ptr, sizeof(X86_THREAD_CREATE_ARGS)) != 1U
    ) {
        return RESULT_RANGE;
    }
    X86_THREAD_CREATE_ARGS args = {0};
    if (x86_process_copy_user(cpu, &args, (const void *)(uintptr_t)args_ptr, args_ptr, sizeof(args), 0ULL)) {
        return RESULT_RANGE;
    }
    uint64_t tid = 0ULL;
    if (!x86_process_spawn_thread(cpu->Pid, args.EntryRip, args.StackTop, args.Arg, args.FsBase, &tid)) {
        return RESULT_QUOTA;
    }
    return tid;
}

// ====== sys_set_fs_base ======

static BOOT_U64 sys_set_fs_base(X86_PROCESS_CPU *cpu, BOOT_U64 fs_base) {
    // Intel SDM Vol. 3A §3.4.4: MSR_FS_BASE must be canonical user-space address (< 2^47).
    if (!cpu
        || !cpu->Pid
        || fs_base >= (1ULL << 47)
    ) {
        return RESULT_RANGE;
    }
    X86_PROCESS_SLOT *slot = x86_process_slot_for_pid(cpu->Pid);
    if (!slot) {
        return RESULT_UNKNOWN;
    }
    slot->FsBase = fs_base;
    __writemsr(MSR_FS_BASE, fs_base);
    return 0ULL;
}

// ====== sys_pipe ======

static BOOT_U64 sys_pipe(X86_PROCESS_CPU *cpu, BOOT_U64 fds_ptr) {
    if (!cpu
        || !cpu->Pid
        || !fds_ptr
        || x86_process_copy_range(fds_ptr, sizeof(int32_t) * 2U) != 1U
    ) {
        return RESULT_RANGE;
    }
    KERNEL_PIPE_TABLE *pipes = x86_process_manager_pipe();
    uint64_t owner = syscall_owner_pid_private(cpu);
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

// ====== sys_stat ======

static BOOT_U64 sys_stat(
    X86_PROCESS_CPU *cpu,
    BOOT_U64 path_ptr,
    BOOT_U64 path_len,
    BOOT_U64 stat_ptr
) {
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs
        || !cpu
        || !cpu->Pid
    ) {
        return RESULT_UNKNOWN;
    }
    if (!stat_ptr
        || x86_process_copy_range(stat_ptr, sizeof(X86_STAT)) != 1U
    ) {
        return RESULT_RANGE;
    }
    char path[KERNEL_VFS_PATH_CAPACITY] = {0};
    BOOT_U64 err = copy_user_path_private(cpu, path_ptr, path_len, path);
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

// ====== sys_lseek ======

static BOOT_U64 sys_lseek(X86_PROCESS_CPU *cpu, BOOT_U64 fd, BOOT_U64 offset_raw, BOOT_U64 whence) {
    KERNEL_VFS *vfs = kernel_vfs();
    uint64_t owner = syscall_owner_pid_private(cpu);
    if (!vfs
        || !owner
    ) {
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

// ====== sys_fstat ======

static BOOT_U64 sys_fstat(X86_PROCESS_CPU *cpu, BOOT_U64 fd, BOOT_U64 stat_ptr) {
    uint64_t owner = syscall_owner_pid_private(cpu);
    if (!owner
        || !stat_ptr
        || x86_process_copy_range(stat_ptr, sizeof(X86_STAT)) != 1U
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
    } else {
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

// ====== sys_dup ======

static BOOT_U64 sys_dup(X86_PROCESS_CPU *cpu, BOOT_U64 old_fd, BOOT_U64 target_fd) {
    KERNEL_VFS *vfs = kernel_vfs();
    uint64_t owner = syscall_owner_pid_private(cpu);
    if (!vfs
        || !owner
    ) {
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

// ====== sys_fcntl ======

static BOOT_U64 sys_fcntl(X86_PROCESS_CPU *cpu, BOOT_U64 fd, BOOT_U64 cmd, BOOT_U64 arg) {
    uint64_t owner = syscall_owner_pid_private(cpu);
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
        if (cmd == KERNEL_VFS_F_SETFL
            || cmd == KERNEL_VFS_F_GETFD
            || cmd == KERNEL_VFS_F_SETFD
        ) {
            return 0ULL;
        }
        return RESULT_UNKNOWN;
    }
    if (cmd == KERNEL_VFS_F_DUPFD) {
        return sys_dup(cpu, fd, 0ULL);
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

// ====== sys_getpid ======

static BOOT_U64 sys_getpid(X86_PROCESS_CPU *cpu) {
    uint64_t owner = syscall_owner_pid_private(cpu);
    return owner ? (BOOT_U64)owner : RESULT_UNKNOWN;
}

// ====== x86_process_syscall_dispatch ======

int x86_process_syscall_dispatch(BOOT_U64 *frame)
{
    X86_PROCESS_CPU *cpu = x86_process_cpu_current();
    if (!cpu || !cpu->Current)
        process_die("PROCESS_CPU_INVALID");
    cpu->InSyscall = 1;
    int outcome = 1;
#ifdef KERNEL_TEST_K6_PROCESS
    if (process_negative == 31) (void)*(const volatile unsigned char *)0x10ULL;
    if (process_negative == 32) x86_process_probe_read(X86_LAYOUT_SLOT_ADDRESS(X86_LAYOUT_HEAP_SLOT));
#endif
    if (!x86_process_return_valid(IRET(frame, 0), IRET(frame, 1), IRET(frame, 2), IRET(frame, 3), IRET(frame, 4))) {
        cpu->Current->Kind = X86_PROCESS_BAD_FRAME;
        cpu->Current->Rip = IRET(frame, 0);
        cpu->InSyscall = 0;
        return 2;
    }
    if (process_budget_expired(IRET(frame, 0))) {
        cpu->InSyscall = 0;
        return 2;
    }
    BOOT_U64 number = GPR(frame, GPR_RAX);
    if (number == SYS_EXIT) {
        cpu->Current->Kind = X86_PROCESS_EXIT;
        cpu->Current->Code = GPR(frame, GPR_RDI);
        cpu->InSyscall = 0;
        return 2;
    }
    // Interruptible syscall path on the permanent common IDT: IF=1 outside minimal critical sections.
    if (process_rt.Permanent)
        _enable();
    int ipc_enabled = cpu->Table != 0 || cpu->IpcEndpoint != 0;
    if (cpu->YieldFrame && (number == SYS_YIELD || (ipc_enabled && number == SYS_WAIT_READABLE))) {
        BOOT_U64 handle = GPR(frame, GPR_RDI);
        BOOT_U64 result = 0;
        if (number == SYS_WAIT_READABLE) {
            result = cpu->Table
                ? kernel_ipc_receive_ready(cpu->Table, cpu->Pid, handle)
                : x86_ipc_receive_ready(cpu->IpcChannel, cpu->IpcEndpoint, handle);
        }
        GPR(frame, GPR_RAX) = result;
        if (number == SYS_WAIT_READABLE && result != IPC_WOULD_BLOCK) {
            outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
        } else {
            cpu->Waiting = number == SYS_WAIT_READABLE;
            cpu->WaitHandle = cpu->Waiting ? handle : 0;
            for (BOOT_U32 index = 0; index < USER_FRAME_WORDS; ++index) cpu->YieldFrame[index] = frame[index];
            cpu->Yielded = 1;
            outcome = 2;
        }
    } else if (cpu->YieldFrame && cpu->Table && number == SYS_GUI_WAIT) {
        BOOT_U64 timeout_ms = GPR(frame, GPR_RDI);
        if (timeout_ms > 10000ULL)
            timeout_ms = 10000ULL;
        BOOT_U64 now_ms = x86_gui_uptime_now_ms();
        GPR(frame, GPR_RAX) = 0;
        if (timeout_ms == 0ULL || x86_gui_wait_ready(cpu->Pid) ||
            kernel_ipc_any_readable(cpu->Table, cpu->Pid)) {
            outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
        } else {
            BOOT_U64 deadline = now_ms + timeout_ms;
            cpu->Waiting = 1;
            cpu->WaitHandle = WAIT_HANDLE_GUI_MASK | (deadline & ~WAIT_HANDLE_GUI_MASK);
            for (BOOT_U32 index = 0; index < USER_FRAME_WORDS; ++index) cpu->YieldFrame[index] = frame[index];
            cpu->Yielded = 1;
            outcome = 2;
        }
    } else if (cpu->YieldFrame && cpu->Table && number == SYS_SLEEP_MS) {
        BOOT_U64 ms = GPR(frame, GPR_RDI);
        if (ms > 60000ULL) {
            ms = 60000ULL;
        }
        GPR(frame, GPR_RAX) = 0ULL;
        if (ms == 0ULL) {
            outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
        } else {
            BOOT_U64 deadline = x86_gui_uptime_now_ms() + ms;
            cpu->Waiting = 1;
            cpu->WaitHandle = WAIT_HANDLE_SLEEP_MASK | (deadline & WAIT_HANDLE_DEADLINE_MASK);
            for (BOOT_U32 index = 0; index < USER_FRAME_WORDS; ++index) cpu->YieldFrame[index] = frame[index];
            cpu->Yielded = 1;
            outcome = 2;
        }
    } else if (cpu->YieldFrame && cpu->Table && number == SYS_POLL) {
        BOOT_U64 fds_ptr = GPR(frame, GPR_RDI);
        BOOT_U64 nfds = GPR(frame, GPR_RSI);
        int64_t timeout_ms = (int64_t)GPR(frame, GPR_RDX);
        KERNEL_PIPE_TABLE *pipes = x86_process_manager_pipe();
        uint64_t gen_before = kernel_pipe_generation(pipes);
        BOOT_U64 res = sys_poll(cpu, fds_ptr, nfds);
        GPR(frame, GPR_RAX) = res;
        if (res != 0ULL
            || timeout_ms == 0LL
        ) {
            outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
        } else {
            BOOT_U64 deadline = WAIT_HANDLE_DEADLINE_MASK;
            if (timeout_ms > 0LL) {
                BOOT_U64 cap_ms = (BOOT_U64)timeout_ms > 60000ULL ? 60000ULL : (BOOT_U64)timeout_ms;
                deadline = x86_gui_uptime_now_ms() + cap_ms;
            }
            x86_process_set_poll_gen(cpu->Pid, gen_before);
            cpu->Waiting = 1;
            cpu->WaitHandle = WAIT_HANDLE_POLL_MASK | (deadline & WAIT_HANDLE_DEADLINE_MASK);
            for (BOOT_U32 index = 0; index < USER_FRAME_WORDS; ++index) cpu->YieldFrame[index] = frame[index];
            cpu->Yielded = 1;
            outcome = 2;
        }
    } else if (cpu->YieldFrame && cpu->Table && number == SYS_FUTEX_WAIT) {
        BOOT_U64 uaddr = GPR(frame, GPR_RDI);
        BOOT_U64 expected = GPR(frame, GPR_RSI);
        BOOT_U64 timeout_ms = GPR(frame, GPR_RDX);
        KERNEL_FUTEX_TABLE *futex = x86_process_manager_futex();
        if (!futex
            || (uaddr & 3ULL) != 0ULL
            || x86_process_copy_range(uaddr, 4ULL) != 1U
        ) {
            GPR(frame, GPR_RAX) = RESULT_RANGE;
            outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
        } else {
            uint32_t cur_val = 0U;
            if (x86_process_copy_user(cpu, &cur_val, (const void *)(uintptr_t)uaddr, uaddr, sizeof(cur_val), 0ULL)) {
                GPR(frame, GPR_RAX) = RESULT_RANGE;
                outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
            } else if (cur_val != (uint32_t)expected) {
                GPR(frame, GPR_RAX) = IPC_WOULD_BLOCK;
                outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
            } else {
                uint64_t deadline = 0ULL;
                if (timeout_ms > 0ULL) {
                    if (timeout_ms > 60000ULL) {
                        timeout_ms = 60000ULL;
                    }
                    deadline = x86_gui_uptime_now_ms() + timeout_ms;
                }
                uint64_t space_id = cpu->UserRoot & X86_CR3_ADDR_MASK;
                if (!kernel_futex_wait_enqueue(futex, cpu->Pid, space_id, uaddr, deadline)) {
                    GPR(frame, GPR_RAX) = RESULT_QUOTA;
                    outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
                } else {
                    GPR(frame, GPR_RAX) = 0ULL;
                    cpu->Waiting = 1;
                    cpu->WaitHandle = WAIT_HANDLE_FUTEX_MASK;
                    for (BOOT_U32 index = 0; index < USER_FRAME_WORDS; ++index) cpu->YieldFrame[index] = frame[index];
                    cpu->Yielded = 1;
                    outcome = 2;
                }
            }
        }
    } else if (ipc_enabled && (number == SYS_SEND || number == SYS_RECV)) {
        BOOT_U64 handle = GPR(frame, GPR_RDI), pointer = GPR(frame, GPR_RSI), length = GPR(frame, GPR_RDX);
        GPR(frame, GPR_RAX) = number == SYS_SEND ? sys_send(cpu, handle, pointer, length) : sys_recv(cpu, handle, pointer, length);
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_OPEN) {
        GPR(frame, GPR_RAX) = sys_open(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI), GPR(frame, GPR_RDX));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_READ) {
        GPR(frame, GPR_RAX) = sys_read(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI), GPR(frame, GPR_RDX));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_WRITE_FILE) {
        GPR(frame, GPR_RAX) = sys_write_file(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI), GPR(frame, GPR_RDX));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_CLOSE) {
        GPR(frame, GPR_RAX) = sys_close(cpu, GPR(frame, GPR_RDI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_UNLINK) {
        GPR(frame, GPR_RAX) = sys_unlink(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_SPAWN) {
        ++cpu->SyscallNoSuspend;
        GPR(frame, GPR_RAX) = sys_spawn(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI), GPR(frame, GPR_RDX));
        --cpu->SyscallNoSuspend;
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_WAIT_PID) {
        GPR(frame, GPR_RAX) = sys_wait_pid(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_LIST_DIR) {
        GPR(frame, GPR_RAX) = sys_list_dir(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI), GPR(frame, GPR_RDX));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_SYNC) {
        GPR(frame, GPR_RAX) = sys_sync(cpu);
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_CONSOLE_READ) {
        GPR(frame, GPR_RAX) = sys_console_read(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_DISPLAY_INFO) {
        GPR(frame, GPR_RAX) = x86_gui_sys_display_info(cpu, GPR(frame, GPR_RDI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_DISPLAY_ACQUIRE) {
        ++cpu->SyscallNoSuspend;
        GPR(frame, GPR_RAX) = x86_gui_sys_display_acquire(cpu, GPR(frame, GPR_RDI));
        --cpu->SyscallNoSuspend;
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_DISPLAY_PRESENT) {
        GPR(frame, GPR_RAX) = x86_gui_sys_display_present(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_INPUT_POLL) {
        GPR(frame, GPR_RAX) = x86_gui_sys_input_poll(cpu, GPR(frame, GPR_RDI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_SHM_CREATE) {
        ++cpu->SyscallNoSuspend;
        GPR(frame, GPR_RAX) = x86_gui_sys_shm_create(cpu, GPR(frame, GPR_RDI));
        --cpu->SyscallNoSuspend;
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_SHM_MAP) {
        ++cpu->SyscallNoSuspend;
        GPR(frame, GPR_RAX) = x86_gui_sys_shm_map(cpu, GPR(frame, GPR_RDI));
        --cpu->SyscallNoSuspend;
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_PROCESS_STOP) {
        ++cpu->SyscallNoSuspend;
        GPR(frame, GPR_RAX) = sys_process_stop(cpu, GPR(frame, GPR_RDI));
        --cpu->SyscallNoSuspend;
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_IPC_CLOSE) {
        GPR(frame, GPR_RAX) = sys_ipc_close(cpu, GPR(frame, GPR_RDI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_SHM_PUBLISH) {
        GPR(frame, GPR_RAX) = x86_gui_sys_shm_publish(cpu, GPR(frame, GPR_RDI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_SHM_VIEW) {
        ++cpu->SyscallNoSuspend;
        GPR(frame, GPR_RAX) = x86_gui_sys_shm_view(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI));
        --cpu->SyscallNoSuspend;
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_SHM_UNMAP) {
        ++cpu->SyscallNoSuspend;
        GPR(frame, GPR_RAX) = x86_gui_sys_shm_unmap(cpu, GPR(frame, GPR_RDI));
        --cpu->SyscallNoSuspend;
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_SYS_INFO) {
        GPR(frame, GPR_RAX) = sys_sys_info(cpu, GPR(frame, GPR_RDI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_GPU_INFO) {
        GPR(frame, GPR_RAX) = x86_gui_sys_gpu_info(cpu, GPR(frame, GPR_RDI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_NET_INFO) {
        GPR(frame, GPR_RAX) = sys_net_info(cpu, GPR(frame, GPR_RDI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_NET_PING) {
        GPR(frame, GPR_RAX) = sys_net_ping(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_NET_RESOLVE) {
        GPR(frame, GPR_RAX) = sys_net_resolve(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI), GPR(frame, GPR_RDX));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_NET_TCP_OPEN) {
        GPR(frame, GPR_RAX) = sys_net_tcp_open(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI), GPR(frame, GPR_RDX));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_NET_TCP_SEND) {
        GPR(frame, GPR_RAX) = sys_net_tcp_send(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI), GPR(frame, GPR_RDX));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_NET_TCP_RECV) {
        GPR(frame, GPR_RAX) = sys_net_tcp_recv(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI), GPR(frame, GPR_RDX));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_NET_TCP_CLOSE) {
        GPR(frame, GPR_RAX) = sys_net_tcp_close(cpu, GPR(frame, GPR_RDI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_MKDIR) {
        GPR(frame, GPR_RAX) = sys_mkdir(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_RMDIR) {
        GPR(frame, GPR_RAX) = sys_rmdir(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_RENAME) {
        GPR(frame, GPR_RAX) = sys_rename(cpu, GPR(frame, GPR_RDI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_NET_TCP_LISTEN) {
        GPR(frame, GPR_RAX) = sys_net_tcp_listen(cpu, GPR(frame, GPR_RDI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_NET_TCP_ACCEPT) {
        GPR(frame, GPR_RAX) = sys_net_tcp_accept(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI), GPR(frame, GPR_RDX));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_INTEGRITY_POLL) {
        GPR(frame, GPR_RAX) = sys_integrity_poll(cpu, GPR(frame, GPR_RDI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_INTEGRITY_ACTION) {
        GPR(frame, GPR_RAX) = sys_integrity_action(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_MMAP) {
        ++cpu->SyscallNoSuspend;
        GPR(frame, GPR_RAX) = x86_process_sys_mmap(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI), GPR(frame, GPR_RDX));
        --cpu->SyscallNoSuspend;
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_MUNMAP) {
        ++cpu->SyscallNoSuspend;
        GPR(frame, GPR_RAX) = x86_process_sys_munmap(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI));
        --cpu->SyscallNoSuspend;
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_MPROTECT) {
        ++cpu->SyscallNoSuspend;
        GPR(frame, GPR_RAX) = x86_process_sys_mprotect(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI), GPR(frame, GPR_RDX));
        --cpu->SyscallNoSuspend;
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_FUTEX_WAKE) {
        GPR(frame, GPR_RAX) = sys_futex_wake(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_POLL) {
        GPR(frame, GPR_RAX) = sys_poll(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_CLOCK_REALTIME) {
        GPR(frame, GPR_RAX) = x86_gui_realtime_now_ms();
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_LSEEK) {
        GPR(frame, GPR_RAX) = sys_lseek(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI), GPR(frame, GPR_RDX));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_FSTAT) {
        GPR(frame, GPR_RAX) = sys_fstat(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_DUP) {
        GPR(frame, GPR_RAX) = sys_dup(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_FCNTL) {
        GPR(frame, GPR_RAX) = sys_fcntl(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI), GPR(frame, GPR_RDX));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_THREAD_CREATE) {
        ++cpu->SyscallNoSuspend;
        GPR(frame, GPR_RAX) = sys_thread_create(cpu, GPR(frame, GPR_RDI));
        --cpu->SyscallNoSuspend;
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_SET_FS_BASE) {
        GPR(frame, GPR_RAX) = sys_set_fs_base(cpu, GPR(frame, GPR_RDI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_PIPE) {
        GPR(frame, GPR_RAX) = sys_pipe(cpu, GPR(frame, GPR_RDI));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_STAT) {
        GPR(frame, GPR_RAX) = sys_stat(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI), GPR(frame, GPR_RDX));
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else if (number == SYS_GETPID) {
        GPR(frame, GPR_RAX) = sys_getpid(cpu);
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    } else {
        GPR(frame, GPR_RAX) = number == SYS_WRITE ? sys_write(cpu, GPR(frame, GPR_RDI), GPR(frame, GPR_RSI)) : RESULT_UNKNOWN;
#ifdef KERNEL_TEST_K6_PROCESS
        if (process_delay_next_syscall) {
            process_delay_next_syscall = 0;
            BOOT_U32 attempt = 0;
            while (!kernel_deadline_expired(cpu->BudgetClock, &cpu->BudgetDeadline)) {
                if (++attempt == 0x1000000U) process_die("PROCESS_CLOCK_FAILED");
                _mm_pause();
            }
            if (!kernel_log(0, "KERNEL_K6_SYSCALL_DEADLINE_OK")) process_die("PROCESS_CONSOLE_FAILED");
        }
#endif
        outcome = process_budget_expired(IRET(frame, 0)) ? 2 : 1;
    }
    if (process_rt.Permanent)
        _disable();
    cpu->InSyscall = 0;
    return outcome;
}

// ====== x86_process_copy_recover ======

int x86_process_copy_recover(BOOT_U64 *frame, BOOT_U64 cr2)
{
    enum { VECTOR, ERROR_CODE, RIP, CS, FLAGS };
    X86_PROCESS_CPU *cpu = x86_process_cpu_current();
    if (!cpu || !x86_process_fault_recoverable(frame[RIP], frame[CS], frame[FLAGS], frame[ERROR_CODE], cr2,
        (BOOT_U64)x86_process_copy_first, (BOOT_U64)x86_process_copy_last,
        cpu->CopyPointer, cpu->CopyLength, cpu->CopyWrite)) return 0;
    frame[RIP] = (BOOT_U64)x86_process_copy_fixup;
    frame[FLAGS] &= ~FLAG_AC;
    return 1;
}
