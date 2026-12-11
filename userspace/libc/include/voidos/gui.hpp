#ifndef VOIDC_VOIDOS_GUI_HPP
#define VOIDC_VOIDOS_GUI_HPP

#include <stddef.h>
#include <stdint.h>

namespace voidos {

// ====== ABI structures (match arch/x86/kernel/process/gui.h) ======

struct DisplayInfo {
    uint32_t Width;
    uint32_t Height;
    uint32_t Stride;
    uint32_t Format;
    uint64_t UptimeMs;
    uint64_t OwnerPid;
    uint64_t BackbufferShmId;
    uint64_t RtcPacked;
};

static_assert(sizeof(DisplayInfo) == 48U, "DisplayInfo ABI size");

struct InputEvent {
    uint32_t Kind;
    uint32_t Flags;
    uint32_t Code;
    uint32_t Value;
    int32_t  DeltaX;
    int32_t  DeltaY;
};

static_assert(sizeof(InputEvent) == 24U, "InputEvent ABI size");

// ====== Color ======

struct Color {
    uint32_t Argb;

    constexpr Color() : Argb(0xFF000000U) {}
    constexpr explicit Color(uint32_t argb) : Argb(argb) {}

    static constexpr Color rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255U) {
        return Color(
            (static_cast<uint32_t>(a) << 24)
            | (static_cast<uint32_t>(r) << 16)
            | (static_cast<uint32_t>(g) << 8)
            | static_cast<uint32_t>(b)
        );
    }

    constexpr uint8_t alpha() const { return static_cast<uint8_t>((Argb >> 24) & 0xFFU); }
    constexpr uint8_t red() const   { return static_cast<uint8_t>((Argb >> 16) & 0xFFU); }
    constexpr uint8_t green() const { return static_cast<uint8_t>((Argb >> 8) & 0xFFU); }
    constexpr uint8_t blue() const  { return static_cast<uint8_t>(Argb & 0xFFU); }
};

uint32_t blend_argb(uint32_t dst_argb, Color src);

// ====== Rect ======

struct Rect {
    int32_t X;
    int32_t Y;
    int32_t W;
    int32_t H;
};

// ====== Surface (RAII SHM backing store) ======

class Surface {
public:
    Surface() = default;
    ~Surface();

    Surface(const Surface &) = delete;
    Surface &operator=(const Surface &) = delete;

    Surface(Surface &&other) noexcept;
    Surface &operator=(Surface &&other) noexcept;

    bool create(uint32_t width, uint32_t height);
    void release();
    bool publish() const;

    bool valid() const        { return pixels_ != nullptr && shm_id_ > 0ULL; }
    uint32_t width() const    { return width_; }
    uint32_t height() const   { return height_; }
    uint32_t stride() const   { return width_; }
    uint64_t shm_id() const   { return shm_id_; }
    uint32_t *pixels()        { return pixels_; }
    const uint32_t *pixels() const { return pixels_; }

private:
    uint32_t *pixels_ = nullptr;
    uint64_t  shm_id_ = 0ULL;
    uint32_t  width_  = 0U;
    uint32_t  height_ = 0U;
};

// ====== Canvas (clipped RGBA software painter) ======

class Canvas {
public:
    Canvas(uint32_t *pixels, uint32_t width, uint32_t height, uint32_t stride);
    explicit Canvas(Surface &surface);

    void clear(Color color);
    void put_pixel(int32_t x, int32_t y, Color color);
    void fill_rect(Rect rect, Color color);
    void stroke_rect(Rect rect, int32_t thickness, Color color);
    void fill_rounded_rect(Rect rect, int32_t radius, Color color);
    void blit(
        int32_t dst_x,
        int32_t dst_y,
        const uint32_t *src,
        uint32_t src_w,
        uint32_t src_h,
        uint32_t src_stride
    );

private:
    uint32_t *pixels_;
    uint32_t  width_;
    uint32_t  height_;
    uint32_t  stride_;
};

// ====== Display & Input syscalls ======

bool query_display(DisplayInfo &out);
bool poll_input(InputEvent &out);
int64_t wait_gui(uint64_t timeout_ms);

} // namespace voidos

#endif
