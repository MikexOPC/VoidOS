#include "pipe.h"
#include "kernel/sync/internal.h"
#include "lib/memory/copy.h"

typedef struct {
    KERNEL_LOCK_CONTEXT *Context;
    KERNEL_LOCK_GUARD    Guard;
    uint64_t             SavedIf;
} PIPE_ACCESS;

// ====== pipe_enter_private ======

static int pipe_enter_private(KERNEL_PIPE_TABLE *table, PIPE_ACCESS *access) {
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

// ====== pipe_leave_private ======

static void pipe_leave_private(PIPE_ACCESS *access) {
    if (!access
        || !access->Context
    ) {
        return;
    }
    (void)kernel_lock_release(access->Context, &access->Guard);
    ks_irq_restore(access->SavedIf);
    access->Context = NULL;
}

// ====== pipe_grow_locked_private ======

static int pipe_grow_locked_private(KERNEL_PIPE_TABLE *table) {
    if (table->Capacity >= KERNEL_PIPE_MAX_SLOTS) {
        return 0;
    }
    uint32_t next_cap = table->Capacity ? (table->Capacity * 2U) : KERNEL_PIPE_INIT_CAPACITY;
    if (next_cap > KERNEL_PIPE_MAX_SLOTS) {
        next_cap = KERNEL_PIPE_MAX_SLOTS;
    }
    KERNEL_PIPE_SLOT *next = (KERNEL_PIPE_SLOT *)kernel_heap_alloc(
        table->Heap,
        (size_t)next_cap * sizeof(KERNEL_PIPE_SLOT),
        16U
    );
    if (!next) {
        return 0;
    }
    os_mem_zero(next, (size_t)next_cap * sizeof(KERNEL_PIPE_SLOT));
    if (table->Slots && table->Capacity > 0U) {
        os_mem_copy(next, table->Slots, (size_t)table->Capacity * sizeof(KERNEL_PIPE_SLOT));
        (void)kernel_heap_free(table->Heap, table->Slots);
    }
    table->Slots = next;
    table->Capacity = next_cap;
    return 1;
}

// ====== pipe_decode_fd_private ======

static int pipe_decode_fd_private(
    const KERNEL_PIPE_TABLE *table,
    uint32_t fd,
    uint32_t *index_out,
    uint32_t *is_write_out
) {
    if (fd < KERNEL_PIPE_FD_BASE) {
        return 0;
    }
    uint32_t offset = fd - KERNEL_PIPE_FD_BASE;
    uint32_t index = offset >> 1;
    if (index >= table->Capacity) {
        return 0;
    }
    *index_out = index;
    *is_write_out = offset & 1U;
    return 1;
}

// ====== pipe_release_slot_locked_private ======

static void pipe_release_slot_locked_private(KERNEL_PIPE_TABLE *table, KERNEL_PIPE_SLOT *slot) {
    if (slot->Buffer) {
        (void)kernel_heap_free(table->Heap, slot->Buffer);
    }
    os_mem_zero(slot, sizeof(*slot));
    if (table->ActiveCount > 0U) {
        --table->ActiveCount;
    }
}

// ====== kernel_pipe_init ======

int kernel_pipe_init(KERNEL_PIPE_TABLE *table, KERNEL_HEAP *heap) {
    if (!table
        || !heap
    ) {
        return 0;
    }
    os_mem_zero(table, sizeof(*table));
    if (!kernel_lock_initialize(&table->Gate, KERNEL_PIPE_LOCK_RANK)) {
        return 0;
    }
    table->Heap = heap;
    table->Ready = 1U;
    return 1;
}

// ====== kernel_pipe_destroy ======

void kernel_pipe_destroy(KERNEL_PIPE_TABLE *table) {
    if (!table
        || !table->Ready
    ) {
        return;
    }
    if (table->Slots) {
        for (uint32_t i = 0U; i < table->Capacity; ++i) {
            if (table->Slots[i].InUse && table->Slots[i].Buffer) {
                (void)kernel_heap_free(table->Heap, table->Slots[i].Buffer);
            }
        }
        (void)kernel_heap_free(table->Heap, table->Slots);
    }
    os_mem_zero(table, sizeof(*table));
}

// ====== kernel_pipe_is_fd ======

int kernel_pipe_is_fd(uint32_t fd) {
    return fd >= KERNEL_PIPE_FD_BASE
        && fd < (KERNEL_PIPE_FD_BASE + KERNEL_PIPE_MAX_SLOTS * 2U);
}

// ====== kernel_pipe_create ======

int kernel_pipe_create(
    KERNEL_PIPE_TABLE *table,
    uint64_t owner_pid,
    uint32_t *read_fd_out,
    uint32_t *write_fd_out
) {
    if (!table
        || !table->Ready
        || !owner_pid
        || !read_fd_out
        || !write_fd_out
    ) {
        return KERNEL_PIPE_ERR_INVALID;
    }

    PIPE_ACCESS access;
    if (!pipe_enter_private(table, &access)) {
        return KERNEL_PIPE_ERR_INVALID;
    }

    uint32_t slot_idx = table->Capacity;
    for (uint32_t i = 0U; i < table->Capacity; ++i) {
        if (!table->Slots[i].InUse) {
            slot_idx = i;
            break;
        }
    }

    if (slot_idx == table->Capacity) {
        if (!pipe_grow_locked_private(table)) {
            pipe_leave_private(&access);
            return KERNEL_PIPE_ERR_NOMEM;
        }
        for (uint32_t i = 0U; i < table->Capacity; ++i) {
            if (!table->Slots[i].InUse) {
                slot_idx = i;
                break;
            }
        }
    }

    uint8_t *buf = (uint8_t *)kernel_heap_alloc(table->Heap, KERNEL_PIPE_BUF_SIZE, 16U);
    if (!buf) {
        pipe_leave_private(&access);
        return KERNEL_PIPE_ERR_NOMEM;
    }
    os_mem_zero(buf, KERNEL_PIPE_BUF_SIZE);

    KERNEL_PIPE_SLOT *slot = &table->Slots[slot_idx];
    slot->OwnerPid = owner_pid;
    slot->Buffer = buf;
    slot->Head = 0U;
    slot->Tail = 0U;
    slot->Count = 0U;
    slot->InUse = 1U;
    slot->ReadOpen = 1U;
    slot->WriteOpen = 1U;
    ++table->ActiveCount;

    *read_fd_out = KERNEL_PIPE_FD_BASE + (slot_idx * 2U);
    *write_fd_out = KERNEL_PIPE_FD_BASE + (slot_idx * 2U) + 1U;

    pipe_leave_private(&access);
    return KERNEL_PIPE_OK;
}

// ====== kernel_pipe_read ======

int kernel_pipe_read(
    KERNEL_PIPE_TABLE *table,
    uint64_t owner_pid,
    uint32_t fd,
    uint8_t *buf,
    uint32_t len,
    uint32_t *bytes_read_out
) {
    if (!table
        || !table->Ready
        || !owner_pid
        || !bytes_read_out
        || (len > 0U && !buf)
    ) {
        return KERNEL_PIPE_ERR_INVALID;
    }

    PIPE_ACCESS access;
    if (!pipe_enter_private(table, &access)) {
        return KERNEL_PIPE_ERR_INVALID;
    }

    uint32_t idx = 0U;
    uint32_t is_write = 0U;
    if (!pipe_decode_fd_private(table, fd, &idx, &is_write)
        || is_write
    ) {
        pipe_leave_private(&access);
        return KERNEL_PIPE_ERR_INVALID;
    }

    KERNEL_PIPE_SLOT *slot = &table->Slots[idx];
    if (!slot->InUse
        || slot->OwnerPid != owner_pid
        || !slot->ReadOpen
    ) {
        pipe_leave_private(&access);
        return KERNEL_PIPE_ERR_INVALID;
    }

    if (len == 0U) {
        *bytes_read_out = 0U;
        pipe_leave_private(&access);
        return KERNEL_PIPE_OK;
    }

    if (slot->Count == 0U) {
        *bytes_read_out = 0U;
        int rc = slot->WriteOpen ? KERNEL_PIPE_ERR_AGAIN : KERNEL_PIPE_OK;
        pipe_leave_private(&access);
        return rc;
    }

    uint32_t to_read = len < slot->Count ? len : slot->Count;
    uint32_t first = KERNEL_PIPE_BUF_SIZE - slot->Head;
    if (first > to_read) {
        first = to_read;
    }
    os_mem_copy(buf, slot->Buffer + slot->Head, first);
    if (to_read > first) {
        os_mem_copy(buf + first, slot->Buffer, to_read - first);
    }
    slot->Head = (slot->Head + to_read) % KERNEL_PIPE_BUF_SIZE;
    slot->Count -= to_read;
    *bytes_read_out = to_read;

    pipe_leave_private(&access);
    return KERNEL_PIPE_OK;
}

// ====== kernel_pipe_write ======

int kernel_pipe_write(
    KERNEL_PIPE_TABLE *table,
    uint64_t owner_pid,
    uint32_t fd,
    const uint8_t *buf,
    uint32_t len,
    uint32_t *bytes_written_out
) {
    if (!table
        || !table->Ready
        || !owner_pid
        || !bytes_written_out
        || (len > 0U && !buf)
    ) {
        return KERNEL_PIPE_ERR_INVALID;
    }

    PIPE_ACCESS access;
    if (!pipe_enter_private(table, &access)) {
        return KERNEL_PIPE_ERR_INVALID;
    }

    uint32_t idx = 0U;
    uint32_t is_write = 0U;
    if (!pipe_decode_fd_private(table, fd, &idx, &is_write)
        || !is_write
    ) {
        pipe_leave_private(&access);
        return KERNEL_PIPE_ERR_INVALID;
    }

    KERNEL_PIPE_SLOT *slot = &table->Slots[idx];
    if (!slot->InUse
        || slot->OwnerPid != owner_pid
        || !slot->WriteOpen
    ) {
        pipe_leave_private(&access);
        return KERNEL_PIPE_ERR_INVALID;
    }

    if (!slot->ReadOpen) {
        *bytes_written_out = 0U;
        pipe_leave_private(&access);
        return KERNEL_PIPE_ERR_BROKEN;
    }

    if (len == 0U) {
        *bytes_written_out = 0U;
        pipe_leave_private(&access);
        return KERNEL_PIPE_OK;
    }

    uint32_t avail = KERNEL_PIPE_BUF_SIZE - slot->Count;
    if (avail == 0U) {
        *bytes_written_out = 0U;
        pipe_leave_private(&access);
        return KERNEL_PIPE_ERR_AGAIN;
    }

    uint32_t to_write = len < avail ? len : avail;
    uint32_t first = KERNEL_PIPE_BUF_SIZE - slot->Tail;
    if (first > to_write) {
        first = to_write;
    }
    os_mem_copy(slot->Buffer + slot->Tail, buf, first);
    if (to_write > first) {
        os_mem_copy(slot->Buffer, buf + first, to_write - first);
    }
    slot->Tail = (slot->Tail + to_write) % KERNEL_PIPE_BUF_SIZE;
    slot->Count += to_write;
    *bytes_written_out = to_write;
    ks_atomic_store_release(&table->Generation, table->Generation + 1ULL);

    pipe_leave_private(&access);
    return KERNEL_PIPE_OK;
}

// ====== kernel_pipe_close ======

int kernel_pipe_close(
    KERNEL_PIPE_TABLE *table,
    uint64_t owner_pid,
    uint32_t fd
) {
    if (!table
        || !table->Ready
        || !owner_pid
    ) {
        return KERNEL_PIPE_ERR_INVALID;
    }

    PIPE_ACCESS access;
    if (!pipe_enter_private(table, &access)) {
        return KERNEL_PIPE_ERR_INVALID;
    }

    uint32_t idx = 0U;
    uint32_t is_write = 0U;
    if (!pipe_decode_fd_private(table, fd, &idx, &is_write)) {
        pipe_leave_private(&access);
        return KERNEL_PIPE_ERR_INVALID;
    }

    KERNEL_PIPE_SLOT *slot = &table->Slots[idx];
    if (!slot->InUse
        || slot->OwnerPid != owner_pid
    ) {
        pipe_leave_private(&access);
        return KERNEL_PIPE_ERR_INVALID;
    }

    if (is_write) {
        if (!slot->WriteOpen) {
            pipe_leave_private(&access);
            return KERNEL_PIPE_ERR_INVALID;
        }
        slot->WriteOpen = 0U;
    } else {
        if (!slot->ReadOpen) {
            pipe_leave_private(&access);
            return KERNEL_PIPE_ERR_INVALID;
        }
        slot->ReadOpen = 0U;
    }

    if (!slot->ReadOpen && !slot->WriteOpen) {
        pipe_release_slot_locked_private(table, slot);
    }
    ks_atomic_store_release(&table->Generation, table->Generation + 1ULL);

    pipe_leave_private(&access);
    return KERNEL_PIPE_OK;
}

// ====== kernel_pipe_poll ======

int16_t kernel_pipe_poll(
    KERNEL_PIPE_TABLE *table,
    uint64_t owner_pid,
    uint32_t fd,
    int16_t events
) {
    if (!table
        || !table->Ready
        || !owner_pid
    ) {
        return KERNEL_POLLNVAL;
    }

    PIPE_ACCESS access;
    if (!pipe_enter_private(table, &access)) {
        return KERNEL_POLLNVAL;
    }

    uint32_t idx = 0U;
    uint32_t is_write = 0U;
    if (!pipe_decode_fd_private(table, fd, &idx, &is_write)) {
        pipe_leave_private(&access);
        return KERNEL_POLLNVAL;
    }

    KERNEL_PIPE_SLOT *slot = &table->Slots[idx];
    if (!slot->InUse
        || slot->OwnerPid != owner_pid
    ) {
        pipe_leave_private(&access);
        return KERNEL_POLLNVAL;
    }

    int16_t revents = 0;
    if (is_write) {
        if (!slot->WriteOpen) {
            revents = KERNEL_POLLNVAL;
        } else if (!slot->ReadOpen) {
            revents |= KERNEL_POLLERR;
        } else if ((events & KERNEL_POLLOUT) != 0
            && slot->Count < KERNEL_PIPE_BUF_SIZE
        ) {
            revents |= KERNEL_POLLOUT;
        }
    } else {
        if (!slot->ReadOpen) {
            revents = KERNEL_POLLNVAL;
        } else {
            if ((events & KERNEL_POLLIN) != 0
                && slot->Count > 0U
            ) {
                revents |= KERNEL_POLLIN;
            }
            if (!slot->WriteOpen) {
                revents |= KERNEL_POLLHUP;
            }
        }
    }

    pipe_leave_private(&access);
    return revents;
}

// ====== kernel_pipe_close_owned ======

void kernel_pipe_close_owned(KERNEL_PIPE_TABLE *table, uint64_t owner_pid) {
    if (!table
        || !table->Ready
        || !owner_pid
    ) {
        return;
    }

    PIPE_ACCESS access;
    if (!pipe_enter_private(table, &access)) {
        return;
    }

    for (uint32_t i = 0U; i < table->Capacity; ++i) {
        if (table->Slots[i].InUse
            && table->Slots[i].OwnerPid == owner_pid
        ) {
            pipe_release_slot_locked_private(table, &table->Slots[i]);
        }
    }

    pipe_leave_private(&access);
}

// ====== kernel_pipe_generation ======

uint64_t kernel_pipe_generation(const KERNEL_PIPE_TABLE *table) {
    if (!table
        || !table->Ready
    ) {
        return 0ULL;
    }
    return ks_atomic_load_acquire(&table->Generation);
}
