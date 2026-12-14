#ifndef KERNEL_STARTUP_SERVICES_H
#define KERNEL_STARTUP_SERVICES_H

#include "manager/lifecycle/lifecycle.h"

int kernel_startup_services(const LIFECYCLE_BOOT_HANDOFF *handoff,
    const LIFECYCLE_NODE_DESC *nodes, uint32_t count);
int kernel_startup_integrity(void);
void kernel_services_poll(void);
int kernel_services_sync(void);
int kernel_services_shutdown(int synced);

uint64_t startup_arch_clock_ms(void);
int startup_arch_protect_ro(const void *base, uint64_t bytes);
void *startup_arch_alloc_pages(void *ctx, uint32_t pages);
void startup_arch_free_pages(void *ctx, void *ptr, uint32_t pages);
uint32_t startup_arch_parallel_workers(void);
int startup_arch_parallel_batch(void *exec_ctx, LIFECYCLE_WORK_ITEM *items,
    uint32_t count, uint32_t max_workers);
uint32_t startup_arch_check_heap(void *ctx, uint32_t *err_out);
int startup_arch_register_checks(void);
void startup_arch_poll(void);

#endif
