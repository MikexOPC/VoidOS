#ifndef OS_X86_KERNEL_DRIVERS_IOMMU_INTEL_MANAGER_H
#define OS_X86_KERNEL_DRIVERS_IOMMU_INTEL_MANAGER_H

#include <stddef.h>
#include <stdint.h>
#include "arch/x86/kernel/timer/hpet/watchdog/watchdog.h"
#include "arch/x86/kernel/timer/lapic/timer.h"
#include "kernel/firmware/acpi/root.h"

// ====== vtd_manager_constants ======

// Intel VT-d Architecture Specification Rev. 5.0 §8, §9, §10.4.
#define X86_VTD_DMAR_SIG        0x52414D44U
#define X86_VTD_DMAR_DRHD       0U
#define X86_VTD_DMAR_RMRR       1U
#define X86_VTD_DMAR_MAX_BYTES  4096U

#define X86_VTD_REG_VER         0x000U
#define X86_VTD_REG_CAP         0x008U
#define X86_VTD_REG_ECAP        0x010U
#define X86_VTD_REG_GCMD        0x018U
#define X86_VTD_REG_GSTS        0x01CU
#define X86_VTD_REG_RTADDR      0x020U
#define X86_VTD_REG_CCMD        0x028U
#define X86_VTD_REG_FSTS        0x034U

#define X86_VTD_GCMD_SRTP       (1U << 30)
#define X86_VTD_GCMD_TE         (1U << 31)
#define X86_VTD_GSTS_RTPS       (1U << 30)
#define X86_VTD_GSTS_TES        (1U << 31)
#define X86_VTD_GSTS_PRESERVE   0x96FFFFFFU

#define X86_VTD_CCMD_ICC        (1ULL << 63)
#define X86_VTD_CCMD_GLOBAL     (1ULL << 61)
#define X86_VTD_CCMD_DOMAIN     (2ULL << 61)

// Intel VT-d 5.0 §10.4.8.2 IOTLB_REG: IVT bit 63, IIRG bits [61:60] (01b=global, 10b=domain).
#define X86_VTD_IOTLB_IVT       (1ULL << 63)
#define X86_VTD_IOTLB_GLOBAL    (1ULL << 60)
#define X86_VTD_IOTLB_DOMAIN    (2ULL << 60)
#define X86_VTD_IOTLB_DR        (1ULL << 49)
#define X86_VTD_IOTLB_DW        (1ULL << 48)

#define X86_VTD_SL_READ         (1ULL << 0)
#define X86_VTD_SL_WRITE        (1ULL << 1)

#define X86_VTD_MGR_MAX_DOMAINS 64U

typedef struct {
    uint64_t  DrhdBase;
    uint32_t  DrhdCount;
    uint32_t  RmrrCount;
    uint32_t  HostAddressWidth;
    uint16_t  Segment;
    uint8_t   DrhdFlags;
    uint8_t   Reserved;
} X86_VTD_DMAR_SUMMARY;

typedef struct {
    void     *Context;
    int      (*Read32)(void *context, uint32_t offset, uint32_t *out);
    int      (*Write32)(void *context, uint32_t offset, uint32_t value);
    int      (*Read64)(void *context, uint32_t offset, uint64_t *out);
    int      (*Write64)(void *context, uint32_t offset, uint64_t value);
    void    *(*AllocPage)(void *context, uint64_t *phys_out);
    int      (*VirtToPhys)(void *context, uintptr_t virt, uint64_t *phys_out);
    void     (*Clflush)(void *context, const void *addr, size_t bytes);
    int      (*ClockRead)(void *context, uint32_t *ticks_out);
    uint32_t  ClockMask;
    uint32_t  ClockHz;
} X86_VTD_MGR_OPS;

typedef struct {
    uint32_t  Active;
    uint32_t  DomainId;
    uint8_t   Bus;
    uint8_t   Device;
    uint8_t   Function;
    uint8_t   Reserved;
    uint64_t *TopTableVirt;
    uint64_t  TopTablePhys;
} X86_VTD_MGR_DOMAIN;

typedef struct {
    X86_VTD_MGR_OPS     Ops;
    uint64_t            DrhdBase;
    uint64_t            Cap;
    uint64_t            Ecap;
    uint32_t            Levels;
    uint32_t            AwField;
    uint32_t            IotlbRegOffset;
    uint32_t            Coherent;
    uint32_t            MaxDomains;
    uint32_t            Ready;
    uint32_t            DomainCount;
    uint32_t            Reserved;
    uint64_t           *RootTableVirt;
    uint64_t            RootTablePhys;
    uint64_t           *ContextVirt[256];
    uint64_t            ContextPhys[256];
    X86_VTD_MGR_DOMAIN  Domains[X86_VTD_MGR_MAX_DOMAINS];
} X86_VTD_MANAGER;

// Pure/testable core API.
int x86_vtd_parse_dmar(const uint8_t *bytes, uint32_t length, X86_VTD_DMAR_SUMMARY *out);
int x86_vtd_manager_init(X86_VTD_MANAGER *mgr, uint64_t drhd_base, const X86_VTD_MGR_OPS *ops);
int x86_vtd_manager_attach(X86_VTD_MANAGER *mgr, uint8_t bus, uint8_t dev, uint8_t fn, uint32_t *domain_id_out);
int x86_vtd_manager_map_phys(X86_VTD_MANAGER *mgr, uint32_t domain_id, uint64_t phys_base, uint32_t pages, int writable);
uint32_t x86_vtd_manager_fault_status(const X86_VTD_MANAGER *mgr);

// Global x86 runtime API used at boot and by PCI drivers.
int x86_iommu_start(
    const X86_WATCHDOG_ENV *env,
    const KERNEL_ACPI_DIRECTORY *directory,
    const X86_PM_CLOCK *clock
);
int x86_iommu_active(void);
int x86_iommu_attach_device(uint8_t bus, uint8_t dev, uint8_t fn, uint32_t *domain_id_out);
int x86_iommu_map_virt_pages(uint32_t domain_id, const void *virt_base, uint32_t pages, int writable);
int x86_iommu_map_phys_pages(uint32_t domain_id, uint64_t phys_base, uint32_t pages, int writable);
uint32_t x86_iommu_fault_status(void);

#endif
