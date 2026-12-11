#include "futex.h"
#include "kernel/sync/internal.h"
#include "lib/memory/copy.h"

typedef struct {
    KERNEL_LOCK_CONTEXT *Context;
    KERNEL_LOCK_GUARD    Guard;
    uint64_t             SavedIf;
} FUTEX_ACCESS;

// ====== futex_enter_private ======

static int futex_enter_private(KERNEL_FUTEX_TABLE *table, FUTEX_ACCESS *access) {
    if (!table
        || !access
        || !table->Ready
        || !table->Heap
    ) {
        return 0;
    }
    uint64_t saved_if = ks_irq_save();
    KERNEL_LOCK_CONTEXT *ctx = kernel_lock_current_context();
    if (!ctx) {
        ks_irq_restore(saved_if);
        return 0;
    }
    os_mem_zero(access, sizeof(*access));
    if (!kernel_lock_acquire(&table->Gate, ctx, &access->Guard)) {
        ks_irq_restore(saved_if);
        return 0;
    }
    access->Context = ctx;
    access->SavedIf = saved_if;
    return 1;
}

// ====== futex_leave_private ======

static void futex_leave_private(FUTEX_ACCESS *access) {
    if (!access
        || !access->Context
    ) {
        return;
    }
    (void)kernel_lock_release(access->Context, &access->Guard);
    ks_irq_restore(access->SavedIf);
    access->Context = NULL;
}

// ====== futex_grow_private ======

static int futex_grow_private(KERNEL_FUTEX_TABLE *table) {
    if (table->Capacity >= KERNEL_FUTEX_MAX_WAITERS) {
        return 0;
    }
    uint32_t next_cap = table->Capacity ? (table->Capacity * 2U) : KERNEL_FUTEX_INIT_CAPACITY;
    if (next_cap > KERNEL_FUTEX_MAX_WAITERS) {
        next_cap = KERNEL_FUTEX_MAX_WAITERS;
    }
    uint64_t bytes = (uint64_t)next_cap * (uint64_t)sizeof(KERNEL_FUTEX_WAITER);
    KERNEL_FUTEX_WAITER *fresh = (KERNEL_FUTEX_WAITER *)kernel_heap_alloc(table->Heap, bytes, 8ULL);
    if (!fresh) {
        return 0;
    }
    os_mem_zero(fresh, (size_t)bytes);
    if (table->Waiters) {
        os_mem_copy(fresh, table->Waiters, (size_t)table->Capacity * sizeof(KERNEL_FUTEX_WAITER));
        (void)kernel_heap_free(table->Heap, table->Waiters);
    }
    table->Waiters = fresh;
    table->Capacity = next_cap;
    return 1;
}

// ====== kernel_futex_init ======

int kernel_futex_init(KERNEL_FUTEX_TABLE *table, KERNEL_HEAP *heap) {
    if (!table
        || !heap
    ) {
        return 0;
    }
    os_mem_zero(table, sizeof(*table));
    if (!kernel_lock_initialize(&table->Gate, KERNEL_FUTEX_LOCK_RANK)) {
        return 0;
    }
    table->Heap = heap;
    table->Ready = 1U;
    return 1;
}

// ====== kernel_futex_destroy ======

void kernel_futex_destroy(KERNEL_FUTEX_TABLE *table) {
    if (!table
        || !table->Ready
    ) {
        return;
    }
    if (table->Waiters
        && table->Heap
    ) {
        (void)kernel_heap_free(table->Heap, table->Waiters);
    }
    os_mem_zero(table, sizeof(*table));
}

// ====== kernel_futex_wait_enqueue ======

int kernel_futex_wait_enqueue(
    KERNEL_FUTEX_TABLE *table,
    uint64_t pid,
    uint64_t space_id,
    uint64_t uaddr,
    uint64_t deadline_ms
) {
    if (!table
        || !table->Ready
        || pid == 0ULL
        || space_id == 0ULL
        || (uaddr & 3ULL) != 0ULL
    ) {
        return 0;
    }
    FUTEX_ACCESS access;
    if (!futex_enter_private(table, &access)) {
        return 0;
    }

    uint32_t free_idx = UINT32_MAX;
    for (uint32_t i = 0U; i < table->Capacity; ++i) {
        if (table->Waiters[i].Active
            && table->Waiters[i].Pid == pid
        ) {
            table->Waiters[i].SpaceId = space_id;
            table->Waiters[i].UAddr = uaddr;
            table->Waiters[i].DeadlineMs = deadline_ms;
            table->Waiters[i].Woken = 0U;
            futex_leave_private(&access);
            return 1;
        }
        if (!table->Waiters[i].Active
            && free_idx == UINT32_MAX
        ) {
            free_idx = i;
        }
    }

    if (free_idx == UINT32_MAX) {
        uint32_t old_cap = table->Capacity;
        if (!futex_grow_private(table)) {
            futex_leave_private(&access);
            return 0;
        }
        free_idx = old_cap;
    }

    table->Waiters[free_idx] = (KERNEL_FUTEX_WAITER){
        .Pid        = pid,
        .SpaceId    = space_id,
        .UAddr      = uaddr,
        .DeadlineMs = deadline_ms,
        .Active     = 1U,
        .Woken      = 0U,
    };
    ++table->ActiveCount;
    futex_leave_private(&access);
    return 1;
}

// ====== kernel_futex_wake ======

uint32_t kernel_futex_wake(
    KERNEL_FUTEX_TABLE *table,
    uint64_t space_id,
    uint64_t uaddr,
    uint32_t max_wake
) {
    if (!table
        || !table->Ready
        || space_id == 0ULL
        || (uaddr & 3ULL) != 0ULL
        || max_wake == 0U
    ) {
        return 0U;
    }
    FUTEX_ACCESS access;
    if (!futex_enter_private(table, &access)) {
        return 0U;
    }

    uint32_t woken = 0U;
    for (uint32_t i = 0U; i < table->Capacity && woken < max_wake; ++i) {
        KERNEL_FUTEX_WAITER *w = &table->Waiters[i];
        if (w->Active
            && !w->Woken
            && w->SpaceId == space_id
            && w->UAddr == uaddr
        ) {
            w->Woken = 1U;
            ++woken;
        }
    }

    futex_leave_private(&access);
    return woken;
}

// ====== kernel_futex_poll_ready ======

int kernel_futex_poll_ready(
    KERNEL_FUTEX_TABLE *table,
    uint64_t pid,
    uint64_t now_ms,
    int *timed_out_out
) {
    if (timed_out_out) {
        *timed_out_out = 0;
    }
    if (!table
        || !table->Ready
        || pid == 0ULL
    ) {
        return 1;
    }
    FUTEX_ACCESS access;
    if (!futex_enter_private(table, &access)) {
        return 0;
    }

    int ready = 1;
    for (uint32_t i = 0U; i < table->Capacity; ++i) {
        KERNEL_FUTEX_WAITER *w = &table->Waiters[i];
        if (w->Active
            && w->Pid == pid
        ) {
            int expired = (w->DeadlineMs != 0ULL && now_ms >= w->DeadlineMs);
            if (w->Woken
                || expired
            ) {
                if (timed_out_out
                    && !w->Woken
                    && expired
                ) {
                    *timed_out_out = 1;
                }
                w->Active = 0U;
                w->Woken = 0U;
                if (table->ActiveCount > 0U) {
                    --table->ActiveCount;
                }
                ready = 1;
            } else {
                ready = 0;
            }
            break;
        }
    }

    futex_leave_private(&access);
    return ready;
}

// ====== kernel_futex_cancel_pid ======

void kernel_futex_cancel_pid(KERNEL_FUTEX_TABLE *table, uint64_t pid) {
    if (!table
        || !table->Ready
        || pid == 0ULL
    ) {
        return;
    }
    FUTEX_ACCESS access;
    if (!futex_enter_private(table, &access)) {
        return;
    }

    for (uint32_t i = 0U; i < table->Capacity; ++i) {
        if (table->Waiters[i].Active
            && table->Waiters[i].Pid == pid
        ) {
            table->Waiters[i].Active = 0U;
            table->Waiters[i].Woken = 0U;
            if (table->ActiveCount > 0U) {
                --table->ActiveCount;
            }
        }
    }

    futex_leave_private(&access);
}
