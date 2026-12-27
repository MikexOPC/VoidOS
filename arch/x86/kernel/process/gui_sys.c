#include "gui_internal.h"
#include "kernel/console/video/pointer/shape.h"

// ====== x86_gui_sys_display_info ======

BOOT_U64 x86_gui_sys_display_info(X86_PROCESS_CPU *cpu, BOOT_U64 info_ptr) {
    if (!x86_gui_ready ||
        !cpu
    )
        return RESULT_UNKNOWN;
    if (x86_process_copy_range(info_ptr, sizeof(KERNEL_DISPLAY_INFO)) != 1)
        return RESULT_RANGE;
    if (cpu == &x86_process_cpus[0] &&
        x86_gui_display.Ops &&
        x86_gui_display.Ops->Poll
    )
        (void)x86_gui_display.Ops->Poll(x86_gui_display.Self);
    if (!x86_gui_refresh_display_geometry_private(NULL, NULL, NULL, NULL, NULL))
        return RESULT_UNKNOWN;
    if (cpu == &x86_process_cpus[0]) {
        uint64_t saved_if = ks_irq_save();
        if (!x86_gui_clock) {
            if (x86_tsc_clock_init(&x86_gui_tsc_clock)) {
                x86_gui_clock = &x86_gui_tsc_clock;
            }
            else {
                x86_gui_clock = cpu->BudgetClock;
                if (!kernel_stopwatch_start(x86_gui_clock, &x86_gui_uptime)) {
                    x86_gui_clock = NULL;
                    ks_irq_restore(saved_if);
                    return RESULT_UNKNOWN;
                }
            }
        }
        x86_gui_clock_tick();
        ks_irq_restore(saved_if);
    }
    if (ks_atomic_load_acquire(&x86_gui_clock_failed))
        return RESULT_UNKNOWN;
    uint64_t uptime_ms = ks_atomic_load_acquire(&x86_gui_uptime_ms);
    KERNEL_DISPLAY_INFO info = {0};
    if (!kernel_gui_display_info(&x86_gui_state, uptime_ms, &info))
        return RESULT_UNKNOWN;
    uint64_t cur_sec = uptime_ms / 1000ULL;
    if (cpu == &x86_process_cpus[0] &&
        x86_gui_rtc_base_valid &&
        cur_sec != x86_gui_rtc_last_sec
    ) {
        uint64_t delta_sec = cur_sec >= x86_gui_rtc_base_uptime_sec
            ? (cur_sec - x86_gui_rtc_base_uptime_sec)
            : 0ULL;
        x86_gui_rtc_cached = kernel_gui_epoch_to_rtc_packed(x86_gui_rtc_base_epoch + delta_sec);
        x86_gui_rtc_last_sec = cur_sec;
    }
    info.RtcPacked = x86_gui_rtc_cached;
    if (x86_process_copy_user(cpu, (void *)info_ptr, &info, info_ptr, sizeof(info), 1))
        return RESULT_RANGE;
    return 0;
}

// ====== x86_gui_sys_display_acquire ======

BOOT_U64 x86_gui_sys_display_acquire(X86_PROCESS_CPU *cpu, BOOT_U64 out_ptr) {
    if (cpu != &x86_process_cpus[0])
        return RESULT_QUOTA;
    if (!x86_gui_ready ||
        !cpu ||
        !cpu->Table ||
        !cpu->Pid
    )
        return RESULT_UNKNOWN;
    if (x86_process_copy_range(out_ptr, sizeof(X86_DISPLAY_ACQUIRE_OUT)) != 1)
        return RESULT_RANGE;
    KERNEL_PROCESS_BUDGET budget = {0};
    if (!kernel_process_get_budget(cpu->Table, cpu->Pid, &budget) ||
        !(budget.Flags & KERNEL_BUDGET_FLAG_DISPLAY)
    )
        return RESULT_QUOTA;
    if (x86_gui_display.Ops &&
        x86_gui_display.Ops->Poll
    )
        (void)x86_gui_display.Ops->Poll(x86_gui_display.Self);
    BOOT_U32 w = 0, h = 0, stride = 0, fmt = 0;
    if (!x86_gui_refresh_display_geometry_private(NULL, &w, &h, &stride, &fmt))
        return RESULT_UNKNOWN;
    uint64_t bytes = (uint64_t)stride * (uint64_t)h * 4ULL;
    uint32_t pages = (uint32_t)((bytes + 4095ULL) / 4096ULL);
    if (!pages ||
        pages > KERNEL_GUI_SHM_MAX_PAGES
    )
        return RESULT_LENGTH;
    X86_PROCESS_SLOT *slot = x86_process_slot_for_pid(cpu->Pid);
    if (!slot)
        return RESULT_UNKNOWN;
    int already_owner = (kernel_gui_display_owner(&x86_gui_state) == cpu->Pid);
    KERNEL_PHYSICAL_LEASE lease = {0};
    uint64_t saved_if = ks_irq_save();
    int alloc_ok = x86_page_window_allocate_lease(process_rt.Window, pages, &lease);
    ks_irq_restore(saved_if);
    if (!alloc_ok)
        return RESULT_QUOTA;
    if (!x86_gui_update_holdings_private((int64_t)pages)) {
        saved_if = ks_irq_save();
        (void)x86_page_window_free_lease(process_rt.Window, &lease);
        ks_irq_restore(saved_if);
        return RESULT_QUOTA;
    }
    uint64_t shm_id = 0;
    if (!kernel_gui_shm_create(&x86_gui_state, cpu->Pid, pages, lease.Base, 1, &shm_id) ||
        !x86_gui_store_shm_lease_private(shm_id, &lease)
    ) {
        if (shm_id)
            (void)kernel_gui_shm_release_unmapped(&x86_gui_state, shm_id, NULL, NULL, NULL);
        saved_if = ks_irq_save();
        (void)x86_page_window_free_lease(process_rt.Window, &lease);
        ks_irq_restore(saved_if);
        (void)x86_gui_update_holdings_private(-(int64_t)pages);
        return RESULT_QUOTA;
    }
    uint64_t user_virt = 0;
    if (!x86_gui_map_shm_into_slot_private(cpu->Pid, slot, shm_id, pages, lease.Base, 1, &user_virt)) {
        (void)kernel_gui_shm_release_unmapped(&x86_gui_state, shm_id, NULL, NULL, NULL);
        x86_gui_free_shm_backing_private(shm_id);
        return RESULT_QUOTA;
    }
    if (already_owner) {
        uint64_t cur_if = ks_irq_save();
        x86_gui_cursor.Drawn = 0U;
        x86_gui_cursor.SurfaceReady = 0U;
        ks_irq_restore(cur_if);
        x86_gui_kunmap_backbuffer_private();
    }
    if (!x86_gui_kmap_backbuffer_private(lease.Base, pages)) {
        int freed = 0;
        (void)kernel_gui_shm_unmap_record(&x86_gui_state, cpu->Pid, shm_id, NULL, NULL, NULL, &freed);
        x86_gui_unmap_pt_from_slot_private(cpu->Pid, slot, shm_id);
        if (freed)
            x86_gui_free_shm_backing_private(shm_id);
        return RESULT_QUOTA;
    }
    uint64_t old_shm_id = 0;
    int bound = already_owner
        ? kernel_gui_display_rebind(&x86_gui_state, cpu->Pid, shm_id, &old_shm_id)
        : kernel_gui_display_acquire(&x86_gui_state, cpu->Pid, shm_id);
    if (!bound) {
        x86_gui_kunmap_backbuffer_private();
        int freed = 0;
        (void)kernel_gui_shm_unmap_record(&x86_gui_state, cpu->Pid, shm_id, NULL, NULL, NULL, &freed);
        x86_gui_unmap_pt_from_slot_private(cpu->Pid, slot, shm_id);
        if (freed)
            x86_gui_free_shm_backing_private(shm_id);
        return RESULT_QUOTA;
    }
    if (already_owner &&
        old_shm_id
    ) {
        int freed = 0;
        if (kernel_gui_shm_unmap_record(&x86_gui_state, cpu->Pid, old_shm_id, NULL, NULL, NULL, &freed)) {
            x86_gui_unmap_pt_from_slot_private(cpu->Pid, slot, old_shm_id);
            if (freed)
                x86_gui_free_shm_backing_private(old_shm_id);
        }
        uint64_t cur_if = ks_irq_save();
        if (x86_gui_cursor.X >= (int32_t)w)
            x86_gui_cursor.X = (int32_t)w - 1;
        if (x86_gui_cursor.Y >= (int32_t)h)
            x86_gui_cursor.Y = (int32_t)h - 1;
        x86_gui_cursor.RequestedX = x86_gui_cursor.X;
        x86_gui_cursor.RequestedY = x86_gui_cursor.Y;
        x86_gui_cursor.BackbufferShmId = shm_id;
        ks_irq_restore(cur_if);
    }
    else {
        x86_gui_present_calls = 0ULL;
        x86_gui_present_ticks_total = 0ULL;
        x86_gui_present_ticks_max = 0U;
        x86_gui_cursor.X = (int32_t)(w / 2U);
        x86_gui_cursor.Y = (int32_t)(h / 2U);
        x86_gui_cursor.Drawn = 0U;
        x86_gui_cursor.RequestedX = x86_gui_cursor.X;
        x86_gui_cursor.RequestedY = x86_gui_cursor.Y;
        x86_gui_cursor.Presenting = 0U;
        x86_gui_cursor.SurfaceReady = 0U;
        x86_gui_cursor.BackbufferShmId = shm_id;
        x86_gui_cursor.Moves = 0ULL;
        x86_gui_cursor.IrqOffTicksTotal = 0ULL;
        x86_gui_cursor.IrqOffTicksMax = 0U;
        x86_gui_cursor.Retries = 0U;
        x86_gui_cursor.Active = 1U;
    }
    X86_DISPLAY_ACQUIRE_OUT out = {0};
    out.ShmId = shm_id;
    out.UserVirt = user_virt;
    out.Width = w;
    out.Height = h;
    out.Stride = stride;
    out.Format = fmt | 0x80000000U;
    if (x86_process_copy_user(cpu, (void *)out_ptr, &out, out_ptr, sizeof(out), 1)) {
        x86_gui_release_owned(cpu->Pid, slot);
        return RESULT_RANGE;
    }
    return 0;
}

// ====== x86_gui_sys_display_present ======

BOOT_U64 x86_gui_sys_display_present(X86_PROCESS_CPU *cpu, BOOT_U64 rects_ptr, BOOT_U64 count) {
    if (cpu != &x86_process_cpus[0])
        return RESULT_QUOTA;
    if (!x86_gui_ready ||
        !cpu ||
        !cpu->Pid
    )
        return RESULT_UNKNOWN;
    if (!count ||
        count > X86_GUI_MAX_RECTS_CALL
    )
        return RESULT_LENGTH;
    KERNEL_DISPLAY_INFO info = {0};
    if (!kernel_gui_display_info(&x86_gui_state, 0, &info) ||
        info.OwnerPid != cpu->Pid
    )
        return RESULT_QUOTA;
    BOOT_U64 byte_len = count * sizeof(KERNEL_DISPLAY_RECT);
    if (x86_process_copy_range(rects_ptr, byte_len) != 1)
        return RESULT_RANGE;
    KERNEL_DISPLAY_RECT rects[X86_GUI_MAX_RECTS_CALL];
    if (x86_process_copy_user(cpu, rects, (const void *)rects_ptr, rects_ptr, byte_len, 0))
        return RESULT_RANGE;
    BOOT_U64 fb_base = 0;
    BOOT_U32 fb_w = 0, fb_h = 0, fb_stride = 0, fb_fmt = 0;
    if (!x86_gui_refresh_display_geometry_private(&fb_base, &fb_w, &fb_h, &fb_stride, &fb_fmt))
        return RESULT_UNKNOWN;
    if (!x86_gui_kmap_active)
        return RESULT_UNKNOWN;
    uint64_t mapped_bytes = (uint64_t)x86_gui_kmap_pages * PAGE_BYTES;
    uint64_t needed_bytes = (uint64_t)fb_stride * (uint64_t)fb_h * 4ULL;
    if (needed_bytes > mapped_bytes)
        return RESULT_UNKNOWN;
    int complete_frame = 0;
    for (BOOT_U64 idx = 0; idx < count; ++idx) {
        if (!kernel_gui_rect_valid(fb_w, fb_h, &rects[idx]))
            return RESULT_RANGE;
        if (!rects[idx].X &&
            !rects[idx].Y &&
            rects[idx].Width == fb_w &&
            rects[idx].Height == fb_h
        )
            complete_frame = 1;
    }
    uint32_t t0 = 0, t1 = 0;
    int timed = x86_gui_clock && kernel_clock_now(x86_gui_clock, &t0);
    const uint32_t *bb_pixels = (const uint32_t *)(uintptr_t)X86_LAYOUT_GUI_BACKBUFFER_VIRTUAL;
    volatile uint32_t *fb_pixels = (volatile uint32_t *)(uintptr_t)fb_base;
    uint64_t cur_if = ks_irq_save();
    if (x86_gui_cursor.Presenting) {
        ks_irq_restore(cur_if);
        return RESULT_UNKNOWN;
    }
    x86_gui_cursor.Presenting = 1U;
    int sw_cursor = !(x86_gui_display.Ops && x86_gui_display.Ops->Cursor);
    int cur_drawn = sw_cursor && x86_gui_cursor.Drawn;
    int32_t cx0 = x86_gui_cursor.X;
    int32_t cy0 = x86_gui_cursor.Y;
    int32_t cx1 = cx0 + (int32_t)x86_gui_cursor.W;
    int32_t cy1 = cy0 + (int32_t)x86_gui_cursor.H;
    ks_irq_restore(cur_if);
    BOOT_U64 present_result = 0;
    for (BOOT_U64 idx = 0; idx < count; ++idx) {
        const KERNEL_DISPLAY_RECT *r = &rects[idx];
        int hits_cursor = cur_drawn &&
            (int32_t)r->X < cx1 &&
            (int32_t)(r->X + r->Width) > cx0 &&
            (int32_t)r->Y < cy1 &&
            (int32_t)(r->Y + r->Height) > cy0;
        for (uint32_t row = 0; row < r->Height; ++row) {
            uint32_t py = r->Y + row;
            size_t row_off = (size_t)py * (size_t)fb_stride + (size_t)r->X;
            const uint32_t *src32 = bb_pixels + row_off;
            volatile uint32_t *dst32 = fb_pixels + row_off;
            uint32_t width = r->Width;
            if (hits_cursor &&
                (int32_t)py >= cy0 &&
                (int32_t)py < cy1
            ) {
                uint32_t crow = (uint32_t)((int32_t)py - cy0);
                uint32_t rs = x86_gui_cursor.RowStart[crow];
                uint32_t re = x86_gui_cursor.RowEnd[crow];
                if (rs < re) {
                    int32_t rx0 = (int32_t)r->X;
                    int32_t rx1 = rx0 + (int32_t)width;
                    int32_t sx0 = cx0 + (int32_t)rs;
                    int32_t sx1 = cx0 + (int32_t)re;
                    if (sx0 < rx0) sx0 = rx0;
                    if (sx1 > rx1) sx1 = rx1;
                    if (sx0 < sx1) {
                        uint32_t pre = (uint32_t)(sx0 - rx0);
                        uint32_t mid = (uint32_t)(sx1 - sx0);
                        uint32_t post_off = pre + mid;
                        for (uint32_t p = 0; p < pre; ++p)
                            dst32[p] = src32[p];
                        for (uint32_t p = 0; p < mid; ++p) {
                            uint32_t ccol = (uint32_t)((sx0 + (int32_t)p) - cx0);
                            uint32_t bg = src32[pre + p];
                            x86_gui_cursor.Saved[crow * 18U + ccol] = bg;
                            uint32_t sample = x86_gui_cursor.Sprite[crow * 18U + ccol];
                            dst32[pre + p] = sample
                                ? (kernel_pointer_blend(sample, bg & 0x00FFFFFFU) | 0xFF000000U)
                                : bg;
                        }
                        for (uint32_t p = post_off; p < width; ++p)
                            dst32[p] = src32[p];
                        continue;
                    }
                }
            }
            uint32_t p = 0;
            if ((((uintptr_t)dst32) & 7U) != 0U &&
                p < width
            ) {
                dst32[0] = src32[0];
                ++p;
            }
            volatile uint64_t *dst64 = (volatile uint64_t *)(dst32 + p);
            const uint32_t *s = src32 + p;
            uint32_t pairs = (width - p) >> 1;
            for (uint32_t q = 0; q < pairs; ++q) {
                uint64_t packed = (uint64_t)s[q * 2U] | ((uint64_t)s[q * 2U + 1U] << 32);
                dst64[q] = packed;
            }
            p += pairs * 2U;
            if (p < width)
                dst32[p] = src32[p];
        }
        if (x86_gui_display.Ops &&
            x86_gui_display.Ops->Rect
        ) {
            if (!x86_gui_display.Ops->Rect(x86_gui_display.Self, r->X, r->Y, r->Width, r->Height)) {
                present_result = RESULT_UNKNOWN;
                goto finish_present;
            }
        }
    }
finish_present:
    cur_if = ks_irq_save();
    x86_gui_cursor.Presenting = 0U;
    if (!present_result &&
        complete_frame
    )
        x86_gui_cursor.SurfaceReady = 1U;
    x86_gui_cursor_position(x86_gui_cursor.RequestedX, x86_gui_cursor.RequestedY);
    ks_irq_restore(cur_if);
    if (present_result)
        return present_result;
    if (timed &&
        kernel_clock_now(x86_gui_clock, &t1)
    ) {
        uint32_t delta = kernel_clock_delta(x86_gui_clock, t0, t1);
        x86_gui_present_ticks_total += delta;
        if (delta > x86_gui_present_ticks_max)
            x86_gui_present_ticks_max = delta;
    }
    ++x86_gui_present_calls;
    return 0;
}

// ====== x86_gui_sys_input_poll ======

BOOT_U64 x86_gui_sys_input_poll(X86_PROCESS_CPU *cpu, BOOT_U64 event_ptr) {
    if (!x86_gui_ready ||
        !cpu ||
        !cpu->Pid
    )
        return RESULT_UNKNOWN;
    if (x86_process_copy_range(event_ptr, sizeof(KERNEL_INPUT_EVENT)) != 1)
        return RESULT_RANGE;
    (void)x86_xhci_poll();
    KERNEL_INPUT_EVENT ev = {0};
    int status = kernel_gui_input_poll(&x86_gui_state, cpu->Pid, &ev);
    if (status < 0)
        return RESULT_QUOTA;
    if (status == 0)
        return 0;
    if (x86_process_copy_user(cpu, (void *)event_ptr, &ev, event_ptr, sizeof(ev), 1))
        return RESULT_RANGE;
    return 1;
}

// ====== x86_gui_sys_shm_create ======

BOOT_U64 x86_gui_sys_shm_create(X86_PROCESS_CPU *cpu, BOOT_U64 pages) {
    if (cpu != &x86_process_cpus[0])
        return RESULT_QUOTA;
    if (!x86_gui_ready ||
        !cpu ||
        !cpu->Pid
    )
        return RESULT_UNKNOWN;
    if (!pages ||
        pages > KERNEL_GUI_SHM_MAX_PAGES
    )
        return RESULT_LENGTH;
    KERNEL_PHYSICAL_LEASE lease = {0};
    uint64_t saved_if = ks_irq_save();
    int alloc_ok = x86_page_window_allocate_lease(process_rt.Window, pages, &lease);
    ks_irq_restore(saved_if);
    if (!alloc_ok)
        return RESULT_QUOTA;
    if (!x86_gui_update_holdings_private((int64_t)pages)) {
        saved_if = ks_irq_save();
        (void)x86_page_window_free_lease(process_rt.Window, &lease);
        ks_irq_restore(saved_if);
        return RESULT_QUOTA;
    }
    uint64_t shm_id = 0;
    if (!kernel_gui_shm_create(&x86_gui_state, cpu->Pid, (uint32_t)pages, lease.Base, 0, &shm_id) ||
        !x86_gui_store_shm_lease_private(shm_id, &lease)
    ) {
        if (shm_id)
            (void)kernel_gui_shm_release_unmapped(&x86_gui_state, shm_id, NULL, NULL, NULL);
        saved_if = ks_irq_save();
        (void)x86_page_window_free_lease(process_rt.Window, &lease);
        ks_irq_restore(saved_if);
        (void)x86_gui_update_holdings_private(-(int64_t)pages);
        return RESULT_QUOTA;
    }
    return shm_id;
}

// ====== x86_gui_sys_shm_map ======

BOOT_U64 x86_gui_sys_shm_map(X86_PROCESS_CPU *cpu, BOOT_U64 shm_id) {
    if (cpu != &x86_process_cpus[0])
        return RESULT_QUOTA;
    if (!x86_gui_ready ||
        !cpu ||
        !cpu->Pid ||
        !shm_id
    )
        return RESULT_UNKNOWN;
    X86_PROCESS_SLOT *slot = x86_process_slot_for_pid(cpu->Pid);
    if (!slot)
        return RESULT_UNKNOWN;
    uint32_t pages = 0;
    uint64_t phys_base = 0;
    int writable = 0;
    if (!kernel_gui_shm_pin(&x86_gui_state, cpu->Pid, shm_id, &pages, &phys_base, &writable))
        return RESULT_RANGE;
    uint64_t user_virt = 0;
    int mapped = x86_gui_map_shm_into_slot_private(
        cpu->Pid,
        slot,
        shm_id,
        pages,
        phys_base,
        writable,
        &user_virt
    );
    int freed = 0;
    if (!kernel_gui_shm_unpin(&x86_gui_state, shm_id, &freed))
        kernel_panic("GUI_SHM_PIN_LOST");
    if (freed)
        x86_gui_free_shm_backing_private(shm_id);
    if (!mapped)
        return RESULT_QUOTA;
    return user_virt;
}

// ====== x86_gui_sys_shm_unmap ======

BOOT_U64 x86_gui_sys_shm_unmap(X86_PROCESS_CPU *cpu, BOOT_U64 shm_id) {
    if (cpu != &x86_process_cpus[0])
        return RESULT_QUOTA;
    if (!x86_gui_ready ||
        !cpu ||
        !cpu->Pid ||
        !shm_id
    )
        return RESULT_UNKNOWN;
    X86_PROCESS_SLOT *slot = x86_process_slot_for_pid(cpu->Pid);
    if (!slot)
        return RESULT_UNKNOWN;
    int freed = 0;
    if (!kernel_gui_shm_unmap_record(&x86_gui_state, cpu->Pid, shm_id, NULL, NULL, NULL, &freed))
        return RESULT_RANGE;
    x86_gui_unmap_pt_from_slot_private(cpu->Pid, slot, shm_id);
    if (freed)
        x86_gui_free_shm_backing_private(shm_id);
    return 0;
}

// ====== x86_gui_sys_shm_publish ======

BOOT_U64 x86_gui_sys_shm_publish(X86_PROCESS_CPU *cpu, BOOT_U64 shm_id) {
    if (cpu != &x86_process_cpus[0])
        return RESULT_QUOTA;
    if (!x86_gui_ready ||
        !cpu ||
        !cpu->Pid
    )
        return RESULT_UNKNOWN;
    return kernel_gui_shm_publish(&x86_gui_state, cpu->Pid, shm_id) ? 0 : RESULT_RANGE;
}

// ====== x86_gui_sys_shm_view ======

BOOT_U64 x86_gui_sys_shm_view(X86_PROCESS_CPU *cpu, BOOT_U64 shm_id, BOOT_U64 out_ptr) {
    if (cpu != &x86_process_cpus[0])
        return RESULT_QUOTA;
    if (!cpu ||
        x86_process_copy_range(out_ptr, 16U) != 1
    )
        return RESULT_RANGE;
    BOOT_U64 address = x86_gui_sys_shm_map(cpu, shm_id);
    if (address >= RESULT_QUOTA)
        return address;
    uint32_t pages = 0;
    if (!kernel_gui_shm_find_mapping(&x86_gui_state, cpu->Pid, shm_id, NULL, &pages, NULL)) {
        (void)x86_gui_sys_shm_unmap(cpu, shm_id);
        return RESULT_UNKNOWN;
    }
    BOOT_U64 out[2] = {address, (BOOT_U64)pages * PAGE_BYTES};
    if (x86_process_copy_user(cpu, (void *)out_ptr, out, out_ptr, sizeof(out), 1)) {
        (void)x86_gui_sys_shm_unmap(cpu, shm_id);
        return RESULT_RANGE;
    }
    return 0;
}

// ====== x86_gui_sys_gpu_info ======

BOOT_U64 x86_gui_sys_gpu_info(X86_PROCESS_CPU *cpu, BOOT_U64 out_ptr) {
    if (!cpu
        || !cpu->Table
        || !cpu->Pid
    ) {
        return RESULT_QUOTA;
    }
    KERNEL_PROCESS_BUDGET budget = {0};
    if (!kernel_process_get_budget(cpu->Table, cpu->Pid, &budget)
        || !(budget.Flags & KERNEL_BUDGET_FLAG_SYSINFO)
    ) {
        return RESULT_QUOTA;
    }
    if (!out_ptr
        || x86_process_copy_range(out_ptr, sizeof(X86_GPU_INFO)) != 1
    ) {
        return RESULT_RANGE;
    }

    X86_GPU_INFO info = {0};
    BOOT_U64 fb_base = 0;
    BOOT_U32 fb_w = 0, fb_h = 0, fb_stride = 0, fb_fmt = 0;
    (void)x86_gui_refresh_display_geometry_private(&fb_base, &fb_w, &fb_h, &fb_stride, &fb_fmt);

    int has_virtio_2d = (x86_gui_display.Ops != NULL && x86_gui_display.Ops->Rect != NULL);
    int has_hw_cursor = (x86_gui_display.Ops != NULL && x86_gui_display.Ops->Cursor != NULL);
    info.Backend = has_virtio_2d ? X86_GPU_BACKEND_VIRTIO_2D : X86_GPU_BACKEND_GOP_SW;
    info.Caps = (has_virtio_2d ? X86_GPU_CAP_2D_FLUSH : 0U) | (has_hw_cursor ? X86_GPU_CAP_HW_CURSOR : 0U);
    info.Width = fb_w;
    info.Height = fb_h;
    info.Stride = fb_stride;
    info.Format = fb_fmt;
    info.PresentCalls = x86_gui_present_calls;
    info.MaxShmBytes = (BOOT_U64)KERNEL_GUI_SHM_MAX_PAGES * PAGE_BYTES;
    info.VendorId = has_virtio_2d ? 0x1AF4U : 0U;
    info.DeviceId = has_virtio_2d ? 0x1050U : 0U;
    const char *label = has_virtio_2d ? "VirtIO-GPU 2D" : "UEFI GOP SW";
    for (uint32_t i = 0; i < 15U && label[i]; ++i)
        info.Name[i] = label[i];

    if (x86_process_copy_user(cpu, (void *)out_ptr, &info, out_ptr, sizeof(info), 1))
        return RESULT_RANGE;
    return 0;
}
