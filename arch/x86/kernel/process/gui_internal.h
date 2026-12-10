#ifndef OS_ARCH_X86_KERNEL_PROCESS_GUI_INTERNAL_H
#define OS_ARCH_X86_KERNEL_PROCESS_GUI_INTERNAL_H

#include "gui.h"
#include "manager.h"
#include "arch/x86/kernel/exceptions/terminal.h"
#include "arch/x86/kernel/drivers/video/framebuffer/integration/kernel.h"
#include "arch/x86/kernel/drivers/usb/xhci/native.h"
#include "arch/x86/kernel/timer/tsc/tsc.h"
#include "kernel/mm/physical/holdings.h"
#include "kernel/diagnostics/log.h"

#define X86_GUI_MAX_RECTS_CALL 16U

typedef struct {
    int32_t   X;
    int32_t   Y;
    uint32_t  W;
    uint32_t  H;
    uint32_t  Active;
    uint32_t  Drawn;
    int32_t   RequestedX;
    int32_t   RequestedY;
    uint32_t  Presenting;
    uint32_t  SurfaceReady;
    uint64_t  BackbufferShmId;
    uint32_t  Saved[18U * 18U];
    uint32_t  Sprite[18U * 18U];
    uint8_t   RowStart[18U];
    uint8_t   RowEnd[18U];
    uint64_t  Moves;
    uint64_t  IrqOffTicksTotal;
    uint32_t  IrqOffTicksMax;
    uint32_t  Retries;
} X86_GUI_CURSOR_STATE;

extern KERNEL_GUI           x86_gui_state;
extern KERNEL_DISPLAY       x86_gui_display;
extern uint32_t             x86_gui_ready;
extern const KERNEL_CLOCK  *x86_gui_clock;
extern KERNEL_CLOCK         x86_gui_tsc_clock;
extern KERNEL_STOPWATCH     x86_gui_uptime;
extern uint64_t             x86_gui_uptime_ms;
extern uint64_t             x86_gui_clock_failed;
extern uint64_t             x86_gui_rtc_cached;
extern uint64_t             x86_gui_rtc_last_sec;
extern uint64_t             x86_gui_rtc_base_epoch;
extern uint64_t             x86_gui_rtc_base_uptime_sec;
extern uint32_t             x86_gui_rtc_base_valid;
extern uint32_t             x86_gui_kmap_pages;
extern uint32_t             x86_gui_kmap_active;
extern uint64_t             x86_gui_present_calls;
extern uint64_t             x86_gui_present_ticks_total;
extern uint32_t             x86_gui_present_ticks_max;
extern X86_GUI_CURSOR_STATE x86_gui_cursor;

void x86_gui_cursor_restore_private(volatile uint32_t *fb_pixels, uint32_t fb_stride);
int  x86_gui_update_holdings_private(int64_t delta_pages);
int  x86_gui_store_shm_lease_private(uint64_t shm_id, const KERNEL_PHYSICAL_LEASE *lease);
void x86_gui_free_shm_backing_private(uint64_t shm_id);

int  x86_gui_map_shm_into_slot_private(
    uint64_t pid,
    X86_PROCESS_SLOT *slot,
    uint64_t shm_id,
    uint32_t pages,
    uint64_t phys_base,
    int writable,
    uint64_t *user_virt_out
);

void x86_gui_unmap_pt_from_slot_private(
    uint64_t pid,
    X86_PROCESS_SLOT *slot,
    uint64_t shm_id
);

int  x86_gui_refresh_display_geometry_private(
    BOOT_U64 *fb_base_out,
    BOOT_U32 *width_out,
    BOOT_U32 *height_out,
    BOOT_U32 *stride_out,
    BOOT_U32 *format_out
);

int  x86_gui_kmap_backbuffer_private(uint64_t phys_base, uint32_t pages);
void x86_gui_kunmap_backbuffer_private(void);

#endif
