#ifndef OS_X86_PROCESS_SLOT_H
#define OS_X86_PROCESS_SLOT_H
#include "process.h"

#define X86_PROCESS_FRAME_WORDS 84U
#define X86_PROCESS_KSTACK_PAGES 4U
#define X86_PROCESS_KSTACK_BYTES (X86_PROCESS_KSTACK_PAGES * 4096U)
#define IPC_MESSAGE_BYTES 128U
#define IPC_WOULD_BLOCK (~5ULL)

typedef struct { BOOT_U64 Storage[142]; } IPC_CHANNEL;
typedef struct {
    _Alignas(16) BOOT_U64 Frame[X86_PROCESS_FRAME_WORDS];
    KERNEL_PHYSICAL_LEASE Lease;
    KERNEL_PHYSICAL_LEASE KernelStackLease;
    BOOT_U64 KernelRoot, ImageEntry, WindowEntry;
    BOOT_U64 Entry, StackTop, RemainingIrqs, Written;
    BOOT_U64 KernelStackBase, SyscallResumeRsp;
    BOOT_U32 RemainingTicks, Yields, Waiting;
    BOOT_U32 SyscallSuspended, SyscallPreempts;
    BOOT_U64 FsBase;
    BOOT_U64 OwnerPid;
    BOOT_U32 SharedAddressSpace;
    BOOT_U32 KernelStackSlot;
    void *MmapState;
} X86_PROCESS_SLOT;

BOOT_U64 x86_ipc_open(IPC_CHANNEL *channel);
void x86_ipc_close(IPC_CHANNEL *channel);
void x86_ipc_finish(IPC_CHANNEL *channel);
BOOT_U64 x86_ipc_send(IPC_CHANNEL *channel, BOOT_U64 owner, BOOT_U64 handle, const unsigned char *bytes, BOOT_U64 len);
BOOT_U64 x86_ipc_peek(const IPC_CHANNEL *channel, BOOT_U64 owner, BOOT_U64 handle, unsigned char *bytes, BOOT_U64 capacity);
BOOT_U64 x86_ipc_consume(IPC_CHANNEL *channel, BOOT_U64 owner, BOOT_U64 handle);
BOOT_U64 x86_ipc_receive_ready(const IPC_CHANNEL *channel, BOOT_U64 owner, BOOT_U64 handle);

// BSP, IF=0, runtime open, trusted kernel storage. A blocked turn returns 0.
int x86_process_slot_prepare(X86_PROCESS_SLOT *slot, const X86_PROCESS_IMAGE *image);
int x86_process_slot_prepare_budgeted(X86_PROCESS_SLOT *slot, const X86_PROCESS_IMAGE *image,
    BOOT_U32 max_image_pages, BOOT_U32 cpu_budget_ms);
int x86_process_slot_prepare_thread(X86_PROCESS_SLOT *slot, const X86_PROCESS_SLOT *parent,
    BOOT_U64 entry_rip, BOOT_U64 stack_top, BOOT_U64 fs_base, BOOT_U32 cpu_budget_ms);
int x86_process_slot_step(X86_PROCESS_SLOT *slot, X86_PROCESS_RESULT *result,
    IPC_CHANNEL *channel, BOOT_U64 endpoint, int renew_budget);
int x86_process_slot_reap(X86_PROCESS_SLOT *slot);
#endif
