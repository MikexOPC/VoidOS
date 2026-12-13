#ifndef X86_STARTUP_SERVICES_H
#define X86_STARTUP_SERVICES_H

#include "arch/x86/kernel/timer/lapic/timer.h"

int x86_startup_services(const X86_WATCHDOG_ENV *env, const X86_PM_CLOCK *clock,
    const KERNEL_ACPI_DIRECTORY *directory);
int x86_startup_userspace(const X86_WATCHDOG_ENV *env);
void x86_services_poll(void);
int x86_services_sync(void);
int x86_services_shutdown(int synced);

#endif
