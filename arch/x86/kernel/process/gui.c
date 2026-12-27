#include "gui_internal.h"
#include <intrin.h>
#include "kernel/console/video/pointer/shape.h"
#include "arch/x86/mm/heap/binding.h"
#include "kernel/security/random.h"

// User SHM virtual window: PD[128..511] = [0x10000000, 0x40000000) (768 MiB, 2 MiB-aligned slots).
#define X86_GUI_PD_START       128U
#define X86_GUI_PD_END         512U
#define X86_GUI_PD_BYTE_OFFSET (1024ULL * 8ULL)

typedef struct {
    uint64_t               ShmId;
    KERNEL_PHYSICAL_LEASE  Lease;
    uint32_t               Active;
    uint32_t               Reserved;
} X86_GUI_SHM_LEASE;

typedef struct {
    uint64_t               Pid;
    uint64_t               ShmId;
    KERNEL_PHYSICAL_LEASE  PtLease;
    uint32_t               PdIndex;
    uint32_t               PdCount;
    uint32_t               Active;
    uint32_t               Reserved;
} X86_GUI_PT_LEASE;

KERNEL_GUI x86_gui_state;
KERNEL_DISPLAY x86_gui_display;
static KERNEL_HOLDING x86_gui_holding;
static uint64_t x86_gui_held_pages;
static volatile long x86_gui_holdings_lock;
static X86_GUI_SHM_LEASE *x86_gui_shm_leases;
static uint32_t x86_gui_shm_lease_cap;
static X86_GUI_PT_LEASE *x86_gui_pt_leases;
static uint32_t x86_gui_pt_lease_cap;
uint32_t x86_gui_ready;
const KERNEL_CLOCK *x86_gui_clock;
KERNEL_CLOCK x86_gui_tsc_clock;
KERNEL_STOPWATCH x86_gui_uptime;
static uint64_t x86_gui_uptime_base_ms;
uint64_t x86_gui_uptime_ms;
uint64_t x86_gui_clock_failed;
uint64_t x86_gui_rtc_cached;
uint64_t x86_gui_rtc_last_sec = ~0ULL;
uint64_t x86_gui_rtc_base_epoch;
uint64_t x86_gui_rtc_base_uptime_sec;
uint32_t x86_gui_rtc_base_valid;
static KERNEL_PHYSICAL_LEASE x86_gui_kmap_tables;
uint32_t x86_gui_kmap_pages;
uint32_t x86_gui_kmap_active;
uint64_t x86_gui_present_calls;
uint64_t x86_gui_present_ticks_total;
uint32_t x86_gui_present_ticks_max;
X86_GUI_CURSOR_STATE x86_gui_cursor;

typedef struct {
    uint32_t  X;
    uint32_t  Y;
    uint32_t  W;
    uint32_t  H;
    uint32_t  Saved[18U * 18U];
    uint32_t  Composed[18U * 18U];
} X86_GUI_CURSOR_FRAME;

static X86_GUI_SHM_LEASE *find_shm_lease_private(uint64_t shm_id);

// ====== gui_cursor_init_sprite_private ======

static void gui_cursor_init_sprite_private(void)
{
    for (uint32_t row = 0; row < 18U; ++row) {
        uint8_t start = 18U;
        uint8_t end = 0U;
        for (uint32_t col = 0; col < 18U; ++col) {
            uint32_t sample = kernel_pointer_sample(col, row);
            x86_gui_cursor.Sprite[row * 18U + col] = sample;
            if (sample) {
                if (start == 18U)
                    start = (uint8_t)col;
                end = (uint8_t)(col + 1U);
            }
        }
        x86_gui_cursor.RowStart[row] = start;
        x86_gui_cursor.RowEnd[row] = end;
    }
}

// ====== x86_gui_cursor_restore_private ======

void x86_gui_cursor_restore_private(volatile uint32_t *fb_pixels, uint32_t fb_stride)
{
    if (!x86_gui_cursor.Drawn)
        return;
    uint32_t x0 = (uint32_t)x86_gui_cursor.X;
    uint32_t y0 = (uint32_t)x86_gui_cursor.Y;
    uint32_t w = x86_gui_cursor.W;
    for (uint32_t row = 0; row < x86_gui_cursor.H; ++row) {
        uint32_t start = x86_gui_cursor.RowStart[row];
        uint32_t end = x86_gui_cursor.RowEnd[row];
        if (start >= end || start >= w)
            continue;
        if (end > w)
            end = w;
        volatile uint32_t *dst32 = fb_pixels + (size_t)(y0 + row) * (size_t)fb_stride + (size_t)(x0 + start);
        const uint32_t *src32 = &x86_gui_cursor.Saved[row * 18U + start];
        uint32_t count = end - start;
        uint32_t p = 0;
        if ((((uintptr_t)dst32) & 7U) != 0U && p < count) {
            dst32[0] = src32[0];
            ++p;
        }
        volatile uint64_t *dst64 = (volatile uint64_t *)(dst32 + p);
        uint32_t pairs = (count - p) >> 1;
        for (uint32_t q = 0; q < pairs; ++q) {
            uint64_t packed = (uint64_t)src32[p + q * 2U] | ((uint64_t)src32[p + q * 2U + 1U] << 32);
            dst64[q] = packed;
        }
        p += pairs * 2U;
        if (p < count)
            dst32[p] = src32[p];
    }
    x86_gui_cursor.Drawn = 0U;
}

// ====== gui_cursor_prepare_private ======

static int gui_cursor_prepare_private(volatile uint32_t *fb_pixels, int32_t target_x, int32_t target_y,
    uint32_t fb_w, uint32_t fb_h, uint32_t fb_stride,
    X86_GUI_CURSOR_FRAME *frame)
{
    if (!fb_pixels || !fb_w || !fb_h || !frame)
        return 0;
    if (target_x < 0) target_x = 0;
    if (target_y < 0) target_y = 0;
    if ((uint32_t)target_x >= fb_w) target_x = (int32_t)(fb_w - 1U);
    if ((uint32_t)target_y >= fb_h) target_y = (int32_t)(fb_h - 1U);
    uint32_t x0 = (uint32_t)target_x;
    uint32_t y0 = (uint32_t)target_y;
    uint32_t cw = fb_w - x0;
    uint32_t ch = fb_h - y0;
    if (cw > 18U) cw = 18U;
    if (ch > 18U) ch = 18U;

    int old_drawn = (int)x86_gui_cursor.Drawn;
    int32_t ox0 = x86_gui_cursor.X;
    int32_t oy0 = x86_gui_cursor.Y;
    int32_t ow = (int32_t)x86_gui_cursor.W;
    int32_t oh = (int32_t)x86_gui_cursor.H;

    // Sample background without erasing the old cursor first: reuse cached Saved pixels
    // wherever the new sprite overlaps the old sprite, and read presented VRAM only outside it.
    for (uint32_t row = 0; row < ch; ++row) {
        uint32_t start = x86_gui_cursor.RowStart[row];
        uint32_t end = x86_gui_cursor.RowEnd[row];
        if (start >= end || start >= cw)
            continue;
        if (end > cw)
            end = cw;
        int32_t py = (int32_t)(y0 + row);
        size_t fb_row = (size_t)py * (size_t)fb_stride;
        for (uint32_t col = start; col < end; ++col) {
            int32_t px = (int32_t)(x0 + col);
            uint32_t bg;
            if (old_drawn &&
                px >= ox0 && px < ox0 + ow &&
                py >= oy0 && py < oy0 + oh
            ) {
                uint32_t orow = (uint32_t)(py - oy0);
                uint32_t ocol = (uint32_t)(px - ox0);
                if (ocol >= x86_gui_cursor.RowStart[orow] &&
                    ocol < x86_gui_cursor.RowEnd[orow]
                ) {
                    bg = x86_gui_cursor.Saved[orow * 18U + ocol];
                }
                else {
                    bg = fb_pixels[fb_row + (size_t)px];
                }
            }
            else {
                bg = fb_pixels[fb_row + (size_t)px];
            }
            frame->Saved[row * 18U + col] = bg;
        }
    }

    for (uint32_t row = 0; row < ch; ++row) {
        uint32_t start = x86_gui_cursor.RowStart[row];
        uint32_t end = x86_gui_cursor.RowEnd[row];
        if (start >= end || start >= cw)
            continue;
        if (end > cw)
            end = cw;
        uint32_t span = end - start;
        const uint32_t *sav = &frame->Saved[row * 18U + start];
        uint32_t *comp = &frame->Composed[row * 18U + start];
        for (uint32_t i = 0; i < span; ++i) {
            uint32_t sample = x86_gui_cursor.Sprite[row * 18U + start + i];
            comp[i] = sample
                ? (kernel_pointer_blend(sample, sav[i] & 0x00FFFFFFU) | 0xFF000000U)
                : sav[i];
        }
    }
    frame->X = x0;
    frame->Y = y0;
    frame->W = cw;
    frame->H = ch;
    return 1;
}

// ====== gui_cursor_restore_outside_private ======

static void gui_cursor_restore_outside_private(
    volatile uint32_t *fb_pixels,
    uint32_t fb_stride,
    const X86_GUI_CURSOR_FRAME *next
)
{
    if (!x86_gui_cursor.Drawn)
        return;
    int32_t ox0 = x86_gui_cursor.X;
    int32_t oy0 = x86_gui_cursor.Y;
    uint32_t ow = x86_gui_cursor.W;
    uint32_t oh = x86_gui_cursor.H;
    int32_t nx0 = (int32_t)next->X;
    int32_t ny0 = (int32_t)next->Y;
    int32_t nx1 = nx0 + (int32_t)next->W;
    int32_t ny1 = ny0 + (int32_t)next->H;
    for (uint32_t row = 0; row < oh; ++row) {
        uint32_t start = x86_gui_cursor.RowStart[row];
        uint32_t end = x86_gui_cursor.RowEnd[row];
        if (start >= end || start >= ow)
            continue;
        if (end > ow)
            end = ow;
        int32_t py = oy0 + (int32_t)row;
        size_t fb_row = (size_t)py * (size_t)fb_stride;
        for (uint32_t col = start; col < end; ++col) {
            int32_t px = ox0 + (int32_t)col;
            if (px >= nx0 && px < nx1 && py >= ny0 && py < ny1) {
                uint32_t nrow = (uint32_t)(py - ny0);
                uint32_t ncol = (uint32_t)(px - nx0);
                if (ncol >= x86_gui_cursor.RowStart[nrow] &&
                    ncol < x86_gui_cursor.RowEnd[nrow]
                )
                    continue;
            }
            fb_pixels[fb_row + (size_t)px] = x86_gui_cursor.Saved[row * 18U + col];
        }
    }
    x86_gui_cursor.Drawn = 0U;
}

// ====== gui_cursor_commit_private ======

static void gui_cursor_commit_private(volatile uint32_t *fb_pixels, uint32_t fb_stride,
    const X86_GUI_CURSOR_FRAME *frame)
{
    uint32_t x0 = frame->X;
    uint32_t y0 = frame->Y;
    uint32_t cw = frame->W;
    uint32_t ch = frame->H;
    // Draw the new cursor before erasing stale pixels of the old one so the cursor never vanishes.
    for (uint32_t row = 0; row < ch; ++row) {
        uint32_t start = x86_gui_cursor.RowStart[row];
        uint32_t end = x86_gui_cursor.RowEnd[row];
        if (start >= end || start >= cw)
            continue;
        if (end > cw)
            end = cw;
        uint32_t count = end - start;
        volatile uint32_t *dst32 = fb_pixels + (size_t)(y0 + row) * (size_t)fb_stride + (size_t)(x0 + start);
        const uint32_t *src32 = &frame->Composed[row * 18U + start];
        uint32_t p = 0;
        if ((((uintptr_t)dst32) & 7U) != 0U && p < count) {
            dst32[0] = src32[0];
            ++p;
        }
        volatile uint64_t *dst64 = (volatile uint64_t *)(dst32 + p);
        uint32_t pairs = (count - p) >> 1;
        for (uint32_t q = 0; q < pairs; ++q) {
            uint64_t packed = (uint64_t)src32[p + q * 2U] | ((uint64_t)src32[p + q * 2U + 1U] << 32);
            dst64[q] = packed;
        }
        p += pairs * 2U;
        if (p < count)
            dst32[p] = src32[p];
    }
    gui_cursor_restore_outside_private(fb_pixels, fb_stride, frame);
    for (uint32_t row = 0; row < ch; ++row) {
        uint32_t start = x86_gui_cursor.RowStart[row];
        uint32_t end = x86_gui_cursor.RowEnd[row];
        if (start >= end || start >= cw)
            continue;
        if (end > cw)
            end = cw;
        uint32_t count = end - start;
        const uint32_t *sav_src = &frame->Saved[row * 18U + start];
        uint32_t *sav_dst = &x86_gui_cursor.Saved[row * 18U + start];
        for (uint32_t i = 0; i < count; ++i)
            sav_dst[i] = sav_src[i];
    }
    x86_gui_cursor.X = (int32_t)x0;
    x86_gui_cursor.Y = (int32_t)y0;
    x86_gui_cursor.W = cw;
    x86_gui_cursor.H = ch;
    x86_gui_cursor.Drawn = 1U;
}

// ====== x86_gui_cursor_position ======

void x86_gui_cursor_position(int32_t x, int32_t y)
{
    if (!x86_gui_ready)
        return;
    BOOT_U64 fb_base = 0;
    BOOT_U32 fb_w = 0, fb_h = 0, fb_stride = 0, fb_fmt = 0;
    if (!x86_fb_kernel_surface_info(&fb_base, &fb_w, &fb_h, &fb_stride, &fb_fmt) || !fb_base)
        return;
    volatile uint32_t *fb_pixels = (volatile uint32_t *)(uintptr_t)fb_base;
    uint64_t saved_if = ks_irq_save();
    if (!x86_gui_cursor.Active) {
        ks_irq_restore(saved_if);
        return;
    }
    x86_gui_cursor.RequestedX = x;
    x86_gui_cursor.RequestedY = y;
    if (x86_gui_display.Ops && x86_gui_display.Ops->Cursor) {
        if (!x86_gui_cursor.SurfaceReady ||
            (x86_gui_cursor.Drawn && x == x86_gui_cursor.X && y == x86_gui_cursor.Y)) {
            ks_irq_restore(saved_if);
            return;
        }
        uint32_t cx = x < 0 ? 0U : (uint32_t)x;
        uint32_t cy = y < 0 ? 0U : (uint32_t)y;
        if (x86_gui_display.Ops->Cursor(x86_gui_display.Self, cx, cy, 1U)) {
            x86_gui_cursor.X = x;
            x86_gui_cursor.Y = y;
            x86_gui_cursor.Drawn = 1U;
            ++x86_gui_cursor.Moves;
            ks_irq_restore(saved_if);
            return;
        }
    }
    if (x86_gui_cursor.Presenting || !x86_gui_cursor.SurfaceReady ||
        (x86_gui_cursor.Drawn && x == x86_gui_cursor.X && y == x86_gui_cursor.Y)) {
        ks_irq_restore(saved_if);
        return;
    }
    X86_GUI_CURSOR_FRAME frame;
    uint32_t t0 = 0, t1 = 0;
    int timed = x86_gui_clock && kernel_clock_now(x86_gui_clock, &t0);
    if (!gui_cursor_prepare_private(fb_pixels, x, y, fb_w, fb_h, fb_stride, &frame)) {
        ks_irq_restore(saved_if);
        return;
    }
    gui_cursor_commit_private(fb_pixels, fb_stride, &frame);
    if (timed && kernel_clock_now(x86_gui_clock, &t1)) {
        uint32_t delta = kernel_clock_delta(x86_gui_clock, t0, t1);
        x86_gui_cursor.IrqOffTicksTotal += delta;
        if (delta > x86_gui_cursor.IrqOffTicksMax)
            x86_gui_cursor.IrqOffTicksMax = delta;
    }
    ++x86_gui_cursor.Moves;
    ks_irq_restore(saved_if);
}

// ====== x86_gui_clock_tick ======

void x86_gui_clock_tick(void)
{
    if (x86_tsc_ready()) {
        ks_atomic_store_release(&x86_gui_uptime_ms, x86_tsc_uptime_ms());
        return;
    }
    if (!x86_gui_clock)
        return;
    if (!kernel_stopwatch_sample(x86_gui_clock, &x86_gui_uptime) ||
        x86_gui_uptime.Lost
    ) {
        // 24-bit ACPI PM timer wrapped while idle/paused: re-anchor monotonically instead of poisoning display_info.
        x86_gui_uptime_base_ms = ks_atomic_load_acquire(&x86_gui_uptime_ms);
        if (!kernel_stopwatch_start(x86_gui_clock, &x86_gui_uptime)) {
            ks_atomic_store_release(&x86_gui_clock_failed, 1);
        }
        return;
    }
    uint64_t ticks = x86_gui_uptime.Total;
    uint64_t hz = x86_gui_clock->Hz;
    uint64_t milliseconds = x86_gui_uptime_base_ms + ticks / hz * 1000ULL + ticks % hz * 1000ULL / hz;
    ks_atomic_store_release(&x86_gui_uptime_ms, milliseconds);
}

// ====== x86_gui_uptime_now_ms ======

uint64_t x86_gui_uptime_now_ms(void)
{
    if (x86_tsc_ready())
        return x86_tsc_uptime_ms();
    return ks_atomic_load_acquire(&x86_gui_uptime_ms);
}

// ====== x86_gui_wait_ready ======

int x86_gui_wait_ready(uint64_t pid)
{
    if (!x86_gui_ready || !pid)
        return 0;
    (void)x86_xhci_poll();
    return kernel_gui_has_input(&x86_gui_state, pid);
}


// ====== x86_gui_update_holdings_private ======

int x86_gui_update_holdings_private(int64_t delta_pages)
{
    uint64_t h_if = ks_irq_save();
    while (_InterlockedCompareExchange(&x86_gui_holdings_lock, 1L, 0L) != 0L)
        _mm_pause();
    int ok = 0;
    if (!(delta_pages < 0 && (uint64_t)(-delta_pages) > x86_gui_held_pages)) {
        uint64_t next = delta_pages >= 0
            ? (x86_gui_held_pages + (uint64_t)delta_pages)
            : (x86_gui_held_pages - (uint64_t)(-delta_pages));
        if (kernel_holdings_update(&x86_gui_holding, next)) {
            x86_gui_held_pages = next;
            ok = 1;
        }
    }
    _InterlockedExchange(&x86_gui_holdings_lock, 0L);
    ks_irq_restore(h_if);
    return ok;
}

// ====== x86_gui_store_shm_lease_private ======

int x86_gui_store_shm_lease_private(uint64_t shm_id, const KERNEL_PHYSICAL_LEASE *lease)
{
    KERNEL_HEAP *heap = kernel_heap();
    if (!heap || !shm_id || !lease)
        return 0;
    for (uint32_t idx = 0; idx < x86_gui_shm_lease_cap; ++idx) {
        if (!x86_gui_shm_leases[idx].Active) {
            x86_gui_shm_leases[idx].ShmId = shm_id;
            x86_gui_shm_leases[idx].Lease = *lease;
            x86_gui_shm_leases[idx].Active = 1;
            return 1;
        }
    }
    if (x86_gui_shm_lease_cap >= KERNEL_GUI_SHM_MAX_OBJECTS)
        return 0;
    uint32_t next_cap = x86_gui_shm_lease_cap ? x86_gui_shm_lease_cap * 2U : KERNEL_GUI_SHM_INIT_OBJECTS;
    if (next_cap > KERNEL_GUI_SHM_MAX_OBJECTS)
        next_cap = KERNEL_GUI_SHM_MAX_OBJECTS;
    X86_GUI_SHM_LEASE *grown = kernel_heap_alloc(heap, (size_t)next_cap * sizeof(*grown), 16);
    if (!grown)
        return 0;
    for (uint32_t idx = 0; idx < next_cap; ++idx) {
        grown[idx].Active = 0;
        grown[idx].ShmId = 0;
    }
    if (x86_gui_shm_leases) {
        for (uint32_t idx = 0; idx < x86_gui_shm_lease_cap; ++idx)
            grown[idx] = x86_gui_shm_leases[idx];
        (void)kernel_heap_free(heap, x86_gui_shm_leases);
    }
    uint32_t slot = x86_gui_shm_lease_cap;
    x86_gui_shm_leases = grown;
    x86_gui_shm_lease_cap = next_cap;
    x86_gui_shm_leases[slot].ShmId = shm_id;
    x86_gui_shm_leases[slot].Lease = *lease;
    x86_gui_shm_leases[slot].Active = 1;
    return 1;
}

// ====== find_shm_lease_private ======

static X86_GUI_SHM_LEASE *find_shm_lease_private(uint64_t shm_id)
{
    for (uint32_t idx = 0; idx < x86_gui_shm_lease_cap; ++idx) {
        if (x86_gui_shm_leases[idx].Active && x86_gui_shm_leases[idx].ShmId == shm_id)
            return &x86_gui_shm_leases[idx];
    }
    return NULL;
}

// ====== x86_gui_free_shm_backing_private ======

void x86_gui_free_shm_backing_private(uint64_t shm_id)
{
    X86_GUI_SHM_LEASE *entry = find_shm_lease_private(shm_id);
    if (!entry)
        return;
    KERNEL_PHYSICAL_LEASE lease = entry->Lease;
    uint64_t pages = lease.Pages;
    entry->Active = 0;
    entry->ShmId = 0;
    uint64_t saved_if = ks_irq_save();
    if (!x86_page_window_free_lease(process_rt.Window, &lease))
        process_die("GUI_SHM_FREE_FAILED");
    ks_irq_restore(saved_if);
    if (!x86_gui_update_holdings_private(-(int64_t)pages))
        process_die("GUI_HOLDING_UNDERFLOW");
}

// ====== store_pt_lease_private ======

static int store_pt_lease_private(uint64_t pid, uint64_t shm_id,
    const KERNEL_PHYSICAL_LEASE *pt_lease, uint32_t pd_index, uint32_t pd_count)
{
    KERNEL_HEAP *heap = kernel_heap();
    if (!heap || !pid || !shm_id || !pt_lease)
        return 0;
    for (uint32_t idx = 0; idx < x86_gui_pt_lease_cap; ++idx) {
        if (!x86_gui_pt_leases[idx].Active) {
            x86_gui_pt_leases[idx].Pid = pid;
            x86_gui_pt_leases[idx].ShmId = shm_id;
            x86_gui_pt_leases[idx].PtLease = *pt_lease;
            x86_gui_pt_leases[idx].PdIndex = pd_index;
            x86_gui_pt_leases[idx].PdCount = pd_count;
            x86_gui_pt_leases[idx].Active = 1;
            return 1;
        }
    }
    if (x86_gui_pt_lease_cap >= KERNEL_GUI_SHM_MAX_MAPPINGS)
        return 0;
    uint32_t next_cap = x86_gui_pt_lease_cap ? x86_gui_pt_lease_cap * 2U : KERNEL_GUI_SHM_INIT_MAPPINGS;
    if (next_cap > KERNEL_GUI_SHM_MAX_MAPPINGS)
        next_cap = KERNEL_GUI_SHM_MAX_MAPPINGS;
    X86_GUI_PT_LEASE *grown = kernel_heap_alloc(heap, (size_t)next_cap * sizeof(*grown), 16);
    if (!grown)
        return 0;
    for (uint32_t idx = 0; idx < next_cap; ++idx)
        grown[idx].Active = 0;
    if (x86_gui_pt_leases) {
        for (uint32_t idx = 0; idx < x86_gui_pt_lease_cap; ++idx)
            grown[idx] = x86_gui_pt_leases[idx];
        (void)kernel_heap_free(heap, x86_gui_pt_leases);
    }
    uint32_t slot = x86_gui_pt_lease_cap;
    x86_gui_pt_leases = grown;
    x86_gui_pt_lease_cap = next_cap;
    x86_gui_pt_leases[slot].Pid = pid;
    x86_gui_pt_leases[slot].ShmId = shm_id;
    x86_gui_pt_leases[slot].PtLease = *pt_lease;
    x86_gui_pt_leases[slot].PdIndex = pd_index;
    x86_gui_pt_leases[slot].PdCount = pd_count;
    x86_gui_pt_leases[slot].Active = 1;
    return 1;
}

// ====== x86_gui_map_shm_into_slot_private ======

int x86_gui_map_shm_into_slot_private(uint64_t pid, X86_PROCESS_SLOT *slot,
    uint64_t shm_id, uint32_t pages, uint64_t phys_base, int writable, uint64_t *user_virt_out)
{
    if (!slot || !pages || !phys_base || !user_virt_out)
        return 0;
    if (kernel_gui_shm_find_mapping(&x86_gui_state, pid, shm_id, NULL, NULL, NULL))
        return 0;
    uint32_t pd_count = (pages + 511U) / 512U;
    uint32_t shm_slots = X86_GUI_PD_END - X86_GUI_PD_START;
    uint64_t rnd = 0ULL;
    (void)kernel_random_u64(&rnd);
    uint32_t start_idx = (uint32_t)(rnd % (uint64_t)shm_slots);

    uint64_t saved_if = ks_irq_save();
    BOOT_U64 pd_entries[X86_GUI_PD_END - X86_GUI_PD_START];
    if (!x86_page_window_read_lease(process_rt.Window, &slot->Lease,
        X86_GUI_PD_BYTE_OFFSET + (BOOT_U64)X86_GUI_PD_START * 8ULL,
        pd_entries, sizeof(pd_entries))) {
        ks_irq_restore(saved_if);
        return 0;
    }
    uint32_t found = X86_GUI_PD_END;
    uint32_t run = 0;
    for (uint32_t idx = start_idx; idx < shm_slots; ++idx) {
        if (pd_entries[idx] == 0) {
            if (++run == pd_count) {
                found = X86_GUI_PD_START + idx + 1U - pd_count;
                break;
            }
        } else {
            run = 0;
        }
    }
    if (found == X86_GUI_PD_END && start_idx > 0U) {
        run = 0;
        uint32_t wrap_end = start_idx + pd_count - 1U;
        if (wrap_end > shm_slots)
            wrap_end = shm_slots;
        for (uint32_t idx = 0U; idx < wrap_end; ++idx) {
            if (pd_entries[idx] == 0) {
                if (++run == pd_count) {
                    found = X86_GUI_PD_START + idx + 1U - pd_count;
                    break;
                }
            } else {
                run = 0;
            }
        }
    }
    if (found == X86_GUI_PD_END) {
        ks_irq_restore(saved_if);
        return 0;
    }
    KERNEL_PHYSICAL_LEASE pt_lease = {0};
    if (!x86_page_window_allocate_lease(process_rt.Window, pd_count, &pt_lease)) {
        ks_irq_restore(saved_if);
        return 0;
    }
    if (!x86_gui_update_holdings_private((int64_t)pd_count)) {
        (void)x86_page_window_free_lease(process_rt.Window, &pt_lease);
        ks_irq_restore(saved_if);
        return 0;
    }
    // Intel SDM Vol. 3A (December 2024), section 5.6.1: leaf R/W bit 1 controls user writes.
    BOOT_U64 pte_flags = PTE_PRESENT | PTE_USER | PTE_NX;
    if (writable)
        pte_flags |= PTE_WRITE;
    BOOT_U64 branch_flags = PTE_PRESENT | PTE_WRITE | PTE_USER;
    for (uint32_t pd_off = 0; pd_off < pd_count; ++pd_off) {
        BOOT_U64 pt_buf[512];
        for (uint32_t entry_idx = 0; entry_idx < 512U; ++entry_idx) {
            uint32_t page = pd_off * 512U + entry_idx;
            pt_buf[entry_idx] = (page < pages)
                ? ((phys_base + (BOOT_U64)page * PAGE_BYTES) | pte_flags)
                : 0ULL;
        }
        if (!x86_page_window_write_lease(process_rt.Window, &pt_lease,
            (BOOT_U64)pd_off * PAGE_BYTES, pt_buf, sizeof(pt_buf))) {
            (void)x86_page_window_free_lease(process_rt.Window, &pt_lease);
            (void)x86_gui_update_holdings_private(-(int64_t)pd_count);
            ks_irq_restore(saved_if);
            return 0;
        }
    }
    for (uint32_t idx = 0; idx < pd_count; ++idx) {
        BOOT_U64 pde = (pt_lease.Base + (BOOT_U64)idx * PAGE_BYTES) | branch_flags;
        if (!x86_page_window_write_lease(process_rt.Window, &slot->Lease,
            X86_GUI_PD_BYTE_OFFSET + (BOOT_U64)(found + idx) * 8ULL, &pde, sizeof(pde))) {
            for (uint32_t undo = 0; undo < idx; ++undo) {
                BOOT_U64 zero = 0;
                (void)x86_page_window_write_lease(process_rt.Window, &slot->Lease,
                    X86_GUI_PD_BYTE_OFFSET + (BOOT_U64)(found + undo) * 8ULL, &zero, sizeof(zero));
            }
            (void)x86_page_window_free_lease(process_rt.Window, &pt_lease);
            (void)x86_gui_update_holdings_private(-(int64_t)pd_count);
            ks_irq_restore(saved_if);
            return 0;
        }
    }
    ks_irq_restore(saved_if);
    uint64_t user_virt = (uint64_t)found * (2ULL * 1024ULL * 1024ULL);
    if (!store_pt_lease_private(pid, shm_id, &pt_lease, found, pd_count) ||
        !kernel_gui_shm_map_record(&x86_gui_state, pid, shm_id, user_virt)) {
        for (uint32_t idx = 0; idx < x86_gui_pt_lease_cap; ++idx) {
            if (x86_gui_pt_leases[idx].Active && x86_gui_pt_leases[idx].Pid == pid
                && x86_gui_pt_leases[idx].ShmId == shm_id
            )
                x86_gui_pt_leases[idx].Active = 0;
        }
        saved_if = ks_irq_save();
        for (uint32_t idx = 0; idx < pd_count; ++idx) {
            BOOT_U64 zero = 0;
            (void)x86_page_window_write_lease(process_rt.Window, &slot->Lease,
                X86_GUI_PD_BYTE_OFFSET + (BOOT_U64)(found + idx) * 8ULL, &zero, sizeof(zero));
        }
        (void)x86_page_window_free_lease(process_rt.Window, &pt_lease);
        (void)x86_gui_update_holdings_private(-(int64_t)pd_count);
        ks_irq_restore(saved_if);
        return 0;
    }
    *user_virt_out = user_virt;
    return 1;
}

// ====== x86_gui_unmap_pt_from_slot_private ======

void x86_gui_unmap_pt_from_slot_private(uint64_t pid, X86_PROCESS_SLOT *slot, uint64_t shm_id)
{
    for (uint32_t idx = 0; idx < x86_gui_pt_lease_cap; ++idx) {
        if (!x86_gui_pt_leases[idx].Active ||
            x86_gui_pt_leases[idx].Pid != pid ||
            x86_gui_pt_leases[idx].ShmId != shm_id)
            continue;
        KERNEL_PHYSICAL_LEASE pt_lease = x86_gui_pt_leases[idx].PtLease;
        uint64_t pt_pages = pt_lease.Pages;
        uint32_t pd_index = x86_gui_pt_leases[idx].PdIndex;
        uint32_t pd_count = x86_gui_pt_leases[idx].PdCount;
        x86_gui_pt_leases[idx].Active = 0;
        uint64_t saved_if = ks_irq_save();
        if (slot) {
            for (uint32_t k = 0; k < pd_count; ++k) {
                BOOT_U64 zero = 0;
                (void)x86_page_window_write_lease(process_rt.Window, &slot->Lease,
                    X86_GUI_PD_BYTE_OFFSET + (BOOT_U64)(pd_index + k) * 8ULL, &zero, sizeof(zero));
            }
        }
        if (!x86_page_window_free_lease(process_rt.Window, &pt_lease))
            process_die("GUI_PT_FREE_FAILED");
        ks_irq_restore(saved_if);
        if (!x86_gui_update_holdings_private(-(int64_t)pt_pages))
            process_die("GUI_PT_HOLDING_UNDERFLOW");
        break;
    }
}

// ====== x86_gui_refresh_display_geometry_private ======

int x86_gui_refresh_display_geometry_private(BOOT_U64 *fb_base_out,
    BOOT_U32 *width_out, BOOT_U32 *height_out, BOOT_U32 *stride_out, BOOT_U32 *format_out)
{
    BOOT_U64 base = 0;
    BOOT_U32 w = 0, h = 0, stride = 0, fmt = 0;
    if (!x86_fb_kernel_surface_info(&base, &w, &h, &stride, &fmt))
        return 0;
    (void)kernel_gui_set_display_geometry(&x86_gui_state, w, h, stride, fmt);
    if (fb_base_out) *fb_base_out = base;
    if (width_out) *width_out = w;
    if (height_out) *height_out = h;
    if (stride_out) *stride_out = stride;
    if (format_out) *format_out = fmt;
    return 1;
}

static void init_cmos_rtc_base_private(void);

// ====== x86_gui_init ======

int x86_gui_init(void)
{
    if (x86_gui_ready)
        return 1;
    KERNEL_HEAP *heap = kernel_heap();
    if (!heap || !kernel_gui_init(&x86_gui_state, heap))
        return 0;
    x86_gui_held_pages = 0;
    if (!kernel_holdings_register(&x86_gui_holding, 0)) {
        (void)kernel_gui_destroy(&x86_gui_state);
        return 0;
    }
    kernel_gui_global_set(&x86_gui_state);
    gui_cursor_init_sprite_private();
    init_cmos_rtc_base_private();
    (void)x86_gui_refresh_display_geometry_private(NULL, NULL, NULL, NULL, NULL);
    x86_gui_ready = 1;
    return 1;
}

// ====== x86_gui_bind_display ======

void x86_gui_bind_display(KERNEL_DISPLAY display)
{
    x86_gui_display = display;
    if (x86_gui_ready)
        (void)x86_gui_refresh_display_geometry_private(NULL, NULL, NULL, NULL, NULL);
}

// ====== x86_gui_kmap_backbuffer_private ======

// Intel SDM Vol. 3A §4.5 (4-level paging): supervisor-only (U/S=0), read-only (R/W=0), NX=1 leaf mapping.
int x86_gui_kmap_backbuffer_private(uint64_t phys_base, uint32_t pages)
{
    if (x86_gui_kmap_active || !phys_base || !pages || pages > KERNEL_GUI_SHM_MAX_PAGES)
        return 0;
    volatile BOOT_U64 *root = x86_window_entries(0);
    if (!root || root[X86_LAYOUT_GUI_BACKBUFFER_SLOT] != 0ULL)
        return 0;
    uint32_t pd_count = (pages + 511U) / 512U;
    uint32_t table_pages = 2U + pd_count; // [0]=PDPT, [1]=PD, [2..]=PTs
    KERNEL_PHYSICAL_LEASE tables = {0};
    uint64_t saved_if = ks_irq_save();
    int alloc_ok = x86_page_window_allocate_lease(process_rt.Window, table_pages, &tables);
    ks_irq_restore(saved_if);
    if (!alloc_ok)
        return 0;
    if (!x86_gui_update_holdings_private((int64_t)table_pages)) {
        saved_if = ks_irq_save();
        (void)x86_page_window_free_lease(process_rt.Window, &tables);
        ks_irq_restore(saved_if);
        return 0;
    }

    BOOT_U64 page_buf[512];
    for (uint32_t i = 0; i < 512U; ++i)
        page_buf[i] = 0ULL;
    // PDPT[0] -> PD (supervisor-only, U/S=0)
    page_buf[0] = (tables.Base + PAGE_BYTES) | PTE_PRESENT | PTE_WRITE;
    saved_if = ks_irq_save();
    int ok = x86_page_window_write_lease(process_rt.Window, &tables, 0ULL, page_buf, sizeof(page_buf));
    ks_irq_restore(saved_if);
    if (!ok)
        goto fail;

    // PD[0..pd_count-1] -> PTs (supervisor-only, U/S=0)
    for (uint32_t i = 0; i < 512U; ++i)
        page_buf[i] = (i < pd_count)
            ? ((tables.Base + (BOOT_U64)(2U + i) * PAGE_BYTES) | PTE_PRESENT | PTE_WRITE)
            : 0ULL;
    saved_if = ks_irq_save();
    ok = x86_page_window_write_lease(process_rt.Window, &tables, PAGE_BYTES, page_buf, sizeof(page_buf));
    ks_irq_restore(saved_if);
    if (!ok)
        goto fail;

    // PT leaves: supervisor-only (U/S=0), read-only (R/W=0), non-executable (NX=1), WB cacheable.
    BOOT_U64 leaf_flags = PTE_PRESENT | PTE_NX;
    for (uint32_t pd_off = 0; pd_off < pd_count; ++pd_off) {
        for (uint32_t i = 0; i < 512U; ++i) {
            uint32_t pg = pd_off * 512U + i;
            page_buf[i] = (pg < pages) ? ((phys_base + (BOOT_U64)pg * PAGE_BYTES) | leaf_flags) : 0ULL;
        }
        saved_if = ks_irq_save();
        ok = x86_page_window_write_lease(process_rt.Window, &tables,
            (BOOT_U64)(2U + pd_off) * PAGE_BYTES, page_buf, sizeof(page_buf));
        ks_irq_restore(saved_if);
        if (!ok)
            goto fail;
    }

    saved_if = ks_irq_save();
    root[X86_LAYOUT_GUI_BACKBUFFER_SLOT] = tables.Base | PTE_PRESENT | PTE_WRITE;
    x86_gui_kmap_tables = tables;
    x86_gui_kmap_pages = pages;
    x86_gui_kmap_active = 1U;
    ks_irq_restore(saved_if);
    return 1;

fail:
    saved_if = ks_irq_save();
    (void)x86_page_window_free_lease(process_rt.Window, &tables);
    ks_irq_restore(saved_if);
    (void)x86_gui_update_holdings_private(-(int64_t)table_pages);
    return 0;
}

// ====== x86_gui_kunmap_backbuffer_private ======

void x86_gui_kunmap_backbuffer_private(void)
{
    if (!x86_gui_kmap_active)
        return;
    volatile BOOT_U64 *root = x86_window_entries(0);
    KERNEL_PHYSICAL_LEASE tables = x86_gui_kmap_tables;
    uint64_t table_pages = tables.Pages;
    uint64_t saved_if = ks_irq_save();
    x86_gui_kmap_active = 0U;
    x86_gui_kmap_pages = 0U;
    if (root)
        root[X86_LAYOUT_GUI_BACKBUFFER_SLOT] = 0ULL;
    // Intel SDM Vol. 3A Â§4.10.4.1: MOV CR3 invalidates non-global TLB entries for the unmapped slot.
    __writecr3(__readcr3());
    if (!x86_page_window_free_lease(process_rt.Window, &tables))
        process_die("GUI_KMAP_FREE_FAILED");
    ks_irq_restore(saved_if);
    if (!x86_gui_update_holdings_private(-(int64_t)table_pages))
        process_die("GUI_KMAP_HOLDING_UNDERFLOW");
}

// ====== x86_gui_release_owned ======

void x86_gui_release_owned(uint64_t pid, X86_PROCESS_SLOT *slot)
{
    if (!x86_gui_ready || !pid)
        return;
    uint64_t disp_shm = 0;
    (void)kernel_gui_display_release(&x86_gui_state, pid, &disp_shm);
    if (disp_shm != 0) {
        uint64_t saved_if = ks_irq_save();
        x86_gui_cursor.Active = 0U;
        x86_gui_cursor.Drawn = 0U;
        x86_gui_cursor.Presenting = 0U;
        x86_gui_cursor.SurfaceReady = 0U;
        x86_gui_cursor.BackbufferShmId = 0ULL;
        ks_irq_restore(saved_if);
        x86_gui_kunmap_backbuffer_private();
        if (x86_gui_cursor.Moves > 0ULL && x86_gui_clock && x86_gui_clock->Hz) {
            uint64_t avg_ns = (x86_gui_cursor.IrqOffTicksTotal / x86_gui_cursor.Moves) * 1000000000ULL / x86_gui_clock->Hz;
            uint64_t max_ns = (uint64_t)x86_gui_cursor.IrqOffTicksMax * 1000000000ULL / x86_gui_clock->Hz;
            (void)kernel_text("GUI_CURSOR_STATS moves=");
            (void)kernel_number(x86_gui_cursor.Moves);
            (void)kernel_text(" avg_ns=");
            (void)kernel_number(avg_ns);
            (void)kernel_text(" max_ns=");
            (void)kernel_number(max_ns);
            (void)kernel_text(" retries=");
            (void)kernel_number(x86_gui_cursor.Retries);
            (void)kernel_text("\n");
        }
        if (x86_gui_present_calls > 0ULL && x86_gui_clock && x86_gui_clock->Hz) {
            uint64_t avg_us = (x86_gui_present_ticks_total / x86_gui_present_calls) * 1000000ULL / x86_gui_clock->Hz;
            uint64_t max_us = (uint64_t)x86_gui_present_ticks_max * 1000000ULL / x86_gui_clock->Hz;
            (void)kernel_text("GUI_PRESENT_STATS calls=");
            (void)kernel_number(x86_gui_present_calls);
            (void)kernel_text(" avg_us=");
            (void)kernel_number(avg_us);
            (void)kernel_text(" max_us=");
            (void)kernel_number(max_us);
            (void)kernel_text("\n");
        }
    }
    uint64_t shm_id = 0, user_virt = 0, phys_base = 0;
    uint32_t pages = 0;
    int freed = 0;
    while (kernel_gui_shm_pop_owned(&x86_gui_state, pid, &shm_id, &user_virt, &pages, &phys_base, &freed)) {
        if (user_virt)
            x86_gui_unmap_pt_from_slot_private(pid, slot, shm_id);
        if (freed)
            x86_gui_free_shm_backing_private(shm_id);
    }
}

// ====== read_cmos_reg_private ======

static uint8_t read_cmos_reg_private(uint8_t reg)
{
    // Motorola MC146818 / Intel ICH LPC CMOS RTC: port 0x70 = index (bit 7 NMI=0), port 0x71 = data.
    uint64_t saved_if = ks_irq_save();
    x86_write_port(0x70U, reg & 0x7FU);
    uint8_t value = x86_read_port(0x71U);
    ks_irq_restore(saved_if);
    return value;
}

// ====== bcd_to_bin_private ======

static uint8_t bcd_to_bin_private(uint8_t value)
{
    return (uint8_t)(((value >> 4) * 10U) + (value & 0x0FU));
}

// ====== init_cmos_rtc_base_private ======

static void init_cmos_rtc_base_private(void)
{
    // MC146818 Status Register A (0x0A) bit 7 = UIP (Update In Progress).
    // Status Register B (0x0B) bit 2 = DM (0=BCD, 1=binary), bit 1 = 24/12h (1=24h).
    // Read once at GUI init with interrupts enabled during UIP wait; SYS_DISPLAY_INFO advances by uptime_ms.
    uint8_t sec = 0, min = 0, hour = 0, day = 0, month = 0, year = 0, reg_b = 0;
    uint8_t sec2 = 0, min2 = 0, hour2 = 0, day2 = 0, month2 = 0, year2 = 0;
    int consistent = 0;
    for (uint32_t attempt = 0; attempt < 8U; ++attempt) {
        uint32_t spin = 0;
        while ((read_cmos_reg_private(0x0AU) & 0x80U) != 0U && spin < 10000U)
            ++spin;
        if (spin >= 10000U)
            return;
        sec = read_cmos_reg_private(0x00U);
        min = read_cmos_reg_private(0x02U);
        hour = read_cmos_reg_private(0x04U);
        day = read_cmos_reg_private(0x07U);
        month = read_cmos_reg_private(0x08U);
        year = read_cmos_reg_private(0x09U);
        reg_b = read_cmos_reg_private(0x0BU);
        sec2 = read_cmos_reg_private(0x00U);
        min2 = read_cmos_reg_private(0x02U);
        hour2 = read_cmos_reg_private(0x04U);
        day2 = read_cmos_reg_private(0x07U);
        month2 = read_cmos_reg_private(0x08U);
        year2 = read_cmos_reg_private(0x09U);
        if (sec == sec2 && min == min2 && hour == hour2 &&
            day == day2 && month == month2 && year == year2) {
            consistent = 1;
            break;
        }
    }
    if (!consistent)
        return;
    uint8_t pm = (uint8_t)(hour & 0x80U);
    hour = (uint8_t)(hour & 0x7FU);
    if ((reg_b & 0x04U) == 0U) {
        sec = bcd_to_bin_private(sec);
        min = bcd_to_bin_private(min);
        hour = bcd_to_bin_private(hour);
        day = bcd_to_bin_private(day);
        month = bcd_to_bin_private(month);
        year = bcd_to_bin_private(year);
    }
    if ((reg_b & 0x02U) == 0U) {
        if (pm)
            hour = (uint8_t)((hour % 12U) + 12U);
        else if (hour == 12U)
            hour = 0U;
    }
    int valid = 0;
    uint64_t epoch = kernel_gui_rtc_to_epoch(2000U + (uint32_t)year, month, day, hour, min, sec, &valid);
    if (!valid)
        return;
    x86_gui_rtc_base_epoch = epoch;
    x86_gui_rtc_base_uptime_sec = ks_atomic_load_acquire(&x86_gui_uptime_ms) / 1000ULL;
    x86_gui_rtc_base_valid = 1U;
    x86_gui_rtc_cached = kernel_gui_epoch_to_rtc_packed(epoch);
    x86_gui_rtc_last_sec = x86_gui_rtc_base_uptime_sec;
}

// ====== x86_gui_realtime_now_ms ======

uint64_t x86_gui_realtime_now_ms(void) {
    uint64_t up_ms = x86_gui_uptime_now_ms();
    if (!x86_gui_rtc_base_valid) {
        return up_ms;
    }
    uint64_t up_sec = up_ms / 1000ULL;
    uint64_t delta_sec = up_sec >= x86_gui_rtc_base_uptime_sec
        ? (up_sec - x86_gui_rtc_base_uptime_sec)
        : 0ULL;
    return (x86_gui_rtc_base_epoch + delta_sec) * 1000ULL + (up_ms % 1000ULL);
}

// ====== x86_rtc_fat_timestamp ======

// Microsoft FAT32 File System Specification v1.03, Â§6 & MC146818 CMOS RTC (ports 0x70/0x71).
BOOT_U32 x86_rtc_fat_timestamp(void)
{
    uint8_t sec = 0, min = 0, hour = 0, day = 0, month = 0, year = 0, reg_b = 0;
    uint8_t sec2 = 0, min2 = 0, hour2 = 0, day2 = 0, month2 = 0, year2 = 0;
    int consistent = 0;
    for (uint32_t attempt = 0; attempt < 8U; ++attempt) {
        uint32_t spin = 0;
        while ((read_cmos_reg_private(0x0AU) & 0x80U) != 0U && spin < 10000U)
            ++spin;
        if (spin >= 10000U)
            return 0U;
        sec = read_cmos_reg_private(0x00U);
        min = read_cmos_reg_private(0x02U);
        hour = read_cmos_reg_private(0x04U);
        day = read_cmos_reg_private(0x07U);
        month = read_cmos_reg_private(0x08U);
        year = read_cmos_reg_private(0x09U);
        reg_b = read_cmos_reg_private(0x0BU);
        sec2 = read_cmos_reg_private(0x00U);
        min2 = read_cmos_reg_private(0x02U);
        hour2 = read_cmos_reg_private(0x04U);
        day2 = read_cmos_reg_private(0x07U);
        month2 = read_cmos_reg_private(0x08U);
        year2 = read_cmos_reg_private(0x09U);
        if (sec == sec2 && min == min2 && hour == hour2 &&
            day == day2 && month == month2 && year == year2) {
            consistent = 1;
            break;
        }
    }
    if (!consistent)
        return 0U;
    uint8_t pm = (uint8_t)(hour & 0x80U);
    hour = (uint8_t)(hour & 0x7FU);
    if ((reg_b & 0x04U) == 0U) {
        sec = bcd_to_bin_private(sec);
        min = bcd_to_bin_private(min);
        hour = bcd_to_bin_private(hour);
        day = bcd_to_bin_private(day);
        month = bcd_to_bin_private(month);
        year = bcd_to_bin_private(year);
    }
    if ((reg_b & 0x02U) == 0U) {
        if (pm)
            hour = (uint8_t)((hour % 12U) + 12U);
        else if (hour == 12U)
            hour = 0U;
    }
    uint32_t full_year = 2000U + (uint32_t)year;
    if (full_year < 1980U || full_year > 2107U ||
        month < 1U || month > 12U || day < 1U || day > 31U ||
        hour > 23U || min > 59U || sec > 59U)
        return 0U;
    uint32_t fat_date = ((full_year - 1980U) << 9) | ((uint32_t)month << 5) | (uint32_t)day;
    uint32_t fat_time = ((uint32_t)hour << 11) | ((uint32_t)min << 5) | ((uint32_t)sec >> 1);
    return (fat_date << 16) | fat_time;
}
