#include "holdings.h"
#include "kernel/sync/internal.h"

static KERNEL_HOLDING *holders[KERNEL_HOLDINGS];
static uint64_t holdings_lock;

// ====== holdings_lock_enter_private ======

static uint64_t holdings_lock_enter_private(void)
{
    uint64_t saved_if = ks_irq_save();
    while (!ks_atomic_compare(&holdings_lock, 0ULL, 1ULL))
        ks_pause();
    return saved_if;
}

// ====== holdings_lock_leave_private ======

static void holdings_lock_leave_private(uint64_t saved_if)
{
    ks_atomic_store_release(&holdings_lock, 0ULL);
    ks_irq_restore(saved_if);
}

// ====== find_private ======

static BOOT_U32 find_private(const KERNEL_HOLDING *holder)
{
    for (BOOT_U32 index = 0; index < KERNEL_HOLDINGS; ++index) if (holders[index] == holder) return index;

    return KERNEL_HOLDINGS;
}

// ====== kernel_holdings_register ======

int kernel_holdings_register(KERNEL_HOLDING *holder, BOOT_U64 pages)
{
    if (!holder) return 0;

    uint64_t saved_if = holdings_lock_enter_private();
    int ok = 0;
    if (find_private(holder) == KERNEL_HOLDINGS) {
        BOOT_U32 slot = find_private(0);
        if (slot != KERNEL_HOLDINGS) {
            holder->Self = (BOOT_U64)holder;
            holder->Pages = pages;
            holders[slot] = holder;
            ok = 1;
        }
    }
    holdings_lock_leave_private(saved_if);
    return ok;
}

// ====== kernel_holdings_update ======

int kernel_holdings_update(KERNEL_HOLDING *holder, BOOT_U64 pages)
{
    if (!holder) return 0;

    uint64_t saved_if = holdings_lock_enter_private();
    int ok = 0;
    if (holder->Self == (BOOT_U64)holder && find_private(holder) != KERNEL_HOLDINGS) {
        holder->Pages = pages;
        ok = 1;
    }
    holdings_lock_leave_private(saved_if);
    return ok;
}

// ====== kernel_holdings_unregister ======

int kernel_holdings_unregister(KERNEL_HOLDING *holder)
{
    if (!holder) return 0;

    uint64_t saved_if = holdings_lock_enter_private();
    BOOT_U32 slot = find_private(holder);
    int ok = 0;
    if (slot != KERNEL_HOLDINGS) {
        holders[slot] = 0;
        *holder = (KERNEL_HOLDING){0};
        ok = 1;
    }
    holdings_lock_leave_private(saved_if);
    return ok;
}

// ====== kernel_holdings_total ======

BOOT_U64 kernel_holdings_total(void)
{
    uint64_t saved_if = holdings_lock_enter_private();
    BOOT_U64 total = 0;

    for (BOOT_U32 index = 0; index < KERNEL_HOLDINGS; ++index) {
        const KERNEL_HOLDING *holder = holders[index];

        if (!holder) continue;

        if (holder->Self != (BOOT_U64)holder || holder->Pages > UINT64_MAX - total) {
            holdings_lock_leave_private(saved_if);
            return UINT64_MAX;
        }

        total += holder->Pages;
    }

    holdings_lock_leave_private(saved_if);
    return total;
}
