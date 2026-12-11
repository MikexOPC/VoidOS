#include "../include/voidos/gui.hpp"
#include "../include/voidos/syscall.h"

namespace voidos {

// ====== blend_argb ======

uint32_t blend_argb(uint32_t dst_argb, Color src) {
    uint32_t a = src.alpha();
    if (a == 255U) {
        return src.Argb;
    }
    if (a == 0U) {
        return dst_argb;
    }
    uint32_t inv = 255U - a;
    uint32_t dr = (dst_argb >> 16) & 0xFFU;
    uint32_t dg = (dst_argb >> 8) & 0xFFU;
    uint32_t db = dst_argb & 0xFFU;

    uint32_t r = (src.red() * a + dr * inv + 127U) / 255U;
    uint32_t g = (src.green() * a + dg * inv + 127U) / 255U;
    uint32_t b = (src.blue() * a + db * inv + 127U) / 255U;
    return 0xFF000000U | (r << 16) | (g << 8) | b;
}

// ====== Surface ======

Surface::~Surface() {
    release();
}

Surface::Surface(Surface &&other) noexcept
    : pixels_(other.pixels_),
      shm_id_(other.shm_id_),
      width_(other.width_),
      height_(other.height_) {
    other.pixels_ = nullptr;
    other.shm_id_ = 0ULL;
    other.width_ = 0U;
    other.height_ = 0U;
}

Surface &Surface::operator=(Surface &&other) noexcept {
    if (this != &other) {
        release();
        pixels_ = other.pixels_;
        shm_id_ = other.shm_id_;
        width_ = other.width_;
        height_ = other.height_;
        other.pixels_ = nullptr;
        other.shm_id_ = 0ULL;
        other.width_ = 0U;
        other.height_ = 0U;
    }
    return *this;
}

bool Surface::create(uint32_t width, uint32_t height) {
    release();
    if (width == 0U
        || height == 0U
        || width > 8192U
        || height > 8192U
    ) {
        return false;
    }
    uint64_t bytes = static_cast<uint64_t>(width) * static_cast<uint64_t>(height) * 4ULL;
    uint64_t pages = (bytes + 4095ULL) / 4096ULL;
    int64_t id = void_syscall(SYS_SHM_CREATE, pages, 0UL, 0UL);
    if (id <= 0) {
        return false;
    }
    int64_t addr = void_syscall(SYS_SHM_MAP, static_cast<uint64_t>(id), 0UL, 0UL);
    if (addr < 0x10000000LL) {
        return false;
    }
    pixels_ = reinterpret_cast<uint32_t *>(static_cast<uintptr_t>(addr));
    shm_id_ = static_cast<uint64_t>(id);
    width_ = width;
    height_ = height;
    return true;
}

void Surface::release() {
    if (shm_id_ != 0ULL) {
        (void)void_syscall(SYS_SHM_UNMAP, shm_id_, 0UL, 0UL);
    }
    pixels_ = nullptr;
    shm_id_ = 0ULL;
    width_ = 0U;
    height_ = 0U;
}

bool Surface::publish() const {
    if (!valid()) {
        return false;
    }
    return void_syscall(SYS_SHM_PUBLISH, shm_id_, 0UL, 0UL) == 0;
}

// ====== Canvas ======

Canvas::Canvas(uint32_t *pixels, uint32_t width, uint32_t height, uint32_t stride)
    : pixels_(pixels),
      width_(width),
      height_(height),
      stride_(stride >= width ? stride : width) {}

Canvas::Canvas(Surface &surface)
    : pixels_(surface.pixels()),
      width_(surface.width()),
      height_(surface.height()),
      stride_(surface.stride()) {}

void Canvas::clear(Color color) {
    if (pixels_ == nullptr
        || width_ == 0U
        || height_ == 0U
    ) {
        return;
    }
    for (uint32_t y = 0U; y < height_; ++y) {
        uint32_t *row = pixels_ + static_cast<size_t>(y) * stride_;
        for (uint32_t x = 0U; x < width_; ++x) {
            row[x] = color.Argb;
        }
    }
}

void Canvas::put_pixel(int32_t x, int32_t y, Color color) {
    if (pixels_ == nullptr
        || x < 0
        || y < 0
        || static_cast<uint32_t>(x) >= width_
        || static_cast<uint32_t>(y) >= height_
    ) {
        return;
    }
    size_t idx = static_cast<size_t>(y) * stride_ + static_cast<size_t>(x);
    pixels_[idx] = blend_argb(pixels_[idx], color);
}

void Canvas::fill_rect(Rect rect, Color color) {
    if (pixels_ == nullptr
        || rect.W <= 0
        || rect.H <= 0
    ) {
        return;
    }
    int64_t x0 = rect.X;
    int64_t y0 = rect.Y;
    int64_t x1 = x0 + rect.W;
    int64_t y1 = y0 + rect.H;
    if (x0 < 0) { x0 = 0; }
    if (y0 < 0) { y0 = 0; }
    if (x1 > static_cast<int64_t>(width_)) { x1 = static_cast<int64_t>(width_); }
    if (y1 > static_cast<int64_t>(height_)) { y1 = static_cast<int64_t>(height_); }
    if (x0 >= x1
        || y0 >= y1
    ) {
        return;
    }

    uint8_t alpha = color.alpha();
    for (int64_t y = y0; y < y1; ++y) {
        uint32_t *row = pixels_ + static_cast<size_t>(y) * stride_;
        if (alpha == 255U) {
            for (int64_t x = x0; x < x1; ++x) {
                row[x] = color.Argb;
            }
        } else if (alpha > 0U) {
            for (int64_t x = x0; x < x1; ++x) {
                row[x] = blend_argb(row[x], color);
            }
        }
    }
}

void Canvas::stroke_rect(Rect rect, int32_t thickness, Color color) {
    if (thickness <= 0
        || rect.W <= 0
        || rect.H <= 0
    ) {
        return;
    }
    int64_t t2 = static_cast<int64_t>(thickness) * 2LL;
    if (t2 >= static_cast<int64_t>(rect.W)
        || t2 >= static_cast<int64_t>(rect.H)
    ) {
        fill_rect(rect, color);
        return;
    }
    int32_t inner_h = static_cast<int32_t>(static_cast<int64_t>(rect.H) - t2);
    fill_rect({rect.X, rect.Y, rect.W, thickness}, color);
    fill_rect({rect.X, rect.Y + rect.H - thickness, rect.W, thickness}, color);
    fill_rect({rect.X, rect.Y + thickness, thickness, inner_h}, color);
    fill_rect({rect.X + rect.W - thickness, rect.Y + thickness, thickness, inner_h}, color);
}

void Canvas::fill_rounded_rect(Rect rect, int32_t radius, Color color) {
    if (pixels_ == nullptr
        || rect.W <= 0
        || rect.H <= 0
    ) {
        return;
    }
    int32_t max_r = (rect.W < rect.H ? rect.W : rect.H) / 2;
    if (radius <= 0) {
        fill_rect(rect, color);
        return;
    }
    if (radius > max_r) {
        radius = max_r;
    }

    fill_rect({rect.X + radius, rect.Y, rect.W - 2 * radius, rect.H}, color);
    fill_rect({rect.X, rect.Y + radius, radius, rect.H - 2 * radius}, color);
    fill_rect({rect.X + rect.W - radius, rect.Y + radius, radius, rect.H - 2 * radius}, color);

    int64_t r2 = static_cast<int64_t>(radius) * static_cast<int64_t>(radius);
    for (int32_t dy = 0; dy < radius; ++dy) {
        int64_t cy = static_cast<int64_t>(radius - 1 - dy);
        for (int32_t dx = 0; dx < radius; ++dx) {
            int64_t cx = static_cast<int64_t>(radius - 1 - dx);
            if (cx * cx + cy * cy <= r2) {
                put_pixel(rect.X + dx, rect.Y + dy, color);
                put_pixel(rect.X + rect.W - 1 - dx, rect.Y + dy, color);
                put_pixel(rect.X + dx, rect.Y + rect.H - 1 - dy, color);
                put_pixel(rect.X + rect.W - 1 - dx, rect.Y + rect.H - 1 - dy, color);
            }
        }
    }
}

void Canvas::blit(
    int32_t dst_x,
    int32_t dst_y,
    const uint32_t *src,
    uint32_t src_w,
    uint32_t src_h,
    uint32_t src_stride
) {
    if (pixels_ == nullptr
        || src == nullptr
        || src_w == 0U
        || src_h == 0U
    ) {
        return;
    }
    if (src_stride < src_w) {
        src_stride = src_w;
    }
    for (uint32_t sy = 0U; sy < src_h; ++sy) {
        int64_t dy = static_cast<int64_t>(dst_y) + static_cast<int64_t>(sy);
        if (dy < 0
            || dy >= static_cast<int64_t>(height_)
        ) {
            continue;
        }
        const uint32_t *srow = src + static_cast<size_t>(sy) * src_stride;
        uint32_t *drow = pixels_ + static_cast<size_t>(dy) * stride_;
        for (uint32_t sx = 0U; sx < src_w; ++sx) {
            int64_t dx = static_cast<int64_t>(dst_x) + static_cast<int64_t>(sx);
            if (dx >= 0
                && dx < static_cast<int64_t>(width_)
            ) {
                drow[dx] = srow[sx];
            }
        }
    }
}

// ====== Display & Input syscalls ======

bool query_display(DisplayInfo &out) {
    return void_syscall(SYS_DISPLAY_INFO, reinterpret_cast<uintptr_t>(&out), 0UL, 0UL) == 0;
}

bool poll_input(InputEvent &out) {
    return void_syscall(SYS_INPUT_POLL, reinterpret_cast<uintptr_t>(&out), 0UL, 0UL) > 0;
}

int64_t wait_gui(uint64_t timeout_ms) {
    return void_syscall(SYS_GUI_WAIT, timeout_ms, 0UL, 0UL);
}

} // namespace voidos
