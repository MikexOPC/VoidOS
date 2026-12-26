#include "internal.h"
#include "gui.h"
#include "kernel/net/net.h"
#include "kernel/mm/heap/heap.h"
#include "integrity/integrity.h"
#include "arch/x86/kernel/cpu/percpu/internal.h"
#ifdef KERNEL_PS2_INPUT
#include "arch/x86/kernel/scheduler/irq/preempt.h"
#endif

extern KERNEL_HEAP *kernel_heap(void);

// ====== x86_sys_sys_info ======

BOOT_U64 x86_sys_sys_info(X86_PROCESS_CPU *cpu, BOOT_U64 out_ptr) {
    if (!x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_SYSINFO)) {
        return RESULT_QUOTA;
    }
    if (!out_ptr || x86_process_copy_range(out_ptr, sizeof(X86_SYS_INFO)) != 1) {
        return RESULT_RANGE;
    }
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
    if (x86_process_copy_user(cpu, (void *)out_ptr, &info, out_ptr, sizeof(info), 1)) {
        return RESULT_RANGE;
    }
    return 0ULL;
}

// ====== x86_sys_net_info ======

BOOT_U64 x86_sys_net_info(X86_PROCESS_CPU *cpu, BOOT_U64 out_ptr) {
    if (!x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_SYSINFO)) {
        return RESULT_QUOTA;
    }
    if (!out_ptr || x86_process_copy_range(out_ptr, sizeof(KERNEL_NET_INFO)) != 1) {
        return RESULT_RANGE;
    }
    KERNEL_NET_INFO info;
    if (!kernel_net_info(&info)) {
        return RESULT_UNKNOWN;
    }
    if (x86_process_copy_user(cpu, (void *)out_ptr, &info, out_ptr, sizeof(info), 1)) {
        return RESULT_RANGE;
    }
    return 0;
}

// ====== x86_sys_net_ping ======

BOOT_U64 x86_sys_net_ping(X86_PROCESS_CPU *cpu, BOOT_U64 ip, BOOT_U64 timeout_ms) {
    if (!x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_NET)) {
        return RESULT_QUOTA;
    }
    uint32_t rtt = 0U;
    uint32_t tmo = (timeout_ms > 0 && timeout_ms <= 5000ULL) ? (uint32_t)timeout_ms : 2000U;
    int rc = kernel_net_ping((uint32_t)ip, tmo, &rtt);
    return (rc == KERNEL_NET_OK) ? (BOOT_U64)rtt : (BOOT_U64)(int64_t)rc;
}

// ====== x86_sys_net_resolve ======

BOOT_U64 x86_sys_net_resolve(X86_PROCESS_CPU *cpu, BOOT_U64 host_ptr, BOOT_U64 host_len, BOOT_U64 ip_out_ptr) {
    if (!x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_NET)) {
        return RESULT_QUOTA;
    }
    if (!host_ptr ||
        !host_len ||
        host_len > 253ULL ||
        !ip_out_ptr ||
        x86_process_copy_range(host_ptr, host_len) != 1 ||
        x86_process_copy_range(ip_out_ptr, sizeof(uint32_t)) != 1
    ) {
        return RESULT_RANGE;
    }
    char host[256];
    if (x86_process_copy_user(cpu, host, (const void *)host_ptr, host_ptr, host_len, 0)) {
        return RESULT_RANGE;
    }
    uint32_t ip = 0U;
    int rc = kernel_net_dns_resolve(host, (uint32_t)host_len, &ip, 2500U);
    if (rc != KERNEL_NET_OK) {
        return (BOOT_U64)(int64_t)rc;
    }
    if (x86_process_copy_user(cpu, (void *)ip_out_ptr, &ip, ip_out_ptr, sizeof(ip), 1)) {
        return RESULT_RANGE;
    }
    return 0;
}

// ====== x86_sys_net_tcp_open ======

BOOT_U64 x86_sys_net_tcp_open(X86_PROCESS_CPU *cpu, BOOT_U64 ip, BOOT_U64 port, BOOT_U64 timeout_ms) {
    if (!x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_NET)) {
        return RESULT_QUOTA;
    }
    if (!cpu || !cpu->Pid || !ip || !port || port > 65535ULL) {
        return RESULT_RANGE;
    }
    uint32_t tmo = (timeout_ms > 0 && timeout_ms <= 5000ULL) ? (uint32_t)timeout_ms : 3000U;
    int rc = kernel_net_tcp_open(cpu->Pid, (uint32_t)ip, (uint16_t)port, tmo);
    return (BOOT_U64)(int64_t)rc;
}

// ====== x86_sys_net_tcp_send ======

BOOT_U64 x86_sys_net_tcp_send(X86_PROCESS_CPU *cpu, BOOT_U64 handle, BOOT_U64 data_ptr, BOOT_U64 len) {
    if (!x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_NET)) {
        return RESULT_QUOTA;
    }
    if (!cpu || !cpu->Pid || !data_ptr || !len) {
        return RESULT_RANGE;
    }
    uint32_t chunk = len > SYS_IO_CHUNK ? SYS_IO_CHUNK : (uint32_t)len;
    if (x86_syscall_copy_range_chunked(data_ptr, chunk, SYS_IO_CHUNK) != 1U) {
        return RESULT_RANGE;
    }
    uint8_t buf[SYS_IO_CHUNK];
    if (x86_process_copy_user(cpu, buf, (const void *)data_ptr, data_ptr, chunk, 0)) {
        return RESULT_RANGE;
    }
    int rc = kernel_net_tcp_send(cpu->Pid, (int)handle, buf, chunk, 3000U);
    return (BOOT_U64)(int64_t)rc;
}

// ====== x86_sys_net_tcp_recv ======

BOOT_U64 x86_sys_net_tcp_recv(X86_PROCESS_CPU *cpu, BOOT_U64 handle, BOOT_U64 out_ptr, BOOT_U64 cap) {
    if (!x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_NET)) {
        return RESULT_QUOTA;
    }
    if (!cpu || !cpu->Pid || !out_ptr || !cap) {
        return RESULT_RANGE;
    }
    uint32_t want = cap > SYS_IO_CHUNK ? SYS_IO_CHUNK : (uint32_t)cap;
    if (x86_syscall_copy_range_chunked(out_ptr, want, SYS_IO_CHUNK) != 1U) {
        return RESULT_RANGE;
    }
    uint8_t buf[SYS_IO_CHUNK];
    int rc = kernel_net_tcp_recv(cpu->Pid, (int)handle, buf, want, 2500U);
    if (rc > 0) {
        if (x86_process_copy_user(cpu, (void *)out_ptr, buf, out_ptr, (BOOT_U64)rc, 1)) {
            return RESULT_RANGE;
        }
    }
    return (BOOT_U64)(int64_t)rc;
}

// ====== x86_sys_net_tcp_close ======

BOOT_U64 x86_sys_net_tcp_close(X86_PROCESS_CPU *cpu, BOOT_U64 handle) {
    if (!x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_NET)) {
        return RESULT_QUOTA;
    }
    if (!cpu || !cpu->Pid) {
        return RESULT_RANGE;
    }
    return (BOOT_U64)(int64_t)kernel_net_tcp_close(cpu->Pid, (int)handle);
}

// ====== x86_sys_net_tcp_listen ======

BOOT_U64 x86_sys_net_tcp_listen(X86_PROCESS_CPU *cpu, BOOT_U64 port) {
    if (!x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_NET)) {
        return RESULT_QUOTA;
    }
    if (!cpu || !cpu->Pid || port == 0ULL || port > 65535ULL) {
        return RESULT_RANGE;
    }
    return (BOOT_U64)(int64_t)kernel_net_tcp_listen(cpu->Pid, (uint16_t)port);
}

// ====== x86_sys_net_tcp_accept ======

BOOT_U64 x86_sys_net_tcp_accept(X86_PROCESS_CPU *cpu, BOOT_U64 listen_handle, BOOT_U64 timeout_ms, BOOT_U64 peer_out_ptr) {
    if (!x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_NET)) {
        return RESULT_QUOTA;
    }
    if (!cpu || !cpu->Pid) {
        return RESULT_RANGE;
    }
    struct {
        uint32_t  Ip;
        uint16_t  Port;
        uint16_t  Reserved;
    } peer;
    if (peer_out_ptr != 0ULL && x86_process_copy_range(peer_out_ptr, (BOOT_U64)sizeof(peer)) != 1) {
        return RESULT_RANGE;
    }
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

// ====== x86_sys_integrity_poll ======

BOOT_U64 x86_sys_integrity_poll(X86_PROCESS_CPU *cpu, BOOT_U64 out_ptr) {
    if (!x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_INTEGRITY)) {
        return RESULT_QUOTA;
    }
    if (!out_ptr || x86_process_copy_range(out_ptr, (BOOT_U64)sizeof(INTEGRITY_EVENT)) != 1) {
        return RESULT_RANGE;
    }
    INTEGRITY_EVENT ev = {0};
    int rc = integrity_pop_event(&ev);
    if (rc != INTEGRITY_OK) {
        return (BOOT_U64)(int64_t)rc;
    }
    if (x86_process_copy_user(cpu, (void *)out_ptr, &ev, out_ptr, (BOOT_U64)sizeof(ev), 1)) {
        return RESULT_RANGE;
    }
    return 0ULL;
}

// ====== x86_sys_integrity_action ======

BOOT_U64 x86_sys_integrity_action(X86_PROCESS_CPU *cpu, BOOT_U64 subsystem_id, BOOT_U64 action) {
    if (!x86_syscall_has_cap(cpu, KERNEL_BUDGET_FLAG_INTEGRITY)) {
        return RESULT_QUOTA;
    }
    if (subsystem_id >= INTEGRITY_MAX_SUBSYSTEMS || action > INTEGRITY_ACTION_RECOVER) {
        return RESULT_RANGE;
    }
    int rc = integrity_apply_action((uint32_t)subsystem_id, (uint32_t)action, x86_gui_uptime_now_ms());
    return (BOOT_U64)(int64_t)rc;
}
