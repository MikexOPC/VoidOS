#include "services.h"
#include "arch/x86/kernel/drivers/storage/virtio_blk/native.h"
#include "arch/x86/kernel/drivers/net/virtio_net/native.h"
#include "arch/x86/kernel/drivers/net/e1000/native.h"
#include "arch/x86/kernel/drivers/memory/iommu/intel/manager/manager.h"
#include "arch/x86/kernel/drivers/storage/ahci/native.h"
#include "arch/x86/kernel/drivers/storage/nvme/native.h"
#include "arch/x86/mm/heap/binding.h"
#include "arch/x86/kernel/process/gui.h"
#include "arch/x86/configs/layout.h"
#include "arch/x86/mm/window/access.h"
#include "integrity/integrity.h"
#include "manager/lifecycle/lifecycle.h"
#include "kernel/vfs/vfs.h"
#include "kernel/net/net.h"
#include "kernel/security/random.h"
#include "arch/x86/kernel/drivers/usb/xhci/native.h"
#include "arch/x86/kernel/cpu/percpu/percpu.h"
#include "kernel/diagnostics/log.h"
#ifdef KERNEL_USER_PROCESS
#include "arch/x86/kernel/drivers/input/ps2/shell/bridge.h"
#include "arch/x86/kernel/descriptors/protection.h"
#include "arch/x86/kernel/process/manager.h"
#endif
#include "arch/x86/kernel/process/process.h"

// ====== integrity_check_heap_private ======

static uint32_t integrity_check_heap_private(void *ctx, uint32_t *err_out)
{
    (void)ctx;
    KERNEL_HEAP *h = kernel_heap();
    if (!h) {
        if (err_out) *err_out = 1U;
        return INTEGRITY_STATE_FAILED;
    }
    KERNEL_HEAP_STATS st = kernel_heap_stats(h);
    if (st.Rejected > 0ULL) {
        if (err_out) *err_out = 2U;
        return INTEGRITY_STATE_DEGRADED;
    }
    if (h->Pages > 0U && st.FreePages * 10ULL < (uint64_t)h->Pages) {
        if (err_out) *err_out = 3U;
        return INTEGRITY_STATE_DEGRADED;
    }
    return INTEGRITY_STATE_OK;
}

// ====== integrity_check_vfs_private ======

static uint32_t integrity_check_vfs_private(void *ctx, uint32_t *err_out)
{
    (void)ctx;
    KERNEL_VFS *vfs = kernel_vfs();
    if (!vfs || vfs->MountCount == 0U) {
        if (err_out) *err_out = 1U;
        return INTEGRITY_STATE_FAILED;
    }
    return INTEGRITY_STATE_OK;
}

// ====== integrity_check_net_private ======

static uint32_t integrity_check_net_private(void *ctx, uint32_t *err_out)
{
    (void)ctx;
    KERNEL_NET_INFO info = {0};
    if (!kernel_net_info(&info) || !info.Present)
        return INTEGRITY_STATE_OK;
    if (!info.LinkUp) {
        if (err_out) *err_out = 1U;
        return INTEGRITY_STATE_DEGRADED;
    }
    return INTEGRITY_STATE_OK;
}

// ====== integrity_recover_net_private ======

static int integrity_recover_net_private(void *ctx)
{
    (void)ctx;
    kernel_net_poll();
    KERNEL_NET_INFO info = {0};
    return (kernel_net_info(&info) && (!info.Present || info.LinkUp)) ? 1 : 0;
}

// ====== integrity_check_smp_private ======

static uint32_t integrity_check_smp_private(void *ctx, uint32_t *err_out)
{
    (void)ctx;
    if (x86_percpu_online_count() == 0U) {
        if (err_out) *err_out = 1U;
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
        if (err_out) *err_out = 1U;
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

// ====== x86_kernel_image_protect_ro_private ======

// Intel SDM Vol. 3A §4.5 (4-level paging): clear PTE.R/W (bit 1) on kernel data pages; CR0.WP=1 enforces RO in Ring 0.
// Intel SDM Vol. 3A §4.10.4.2: invlpg + paging generation bump via x86_invalidate_page for SMP coherence.
static int x86_kernel_image_protect_ro_private(const void *base, uint64_t bytes)
{
    uint64_t addr = (uint64_t)(uintptr_t)base;
    if (!addr
        || (addr & 4095ULL) != 0ULL
        || !bytes
        || (bytes & 4095ULL) != 0ULL
        || !X86_KERNEL_IMAGE_CONTAINS(addr, bytes)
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
        if ((pte & (pte_present | pte_write | pte_nx)) != (pte_present | pte_write | pte_nx)
            || (pte & pte_user) != 0ULL
        ) {
            return 0;
        }
        pt[pt_i] = pte & ~pte_write;
        x86_invalidate_page(va);
        if ((pt[pt_i] & pte_write) != 0ULL) {
            return 0;
        }
    }
    return 1;
}

// ====== integrity_boot_setup_private ======

static int integrity_boot_setup_private(void)
{
    uint64_t canary = 0ULL;
    if (integrity_init() != INTEGRITY_OK)
        return 0;
    if (!kernel_random_u64(&canary) || canary == 0ULL)
        return 0;
    if (integrity_set_canary(canary) != INTEGRITY_OK)
        return 0;
    if (integrity_register("heap", INTEGRITY_PHASE_ESSENTIAL | INTEGRITY_PHASE_BACKGROUND,
            integrity_check_heap_private, NULL, NULL, NULL) != INTEGRITY_OK ||
        integrity_register("vfs", INTEGRITY_PHASE_ESSENTIAL,
            integrity_check_vfs_private, NULL, NULL, NULL) != INTEGRITY_OK ||
        integrity_register("net", INTEGRITY_PHASE_BACKGROUND,
            integrity_check_net_private, integrity_recover_net_private, NULL, NULL) != INTEGRITY_OK ||
        integrity_register("smp", INTEGRITY_PHASE_BACKGROUND,
            integrity_check_smp_private, NULL, NULL, NULL) != INTEGRITY_OK)
        return 0;
#ifdef KERNEL_USER_PROCESS
    if (integrity_register("bridge", INTEGRITY_PHASE_BACKGROUND,
            integrity_check_bridge_private, integrity_recover_bridge_private, NULL, NULL) != INTEGRITY_OK)
        return 0;
#endif
    integrity_set_protect_ro(x86_kernel_image_protect_ro_private);
    integrity_seal();
    if (!integrity_is_ro_protected())
        return 0;
    if (!integrity_run_boot_checks(x86_gui_uptime_now_ms()))
        return 0;
    return kernel_log(0, "KERNEL_INTEGRITY_BOOT_OK");
}

typedef struct {
    const X86_WATCHDOG_ENV       *Env;
    const X86_PM_CLOCK           *Clock;
    const KERNEL_ACPI_DIRECTORY  *Directory;
} LIFECYCLE_BOOT_CTX;

static LIFECYCLE_BOOT_CTX g_lc_ctx;

// ====== lc_clock_ms_private ======

static uint64_t lc_clock_ms_private(void *ctx)
{
    (void)ctx;
    return x86_gui_uptime_now_ms();
}

// ====== lc_start_iommu_private ======

static int lc_start_iommu_private(void *ctx)
{
    LIFECYCLE_BOOT_CTX *b = (LIFECYCLE_BOOT_CTX *)ctx;
    if (!x86_iommu_start(b->Env, b->Directory, b->Clock))
        kernel_log(2, "IOMMU_START_FAILED");
    return 1;
}

// ====== lc_start_virtio_blk_private ======

static int lc_start_virtio_blk_private(void *ctx)
{
    LIFECYCLE_BOOT_CTX *b = (LIFECYCLE_BOOT_CTX *)ctx;
    if (!x86_virtio_blk_start(b->Env, b->Directory, b->Clock)) {
        kernel_log(3, "VIRTIO_BLK_START_FAILED");
        return 0;
    }
    return 1;
}

// ====== lc_stop_virtio_blk_private ======

static int lc_stop_virtio_blk_private(void *ctx)
{
    (void)ctx;
    x86_virtio_blk_stop();
    return 1;
}

// ====== lc_start_ahci_private ======

static int lc_start_ahci_private(void *ctx)
{
    LIFECYCLE_BOOT_CTX *b = (LIFECYCLE_BOOT_CTX *)ctx;
    if (!x86_ahci_start(b->Env, b->Directory, b->Clock)) {
        kernel_log(3, "AHCI_START_FAILED");
        return 0;
    }
    return 1;
}

// ====== lc_stop_ahci_private ======

static int lc_stop_ahci_private(void *ctx)
{
    (void)ctx;
    x86_ahci_stop();
    return 1;
}

// ====== lc_start_nvme_private ======

static int lc_start_nvme_private(void *ctx)
{
    LIFECYCLE_BOOT_CTX *b = (LIFECYCLE_BOOT_CTX *)ctx;
    if (!x86_nvme_start(b->Env, b->Directory, b->Clock)) {
        kernel_log(3, "NVME_START_FAILED");
        return 0;
    }
    return 1;
}

// ====== lc_stop_nvme_private ======

static int lc_stop_nvme_private(void *ctx)
{
    (void)ctx;
    x86_nvme_stop();
    return 1;
}

// ====== lc_start_xhci_private ======

static int lc_start_xhci_private(void *ctx)
{
    LIFECYCLE_BOOT_CTX *b = (LIFECYCLE_BOOT_CTX *)ctx;
    if (!x86_xhci_start(b->Env, b->Directory, b->Clock)) {
        kernel_log(3, "XHCI_START_FAILED");
        return 0;
    }
    return 1;
}

// ====== lc_stop_xhci_private ======

static int lc_stop_xhci_private(void *ctx)
{
    (void)ctx;
    return x86_xhci_stop();
}

// ====== lc_start_vfs_private ======

static int lc_start_vfs_private(void *ctx)
{
    (void)ctx;
    kernel_vfs_set_clock(x86_rtc_fat_timestamp);
    if (!kernel_vfs_system_start(kernel_heap(), x86_virtio_blk_cache(), x86_ahci_cache(),
            x86_xhci_msc_cache(), x86_nvme_cache())) {
        kernel_log(3, "VFS_START_FAILED");
        return 0;
    }
    for (uint32_t usb_idx = 1U; usb_idx < XHCI_MAX_MSC_DEVICES; ++usb_idx) {
        KERNEL_BLOCK_CACHE *extra_usb = x86_xhci_msc_cache_at(usb_idx);
        const char *extra_prefix = x86_xhci_msc_mount_at(usb_idx);
        if (extra_usb && extra_prefix &&
            kernel_vfs_mount_fat(kernel_vfs(), extra_prefix, extra_usb) == KERNEL_STORAGE_OK) {
            (void)kernel_text("KERNEL_VFS_USB_EXTRA_MOUNTED: ");
            (void)kernel_text(extra_prefix);
            (void)kernel_text("\n");
        }
    }
    return 1;
}

// ====== lc_start_net_private ======

static int lc_start_net_private(void *ctx)
{
    LIFECYCLE_BOOT_CTX *b = (LIFECYCLE_BOOT_CTX *)ctx;
    if (!x86_virtio_net_start(b->Env, b->Directory, b->Clock)) {
        kernel_log(3, "VIRTIO_NET_START_FAILED");
        return 0;
    }
    if (!x86_virtio_net_device() && !x86_e1000_start(b->Env, b->Directory, b->Clock)) {
        kernel_log(3, "E1000_START_FAILED");
        return 0;
    }
    return 1;
}

// ====== lc_stop_net_private ======

static int lc_stop_net_private(void *ctx)
{
    (void)ctx;
    x86_virtio_net_stop();
    x86_e1000_stop();
    return 1;
}

// ====== lc_start_security_private ======

static int lc_start_security_private(void *ctx)
{
    (void)ctx;
#ifdef KERNEL_USER_PROCESS
    int user_allowed = x86_user_mode_allowed();
#else
    int user_allowed = 0;
#endif
    if (!kernel_security_audit_wx_and_guards(user_allowed) ||
        !kernel_security_audit_speculative()) {
        kernel_log(3, "SECURITY_AUDIT_FAILED");
        return 0;
    }
    if (!integrity_boot_setup_private()) {
        kernel_log(3, "INTEGRITY_BOOT_FAILED");
        return 0;
    }
    return 1;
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

    const LIFECYCLE_BOOT_HANDOFF *handoff = NULL;
    uint64_t canary = 0ULL;
    if (env->Context->Info.Lifecycle.Magic != 0U) {
        handoff = &env->Context->Info.Lifecycle;
    }

    if (lifecycle_init(handoff) != LIFECYCLE_OK)
        return 0;
    if (!kernel_random_u64(&canary) || canary == 0ULL ||
        lifecycle_set_canary(canary) != LIFECYCLE_OK)
        return 0;

    g_lc_ctx.Env = env;
    g_lc_ctx.Clock = clock;
    g_lc_ctx.Directory = directory;

    const LIFECYCLE_NODE_DESC nodes[] = {
        { 1U,  LIFECYCLE_PARENT_NONE, 1U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
          "iommu", lc_start_iommu_private, NULL, &g_lc_ctx },
        { 20U, 1U, 2U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
          "virtio_blk", lc_start_virtio_blk_private, lc_stop_virtio_blk_private, &g_lc_ctx },
        { 21U, 1U, 2U, 1U, LIFECYCLE_FLAG_ESSENTIAL | LIFECYCLE_FLAG_PARALLEL,
          "ahci", lc_start_ahci_private, lc_stop_ahci_private, &g_lc_ctx },
        { 22U, 1U, 2U, 2U, LIFECYCLE_FLAG_ESSENTIAL | LIFECYCLE_FLAG_PARALLEL,
          "nvme", lc_start_nvme_private, lc_stop_nvme_private, &g_lc_ctx },
        { 23U, 1U, 2U, 3U, LIFECYCLE_FLAG_ESSENTIAL | LIFECYCLE_FLAG_PARALLEL,
          "xhci", lc_start_xhci_private, lc_stop_xhci_private, &g_lc_ctx },
        { 30U, 20U, 3U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
          "vfs", lc_start_vfs_private, NULL, &g_lc_ctx },
        { 31U, 1U, 3U, 1U, LIFECYCLE_FLAG_PARALLEL | LIFECYCLE_FLAG_DEFER_OK,
          "net", lc_start_net_private, lc_stop_net_private, &g_lc_ctx },
        { 40U, 30U, 4U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
          "security", lc_start_security_private, NULL, &g_lc_ctx },
    };
    for (uint32_t i = 0U; i < (uint32_t)(sizeof(nodes) / sizeof(nodes[0])); ++i) {
        if (lifecycle_register(&nodes[i]) != LIFECYCLE_OK)
            return 0;
    }
    lifecycle_set_protect_ro(x86_kernel_image_protect_ro_private);
    if (lifecycle_seal() != LIFECYCLE_OK
        || !lifecycle_is_ro_protected()
    ) {
        return 0;
    }
    if (lifecycle_run_startup(lc_clock_ms_private, NULL) != LIFECYCLE_OK)
        return 0;
    return kernel_log(0, "KERNEL_LIFECYCLE_BOOT_OK");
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

// ====== x86_services_poll ======

void x86_services_poll(void) {
#ifdef KERNEL_USER_PROCESS
    x86_shell_bridge_dispatch();
#endif
    (void)x86_xhci_poll();
    kernel_net_try_poll();
    integrity_poll_background(x86_gui_uptime_now_ms());
}

// ====== x86_services_sync ======

int x86_services_sync(void) {
    KERNEL_VFS *vfs = kernel_vfs();
    int sync_status = vfs ? kernel_vfs_sync(vfs) : KERNEL_STORAGE_OK;

    if (sync_status != KERNEL_STORAGE_OK) {
        kernel_log(3, "KERNEL_VFS_SYNC_FAILED");
    }

    return sync_status == KERNEL_STORAGE_OK;
}

// ====== x86_services_shutdown ======

int x86_services_shutdown(int synced) {
    if (lifecycle_run_shutdown(lc_clock_ms_private, NULL) != LIFECYCLE_OK) {
        kernel_log(3, "KERNEL_LIFECYCLE_SHUTDOWN_FAILED");
        return 0;
    }

    if (!synced) {
        return 0;
    }

    (void)kernel_log(0, "KERNEL_LIFECYCLE_SHUTDOWN_OK");
    return 1;
}
