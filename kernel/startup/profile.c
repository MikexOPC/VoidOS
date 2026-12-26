#include "startup.h"
#include "../diagnostics/log.h"
#ifdef KERNEL_PS2_INPUT
#include "kernel/shell/shell.h"
#endif
#ifdef KERNEL_TEST_AP_SERVICE
#include "test/arch/x86/kernel/cpu/percpu/service/integration/probe.h"
#endif

// ====== kernel_profile_after_retire ======

void kernel_profile_after_retire(void)
{
}

// ====== kernel_profile_after_acpi ======

void kernel_profile_after_acpi(const KERNEL_STARTUP *startup, const KERNEL_BOOT_CONTEXT *context, X86_PAGING_INVENTORY *paging)
{
    (void)startup;
    (void)context;
    (void)paging;
}

// ====== kernel_profile_devices ======

int kernel_profile_devices(const KERNEL_STARTUP *startup, const KERNEL_BOOT_CONTEXT *context, X86_PAGING_INVENTORY *paging)
{
    (void)startup;
    (void)context;
    (void)paging;
    return 0;
}

// ====== kernel_profile_finish ======

__declspec(noreturn) void kernel_profile_finish(const KERNEL_STARTUP *startup)
{
    (void)startup;
#ifdef KERNEL_TEST_AP_SERVICE
    xis_service_probe(startup);
#else
    if (!kernel_log(0, "KERNEL_READY")) {
        kernel_panic("SERIAL_UNAVAILABLE");
    }
#ifdef KERNEL_PS2_INPUT
    if (!kernel_shell_exit_requested()) {
        if (!kernel_log(0, "KERNEL_IDLE")) {
            kernel_panic("SERIAL_UNAVAILABLE");
        }
        x86_kernel_idle();
    }
#endif
    x86_kernel_stop(0x4b52454144590001ULL);
#endif
}
