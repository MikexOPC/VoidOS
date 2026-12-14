#include "arch/x86/kernel/startup/services.h"
#include "manager.h"
#include <intrin.h>
#ifdef KERNEL_AP_RUNTIME
#include "kernel/sync/lock.h"
#define X86_IOMMU_LOCK_RANK 180U
static KERNEL_LOCK iommu_lock;
#endif
#include "arch/x86/kernel/interrupts/apic/probe.h"
#include "arch/x86/kernel/timer/tsc/tsc.h"
#include "arch/x86/mm/heap/binding.h"
#include "arch/x86/mm/window/access.h"
#include "kernel/diagnostics/log.h"
#include "kernel/sync/internal.h"

typedef struct {
    uint32_t  InPageOffset;
    uint32_t  Width;
    int       Write;
    uint64_t  Value;
} VTD_MMIO_REQ;

typedef struct {
    X86_PAGE_WINDOW  *Window;
    X86_PM_CLOCK      Clock;
    uint64_t          UcCacheBits;
    uint64_t          DrhdBase;
    KERNEL_HEAP      *Heap;
    X86_VTD_MANAGER   Manager;
    uint32_t          Active;
    uint32_t          Reserved;
} X86_IOMMU_RUNTIME;

static X86_IOMMU_RUNTIME iommu_rt;
static uint8_t iommu_dmar_buf[X86_VTD_DMAR_MAX_BYTES];

// ====== mmio_window_cb ======

// Intel SDM Vol. 3A §11.3: Strong Uncacheable (UC) MMIO register access for VT-d DRHD.
static int mmio_window_cb(void *opaque)
{
    VTD_MMIO_REQ *req = (VTD_MMIO_REQ *)opaque;
    volatile uint8_t *base = (volatile uint8_t *)x86_window_bytes();
    if (!base || !req || req->InPageOffset + req->Width > 4096U)
        return 0;

    volatile uint8_t *ptr = base + req->InPageOffset;
    _ReadWriteBarrier();
    if (req->Width == 4U) {
        volatile uint32_t *reg32 = (volatile uint32_t *)ptr;
        if (req->Write)
            *reg32 = (uint32_t)req->Value;
        else
            req->Value = *reg32;
    } else if (req->Width == 8U) {
        volatile uint64_t *reg64 = (volatile uint64_t *)ptr;
        if (req->Write)
            *reg64 = req->Value;
        else
            req->Value = *reg64;
    } else {
        return 0;
    }
    _ReadWriteBarrier();
    return 1;
}

// ====== vtd_mmio_rw_private ======

static int vtd_mmio_rw_private(
    const X86_IOMMU_RUNTIME *rt,
    uint32_t offset,
    uint32_t width,
    int write,
    uint64_t *value
)
{
    if (!rt || !rt->Window || !rt->DrhdBase || !value || offset >= 4096U)
        return 0;
    VTD_MMIO_REQ req = {offset, width, write, write ? *value : 0ULL};
    uint64_t saved_if = ks_irq_save();
    int ok = x86_apic_borrow(rt->Window, rt->DrhdBase, rt->UcCacheBits, write != 0, mmio_window_cb, &req);
    ks_irq_restore(saved_if);
    if (!ok)
        return 0;
    if (!write)
        *value = req.Value;
    return 1;
}

static int ops_read32_private(void *ctx, uint32_t offset, uint32_t *out)
{
    uint64_t val = 0ULL;
    if (!vtd_mmio_rw_private((const X86_IOMMU_RUNTIME *)ctx, offset, 4U, 0, &val))
        return 0;
    *out = (uint32_t)val;
    return 1;
}

static int ops_write32_private(void *ctx, uint32_t offset, uint32_t value)
{
    uint64_t val = (uint64_t)value;
    return vtd_mmio_rw_private((const X86_IOMMU_RUNTIME *)ctx, offset, 4U, 1, &val);
}

static int ops_read64_private(void *ctx, uint32_t offset, uint64_t *out)
{
    return vtd_mmio_rw_private((const X86_IOMMU_RUNTIME *)ctx, offset, 8U, 0, out);
}

static int ops_write64_private(void *ctx, uint32_t offset, uint64_t value)
{
    return vtd_mmio_rw_private((const X86_IOMMU_RUNTIME *)ctx, offset, 8U, 1, &value);
}

// ====== ops_alloc_page_private ======

static void *ops_alloc_page_private(void *ctx, uint64_t *phys_out)
{
    X86_IOMMU_RUNTIME *rt = (X86_IOMMU_RUNTIME *)ctx;
    if (!rt || !rt->Heap || !phys_out)
        return NULL;
    void *page = kernel_heap_pages(rt->Heap, 1U);
    if (!page)
        return NULL;
    uint64_t phys = 0ULL;
    if (!x86_heap_virt_to_phys((uintptr_t)page, &phys))
        return NULL;
    *phys_out = phys;
    return page;
}

// ====== ops_virt_to_phys_private ======

static int ops_virt_to_phys_private(void *ctx, uintptr_t virt, uint64_t *phys_out)
{
    (void)ctx;
    return x86_heap_virt_to_phys(virt, phys_out);
}

// ====== ops_clflush_private ======

// Intel SDM Vol. 2A CLFLUSH & Intel VT-d 5.0 §10.4.3: flush cache lines when ECAP.C == 0.
static void ops_clflush_private(void *ctx, const void *addr, size_t bytes)
{
    (void)ctx;
    uintptr_t start = ((uintptr_t)addr) & ~(uintptr_t)63U;
    uintptr_t end = (uintptr_t)addr + bytes;
    _mm_mfence();
    for (uintptr_t p = start; p < end; p += 64U)
        _mm_clflush((const void *)p);
    _mm_mfence();
}

// ====== ops_clock_read_private ======

static int ops_clock_read_private(void *ctx, uint32_t *ticks_out)
{
    const X86_IOMMU_RUNTIME *rt = (const X86_IOMMU_RUNTIME *)ctx;
    if (!rt || !ticks_out || !rt->Clock.Ready)
        return 0;
    if (x86_tsc_ready()) {
        *ticks_out = (uint32_t)x86_tsc_now_us();
        return 1;
    }
    *ticks_out = x86_pm_read((unsigned short)rt->Clock.Port) & rt->Clock.Mask;
    return 1;
}

// ====== find_dmar_acpi_private ======

static int find_dmar_acpi_private(
    const X86_WATCHDOG_ENV *env,
    const KERNEL_ACPI_DIRECTORY *directory,
    X86_VTD_DMAR_SUMMARY *out
)
{
    uint8_t header[36];
    for (BOOT_U32 i = 0; i < directory->Count; ++i) {
        if (!x86_page_window_read_acpi(env->Window, env->Context, directory->Entries[i], 36U, header))
            continue;
        uint32_t sig = (uint32_t)header[0]
            | ((uint32_t)header[1] << 8)
            | ((uint32_t)header[2] << 16)
            | ((uint32_t)header[3] << 24);
        if (sig != X86_VTD_DMAR_SIG)
            continue;
        uint32_t len = (uint32_t)header[4]
            | ((uint32_t)header[5] << 8)
            | ((uint32_t)header[6] << 16)
            | ((uint32_t)header[7] << 24);
        if (len < 48U || len > sizeof(iommu_dmar_buf))
            return -1;
        if (!x86_page_window_read_acpi(env->Window, env->Context, directory->Entries[i], len, iommu_dmar_buf))
            return -1;
        return x86_vtd_parse_dmar(iommu_dmar_buf, len, out) ? 1 : -1;
    }
    return 0;
}

// ====== x86_iommu_start ======

int x86_iommu_start(
    const X86_WATCHDOG_ENV *env,
    const KERNEL_ACPI_DIRECTORY *directory,
    const X86_PM_CLOCK *clock
)
{
    if (iommu_rt.Active)
        return 1;
    if (!env || !env->Context || !env->Window || !env->Window->Pool || !directory || !clock || !clock->Ready)
        return 0;

    KERNEL_HEAP *heap = kernel_heap();
    X86_FB_CPU cpu;
    if (!heap || !x86_fb_cpu(&cpu) || !x86_apic_uc_slot(cpu.Pat))
        return 0;

    for (size_t i = 0; i < sizeof(iommu_rt); ++i)
        ((uint8_t *)&iommu_rt)[i] = 0U;

    X86_VTD_DMAR_SUMMARY dmar = {0};
    int found = find_dmar_acpi_private(env, directory, &dmar);
    if (found < 0) {
        kernel_log(3, "KERNEL_IOMMU_DMAR_INVALID");
        return 0;
    }
    if (found == 0 ||
        dmar.DrhdCount == 0U
    ) {
        return kernel_log(1, "KERNEL_IOMMU_ABSENT");
    }
    if (dmar.RmrrCount > 0U) {
        kernel_log(3, "KERNEL_IOMMU_RMRR_REFUSED");
        return 0;
    }

    iommu_rt.Window = env->Window;
    iommu_rt.Clock = *clock;
    iommu_rt.UcCacheBits = x86_apic_cache_bits(x86_apic_uc_slot(cpu.Pat) - 1U);
    iommu_rt.DrhdBase = dmar.DrhdBase;
    iommu_rt.Heap = heap;

    uint32_t clock_mask = x86_tsc_ready() ? 0xFFFFFFFFU : clock->Mask;
    uint32_t clock_hz = x86_tsc_ready() ? X86_TSC_CLOCK_HZ : KERNEL_PM_TIMER_HZ;

    X86_VTD_MGR_OPS ops = {
        &iommu_rt,
        ops_read32_private,
        ops_write32_private,
        ops_read64_private,
        ops_write64_private,
        ops_alloc_page_private,
        ops_virt_to_phys_private,
        ops_clflush_private,
        ops_clock_read_private,
        clock_mask,
        clock_hz
    };

    if (!x86_vtd_manager_init(&iommu_rt.Manager, dmar.DrhdBase, &ops)) {
        kernel_log(3, "KERNEL_IOMMU_INIT_FAILED");
        return 0;
    }

    iommu_rt.Active = 1U;
#ifdef KERNEL_AP_RUNTIME
    (void)kernel_lock_initialize(&iommu_lock, X86_IOMMU_LOCK_RANK);
#endif
    return kernel_text("KERNEL_IOMMU_DRHD: ") && kernel_number(dmar.DrhdBase) &&
        kernel_text("\nKERNEL_IOMMU_LEVELS: ") && kernel_number(iommu_rt.Manager.Levels) &&
        kernel_text("\nKERNEL_IOMMU_ROOT: ") && kernel_number(iommu_rt.Manager.RootTablePhys) &&
        kernel_text("\n") && kernel_log(0, "KERNEL_IOMMU_READY");
}

// ====== x86_iommu_active ======

int x86_iommu_active(void)
{
    return iommu_rt.Active != 0U && iommu_rt.Manager.Ready != 0U;
}

// ====== x86_iommu_attach_device ======

int x86_iommu_attach_device(uint8_t bus, uint8_t dev, uint8_t fn, uint32_t *domain_id_out)
{
    if (!x86_iommu_active())
        return 1;
#ifdef KERNEL_AP_RUNTIME
    KERNEL_LOCK_CONTEXT *ctx = kernel_lock_current_context();
    KERNEL_LOCK_GUARD guard = {0};
    int locked = 0;
    if (ctx && iommu_lock.Ready) {
        if (!kernel_lock_acquire(&iommu_lock, ctx, &guard))
            return 0;
        locked = 1;
    }
    int ok = x86_vtd_manager_attach(&iommu_rt.Manager, bus, dev, fn, domain_id_out);
    if (locked)
        (void)kernel_lock_release(ctx, &guard);
    return ok;
#else
    return x86_vtd_manager_attach(&iommu_rt.Manager, bus, dev, fn, domain_id_out);
#endif
}

// ====== x86_iommu_map_phys_pages ======

int x86_iommu_map_phys_pages(uint32_t domain_id, uint64_t phys_base, uint32_t pages, int writable)
{
    if (!x86_iommu_active())
        return 1;
#ifdef KERNEL_AP_RUNTIME
    KERNEL_LOCK_CONTEXT *ctx = kernel_lock_current_context();
    KERNEL_LOCK_GUARD guard = {0};
    int locked = 0;
    if (ctx && iommu_lock.Ready) {
        if (!kernel_lock_acquire(&iommu_lock, ctx, &guard))
            return 0;
        locked = 1;
    }
    int ok = x86_vtd_manager_map_phys(&iommu_rt.Manager, domain_id, phys_base, pages, writable);
    if (locked)
        (void)kernel_lock_release(ctx, &guard);
    return ok;
#else
    return x86_vtd_manager_map_phys(&iommu_rt.Manager, domain_id, phys_base, pages, writable);
#endif
}

// ====== x86_iommu_map_virt_pages ======

int x86_iommu_map_virt_pages(uint32_t domain_id, const void *virt_base, uint32_t pages, int writable)
{
    if (!x86_iommu_active())
        return 1;
    if (!virt_base || !pages)
        return 0;
#ifdef KERNEL_AP_RUNTIME
    KERNEL_LOCK_CONTEXT *ctx = kernel_lock_current_context();
    KERNEL_LOCK_GUARD guard = {0};
    int locked = 0;
    if (ctx && iommu_lock.Ready) {
        if (!kernel_lock_acquire(&iommu_lock, ctx, &guard))
            return 0;
        locked = 1;
    }
#endif
    const uint8_t *p = (const uint8_t *)virt_base;
    int ok = 1;
    for (uint32_t i = 0; i < pages; ++i) {
        uint64_t phys = 0ULL;
        if (!x86_heap_virt_to_phys((uintptr_t)(p + (size_t)i * 4096U), &phys) ||
            !x86_vtd_manager_map_phys(&iommu_rt.Manager, domain_id, phys, 1U, writable)
        ) {
            ok = 0;
            break;
        }
    }
#ifdef KERNEL_AP_RUNTIME
    if (locked)
        (void)kernel_lock_release(ctx, &guard);
#endif
    return ok;
}

// ====== x86_iommu_fault_status ======

uint32_t x86_iommu_fault_status(void)
{
    if (!x86_iommu_active())
        return 0U;
    return x86_vtd_manager_fault_status(&iommu_rt.Manager);
}

// ====== lc_start_iommu_private ======

static int lc_start_iommu_private(void *ctx) {
    const LIFECYCLE_BOOT_CTX *boot = ctx;
    if (!x86_iommu_start(boot->Env, boot->Directory, boot->Clock)) {
        kernel_log(3, "IOMMU_START_FAILED");
        return 0;
    }
    return 1;
}

X86_SERVICE(iommu_service) = {
    SERVICE_IOMMU, LIFECYCLE_PARENT_NONE, 1U, 0U, LIFECYCLE_FLAG_ESSENTIAL,
    "iommu", lc_start_iommu_private, NULL, NULL
};
