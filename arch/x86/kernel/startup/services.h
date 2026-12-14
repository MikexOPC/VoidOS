#ifndef X86_STARTUP_SERVICES_H
#define X86_STARTUP_SERVICES_H

#include "arch/x86/kernel/timer/lapic/timer.h"

#include "manager/lifecycle/lifecycle.h"

typedef struct {
    const X86_WATCHDOG_ENV       *Env;
    const X86_PM_CLOCK           *Clock;
    const KERNEL_ACPI_DIRECTORY  *Directory;
} LIFECYCLE_BOOT_CTX;

#pragma section(".rdata$vos$m", read)

#define X86_SERVICE(name) \
    extern const LIFECYCLE_NODE_DESC name; \
    __declspec(allocate(".rdata$vos$m")) const LIFECYCLE_NODE_DESC *const entry_##name = &name; \
    const LIFECYCLE_NODE_DESC name

#define SERVICE_IOMMU       1U
#define SERVICE_VIRTIO_BLK  20U
#define SERVICE_AHCI        21U
#define SERVICE_NVME        22U
#define SERVICE_XHCI        23U
#define SERVICE_VFS         30U
#define SERVICE_NET         31U
#define SERVICE_SECURITY    40U

int x86_startup_services(const X86_WATCHDOG_ENV *env, const X86_PM_CLOCK *clock,
    const KERNEL_ACPI_DIRECTORY *directory);
int x86_startup_userspace(const X86_WATCHDOG_ENV *env);
void x86_startup_ap_poll(uint32_t cpu);

#endif
