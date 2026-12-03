#include "native.h"
#include <intrin.h>
#include "arch/x86/configs/layout.h"
#include "arch/x86/kernel/interrupts/apic/probe.h"
#include "arch/x86/kernel/interrupts/registry/registry.h"
#include "arch/x86/kernel/timer/tsc/tsc.h"
#include "arch/x86/kernel/drivers/memory/iommu/intel/manager/manager.h"
#include "arch/x86/mm/devices/lapic.h"
#include "arch/x86/mm/heap/binding.h"
#include "arch/x86/mm/paging/heap/authority.h"
#include "arch/x86/mm/window/access.h"
#include "kernel/diagnostics/log.h"
#include "kernel/net/net.h"
#include "kernel/sync/internal.h"

typedef struct {
    X86_PAGE_WINDOW            *Window;
    const KERNEL_BOOT_CONTEXT  *Context;
} ACPI_READ_CTX;

typedef struct {
    uint32_t  InPageOffset;
    uint32_t  Width;
    int       Write;
    uint32_t  Value;
} MMIO_BORROW_REQ;

// MSI/MSI-X vector 0x49 (within 0x44..0x4F allowed by x86_lapic_idle_except).
#define X86_E1000_VECTOR    0x49U
#define X86_E1000_BAR0_MAX  0x20000U

typedef struct {
    uintptr_t                Self;
    X86_PAGE_WINDOW         *Window;
    const X86_LAPIC_MAPPING *LapicMapping;
    X86_PM_CLOCK             Clock;
    uint64_t                 UcCacheBits;
    uint64_t                 EcamRangeBase;
    uint64_t                 Bar0Phys;
    uint32_t                 Segment;
    uint32_t                 Bus;
    uint32_t                 Device;
    uint32_t                 Function;
    uint32_t                 DeviceId;
    uint32_t                 IsE1000e;
    uint32_t                 Present;
    uint32_t                 Ready;
    uint32_t                 IrqEnabled;
    uint32_t                 MsixCapOffset;
    uint32_t                 MsiCapOffset;
    X86_IRQ_TOKEN            IrqToken;
    uint64_t                 IrqSeq;
    E1000_DEVICE             Driver;
} X86_E1000_RUNTIME;

static X86_E1000_RUNTIME e1000_rt;
static unsigned char e1000_mcfg_scratch[X86_MCFG_BYTES];
static X86_MCFG e1000_mcfg;

// ====== acpi_read_private ======

static int acpi_read_private(void *state, BOOT_U64 physical, BOOT_U32 bytes, unsigned char *output)
{
    const ACPI_READ_CTX *ctx = (const ACPI_READ_CTX *)state;
    return x86_page_window_read_acpi(ctx->Window, ctx->Context, physical, bytes, output);
}

// ====== mmio_window_cb ======

// Intel SDM Vol. 3A §11.3: Strong Uncacheable (UC) scalar MMIO register access.
static int mmio_window_cb(void *opaque)
{
    MMIO_BORROW_REQ *req = (MMIO_BORROW_REQ *)opaque;
    volatile uint8_t *base = (volatile uint8_t *)x86_window_bytes();
    if (!base)
        return 0;

    volatile uint8_t *ptr = base + req->InPageOffset;
    _ReadWriteBarrier();
    if (req->Width == 2U) {
        volatile uint16_t *reg16 = (volatile uint16_t *)ptr;
        if (req->Write)
            *reg16 = (uint16_t)req->Value;
        else
            req->Value = *reg16;
    } else if (req->Width == 4U) {
        volatile uint32_t *reg32 = (volatile uint32_t *)ptr;
        if (req->Write)
            *reg32 = req->Value;
        else
            req->Value = *reg32;
    } else {
        return 0;
    }
    _ReadWriteBarrier();
    return 1;
}

// ====== mmio_rw32_private ======

static int mmio_rw32_private(
    const X86_E1000_RUNTIME *rt,
    uint32_t offset,
    int write,
    uint32_t *value
)
{
    if (!rt || rt->Self != (uintptr_t)rt || !rt->Bar0Phys || !value)
        return 0;
    if ((offset & 3U) != 0U || offset >= X86_E1000_BAR0_MAX)
        return 0;
    uint64_t phys = rt->Bar0Phys + (uint64_t)offset;
    MMIO_BORROW_REQ req = {(uint32_t)(phys & 4095ULL), 4U, write != 0, write ? *value : 0U};
    uint64_t saved_if = ks_irq_save();
    int ok = x86_apic_borrow(rt->Window, phys & ~4095ULL, rt->UcCacheBits, write != 0, mmio_window_cb, &req);
    ks_irq_restore(saved_if);
    if (!ok)
        return 0;
    if (!write)
        *value = req.Value;
    return 1;
}

// ====== transport_read32_private ======

static int transport_read32_private(void *context, uint32_t offset, uint32_t *value_out)
{
    return mmio_rw32_private((const X86_E1000_RUNTIME *)context, offset, 0, value_out);
}

// ====== transport_write32_private ======

static int transport_write32_private(void *context, uint32_t offset, uint32_t value)
{
    return mmio_rw32_private((const X86_E1000_RUNTIME *)context, offset, 1, &value);
}

// ====== transport_clock_private ======

static int transport_clock_private(void *context, uint32_t *ticks_out)
{
    const X86_E1000_RUNTIME *rt = (const X86_E1000_RUNTIME *)context;
    if (!rt || rt->Self != (uintptr_t)rt || !ticks_out || !rt->Clock.Ready)
        return 0;
    if (x86_tsc_ready()) {
        *ticks_out = (uint32_t)x86_tsc_now_us();
        return 1;
    }
    *ticks_out = x86_pm_read((unsigned short)rt->Clock.Port) & rt->Clock.Mask;
    return 1;
}

// ====== transport_barrier_private ======

static void transport_barrier_private(void *context)
{
    (void)context;
    _ReadWriteBarrier();
    _mm_mfence();
    _ReadWriteBarrier();
}

// ====== transport_virt_to_phys_private ======

static int transport_virt_to_phys_private(void *context, uintptr_t virt, uint64_t *phys_out)
{
    (void)context;
    return x86_heap_virt_to_phys(virt, phys_out);
}

// ====== transport_irq_seq_private ======

static uint64_t transport_irq_seq_private(void *context)
{
    const X86_E1000_RUNTIME *rt = (const X86_E1000_RUNTIME *)context;
    return rt ? ks_atomic_load_acquire(&rt->IrqSeq) : 0ULL;
}

// ====== transport_wait_private ======

static void transport_wait_private(void *context, uint64_t expected_seq, uint32_t timeout_ms)
{
    const X86_E1000_RUNTIME *rt = (const X86_E1000_RUNTIME *)context;
    (void)timeout_ms;
    if (!rt || !rt->IrqEnabled || !ks_irq_state()) {
        _mm_pause();
        return;
    }
    uint64_t saved_if = ks_irq_save();
    if (ks_atomic_load_acquire(&rt->IrqSeq) == expected_seq) {
        _enable();
        __halt();
    } else {
        ks_irq_restore(saved_if);
    }
}

// ====== e1000_irq_handle_private ======

static int e1000_irq_handle_private(void)
{
    if (!e1000_rt.LapicMapping || !x86_lapic_eoi_vector(e1000_rt.LapicMapping, X86_E1000_VECTOR))
        return 0;
    ks_atomic_store_release(&e1000_rt.IrqSeq, ks_atomic_load_relaxed(&e1000_rt.IrqSeq) + 1ULL);
    return 1;
}

// ====== e1000_irq_quiet_private ======

static int e1000_irq_quiet_private(void)
{
    return 1;
}

// ====== ecam_rw_private ======

static int ecam_rw_private(
    X86_PAGE_WINDOW *window,
    uint64_t uc_cache,
    uint64_t range_base,
    uint32_t bus,
    uint32_t dev,
    uint32_t fn,
    uint32_t offset,
    uint32_t width,
    int write,
    uint32_t *value
)
{
    uint64_t page = x86_ecam_page(range_base, bus, dev, fn);
    if (!page || offset + width > 4096U || (offset & (width - 1U)))
        return 0;

    MMIO_BORROW_REQ req = {offset, width, write != 0, write ? *value : 0U};
    uint64_t saved_if = ks_irq_save();
    int ok = x86_apic_borrow(window, page, uc_cache, write != 0, mmio_window_cb, &req);
    ks_irq_restore(saved_if);
    if (!ok)
        return 0;
    if (!write)
        *value = req.Value;
    return 1;
}

// ====== discover_pci_private ======

static int discover_pci_private(
    const X86_WATCHDOG_ENV *env,
    const KERNEL_ACPI_DIRECTORY *directory,
    uint64_t uc_cache,
    uint8_t config_out[256]
)
{
    ACPI_READ_CTX acpi_ctx = {env->Window, env->Context};
    uint32_t bits = env->Window->Pool->PhysicalBits;

    int found_mcfg = x86_mcfg_find(
        directory,
        bits,
        acpi_read_private,
        &acpi_ctx,
        e1000_mcfg_scratch,
        sizeof(e1000_mcfg_scratch),
        &e1000_mcfg
    );
    if (found_mcfg == 2)
        return 0;
    if (found_mcfg != 1)
        return -1;

    for (uint32_t r = 0; r < e1000_mcfg.Count; ++r) {
        const X86_ECAM_RANGE *range = &e1000_mcfg.Ranges[r];
        uint32_t last_bus = range->Last > range->First + 3U ? range->First + 3U : range->Last;

        for (uint32_t bus = range->First; bus <= last_bus; ++bus) {
            for (uint32_t dev = 0; dev < 32U; ++dev) {
                for (uint32_t fn = 0; fn < 8U; ++fn) {
                    uint32_t id = 0xFFFFFFFFU;
                    if (!ecam_rw_private(env->Window, uc_cache, range->Base, bus, dev, fn, 0x00U, 4U, 0, &id))
                        continue;
                    if ((id & 0xFFFFU) == 0xFFFFU) {
                        if (fn == 0U)
                            break;
                        continue;
                    }
                    uint16_t vendor = (uint16_t)(id & 0xFFFFU);
                    uint16_t device_id = (uint16_t)(id >> 16);
                    uint32_t is_e1000e = 0U;
                    if (!kernel_e1000_device_supported(vendor, device_id, &is_e1000e))
                        continue;

                    // PCI Local Bus Spec 3.0 §6.2.2: Command bit 1 (Memory Space) | bit 2 (Bus Master).
                    uint32_t cmd = 0U;
                    if (!ecam_rw_private(env->Window, uc_cache, range->Base, bus, dev, fn, 0x04U, 2U, 0, &cmd))
                        return -1;
                    cmd |= 0x06U;
                    if (!ecam_rw_private(env->Window, uc_cache, range->Base, bus, dev, fn, 0x04U, 2U, 1, &cmd))
                        return -1;

                    for (uint32_t word = 0; word < 64U; ++word) {
                        uint32_t val = 0U;
                        if (!ecam_rw_private(env->Window, uc_cache, range->Base, bus, dev, fn, word * 4U, 4U, 0, &val))
                            return -1;
                        config_out[word * 4U + 0U] = (uint8_t)(val & 0xFFU);
                        config_out[word * 4U + 1U] = (uint8_t)((val >> 8) & 0xFFU);
                        config_out[word * 4U + 2U] = (uint8_t)((val >> 16) & 0xFFU);
                        config_out[word * 4U + 3U] = (uint8_t)((val >> 24) & 0xFFU);
                    }
                    e1000_rt.EcamRangeBase = range->Base;
                    e1000_rt.Segment = range->Segment;
                    e1000_rt.Bus = bus;
                    e1000_rt.Device = dev;
                    e1000_rt.Function = fn;
                    e1000_rt.DeviceId = device_id;
                    e1000_rt.IsE1000e = is_e1000e;
                    return 1;
                }
            }
        }
    }
    return 0;
}

// ====== enable_msi_private ======

// PCI Local Bus Spec 3.0 §6.8.1 (MSI Cap 0x05) & Intel SDM Vol. 3A §11.11 (LAPIC MSI address 0xFEE00000).
static int enable_msi_private(const uint8_t pci_cfg[256], uint32_t bsp_apic_id)
{
    if (!(pci_cfg[0x06U] & 0x10U) || !e1000_rt.EcamRangeBase || !x86_irq_registry())
        return 0;
    uint32_t cap = pci_cfg[0x34U] & 0xFCU;
    uint32_t msi_cap = 0U;
    for (uint32_t steps = 0; cap >= 0x40U && cap <= 0xFCU && steps < 48U; ++steps) {
        if (pci_cfg[cap] == 0x05U) {
            msi_cap = cap;
            break;
        }
        cap = pci_cfg[cap + 1U] & 0xFCU;
    }
    if (!msi_cap || msi_cap + 12U > 256U)
        return 0;

    if (!x86_irq_registry_bind(x86_irq_registry(), X86_E1000_VECTOR,
            e1000_irq_handle_private, e1000_irq_quiet_private, &e1000_rt.IrqToken))
        return 0;

    uint32_t ctrl = 0U;
    if (!ecam_rw_private(e1000_rt.Window, e1000_rt.UcCacheBits, e1000_rt.EcamRangeBase,
            e1000_rt.Bus, e1000_rt.Device, e1000_rt.Function, msi_cap + 2U, 2U, 0, &ctrl)) {
        (void)x86_irq_registry_unbind(x86_irq_registry(), &e1000_rt.IrqToken);
        return 0;
    }
    int is_64 = (ctrl & 0x0080U) != 0U;
    uint32_t addr_lo = 0xFEE00000U | ((bsp_apic_id & 0xFFU) << 12);
    uint32_t addr_hi = 0U;
    uint32_t data = X86_E1000_VECTOR;
    int ok = ecam_rw_private(e1000_rt.Window, e1000_rt.UcCacheBits, e1000_rt.EcamRangeBase,
        e1000_rt.Bus, e1000_rt.Device, e1000_rt.Function, msi_cap + 4U, 4U, 1, &addr_lo);
    if (ok && is_64) {
        ok = ecam_rw_private(e1000_rt.Window, e1000_rt.UcCacheBits, e1000_rt.EcamRangeBase,
                e1000_rt.Bus, e1000_rt.Device, e1000_rt.Function, msi_cap + 8U, 4U, 1, &addr_hi) &&
            ecam_rw_private(e1000_rt.Window, e1000_rt.UcCacheBits, e1000_rt.EcamRangeBase,
                e1000_rt.Bus, e1000_rt.Device, e1000_rt.Function, msi_cap + 12U, 2U, 1, &data);
    } else if (ok) {
        ok = ecam_rw_private(e1000_rt.Window, e1000_rt.UcCacheBits, e1000_rt.EcamRangeBase,
            e1000_rt.Bus, e1000_rt.Device, e1000_rt.Function, msi_cap + 8U, 2U, 1, &data);
    }
    ctrl = (ctrl & ~0x0070U) | 0x0001U;
    uint32_t readback = 0U;
    if (!ok ||
        !ecam_rw_private(e1000_rt.Window, e1000_rt.UcCacheBits, e1000_rt.EcamRangeBase,
            e1000_rt.Bus, e1000_rt.Device, e1000_rt.Function, msi_cap + 2U, 2U, 1, &ctrl) ||
        !ecam_rw_private(e1000_rt.Window, e1000_rt.UcCacheBits, e1000_rt.EcamRangeBase,
            e1000_rt.Bus, e1000_rt.Device, e1000_rt.Function, msi_cap + 2U, 2U, 0, &readback) ||
        (readback & 0x0001U) == 0U) {
        (void)x86_irq_registry_unbind(x86_irq_registry(), &e1000_rt.IrqToken);
        return 0;
    }

    uint32_t cmd = 0U;
    if (ecam_rw_private(e1000_rt.Window, e1000_rt.UcCacheBits, e1000_rt.EcamRangeBase,
            e1000_rt.Bus, e1000_rt.Device, e1000_rt.Function, 0x04U, 2U, 0, &cmd)) {
        cmd |= 0x0400U;
        (void)ecam_rw_private(e1000_rt.Window, e1000_rt.UcCacheBits, e1000_rt.EcamRangeBase,
            e1000_rt.Bus, e1000_rt.Device, e1000_rt.Function, 0x04U, 2U, 1, &cmd);
    }
    e1000_rt.MsiCapOffset = msi_cap;
    return 1;
}

// ====== x86_e1000_stop ======

void x86_e1000_stop(void)
{
    if (e1000_rt.Ready) {
        (void)transport_write32_private(&e1000_rt, E1000_REG_IMC, 0xFFFFFFFFU);
        (void)transport_write32_private(&e1000_rt, E1000_REG_RCTL, 0U);
        (void)transport_write32_private(&e1000_rt, E1000_REG_TCTL, 0U);
    }
    if (!e1000_rt.IrqEnabled)
        return;
    if (e1000_rt.MsiCapOffset && e1000_rt.EcamRangeBase) {
        uint32_t ctrl = 0U;
        if (ecam_rw_private(e1000_rt.Window, e1000_rt.UcCacheBits, e1000_rt.EcamRangeBase,
                e1000_rt.Bus, e1000_rt.Device, e1000_rt.Function, e1000_rt.MsiCapOffset + 2U, 2U, 0, &ctrl)) {
            ctrl &= ~0x0001U;
            (void)ecam_rw_private(e1000_rt.Window, e1000_rt.UcCacheBits, e1000_rt.EcamRangeBase,
                e1000_rt.Bus, e1000_rt.Device, e1000_rt.Function, e1000_rt.MsiCapOffset + 2U, 2U, 1, &ctrl);
        }
    }
    if (x86_irq_registry())
        (void)x86_irq_registry_unbind(x86_irq_registry(), &e1000_rt.IrqToken);
    e1000_rt.IrqEnabled = 0U;
}

// ====== x86_e1000_start ======

int x86_e1000_start(
    const X86_WATCHDOG_ENV *env,
    const KERNEL_ACPI_DIRECTORY *directory,
    const X86_PM_CLOCK *clock
)
{
    if (e1000_rt.Ready)
        return 1;
    if (!env || !env->Context || !env->Window || !env->Window->Pool || !env->Inventory ||
        !directory || !clock || !clock->Ready)
        return 0;

    const X86_HEAP_AUTH *heap_auth = x86_heap_owner();
    KERNEL_HEAP *heap = kernel_heap();
    if (!heap_auth || !heap)
        return 0;

    X86_FB_CPU cpu;
    if (!x86_fb_cpu(&cpu) || !x86_apic_uc_slot(cpu.Pat))
        return 0;

    for (uint32_t i = 0; i < sizeof(e1000_rt); ++i)
        ((uint8_t *)&e1000_rt)[i] = 0U;

    uint64_t uc_cache = x86_apic_cache_bits(x86_apic_uc_slot(cpu.Pat) - 1U);
    uint8_t pci_cfg[256];
    int found = discover_pci_private(env, directory, uc_cache, pci_cfg);
    if (found < 0)
        return 0;
    if (found == 0)
        return kernel_log(1, "KERNEL_E1000_ABSENT");

    // Extract BAR0 MMIO physical base (32-bit or 64-bit memory BAR).
    uint32_t bar0_lo = (uint32_t)pci_cfg[0x10U]
        | ((uint32_t)pci_cfg[0x11U] << 8)
        | ((uint32_t)pci_cfg[0x12U] << 16)
        | ((uint32_t)pci_cfg[0x13U] << 24);
    if ((bar0_lo & 1U) != 0U)
        return 0;
    uint64_t bar0_phys = (uint64_t)(bar0_lo & ~0xFU);
    if ((bar0_lo & 0x6U) == 0x4U) {
        uint32_t bar0_hi = (uint32_t)pci_cfg[0x14U]
            | ((uint32_t)pci_cfg[0x15U] << 8)
            | ((uint32_t)pci_cfg[0x16U] << 16)
            | ((uint32_t)pci_cfg[0x17U] << 24);
        bar0_phys |= ((uint64_t)bar0_hi << 32);
    }
    if (!bar0_phys)
        return 0;

    uint8_t *dma_pages = (uint8_t *)kernel_heap_pages(heap, E1000_DMA_PAGES);
    if (!dma_pages)
        return 0;

    uint64_t dma_phys = 0ULL;
    if (!x86_heap_virt_to_phys((uintptr_t)dma_pages, &dma_phys))
        return 0;

    uint32_t iommu_did = 0U;
    if (!x86_iommu_attach_device((uint8_t)e1000_rt.Bus, (uint8_t)e1000_rt.Device, (uint8_t)e1000_rt.Function, &iommu_did) ||
        !x86_iommu_map_virt_pages(iommu_did, dma_pages, E1000_DMA_PAGES, 1))
        return 0;

    e1000_rt.Window = env->Window;
    e1000_rt.LapicMapping = env->Mapping;
    e1000_rt.Clock = *clock;
    e1000_rt.UcCacheBits = uc_cache;
    e1000_rt.Bar0Phys = bar0_phys;
    e1000_rt.Present = 1U;
    e1000_rt.Self = (uintptr_t)&e1000_rt;

    BOOT_U32 lapic_id_reg = 0U;
    uint32_t bsp_apic_id = 0U;
    if (env->Mapping && x86_lapic_read(env->Mapping, 0x020U, &lapic_id_reg)) {
        bsp_apic_id = x86_lapic_x2apic_active() ? (lapic_id_reg & 0xFFU) : (lapic_id_reg >> 24);
    }
    e1000_rt.IrqEnabled = enable_msi_private(pci_cfg, bsp_apic_id) ? 1U : 0U;

    uint32_t clock_mask = x86_tsc_ready() ? 0xffffffffU : clock->Mask;
    uint32_t clock_hz = x86_tsc_ready() ? X86_TSC_CLOCK_HZ : KERNEL_PM_TIMER_HZ;

    E1000_TRANSPORT transport = {
        &e1000_rt,
        transport_read32_private,
        transport_write32_private,
        transport_clock_private,
        transport_barrier_private,
        transport_virt_to_phys_private,
        clock_mask,
        clock_hz,
        e1000_rt.IsE1000e,
        transport_wait_private,
        transport_irq_seq_private,
        e1000_rt.IrqEnabled
    };

    if (kernel_e1000_init(&e1000_rt.Driver, &transport, dma_pages, dma_phys) != KERNEL_NET_OK) {
        x86_e1000_stop();
        return 0;
    }

    e1000_rt.Ready = 1U;
    uint64_t bdf = ((uint64_t)e1000_rt.Bus << 8) | ((uint64_t)e1000_rt.Device << 3) | e1000_rt.Function;
    uint64_t mac_packed = ((uint64_t)e1000_rt.Driver.NetDevice.Mac[0] << 40)
        | ((uint64_t)e1000_rt.Driver.NetDevice.Mac[1] << 32)
        | ((uint64_t)e1000_rt.Driver.NetDevice.Mac[2] << 24)
        | ((uint64_t)e1000_rt.Driver.NetDevice.Mac[3] << 16)
        | ((uint64_t)e1000_rt.Driver.NetDevice.Mac[4] << 8)
        | (uint64_t)e1000_rt.Driver.NetDevice.Mac[5];

    if (!(kernel_text("KERNEL_E1000_BDF: ") && kernel_number(bdf) &&
        kernel_text("\nKERNEL_E1000_DEVID: ") && kernel_number(e1000_rt.DeviceId) &&
        kernel_text("\nKERNEL_E1000_IRQ: ") && kernel_number(e1000_rt.IrqEnabled ? X86_E1000_VECTOR : 0ULL) &&
        kernel_text("\nKERNEL_E1000_MAC: ") && kernel_number(mac_packed) &&
        kernel_text("\n") && kernel_log(0, "KERNEL_E1000_READY")))
        return 0;

    KERNEL_CLOCK net_clock = {transport_clock_private, &e1000_rt, clock_mask, clock_hz};
    (void)x86_tsc_clock_init(&net_clock);
    (void)kernel_net_start(heap, &e1000_rt.Driver.NetDevice, &net_clock);
    KERNEL_NET_INFO ninfo;
    if (kernel_net_info(&ninfo) && ninfo.Configured && ninfo.Gateway) {
        uint32_t rtt_ms = 0U;
        if (kernel_net_ping(ninfo.Gateway, 1500U, &rtt_ms) == KERNEL_NET_OK) {
            (void)(kernel_text("KERNEL_NET_PING_GW_MS: ") && kernel_number(rtt_ms) &&
                kernel_text("\n") && kernel_log(0, "KERNEL_NET_PING_GW_OK"));
        }
    }
    return 1;
}

// ====== x86_e1000_device ======

KERNEL_NET_DEVICE *x86_e1000_device(void)
{
    return e1000_rt.Ready ? &e1000_rt.Driver.NetDevice : NULL;
}
