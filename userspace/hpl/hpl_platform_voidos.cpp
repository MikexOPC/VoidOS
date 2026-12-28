#include <voidos/gui.hpp>
#include <voidos/syscall.h>

extern "C" {
    #include "hpl_platform.h"
    #include "hpl_ttf.h"
    const HplTtfFont *hpl_font_open();
    const HplTtfFont *hpl_font_open_shm(const uint8_t *data, size_t size);
    void hpl_font_close();
    [[noreturn]] void _start();
    [[noreturn]] void hpl_trap();
}

namespace {

    constexpr uint32_t MAGIC = 0x564F4944U;
    constexpr uint64_t SYS_SEND = 3;
    constexpr uint64_t SYS_RECV = 4;
    constexpr uint64_t SYS_IPC_CLOSE = 26;
    constexpr int64_t WOULD_BLOCK = -6;

    enum MessageKind : uint32_t {
        CREATE = 1,
        COMMIT = 3,
        CLOSE = 4,
        KEY = 5,
        MOUSE = 6,
        RESIZE = 9,
        SCROLL = 13,
        FONT_GET = 14,
        FONT_DATA = 15
    };

    struct Message {
        uint32_t magic = MAGIC;
        uint32_t kind;
        uint32_t window;
        uint32_t flags;
        uint64_t shm;
        uint64_t reserved;
        int32_t  x;
        int32_t  y;
        uint32_t width;
        uint32_t height;
        char     title[48];
    };

    static_assert(sizeof(Message) == 96);
    static_assert(offsetof(Message, title) == 48);

    voidos::Surface *surface;
    uint64_t         endpoint;
    HplPlatformEvent state;
    bool             managed_pixels;
    bool             first_frame = true;
    bool             dirty_valid = false;
    int32_t          dirty_x0 = 0;
    int32_t          dirty_y0 = 0;
    int32_t          dirty_x1 = 0;
    int32_t          dirty_y1 = 0;
    constexpr int32_t MAX_TEXT_INPUTS = 32;
    constexpr int32_t TEXT_INPUT_CAP = 256;
    constexpr int32_t MAX_CLIP_STACK = 16;
    constexpr int32_t MAX_SCROLL_SLOTS = 32;

    int32_t          key_ring[16];
    uint32_t         key_head = 0;
    uint32_t         key_tail = 0;
    int32_t          focused_input = -1;
    bool             click_consumed_by_input = false;
    char             input_buf[MAX_TEXT_INPUTS][TEXT_INPUT_CAP];
    int32_t          input_len[MAX_TEXT_INPUTS];
    int32_t          wheel_delta = 0;
    int32_t          clip_stack[MAX_CLIP_STACK][4];
    int32_t          clip_depth = 0;
    int32_t          scroll_y[MAX_SCROLL_SLOTS];
    uint64_t         btn_seen_mask = 0;
    uint64_t         btn_hover_mask = 0;
    bool             btn_just_drawn = true;
    uint64_t         font_shm_id = 0;

    // ====== dirty_reset ======

    void dirty_reset() {
        dirty_valid = false;
        dirty_x0 = 0;
        dirty_y0 = 0;
        dirty_x1 = 0;
        dirty_y1 = 0;
    }

    // ====== dirty_mark ======

    void dirty_mark(int32_t x, int32_t y, int32_t w, int32_t h) {
        if (w <= 0
            || h <= 0
            || state.width <= 0
            || state.height <= 0
        ) {
            return;
        }
        int32_t x0 = x < 0 ? 0 : x;
        int32_t y0 = y < 0 ? 0 : y;
        int64_t ex = static_cast<int64_t>(x) + w;
        int64_t ey = static_cast<int64_t>(y) + h;
        int32_t x1 = ex > state.width ? state.width : static_cast<int32_t>(ex);
        int32_t y1 = ey > state.height ? state.height : static_cast<int32_t>(ey);
        if (x0 >= x1
            || y0 >= y1
        ) {
            return;
        }
        if (!dirty_valid) {
            dirty_x0 = x0;
            dirty_y0 = y0;
            dirty_x1 = x1;
            dirty_y1 = y1;
            dirty_valid = true;
        } else {
            if (x0 < dirty_x0) dirty_x0 = x0;
            if (y0 < dirty_y0) dirty_y0 = y0;
            if (x1 > dirty_x1) dirty_x1 = x1;
            if (y1 > dirty_y1) dirty_y1 = y1;
        }
    }

    // ====== push_key ======

    void push_key(int32_t code) {
        uint32_t next = (key_tail + 1U) & 15U;
        if (next != key_head) {
            key_ring[key_tail] = code;
            key_tail = next;
        }
    }

    // ====== send_message ======

    bool send_message(const Message &message) {
        uint64_t start = hpl_platform_now_ms();
        for (unsigned attempt = 0; attempt < 4096; ++attempt) {
            int64_t sent = void_syscall(SYS_SEND, endpoint, reinterpret_cast<uintptr_t>(&message), sizeof(message));
            if (sent == sizeof(message)) {
                return true;
            }
            if (sent != WOULD_BLOCK
                || hpl_platform_now_ms() - start >= 250
            ) {
                return false;
            }
            void_syscall(SYS_YIELD, 0, 0, 0);
        }
        return false;
    }

    // ====== bounded ======

    int32_t bounded(int32_t value, int32_t limit) {
        if (value < 0) {
            return 0;
        }
        return value < limit ? value : limit - 1;
    }

    // ====== resize_surface ======

    bool resize_surface(const Message &request) {
        voidos::DisplayInfo display{};
        if (request.shm
            || request.width < 160
            || request.height < 120
            || request.width > 8192
            || request.height > 8192
            || !voidos::query_display(display)
            || request.width > display.Width
            || request.height > display.Height
        ) {
            return false;
        }

        voidos::Surface next;
        if (!next.create(request.width, request.height)) {
            return false;
        }
        uint64_t bytes = static_cast<uint64_t>(request.width) * request.height * sizeof(uint32_t);
        if (reinterpret_cast<uintptr_t>(next.pixels()) > 0x40000000ULL - bytes
            || !next.publish()
        ) {
            return false;
        }

        Message response{};
        response.kind = RESIZE;
        response.window = 1;
        response.width = request.width;
        response.height = request.height;
        response.shm = next.shm_id();
        if (!send_message(response)) {
            return false;
        }
        *surface = static_cast<voidos::Surface &&>(next);
        state.width = request.width;
        state.height = request.height;
        btn_seen_mask = 0;
        btn_hover_mask = 0;
        btn_just_drawn = true;
        dirty_reset();
        dirty_mark(0, 0, state.width, state.height);
        return true;
    }

    }

    extern "C" {

    // ====== hpl_entry ======

    [[noreturn, gnu::force_align_arg_pointer]] void hpl_entry(uint64_t arg) {
        constexpr uint64_t connected = 1ULL << 63;
        if (!(arg & connected)
            || arg == connected
        ) {
            hpl_trap();
        }
        voidos::Surface storage;
        surface = &storage;
        endpoint = arg & ~connected;
        _start();
    }

    // ====== hpl_platform_now_ms ======

    uint64_t hpl_platform_now_ms() {
        voidos::DisplayInfo info{};
        if (!voidos::query_display(info)) {
            hpl_trap();
        }
        return info.UptimeMs;
    }

    // ====== hpl_platform_open ======

    int32_t hpl_platform_open(const char *title, int32_t width, int32_t height, uint32_t **out_pixels) {
        if (!out_pixels) {
            return 0;
        }
        *out_pixels = nullptr;
        voidos::DisplayInfo info{};
        if (!surface
            || surface->valid()
            || !endpoint
            || !title
            || width <= 0
            || height <= 0
            || width > 8192
            || height > 8192
            || !voidos::query_display(info)
            || static_cast<uint32_t>(width) > info.Width
            || static_cast<uint32_t>(height) > info.Height
            || !surface->create(width, height)
        ) {
            return 0;
        }

        Message create{};
        create.kind = CREATE;
        create.shm = surface->shm_id();
        create.width = width;
        create.height = height;
        for (size_t i = 0; i + 1 < sizeof(create.title) && title[i]; ++i) {
            create.title[i] = title[i];
        }

        uint64_t bytes = static_cast<uint64_t>(width) * height * sizeof(uint32_t);
        if (reinterpret_cast<uintptr_t>(surface->pixels()) > 0x40000000ULL - bytes
            || !surface->publish()
            || !send_message(create)
        ) {
            surface->release();
            return 0;
        }
        first_frame = true;
        dirty_reset();
        key_head = 0;
        key_tail = 0;
        btn_seen_mask = 0;
        btn_hover_mask = 0;
        btn_just_drawn = true;
        // Request shared read-only font SHM from compositor (falls back to disk if absent).
        Message font_req{};
        font_req.kind = FONT_GET;
        font_req.window = 1;
        if (send_message(font_req)) {
            uint64_t wait_start = hpl_platform_now_ms();
            for (unsigned attempt = 0; attempt < 256; ++attempt) {
                Message reply{};
                int64_t got = void_syscall(SYS_RECV, endpoint, reinterpret_cast<uintptr_t>(&reply), sizeof(reply));
                if (got == WOULD_BLOCK) {
                    if (hpl_platform_now_ms() - wait_start >= 500) {
                        break;
                    }
                    void_syscall(SYS_YIELD, 0, 0, 0);
                    continue;
                }
                if (got == sizeof(reply)
                    && reply.magic == MAGIC
                    && reply.kind == FONT_DATA
                ) {
                    if (reply.shm != 0
                        && reply.width > 0
                        && reply.width <= HPL_TTF_MAX_FILE_BYTES
                    ) {
                        struct ShmView {
                            uint64_t address;
                            uint64_t bytes;
                        } view{};
                        if (void_syscall(SYS_SHM_VIEW, reply.shm, reinterpret_cast<uintptr_t>(&view), 0) == 0
                            && view.address >= 0x10000000ULL
                            && reply.width <= view.bytes
                            && view.address <= 0x40000000ULL - view.bytes
                            && hpl_font_open_shm(reinterpret_cast<const uint8_t *>(view.address), reply.width) != nullptr
                        ) {
                            font_shm_id = reply.shm;
                        } else {
                            (void)void_syscall(SYS_SHM_UNMAP, reply.shm, 0, 0);
                        }
                    }
                    break;
                }
                break;
            }
        }
        state = {};
        state.mouse_x = -1;
        state.mouse_y = -1;
        state.width = width;
        state.height = height;
        *out_pixels = surface->pixels();
        return 1;
    }

    // ====== hpl_platform_poll_event ======

    int32_t hpl_platform_poll_event(HplPlatformEvent *out_event) {
        if (!surface
            || !surface->valid()
            || !out_event
        ) {
            return 0;
        }

        state.mouse_clicked = 0;
        Message msg{};
        int64_t count = void_syscall(SYS_RECV, endpoint, reinterpret_cast<uintptr_t>(&msg), sizeof(msg));
        if (count == WOULD_BLOCK) {
            *out_event = state;
            return 0;
        }
        if (count != sizeof(msg)
            || msg.magic != MAGIC
            || msg.window != 1
        ) {
            if (count < 0) {
                state.should_close = 1;
                *out_event = state;
                return 1;
            }
            hpl_platform_close();
            hpl_trap();
        }
        if (msg.kind == CLOSE) {
            state.should_close = 1;
        }
        else if (msg.kind == KEY) {
            uint32_t scalar = msg.height;
            if (scalar >= 32U && scalar <= 126U) {
                push_key(static_cast<int32_t>(scalar));
            } else if (scalar == 0x0A || scalar == 0x0D) {
                push_key(13);
            } else if (scalar == 0x08 || scalar == 0x7F) {
                push_key(8);
            } else if (scalar == 0x1B) {
                push_key(27);
            }
        }
        else if (msg.kind == MOUSE) {
            bool inside = msg.x >= 0
                && msg.y >= 0
                && msg.x < state.width
                && msg.y < state.height;
            state.mouse_x = inside ? msg.x : -1;
            state.mouse_y = inside ? msg.y : -1;
            int32_t down = msg.flags & 1U;
            state.mouse_clicked = inside && down && !state.mouse_down;
            state.mouse_down = down;
        }
        else if (msg.kind == SCROLL) {
            wheel_delta += static_cast<int32_t>(msg.width) * 32;
        }
        else if (msg.kind == RESIZE
            && managed_pixels
            && !resize_surface(msg)
        ) {
            hpl_trap();
        }
        *out_event = state;
        return 1;
    }

    // ====== hpl_platform_present ======

    void hpl_platform_present(const uint32_t *pixels, int32_t width, int32_t height) {
        if (!surface
            || !surface->valid()
            || pixels != surface->pixels()
            || width != state.width
            || height != state.height
        ) {
            hpl_trap();
        }
        if (!dirty_valid
            || dirty_x1 <= dirty_x0
            || dirty_y1 <= dirty_y0
        ) {
            return;
        }
        Message commit{};
        commit.kind = COMMIT;
        commit.window = 1;
        commit.x = dirty_x0;
        commit.y = dirty_y0;
        commit.width = static_cast<uint32_t>(dirty_x1 - dirty_x0);
        commit.height = static_cast<uint32_t>(dirty_y1 - dirty_y0);
        dirty_reset();
        if (!send_message(commit)) {
            hpl_platform_close();
            hpl_trap();
        }
    }

    // ====== hpl_platform_close ======

    void hpl_platform_close() {
        managed_pixels = false;
        hpl_font_close();
        if (font_shm_id) {
            (void)void_syscall(SYS_SHM_UNMAP, font_shm_id, 0, 0);
            font_shm_id = 0;
        }
        if (surface) {
            surface->release();
        }
        if (endpoint) {
            void_syscall(SYS_IPC_CLOSE, endpoint, 0, 0);
            endpoint = 0;
        }
        state = {};
    }

    // ====== hpl_ui_open ======

    void hpl_ui_open(const char *title, int32_t width, int32_t height) {
        uint32_t *pixels = nullptr;
        if (!hpl_platform_open(title, width, height, &pixels)) {
            hpl_trap();
        }
        managed_pixels = true;
    }

    // ====== hpl_ui_frame ======

    int32_t hpl_ui_frame() {
        click_consumed_by_input = false;
        clip_depth = 0;
        wheel_delta = 0;
        HplPlatformEvent event{};
        if (first_frame) {
            first_frame = false;
            hpl_platform_poll_event(&event);
            return state.width > 0 && !event.should_close;
        }
        bool got_event = false;
        int32_t start_w = state.width;
        int32_t start_h = state.height;
        for (;;) {
            if (hpl_platform_poll_event(&event)) {
                got_event = true;
                if (event.should_close
                    || event.mouse_clicked
                    || key_head != key_tail
                    || state.width != start_w
                    || state.height != start_h
                ) {
                    break;
                }
                continue;
            }
            if (got_event) {
                break;
            }
            void_syscall(SYS_SLEEP_MS, 16, 0, 0);
        }
        return state.width > 0 && !event.should_close;
    }

    // ====== hpl_ui_width ======

    int32_t hpl_ui_width() {
        return state.width;
    }

    // ====== hpl_ui_height ======

    int32_t hpl_ui_height() {
        return state.height;
    }

    // ====== hpl_ui_clear ======

    void hpl_ui_clear(uint32_t rgb) {
        if (!surface
            || !surface->valid()
            || state.width <= 0
            || state.height <= 0
        ) {
            return;
        }
        uint32_t argb = 0xFF000000U | rgb;
        uint32_t *dst = surface->pixels();
        size_t count = static_cast<size_t>(state.width) * static_cast<size_t>(state.height);
        for (size_t i = 0; i < count; ++i) {
            dst[i] = argb;
        }
        dirty_mark(0, 0, state.width, state.height);
        btn_seen_mask = 0;
        btn_hover_mask = 0;
        btn_just_drawn = true;
    }

    // ====== point_in_clip ======

    static bool point_in_clip(int32_t x, int32_t y) {
        if (clip_depth <= 0) {
            return x >= 0 && y >= 0 && x < state.width && y < state.height;
        }
        const int32_t *c = clip_stack[clip_depth - 1];
        return x >= c[0] && y >= c[1] && x < c[2] && y < c[3];
    }

    // ====== hpl_ui_clip_push ======

    void hpl_ui_clip_push(int32_t x, int32_t y, int32_t w, int32_t h) {
        if (clip_depth >= MAX_CLIP_STACK) return;
        int32_t x0 = x < 0 ? 0 : x;
        int32_t y0 = y < 0 ? 0 : y;
        int32_t x1 = x + w > state.width ? state.width : x + w;
        int32_t y1 = y + h > state.height ? state.height : y + h;
        if (clip_depth > 0) {
            const int32_t *p = clip_stack[clip_depth - 1];
            if (x0 < p[0]) x0 = p[0];
            if (y0 < p[1]) y0 = p[1];
            if (x1 > p[2]) x1 = p[2];
            if (y1 > p[3]) y1 = p[3];
        }
        if (x1 < x0) x1 = x0;
        if (y1 < y0) y1 = y0;
        int32_t *dst = clip_stack[clip_depth++];
        dst[0] = x0; dst[1] = y0; dst[2] = x1; dst[3] = y1;
    }

    // ====== hpl_ui_clip_pop ======

    void hpl_ui_clip_pop() {
        if (clip_depth > 0) --clip_depth;
    }

    // ====== hpl_ui_scroll_get ======

    int32_t hpl_ui_scroll_get(int32_t id) {
        return (id >= 0 && id < MAX_SCROLL_SLOTS) ? scroll_y[id] : 0;
    }

    // ====== hpl_ui_scroll_set ======

    void hpl_ui_scroll_set(int32_t id, int32_t offset) {
        if (id >= 0 && id < MAX_SCROLL_SLOTS) scroll_y[id] = offset < 0 ? 0 : offset;
    }

    // ====== hpl_ui_rect ======

    void hpl_ui_rect(
        int32_t x, int32_t y, int32_t width, int32_t height,
        uint32_t bg, int32_t border, uint32_t edge, int32_t radius
    ) {
        if (width <= 0
            || height <= 0
            || width > 8192
            || height > 8192
            || x <= -width
            || y <= -height
            || x >= state.width
            || y >= state.height
        ) {
            return;
        }
        int32_t cx0 = clip_depth > 0 ? clip_stack[clip_depth - 1][0] : 0;
        int32_t cy0 = clip_depth > 0 ? clip_stack[clip_depth - 1][1] : 0;
        int32_t cx1 = clip_depth > 0 ? clip_stack[clip_depth - 1][2] : state.width;
        int32_t cy1 = clip_depth > 0 ? clip_stack[clip_depth - 1][3] : state.height;
        if (cx0 >= cx1 || cy0 >= cy1) return;
        int32_t half = (width < height ? width : height) / 2;
        radius = bounded(radius, half + 1);
        border = bounded(border, half + 1);
        uint32_t stride = surface->stride();
        voidos::Canvas canvas(
            surface->pixels() + static_cast<size_t>(cy0) * stride + static_cast<size_t>(cx0),
            static_cast<uint32_t>(cx1 - cx0),
            static_cast<uint32_t>(cy1 - cy0),
            stride
        );
        int32_t rx = x - cx0;
        int32_t ry = y - cy0;
        if (border) {
            canvas.fill_rounded_rect({rx, ry, width, height}, radius, voidos::Color(edge | 0xFF000000U));
        }
        canvas.fill_rounded_rect(
            {rx + border, ry + border, width - 2 * border, height - 2 * border},
            radius > border ? radius - border : 0, voidos::Color(bg | 0xFF000000U)
        );
        dirty_mark(x > cx0 ? x : cx0, y > cy0 ? y : cy0, width, height);
        btn_just_drawn = true;
    }

    // ====== hpl_ui_button ======

    int32_t hpl_ui_button(
        int32_t id, int32_t x, int32_t y, int32_t width, int32_t height,
        uint32_t bg, uint32_t hover, int32_t border, uint32_t edge,
        uint32_t hover_edge, int32_t radius
    ) {
        bool inside = point_in_clip(state.mouse_x, state.mouse_y)
            && state.mouse_x >= x
            && state.mouse_y >= y
            && state.mouse_x < static_cast<int64_t>(x) + width
            && state.mouse_y < static_cast<int64_t>(y) + height;
        bool tracked = id >= 0 && id < 64;
        uint64_t bit = tracked ? (1ULL << id) : 0ULL;
        bool seen = tracked && ((btn_seen_mask & bit) != 0ULL);
        bool prev_inside = tracked && ((btn_hover_mask & bit) != 0ULL);
        if (!tracked || !seen || inside != prev_inside) {
            hpl_ui_rect(x, y, width, height, inside ? hover : bg, border, inside ? hover_edge : edge, radius);
            if (tracked) {
                btn_seen_mask |= bit;
                if (inside) btn_hover_mask |= bit;
                else btn_hover_mask &= ~bit;
            }
            btn_just_drawn = true;
        } else {
            btn_just_drawn = false;
        }
        if (inside
            && state.mouse_clicked
        ) {
            state.mouse_clicked = 0;
            return 1;
        }
        return 0;
    }

    // ====== blend_pixel ======

    static void blend_pixel(int32_t x, int32_t y, uint32_t rgb, uint32_t alpha, void *user) {
        if (!user
            || !point_in_clip(x, y)
            || alpha == 0U
            || alpha > 255U
        ) {
            return;
        }
        uint32_t *dst = static_cast<uint32_t *>(user) + static_cast<size_t>(y) * static_cast<size_t>(state.width) + static_cast<size_t>(x);
        if (alpha == 255U) {
            *dst = 0xFF000000U | (rgb & 0xFFFFFFU);
            return;
        }
        uint32_t bg = *dst;
        uint32_t inv = 255U - alpha;
        uint32_t sr = (rgb >> 16) & 0xFFU;
        uint32_t sg = (rgb >> 8) & 0xFFU;
        uint32_t sb = rgb & 0xFFU;
        uint32_t dr = (bg >> 16) & 0xFFU;
        uint32_t dg = (bg >> 8) & 0xFFU;
        uint32_t db = bg & 0xFFU;
        uint32_t r = (sr * alpha + dr * inv + 127U) / 255U;
        uint32_t g = (sg * alpha + dg * inv + 127U) / 255U;
        uint32_t b = (sb * alpha + db * inv + 127U) / 255U;
        *dst = 0xFF000000U | (r << 16) | (g << 8) | b;
    }

    // ====== hpl_ui_text ======

    void hpl_ui_text(
        int32_t x, int32_t y, int32_t width, int32_t height,
        const char *text, uint32_t color, int32_t align,
        const char *, int32_t size, int32_t weight
    ) {
        if (!text
            || width <= 0
            || height <= 0
            || width > 8192
            || height > 8192
            || x <= -width
            || y <= -height
            || x >= state.width
            || y >= state.height
        ) {
            return;
        }
        const auto *font = hpl_font_open();
        if (!font
            || size < 1
            || size > HPL_TTF_MAX_GLYPH_PX
        ) {
            hpl_trap();
        }
        if (align == 1 && !btn_just_drawn) {
            btn_just_drawn = true;
            return;
        }
        btn_just_drawn = true;
        int32_t length = hpl_ttf_measure_text(font, text, size);
        if (length > 0
            && length < width
        ) {
            int32_t offset = align == 1 ? (width - length) / 2 : (align == 2 ? width - length : 0);
            x += offset;
            width -= offset;
        }
        int32_t line_h = hpl_ttf_line_height(font, size);
        if (line_h > 0
            && line_h < height
        ) {
            y += (height - line_h) / 2;
        }
        HplTtfStyle style{weight, 0, 0, 0};
        hpl_ttf_draw_text_styled(font, x, y, width, text, size, color, style, blend_pixel, surface->pixels());
        dirty_mark(x, y, width, height);
        btn_just_drawn = true;
    }

    // ====== hpl_ui_shadow ======

    void hpl_ui_shadow(int32_t x, int32_t y, int32_t width, int32_t height, int32_t radius, int32_t blur) {
        if (!surface
            || width <= 0
            || height <= 0
            || blur <= 0
            || width > 8192
            || height > 8192
        ) {
            return;
        }
        int32_t spread = blur > 12 ? 12 : blur;
        int32_t dy = spread / 3;
        int32_t half = (width < height ? width : height) / 2;
        radius = bounded(radius, half + 1);
        voidos::Canvas canvas(*surface);
        canvas.fill_rounded_rect({x, y + dy, width, height}, radius, voidos::Color(0x28000000U));
        dirty_mark(x, y + dy, width, height);
    }

    // ====== hpl_ui_text_int ======

    void hpl_ui_text_int(
        int32_t x, int32_t y, int32_t width, int32_t height,
        const char *fmt, int32_t value, uint32_t color, int32_t align,
        const char *font_name, int32_t size, int32_t weight
    ) {
        if (!fmt) {
            return;
        }
        char num[16];
        int n = 0;
        uint32_t mag = 0U;
        bool neg = value < 0;
        mag = neg ? (0U - static_cast<uint32_t>(value)) : static_cast<uint32_t>(value);
        if (mag == 0U) {
            num[n++] = '0';
        } else {
            char rev[12];
            int r = 0;
            while (mag > 0U && r < 12) {
                rev[r++] = static_cast<char>('0' + (mag % 10U));
                mag /= 10U;
            }
            if (neg) {
                num[n++] = '-';
            }
            while (r > 0 && n < 15) {
                num[n++] = rev[--r];
            }
        }
        num[n] = '\0';

        char out[128];
        int oi = 0;
        bool replaced = false;
        for (int i = 0; fmt[i] != '\0' && oi + 1 < 128; ++i) {
            if (!replaced && fmt[i] == '%' && fmt[i + 1] == 'd') {
                for (int k = 0; k < n && oi + 1 < 128; ++k) {
                    out[oi++] = num[k];
                }
                replaced = true;
                ++i;
                continue;
            }
            out[oi++] = fmt[i];
        }
        out[oi] = '\0';
        hpl_ui_text(x, y, width, height, out, color, align, font_name, size, weight);
    }

    // ====== hpl_ui_poll_key ======

    int32_t hpl_ui_poll_key() {
        if (key_head == key_tail) {
            return 0;
        }
        int32_t code = key_ring[key_head];
        key_head = (key_head + 1U) & 15U;
        return code;
    }

    // ====== hpl_ui_input_get ======

    const char *hpl_ui_input_get(int32_t id) {
        if (id < 0
            || id >= MAX_TEXT_INPUTS
        ) {
            return "";
        }
        return input_buf[id];
    }

    // ====== hpl_ui_input_set ======

    void hpl_ui_input_set(int32_t id, const char *text) {
        if (id < 0
            || id >= MAX_TEXT_INPUTS
        ) {
            return;
        }
        if (!text) {
            input_buf[id][0] = '\0';
            input_len[id] = 0;
            return;
        }
        int32_t n = 0;
        while (text[n] != '\0'
            && n + 1 < TEXT_INPUT_CAP
        ) {
            input_buf[id][n] = text[n];
            ++n;
        }
        input_buf[id][n] = '\0';
        input_len[id] = n;
    }

    // ====== hpl_ui_input_focused ======

    int32_t hpl_ui_input_focused(int32_t id) {
        if (id < 0
            || id >= MAX_TEXT_INPUTS
        ) {
            return 0;
        }
        return focused_input == id ? 1 : 0;
    }

    // ====== hpl_ui_text_input ======

    int32_t hpl_ui_text_input(
        int32_t id, int32_t x, int32_t y, int32_t width, int32_t height,
        uint32_t bg, uint32_t focus_bg, int32_t border, uint32_t border_color,
        uint32_t focus_border_color, int32_t radius,
        const char *placeholder, uint32_t text_color, uint32_t placeholder_color,
        const char *font_name, int32_t font_size, int32_t font_weight
    ) {
        int32_t flags = 0;
        bool inside = state.mouse_x >= x
            && state.mouse_x < x + width
            && state.mouse_y >= y
            && state.mouse_y < y + height;
        if (id >= 0
            && id < MAX_TEXT_INPUTS
        ) {
            if (inside
                && state.mouse_clicked
            ) {
                focused_input = id;
                click_consumed_by_input = true;
            }
            if (focused_input == id) {
                int32_t k = 0;
                while ((k = hpl_ui_poll_key()) != 0) {
                    if (k == 27) {
                        focused_input = -1;
                        break;
                    } else if (k == 13
                        || k == 10
                    ) {
                        flags |= 2;
                    } else if (k == 8) {
                        if (input_len[id] > 0) {
                            --input_len[id];
                            input_buf[id][input_len[id]] = '\0';
                            flags |= 1;
                        }
                    } else if (k >= 32
                        && k <= 126
                    ) {
                        if (input_len[id] + 1 < TEXT_INPUT_CAP) {
                            input_buf[id][input_len[id]] = static_cast<char>(k);
                            ++input_len[id];
                            input_buf[id][input_len[id]] = '\0';
                            flags |= 1;
                        }
                    }
                }
            }
        }
        bool focused = id >= 0
            && id < MAX_TEXT_INPUTS
            && focused_input == id;
        uint32_t draw_bg = focused ? focus_bg : bg;
        uint32_t draw_bc = focused ? focus_border_color : border_color;
        int32_t draw_bd = focused && border < 2 ? 2 : border;
        hpl_ui_rect(x, y, width, height, draw_bg, draw_bd, draw_bc, radius);

        const char *text = (id >= 0 && id < MAX_TEXT_INPUTS) ? input_buf[id] : "";
        bool has_text = text[0] != '\0';
        const char *shown = has_text ? text : (placeholder ? placeholder : "");
        uint32_t col = has_text ? text_color : placeholder_color;
        int32_t fsize = font_size > 0 ? font_size : 16;
        int32_t pad_x = width >= 20 ? 8 : (width / 4);
        if (shown[0] != '\0'
            && width > pad_x * 2
        ) {
            hpl_ui_text(x + pad_x, y, width - pad_x * 2, height, shown, col, 0, font_name, fsize, font_weight);
        }
        if (focused
            && (((hpl_platform_now_ms() / 500U) & 1U) == 0U)
        ) {
            const auto *font = hpl_font_open();
            int32_t tw = (has_text && font) ? hpl_ttf_measure_text(font, text, fsize) : 0;
            int32_t cx = x + pad_x + tw + 1;
            int32_t max_cx = x + width - pad_x;
            if (cx > max_cx) {
                cx = max_cx;
            }
            int32_t ch = fsize + 2;
            if (ch > height - 6) {
                ch = height - 6;
            }
            if (ch > 2) {
                int32_t cy = y + (height - ch) / 2;
                hpl_ui_rect(cx, cy, 2, ch, text_color, 0, text_color, 0);
            }
        }
        return flags;
    }

    // ====== hpl_ui_scroll_begin ======

    int32_t hpl_ui_scroll_begin(int32_t id, int32_t x, int32_t y, int32_t w, int32_t h, int32_t content_h) {
        int32_t max_scroll = content_h > h ? (content_h - h) : 0;
        int32_t off = 0;
        if (id >= 0 && id < MAX_SCROLL_SLOTS) {
            bool inside = state.mouse_x >= x && state.mouse_x < x + w
                && state.mouse_y >= y && state.mouse_y < y + h;
            if (wheel_delta != 0 && inside) {
                scroll_y[id] -= wheel_delta;
                wheel_delta = 0;
            }
            if (scroll_y[id] < 0) scroll_y[id] = 0;
            if (scroll_y[id] > max_scroll) scroll_y[id] = max_scroll;
            off = scroll_y[id];
        }
        hpl_ui_clip_push(x, y, w, h);
        return off;
    }

    // ====== hpl_ui_scroll_end ======

    void hpl_ui_scroll_end(int32_t id, int32_t x, int32_t y, int32_t w, int32_t h, int32_t content_h) {
        hpl_ui_clip_pop();
        if (content_h <= h || w < 10 || h < 12) return;
        int32_t max_scroll = content_h - h;
        int32_t off = (id >= 0 && id < MAX_SCROLL_SLOTS) ? scroll_y[id] : 0;
        int32_t thumb_h = static_cast<int32_t>((static_cast<int64_t>(h) * h) / content_h);
        if (thumb_h < 20) thumb_h = 20;
        if (thumb_h > h) thumb_h = h;
        int32_t track = h - thumb_h;
        int32_t thumb_y = y + (max_scroll > 0 ? static_cast<int32_t>((static_cast<int64_t>(off) * track) / max_scroll) : 0);
        hpl_ui_rect(x + w - 7, thumb_y, 5, thumb_h, 0x94A3B8U, 0, 0x94A3B8U, 2);
    }

    // ====== hpl_ui_present ======

    void hpl_ui_present() {
        if (state.mouse_clicked
            && !click_consumed_by_input
        ) {
            focused_input = -1;
        }
        hpl_platform_present(surface->pixels(), state.width, state.height);
    }

    // ====== hpl_ui_close ======

    void hpl_ui_close() {
        hpl_platform_close();
    }
}
