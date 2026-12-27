use super::*;

impl Applications {
    // ====== check_windows ======

    pub fn check_windows(
        &mut self,
        ui: &VoidDesktop,
        mode: u64,
        now_ms: u64,
        width: u32,
        height: u32,
    ) -> bool {
        if !self.launch(0, now_ms) {
            let _ = libvoid::write_console(b"GUI self-check error 87\n");
            libvoid::exit(87);
        }
        let mut initial_commit = false;
        for _ in 0..10000 {
            if !self.poll(ui, width, height) {
                let _ = libvoid::write_console(b"GUI self-check error 88\n");
                libvoid::exit(88);
            }
            if self.commits(0) != 0 {
                initial_commit = true;
                break;
            }
            libvoid::yield_now();
        }
        if !initial_commit {
            let _ = libvoid::write_console(b"GUI self-check error 89\n");
            libvoid::exit(89);
        }
        if mode == 2 {
            let _ = libvoid::write_console(b"VoidOS gui parent exit probe\n");
            libvoid::exit(42);
        }
        for scalar in b"print gui_ipc_ok\n" {
            if !self.key(0, u32::from(*scalar), 0) {
                let _ = libvoid::write_console(b"GUI self-check error 90\n");
                libvoid::exit(90);
            }
        }
        let before = self.commits(0);
        for _ in 0..10000 {
            if !self.poll(ui, width, height) {
                let _ = libvoid::write_console(b"GUI self-check error 91\n");
                libvoid::exit(91);
            }
            if self.commits(0) >= before + 17 {
                break;
            }
            libvoid::yield_now();
        }
        if self.commits(0) < before + 17 {
            let _ = libvoid::write_console(b"GUI self-check error 92\n");
            libvoid::exit(92);
        }
        let fd = libvoid::open(b"/bin/hplui.elf", libvoid::O_RDONLY);
        if fd < 0 {
            return false;
        }
        if libvoid::close(fd as u64) != 0 {
            libvoid::exit(94);
        }
        let baseline = Self::hpl_resources(0);
        for cycle in 0..6 {
            if !self.launch(3, now_ms) {
                libvoid::exit(94);
            }
            let mut last = None;
            for (w, h) in [(320, 200), (400, 260), (360, 240), (440, 280), (400, 260)] {
                if last.is_some() {
                    self.resize_live(3, w as f32, h as f32, width, height);
                    self.finish_resize(3, now_ms);
                }
                let current = self.wait_hpl_frame(ui, width, height, (w, h), last);
                if last.is_none() {
                    let Some(app) = self.windows.iter().find(|app| app.kind == 3) else {
                        libvoid::exit(96);
                    };
                    let x = app.pos_x + 60.0;
                    let y = app.pos_y + 70.0;
                    self.pointer(x, y, 1);
                    self.pointer(x, y, 1);
                    self.pointer(x, y, 0);
                    self.pointer(-1.0, -1.0, 0);
                }
                last = Some(current);
            }
            if cycle == 5 {
                let _ = libvoid::write_console(b"HPL_TTF_PIXELS_OK\n");
                let _ = libvoid::write_console(b"HPL_RESIZE_OK 400x260\n");
                self.refresh(ui);
                return true;
            }
            if !self.finish_hpl(cycle == 0) {
                libvoid::exit(99);
            }
            self.refresh(ui);
            let current = Self::hpl_resources(cycle + 1);
            if current.active_processes != baseline.active_processes
                || current.channel_count != baseline.channel_count
            {
                libvoid::exit(100);
            }
            if cycle == 0 {
                let _ = libvoid::write_console(b"HPL_PEER_LOSS_OK\n");
            }
        }
        libvoid::exit(98);
    }

    // ====== hpl_resources ======

    fn hpl_resources(cycle: u32) -> libvoid::SysInfo {
        let mut info = libvoid::SysInfo::default();
        if libvoid::sys_info(&mut info) != 0
            || info.total_phys_pages == 0
            || info.free_phys_pages > info.total_phys_pages
        {
            libvoid::exit(101);
        }
        let line = alloc::format!(
            "HPL_RES cycle={} phys={} heap={} processes={} channels={}\n",
            cycle, info.free_phys_pages, info.heap_free_pages, info.active_processes, info.channel_count
        );
        let _ = libvoid::write_console(line.as_bytes());
        info
    }

    // ====== wait_hpl_frame ======

    fn wait_hpl_frame(
        &mut self,
        ui: &VoidDesktop,
        width: u32,
        height: u32,
        target: (u32, u32),
        previous: Option<u64>,
    ) -> u64 {
        for _ in 0..10000 {
            if !self.poll(ui, width, height) {
                libvoid::exit(95);
            }
            let Some(app) = self.windows.iter().find(|app| app.kind == 3) else {
                libvoid::exit(96);
            };
            if (app.width, app.height) != target
                || app.image == Image::default()
                || previous == Some(app.shm)
            {
                libvoid::yield_now();
                continue;
            }
            let blue = app.buffer.as_slice().iter().filter(|pixel| {
                (pixel.r, pixel.g, pixel.b) == (0x36, 0x74, 0xce)
            }).count();
            let ink = app.buffer.as_slice().iter().filter(|pixel| {
                pixel.g > 200 && pixel.r < 80 && pixel.b < 80
            }).count();
            if blue != 240 * 100
                || ink < 20
            {
                libvoid::exit(97);
            }
            return app.shm;
        }
        libvoid::exit(98);
    }

    // ====== pointer ======

    pub fn pointer(&mut self, x: f32, y: f32, buttons: u32) {
        if !self.windows.iter().any(|app| app.kind == 3) {
            return;
        }
        let hit = self.hit_test(x, y);
        let Some(app) = self.windows.iter_mut().find(|app| app.kind == 3) else {
            return;
        };
        let inside = hit.is_some_and(|h| h.kind == 3 && h.zone == HitZone::Client);
        let (px, py) = if inside {
            ((x - app.pos_x - 1.0) as i32, (y - app.pos_y - 32.0) as i32)
        } else {
            (-1, -1)
        };
        let message = GuiMessage::input_mouse(1, px, py, buttons & 7).encode();
        if let Some(last) = app.pending.back_mut()
            && let Some(previous) = GuiMessage::decode(last)
            && previous.kind == libui::proto::MSG_INPUT_MOUSE
            && previous.flags == buttons
            && !self.verify
        {
            *last = message;
            return;
        }
        if app.pending.len() < 4096 {
            app.pending.push_back(message);
        }
    }

    // ====== close_hpl ======

    pub fn close_hpl(&mut self) -> bool {
        if !self.finish_hpl(false) {
            return false;
        }
        Self::hpl_resources(6);
        true
    }

    // ====== finish_hpl ======

    fn finish_hpl(&mut self, disconnect: bool) -> bool {
        let Some(index) = self.windows.iter().position(|app| app.kind == 3) else {
            return false;
        };
        let app = &self.windows[index];
        let wire = GuiMessage::new(libui::proto::MSG_CLOSE_WINDOW, 1).encode();
        if disconnect {
            if libvoid::ipc_close(app.child.endpoint) != 0 {
                return false;
            }
        }
        else if libvoid::ipc_send(app.child.endpoint, &wire) != wire.len() as i64 {
            return false;
        }
        let mut status = libvoid::WaitStatus::default();
        for _ in 0..10000 {
            let result = libvoid::try_wait_pid(app.child.pid, Some(&mut status));
            if result == libvoid::ERR_WOULD_BLOCK {
                libvoid::yield_now();
                continue;
            }
            if result != 0 {
                return false;
            }
            let app = self.windows.remove(index);
            let closed = disconnect || libvoid::ipc_close(app.child.endpoint) == 0;
            let unmapped = libvoid::shm_unmap(app.shm) == 0;
            return closed
                && unmapped
                && status.exit_kind == libvoid::EXIT_KIND_NORMAL
                && status.exit_code == u64::from(disconnect);
        }
        false
    }

    // ====== poll ======

    pub fn poll(&mut self, ui: &VoidDesktop, display_width: u32, display_height: u32) -> bool {
        self.poll_with_activity(ui, display_width, display_height).0
    }

    // ====== poll_with_activity ======

    pub fn poll_with_activity(
        &mut self,
        ui: &VoidDesktop,
        display_width: u32,
        display_height: u32,
    ) -> (bool, bool) {
        const MAX_MSGS_PER_APP: usize = 16;
        let mut structure_changed = false;
        let mut activity = false;
        let mut healthy = true;
        let mut dead = Vec::new();
        let count = self.windows.len();
        if count > 0 {
            let start = self.rr_cursor % count;
            self.rr_cursor = (start + 1) % count;
            for step in 0..count {
                let idx = (start + step) % count;
                let app = &mut self.windows[idx];
                let mut skip_recv = false;
                if app.probe_read_only && app.shm != 0 {
                    let result = libvoid::raw_syscall(
                        libvoid::SYS_RECV,
                        app.child.endpoint,
                        app.view.address,
                        PROTO_WIRE_BYTES as u64,
                    );
                    if result == libvoid::ERR_WOULD_BLOCK {
                        skip_recv = true;
                    } else if result != -2 {
                        healthy = false;
                        dead.push(app.kind);
                        continue;
                    } else {
                        app.probe_read_only = false;
                        activity = true;
                        let _ = libvoid::write_console(b"VoidOS gui surface read-only ok\n");
                    }
                }
                let mut app_dead = false;
                let mut pixels_updated = false;
                let prev_commits = app.commits;
                if !skip_recv {
                    for _ in 0..MAX_MSGS_PER_APP {
                        let mut wire = [0; PROTO_WIRE_BYTES];
                        let result = libvoid::ipc_recv(app.child.endpoint, &mut wire);
                        if result == PROTO_WIRE_BYTES as i64 {
                            let valid = GuiMessage::decode(&wire).is_some_and(|message| {
                                if message.kind == MSG_CLIPBOARD_SET {
                                    if message.a != 0 {
                                        let n = (message.e as usize).min(MAX_CLIPBOARD_SHM_BYTES);
                                        let mapped = libvoid::shm_map(message.a);
                                        if mapped >= 0x1000_0000 && n > 0 {
                                            let src = unsafe {
                                                core::slice::from_raw_parts(mapped as *const u8, n)
                                            };
                                            self.clipboard.clear();
                                            self.clipboard.extend_from_slice(src);
                                            let _ = libvoid::shm_unmap(message.a);
                                        }
                                    } else {
                                        let n = (message.e as usize).min(MAX_TITLE_BYTES);
                                        self.clipboard.clear();
                                        self.clipboard.extend_from_slice(&message.title[..n]);
                                    }
                                    return true;
                                }
                                if message.kind == MSG_CLIPBOARD_GET {
                                    let reply = if self.clipboard.len() <= MAX_TITLE_BYTES {
                                        GuiMessage::clipboard_data(1, &self.clipboard).encode()
                                    } else {
                                        if self.clipboard_shm_id == 0 {
                                            let sid = libvoid::shm_create(1);
                                            if sid > 0 {
                                                let mv = libvoid::shm_map(sid as u64);
                                                if mv >= 0x1000_0000
                                                    && libvoid::shm_publish(sid as u64) == 0
                                                {
                                                    self.clipboard_shm_id = sid as u64;
                                                    self.clipboard_shm_virt = mv as u64;
                                                }
                                            }
                                        }
                                        if self.clipboard_shm_id != 0 && self.clipboard_shm_virt != 0 {
                                            let n = self.clipboard.len().min(MAX_CLIPBOARD_SHM_BYTES);
                                            let dst = unsafe {
                                                core::slice::from_raw_parts_mut(
                                                    self.clipboard_shm_virt as *mut u8,
                                                    n,
                                                )
                                            };
                                            dst.copy_from_slice(&self.clipboard[..n]);
                                            GuiMessage::clipboard_data_shm(
                                                1,
                                                self.clipboard_shm_id,
                                                n as u32,
                                            )
                                            .encode()
                                        } else {
                                            GuiMessage::clipboard_data(1, &self.clipboard).encode()
                                        }
                                    };
                                    app.pending.push_back(reply);
                                    return true;
                                }
                                if message.kind == MSG_FONT_GET {
                                    let (sid, len) = Self::ensure_font_shm(
                                        &mut self.font_shm_id,
                                        &mut self.font_shm_bytes,
                                    );
                                    app.pending
                                        .push_back(GuiMessage::font_data(1, sid, len).encode());
                                    return true;
                                }
                                if message.kind == MSG_COMMIT_RECT || message.kind == MSG_RESIZE_WINDOW {
                                    for row in 0..self.model.row_count() {
                                        if let Some(mut surface) = self.model.row_data(row) {
                                            if surface.kind == app.kind {
                                                surface.pixels = Image::default();
                                                self.model.set_row_data(row, surface);
                                                break;
                                            }
                                        }
                                    }
                                    if message.kind == MSG_COMMIT_RECT {
                                        pixels_updated = true;
                                    }
                                }
                                app.receive(message, display_width, display_height)
                            });
                            if !valid {
                                healthy = false;
                                dead.push(app.kind);
                                app_dead = true;
                                break;
                            }
                            activity = true;
                            if app.probe_read_only && app.shm != 0 {
                                break;
                            }
                        } else if result == libvoid::ERR_PEER_CLOSED {
                            dead.push(app.kind);
                            app_dead = true;
                            break;
                        } else if result == libvoid::ERR_WOULD_BLOCK {
                            break;
                        } else {
                            healthy = false;
                            dead.push(app.kind);
                            app_dead = true;
                            break;
                        }
                    }
                }
                if app_dead {
                    continue;
                }
                if pixels_updated {
                    if prev_commits == 0 {
                        structure_changed = true;
                    } else {
                        let mut found = false;
                        for row in 0..self.model.row_count() {
                            if let Some(mut surface) = self.model.row_data(row) {
                                if surface.kind == app.kind {
                                    surface.pixels = app.image.clone();
                                    surface.client_width = app.width as f32;
                                    surface.client_height = app.height as f32;
                                    self.model.set_row_data(row, surface);
                                    found = true;
                                    break;
                                }
                            }
                        }
                        if !found {
                            structure_changed = true;
                        }
                    }
                }
                for _ in 0..MAX_MSGS_PER_APP {
                    let Some(wire) = app.pending.front() else {
                        break;
                    };
                    let result = libvoid::ipc_send(app.child.endpoint, wire);
                    if result == PROTO_WIRE_BYTES as i64 {
                        app.pending.pop_front();
                        activity = true;
                    } else if result == libvoid::ERR_WOULD_BLOCK {
                        break;
                    } else {
                        healthy = false;
                        dead.push(app.kind);
                        break;
                    }
                }
            }
        }
        for kind in dead {
            if !self.close(kind) {
                return (false, true);
            }
            structure_changed = true;
            activity = true;
        }
        if structure_changed {
            self.refresh(ui);
        }
        (healthy, activity)
    }

}

impl Application {
    // ====== receive ======

    fn receive(&mut self, msg: GuiMessage, display_width: u32, display_height: u32) -> bool {
        if msg.kind == MSG_CREATE_WINDOW {
            if self.shm != 0
                || msg.e == 0
                || msg.f == 0
                || msg.e > display_width
                || msg.f > display_height
            {
                return false;
            }
            let bytes = u64::from(msg.e) * u64::from(msg.f) * 4;
            let mut view = libvoid::ShmView::default();
            if libvoid::shm_view(msg.a, &mut view) != 0 {
                return false;
            }
            if view.address < 0x1000_0000
                || bytes > view.bytes
                || view
                    .address
                    .checked_add(view.bytes)
                    .is_none_or(|end| end > 0x4000_0000)
            {
                let _ = libvoid::shm_unmap(msg.a);
                return false;
            }
            self.shm = msg.a;
            self.view = view;
            self.width = msg.e;
            self.height = msg.f;
            self.view_w = msg.e as f32;
            self.view_h = msg.f as f32;
            let max_x = ((display_width as f32) - (self.view_w + 2.0) - 16.0).max(0.0);
            let max_y = ((display_height as f32) - (self.view_h + 34.0) - 72.0).max(0.0);
            self.pos_x = self.pos_x.clamp(0.0, max_x);
            self.pos_y = self.pos_y.clamp(0.0, max_y);
            self.saved_x = self.pos_x;
            self.saved_y = self.pos_y;
            self.saved_w = self.view_w;
            self.saved_h = self.view_h;
            self.buffer = SharedPixelBuffer::<Rgb8Pixel>::new(self.width, self.height);
            self.image = Image::default();
            return true;
        }
        if msg.kind == MSG_RESIZE_WINDOW {
            if self.shm == 0
                || msg.a == 0
                || msg.e < 160
                || msg.f < 120
                || msg.e > display_width
                || msg.f > display_height
            {
                return false;
            }
            let bytes = u64::from(msg.e) * u64::from(msg.f) * 4;
            if msg.a != self.shm {
                let mut view = libvoid::ShmView::default();
                if libvoid::shm_view(msg.a, &mut view) != 0 {
                    return false;
                }
                if view.address < 0x1000_0000
                    || bytes > view.bytes
                    || view
                        .address
                        .checked_add(view.bytes)
                        .is_none_or(|end| end > 0x4000_0000)
                {
                    let _ = libvoid::shm_unmap(msg.a);
                    return false;
                }
                let old_shm = self.shm;
                self.shm = msg.a;
                self.view = view;
                let _ = libvoid::shm_unmap(old_shm);
            } else if bytes > self.view.bytes {
                return false;
            }
            self.width = msg.e;
            self.height = msg.f;
            self.image = Image::default();
            self.buffer = SharedPixelBuffer::new(0, 0);
            self.buffer = SharedPixelBuffer::<Rgb8Pixel>::new(self.width, self.height);
            return true;
        }
        if msg.kind != MSG_COMMIT_RECT
            || msg.win_id != 1
            || self.shm == 0
            || msg.c < 0
            || msg.d < 0
            || msg.e == 0
            || msg.f == 0
            || (msg.c as u64 + u64::from(msg.e)) > u64::from(self.width)
            || (msg.d as u64 + u64::from(msg.f)) > u64::from(self.height)
        {
            return false;
        }
        let rx = msg.c as usize;
        let ry = msg.d as usize;
        let rw = msg.e as usize;
        let rh = msg.f as usize;
        let stride = self.width as usize;
        core::sync::atomic::fence(core::sync::atomic::Ordering::Acquire);
        self.image = Image::default();
        let dst = self.buffer.make_mut_slice();
        let src_base = self.view.address as *const core::sync::atomic::AtomicU32;
        for row in ry..(ry + rh) {
            let row_off = row * stride + rx;
            let dst_row = &mut dst[row_off..row_off + rw];
            let src_row = unsafe { core::slice::from_raw_parts(src_base.add(row_off), rw) };
            for (out, src) in dst_row.iter_mut().zip(src_row.iter()) {
                let source = src.load(core::sync::atomic::Ordering::Relaxed);
                *out = Rgb8Pixel {
                    r: (source >> 16) as u8,
                    g: (source >> 8) as u8,
                    b: source as u8,
                };
            }
        }
        self.image = Image::from_rgb8(self.buffer.clone());
        if self.commits == 0 {
            if self.kind == 1 {
                let _ = libvoid::write_console(b"VoidOS desktop sysmon ready\n");
            }
            else if self.kind == 2 {
                let _ = libvoid::write_console(b"VoidOS desktop files ready\n");
            }
            else if self.kind == 3 {
                let _ = libvoid::write_console(b"VoidOS desktop calc ready\n");
            }
            else if self.kind == 0 {
                let _ = libvoid::write_console(b"VoidOS desktop terminal ready\n");
            }
        }
        self.commits += 1;
        true
    }
}
