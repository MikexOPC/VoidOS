#include "services.h"
#include "arch/x86/mm/heap/binding.h"
#include "arch/x86/mm/paging/heap/authority.h"
#include "arch/x86/kernel/process/gui.h"
#include "arch/x86/configs/layout.h"
#include "arch/x86/mm/window/access.h"
#include "integrity/integrity.h"
#include "kernel/startup/services.h"
#include "kernel/vfs/vfs.h"
#include "arch/x86/kernel/drivers/usb/xhci/native.h"
#include "arch/x86/kernel/cpu/percpu/percpu.h"
#include "arch/x86/kernel/cpu/percpu/service/native/native.h"
#include "kernel/sync/internal.h"
#include "kernel/diagnostics/log.h"
#include <intrin.h>
#ifdef KERNEL_USER_PROCESS
#include "arch/x86/kernel/drivers/input/ps2/shell/bridge.h"
#include "arch/x86/kernel/descriptors/protection.h"
#include "arch/x86/kernel/process/manager.h"
#endif
#include "arch/x86/kernel/process/process.h"

// ====== startup_arch_check_heap ======

uint32_t startup_arch_check_heap(void *ctx, uint32_t *err_out) {
    (void)ctx;
    KERNEL_HEAP *h = kernel_heap();
    if (!h) {
        if (err_out) {
            *err_out = 1U;
        }
        return INTEGRITY_STATE_FAILED;
    }
    KERNEL_HEAP_STATS st = kernel_heap_stats(h);
    if (st.Rejected > 0ULL) {
        if (err_out) {
            *err_out = 2U;
        }
        return INTEGRITY_STATE_DEGRADED;
    }
    if (h->Pages > 0U && st.FreePages * 10ULL < (uint64_t)h->Pages) {
        if (err_out) {
            *err_out = 3U;
        }
        return INTEGRITY_STATE_DEGRADED;
    }
    return INTEGRITY_STATE_OK;
}

// ====== integrity_check_smp_private ======

static uint32_t integrity_check_smp_private(void *ctx, uint32_t *err_out)
{
    (void)ctx;
    if (x86_percpu_online_count() == 0U) {
        if (err_out) {
            *err_out = 1U;
        }
        return INTEGRITY_STATE_FAILED;
    }
    return INTEGRITY_STATE_OK;
}

#ifdef KERNEL_USER_PROCESS
// ====== integrity_check_bridge_private ======

static uint32_t integrity_check_bridge_private(void *ctx, uint32_t *err_out)
{
    (void)ctx;
    if (!x86_shell_bridge_healthy()) {
        if (err_out) {
            *err_out = 1U;
        }
        return INTEGRITY_STATE_FAILED;
    }
    return INTEGRITY_STATE_OK;
}

// ====== integrity_recover_bridge_private ======

static int integrity_recover_bridge_private(void *ctx)
{
    (void)ctx;
    return x86_shell_bridge_recover();
}
#endif

// ====== startup_arch_protect_ro ======

// Intel SDM Vol. 3A §4.5 (4-level paging): clear PTE.R/W (bit 1) on kernel data pages; CR0.WP=1 enforces RO in Ring 0.
// Intel SDM Vol. 3A §4.10.4.2: invlpg + paging generation bump via x86_invalidate_page for SMP coherence.
int startup_arch_protect_ro(const void *base, uint64_t bytes) {
    uint64_t addr = (uint64_t)(uintptr_t)base;
    int in_image = X86_KERNEL_IMAGE_CONTAINS(addr, bytes);
    int in_heap = !in_image && x86_heap_contains(addr, bytes);
    if (!addr ||
        (addr & 4095ULL) != 0ULL ||
        !bytes ||
        (bytes & 4095ULL) != 0ULL ||
        (!in_image && !in_heap)
    ) {
        return 0;
    }
    const uint64_t pte_present = 1ULL;
    const uint64_t pte_write = 2ULL;
    const uint64_t pte_user = 4ULL;
    const uint64_t pte_nx = (1ULL << 63);
    for (uint64_t off = 0ULL; off < bytes; off += 4096ULL) {
        uint64_t va = addr + off;
        uint32_t pml4_i = (uint32_t)((va >> 39) & 511ULL);
        uint32_t pdpt_i = (uint32_t)((va >> 30) & 511ULL);
        uint32_t pd_i = (uint32_t)((va >> 21) & 511ULL);
        uint32_t pt_i = (uint32_t)((va >> 12) & 511ULL);
        volatile uint64_t *pt = (volatile uint64_t *)(uintptr_t)X86_LAYOUT_RECURSIVE_VIEW(
            X86_LAYOUT_RECURSIVE_SLOT, pml4_i, pdpt_i, pd_i);
        uint64_t pte = pt[pt_i];
        if ((pte & (pte_present | pte_write | pte_nx)) != (pte_present | pte_write | pte_nx) ||
            (pte & pte_user) != 0ULL
        ) {
            return 0;
        }
        pt[pt_i] = pte & ~pte_write;
        x86_invalidate_page(va);
        if ((pt[pt_i] & pte_write) != 0ULL) {
            return 0;
        }
    }
    if (in_heap && !x86_heap_authorize_ro(addr, bytes)) {
        return 0;
    }
    return 1;
}

// ====== startup_arch_alloc_pages ======

void *startup_arch_alloc_pages(void *ctx, uint32_t pages) {
    (void)ctx;
    KERNEL_HEAP *h = kernel_heap();
    if (!h || !pages) {
        return NULL;
    }
    return kernel_heap_pages(h, pages);
}

// ====== startup_arch_free_pages ======

void startup_arch_free_pages(void *ctx, void *ptr, uint32_t pages) {
    (void)ctx;
    (void)pages;
    KERNEL_HEAP *h = kernel_heap();
    if (h && ptr) {
        (void)kernel_heap_free(h, ptr);
    }
}

#define AP_BOOT_IDLE    0ULL
#define AP_BOOT_PENDING 1ULL
#define AP_BOOT_DONE    2ULL
#define AP_BOOT_TIMEOUT_MS 10000ULL

typedef __declspec(align(64)) struct {
    LIFECYCLE_WORK_ITEM *Item;
    uint64_t             State;
    uint64_t             Pad[6];
} X86_AP_BOOT_SLOT;

static X86_AP_BOOT_SLOT g_ap_boot_slots[X86_PERCPU_CAPACITY];

// ====== x86_startup_ap_poll ======

void x86_startup_ap_poll(uint32_t cpu) {
    if (!cpu || cpu >= X86_PERCPU_CAPACITY) {
        return;
    }
    X86_AP_BOOT_SLOT *slot = &g_ap_boot_slots[cpu];
    if (ks_atomic_load_acquire(&slot->State) != AP_BOOT_PENDING) {
        return;
    }
    LIFECYCLE_WORK_ITEM *item = slot->Item;
    if (item && item->StartFn) {
        uint64_t t0 = startup_arch_clock_ms();
        item->Result = item->StartFn(item->Context);
        uint64_t t1 = startup_arch_clock_ms();
        item->ElapsedMs = (t1 >= t0) ? (uint32_t)(t1 - t0) : 0U;
    } else if (item) {
        item->Result = LIFECYCLE_STEP_OK;
        item->ElapsedMs = 0U;
    }
    slot->Item = NULL;
    ks_atomic_store_release(&slot->State, AP_BOOT_DONE);
}

// ====== startup_arch_parallel_workers ======

uint32_t startup_arch_parallel_workers(void) {
    if (!ks_atomic_load_acquire(&xis_native.Published) ||
        xis_native.Count < 2U
    ) {
        return 1U;
    }
    return xis_native.Count > 4U ? 4U : xis_native.Count;
}

// ====== startup_arch_parallel_batch ======

int startup_arch_parallel_batch(void *exec_ctx, LIFECYCLE_WORK_ITEM *items,
    uint32_t count, uint32_t max_workers) {
    (void)exec_ctx;
    if (!items || !count) {
        return 0;
    }
    uint32_t avail = startup_arch_parallel_workers();
    if (max_workers < avail) {
        avail = max_workers;
    }
    if (avail <= 1U) {
        for (uint32_t i = 0U; i < count; ++i) {
            uint64_t t0 = startup_arch_clock_ms();
            items[i].Result = items[i].StartFn ? items[i].StartFn(items[i].Context) : LIFECYCLE_STEP_OK;
            uint64_t t1 = startup_arch_clock_ms();
            items[i].ElapsedMs = (t1 >= t0) ? (uint32_t)(t1 - t0) : 0U;
        }
        return 1;
    }

    uint32_t offset = 0U;
    while (offset < count) {
        uint32_t chunk = count - offset;
        if (chunk > avail) {
            chunk = avail;
        }

        // Dispatch items[1..chunk-1] to APs 1..chunk-1, while BSP runs items[0] concurrently.
        for (uint32_t k = 1U; k < chunk; ++k) {
            X86_AP_BOOT_SLOT *slot = &g_ap_boot_slots[k];
            slot->Item = &items[offset + k];
            ks_atomic_store_release(&slot->State, AP_BOOT_PENDING);
            uint64_t token = xis_publish(k, 0U);
            if (!token || token == XIS_INVALID || !xis_native_send(k)) {
                slot->Item = NULL;
                ks_atomic_store_release(&slot->State, AP_BOOT_IDLE);
                return 0;
            }
        }

        uint64_t t0 = startup_arch_clock_ms();
        items[offset].Result = items[offset].StartFn
            ? items[offset].StartFn(items[offset].Context)
            : LIFECYCLE_STEP_OK;
        uint64_t t1 = startup_arch_clock_ms();
        items[offset].ElapsedMs = (t1 >= t0) ? (uint32_t)(t1 - t0) : 0U;

        uint64_t wait_start = startup_arch_clock_ms();
        for (uint32_t k = 1U; k < chunk; ++k) {
            X86_AP_BOOT_SLOT *slot = &g_ap_boot_slots[k];
            while (ks_atomic_load_acquire(&slot->State) != AP_BOOT_DONE) {
                if (startup_arch_clock_ms() - wait_start >= AP_BOOT_TIMEOUT_MS) {
                    return 0;
                }
                _enable();
                __nop();
                __nop();
                _disable();
                ks_pause();
            }
            ks_atomic_store_release(&slot->State, AP_BOOT_IDLE);
        }
        offset += chunk;
    }
    return 1;
}

// ====== startup_arch_register_checks ======

int startup_arch_register_checks(void) {
    if (integrity_register("smp", INTEGRITY_PHASE_BACKGROUND,
            integrity_check_smp_private, NULL, NULL, NULL) != INTEGRITY_OK) {
        return 0;
    }
#ifdef KERNEL_USER_PROCESS
    if (integrity_register("bridge", INTEGRITY_PHASE_BACKGROUND,
            integrity_check_bridge_private, integrity_recover_bridge_private, NULL, NULL) != INTEGRITY_OK) {
        return 0;
    }
#endif
    return 1;
}

#pragma section(".rdata$vos$a", read)
#pragma section(".rdata$vos$z", read)

__declspec(allocate(".rdata$vos$a")) const LIFECYCLE_NODE_DESC *const services_begin = NULL;
__declspec(allocate(".rdata$vos$z")) const LIFECYCLE_NODE_DESC *const services_end = NULL;

static LIFECYCLE_BOOT_CTX g_lc_ctx;

// ====== startup_arch_clock_ms ======

uint64_t startup_arch_clock_ms(void) {
    return x86_gui_uptime_now_ms();
}

// ====== x86_startup_services ======

int x86_startup_services(const X86_WATCHDOG_ENV *env,
    const X86_PM_CLOCK *clock, const KERNEL_ACPI_DIRECTORY *directory) {
    const X86_HPET_WATCHDOG *watchdog = x86_watchdog_state();
    if (!env ||
        !env->Context ||
        !clock ||
        !directory ||
        !clock->Ready ||
        !x86_watchdog_valid() ||
        env->Window != watchdog->Env.Window ||
        env->Mapping != watchdog->Env.Mapping
    ) {
        return 0;
    }

    g_lc_ctx.Env = env;
    g_lc_ctx.Clock = clock;
    g_lc_ctx.Directory = directory;

    const LIFECYCLE_BOOT_HANDOFF *handoff = NULL;
    if (env->Context->Info.Lifecycle.Magic != 0U) {
        handoff = &env->Context->Info.Lifecycle;
    }

    uintptr_t begin = (uintptr_t)&services_begin + sizeof(services_begin);
    uintptr_t end = (uintptr_t)&services_end;
    if (end <= begin ||
        (end - begin) % sizeof(services_begin) ||
        (end - begin) / sizeof(services_begin) > LIFECYCLE_NODE_LIMIT
    ) {
        return 0;
    }

    static const uint32_t required[] = {
        SERVICE_IOMMU, SERVICE_VIRTIO_BLK, SERVICE_AHCI, SERVICE_NVME,
        SERVICE_XHCI, SERVICE_VFS, SERVICE_NET, SERVICE_SECURITY
    };
    uint32_t count = (uint32_t)((end - begin) / sizeof(services_begin));
    uint32_t node_bytes = count * (uint32_t)sizeof(LIFECYCLE_NODE_DESC);
    uint32_t node_pages = (node_bytes + 4095U) / 4096U;
    LIFECYCLE_NODE_DESC *nodes = (LIFECYCLE_NODE_DESC *)startup_arch_alloc_pages(NULL, node_pages);
    if (!nodes) {
        kernel_log(3, "KERNEL_SERVICE_REGISTRY_NOMEM");
        return 0;
    }
    if (lifecycle_collect((const LIFECYCLE_NODE_DESC *const *)begin, count,
            required, sizeof(required) / sizeof(required[0]), nodes,
            count, &g_lc_ctx) != LIFECYCLE_OK
    ) {
        startup_arch_free_pages(NULL, nodes, node_pages);
        kernel_log(3, "KERNEL_SERVICE_REGISTRY_INVALID");
        return 0;
    }
    int ok = kernel_startup_services(handoff, nodes, count);
    startup_arch_free_pages(NULL, nodes, node_pages);
    return ok;
}

// ====== x86_startup_userspace ======

int x86_startup_userspace(const X86_WATCHDOG_ENV *env) {
#ifdef KERNEL_USER_PROCESS
    if (!x86_user_mode_allowed() || !x86_process_manager_ready()) {
        return 1;
    }

    KERNEL_VFS_STAT init_st = {0};
    if (!kernel_vfs() ||
        kernel_vfs_stat(kernel_vfs(), "/bin/init.elf", &init_st) != KERNEL_STORAGE_OK
    ) {
        kernel_log(1, "KERNEL_VFS_EXEC_SKIPPED");
        return 1;
    }

    BOOT_U64 free_before = 0;
    uint64_t init_pid = 0;
    uint32_t init_state = 0;
    KERNEL_PROCESS_INFO init_info = {0};
    if (!kernel_physical_budget_read(env->Window->Pool, &free_before) ||
        !x86_process_spawn_vfs("/bin/init.elf", KERNEL_PID_KERNEL, 0, NULL, &init_pid) ||
        !x86_process_set_arg(init_pid, 1ULL)) {
        kernel_log(3, "VFS_EXEC_SPAWN_FAILED");
        return 0;
    }
    int stepped = 1;
    while (stepped && init_state != KERNEL_PROC_ZOMBIE) {
        stepped = x86_process_step(init_pid, 1, &init_state);
        if (stepped && init_state != KERNEL_PROC_ZOMBIE) {
            stepped = x86_process_step_children_budget(init_pid, 1);
        }
    }
    if (!stepped || !x86_process_reap(init_pid, &init_info) ||
        init_info.ExitKind != KERNEL_PROC_EXIT_NORMAL || init_info.ExitCode != 0 ||
        !kernel_physical_budget_matches(env->Window->Pool, free_before)) {
        kernel_text("VFS_EXEC_EXIT_KIND: ");
        kernel_number(init_info.ExitKind);
        kernel_text("\nVFS_EXEC_EXIT_CODE: ");
        kernel_number(init_info.ExitCode);
        kernel_text("\nVFS_EXEC_FAULT_VECTOR: ");
        kernel_number(init_info.FaultVector);
        kernel_text("\n");
        kernel_log(3, "VFS_EXEC_RUN_FAILED");
        return 0;
    }
    kernel_log(0, "KERNEL_VFS_EXEC_OK");

    static const unsigned char sh_script[] =
        "print sh_ok\nfl /\nrun /bin/init.elf\nexit\n";
    BOOT_U64 sh_free_before = 0;
    uint64_t sh_pid = 0;
    uint32_t sh_state = 0;
    KERNEL_PROCESS_INFO sh_info = {0};
    if (!kernel_physical_budget_read(env->Window->Pool, &sh_free_before) ||
        !x86_process_console_push(sh_script, (uint32_t)(sizeof(sh_script) - 1U)) ||
        !x86_process_spawn_vfs("/bin/sh.elf", KERNEL_PID_KERNEL, 0, NULL, &sh_pid)) {
        kernel_log(3, "USER_SHELL_SPAWN_FAILED");
        return 0;
    }
    stepped = 1;
    while (stepped && sh_state != KERNEL_PROC_ZOMBIE) {
        stepped = x86_process_step(sh_pid, 0, &sh_state);
        if (stepped && sh_state != KERNEL_PROC_ZOMBIE) {
            stepped = x86_process_step_children(sh_pid);
        }
    }
    if (!stepped || !x86_process_reap(sh_pid, &sh_info) ||
        sh_info.ExitKind != KERNEL_PROC_EXIT_NORMAL || sh_info.ExitCode != 0 ||
        !kernel_physical_budget_matches(env->Window->Pool, sh_free_before)) {
        kernel_log(3, "USER_SHELL_RUN_FAILED");
        return 0;
    }
    kernel_log(0, "KERNEL_USER_SHELL_OK");
#else
    (void)env;
#endif
    return 1;
}

// ====== startup_arch_poll ======

void startup_arch_poll(void) {
#ifdef KERNEL_USER_PROCESS
    x86_shell_bridge_dispatch();
#endif
    (void)x86_xhci_poll();
}
