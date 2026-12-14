#include "arch/x86/kernel/startup/services.h"
#include "virtio_blk/native.h"
#include "ahci/native.h"
#include "nvme/native.h"
#include "arch/x86/kernel/drivers/usb/xhci/native.h"
#include "arch/x86/mm/heap/binding.h"
#include "kernel/diagnostics/log.h"
#include "kernel/vfs/vfs.h"
#include "arch/x86/kernel/process/process.h"

// ====== lc_start_virtio_blk_private ======

static int lc_start_virtio_blk_private(void *ctx) {
    const LIFECYCLE_BOOT_CTX *boot = ctx;
    if (!x86_virtio_blk_start(boot->Env, boot->Directory, boot->Clock)) {
        kernel_log(3, "VIRTIO_BLK_START_FAILED");
        return LIFECYCLE_STEP_FAILED;
    }
    return x86_virtio_blk_cache() ? LIFECYCLE_STEP_OK : LIFECYCLE_STEP_DEGRADED;
}

// ====== lc_stop_virtio_blk_private ======

static int lc_stop_virtio_blk_private(void *ctx) {
    (void)ctx;
    x86_virtio_blk_stop();
    return 1;
}

X86_SERVICE(virtio_blk_service) = {
    SERVICE_VIRTIO_BLK, SERVICE_IOMMU, 2U, 0U, LIFECYCLE_FLAG_PARALLEL,
    "virtio_blk", lc_start_virtio_blk_private, lc_stop_virtio_blk_private, NULL
};

// ====== lc_start_ahci_private ======

static int lc_start_ahci_private(void *ctx) {
    const LIFECYCLE_BOOT_CTX *boot = ctx;
    if (!x86_ahci_start(boot->Env, boot->Directory, boot->Clock)) {
        kernel_log(3, "AHCI_START_FAILED");
        return LIFECYCLE_STEP_FAILED;
    }
    return x86_ahci_cache() ? LIFECYCLE_STEP_OK : LIFECYCLE_STEP_DEGRADED;
}

// ====== lc_stop_ahci_private ======

static int lc_stop_ahci_private(void *ctx) {
    (void)ctx;
    x86_ahci_stop();
    return 1;
}

X86_SERVICE(ahci_service) = {
    SERVICE_AHCI, SERVICE_IOMMU, 2U, 1U, LIFECYCLE_FLAG_PARALLEL,
    "ahci", lc_start_ahci_private, lc_stop_ahci_private, NULL
};

// ====== lc_start_nvme_private ======

static int lc_start_nvme_private(void *ctx) {
    const LIFECYCLE_BOOT_CTX *boot = ctx;
    if (!x86_nvme_start(boot->Env, boot->Directory, boot->Clock)) {
        kernel_log(3, "NVME_START_FAILED");
        return LIFECYCLE_STEP_FAILED;
    }
    return x86_nvme_cache() ? LIFECYCLE_STEP_OK : LIFECYCLE_STEP_DEGRADED;
}

// ====== lc_stop_nvme_private ======

static int lc_stop_nvme_private(void *ctx) {
    (void)ctx;
    x86_nvme_stop();
    return 1;
}

X86_SERVICE(nvme_service) = {
    SERVICE_NVME, SERVICE_IOMMU, 2U, 2U, LIFECYCLE_FLAG_PARALLEL,
    "nvme", lc_start_nvme_private, lc_stop_nvme_private, NULL
};

// ====== lc_start_xhci_private ======

static int lc_start_xhci_private(void *ctx) {
    const LIFECYCLE_BOOT_CTX *boot = ctx;
    if (!x86_xhci_start(boot->Env, boot->Directory, boot->Clock)) {
        kernel_log(3, "XHCI_START_FAILED");
        return LIFECYCLE_STEP_FAILED;
    }
    return x86_xhci_ready() ? LIFECYCLE_STEP_OK : LIFECYCLE_STEP_DEGRADED;
}

// ====== lc_stop_xhci_private ======

static int lc_stop_xhci_private(void *ctx) {
    (void)ctx;
    return x86_xhci_stop();
}

X86_SERVICE(xhci_service) = {
    SERVICE_XHCI, SERVICE_IOMMU, 2U, 3U, LIFECYCLE_FLAG_PARALLEL,
    "xhci", lc_start_xhci_private, lc_stop_xhci_private, NULL
};

// ====== lc_start_vfs_private ======

static int lc_start_vfs_private(void *ctx) {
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

static const LIFECYCLE_DEP vfs_deps[] = {
    { SERVICE_VIRTIO_BLK, LIFECYCLE_DEP_ANY_OF },
    { SERVICE_AHCI,       LIFECYCLE_DEP_ANY_OF },
    { SERVICE_NVME,       LIFECYCLE_DEP_ANY_OF },
    { SERVICE_XHCI,       LIFECYCLE_DEP_ANY_OF }
};

X86_SERVICE(vfs_service) = {
    SERVICE_VFS, LIFECYCLE_PARENT_NONE, 3U, 0U, LIFECYCLE_FLAG_ESSENTIAL | LIFECYCLE_FLAG_BSP_ONLY,
    "vfs", lc_start_vfs_private, NULL, NULL, vfs_deps, 4U
};
