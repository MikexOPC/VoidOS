#include <cassert>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "userspace/libc/include/voidos/gui.hpp"
#ifdef SYS_OPEN
#undef SYS_OPEN
#endif
#include "userspace/libc/include/voidos/syscall.h"

namespace {

uint64_t g_next_shm_id = 1ULL;
uint64_t g_unmap_calls = 0ULL;
void *g_mapped_buf = nullptr;

} // namespace

// ====== void_syscall (host mock for Surface RAII test) ======

extern "C" int64_t void_syscall(uint64_t number, uint64_t arg1, uint64_t, uint64_t) {
    if (number == SYS_SHM_CREATE) {
        size_t bytes = static_cast<size_t>(arg1) * 4096U;
        g_mapped_buf = calloc(1U, bytes);
        if (!g_mapped_buf) {
            return -1;
        }
        return static_cast<int64_t>(g_next_shm_id++);
    }
    if (number == SYS_SHM_MAP) {
        return static_cast<int64_t>(reinterpret_cast<uintptr_t>(g_mapped_buf));
    }
    if (number == SYS_SHM_UNMAP) {
        ++g_unmap_calls;
        free(g_mapped_buf);
        g_mapped_buf = nullptr;
        return 0;
    }
    if (number == SYS_SHM_PUBLISH) {
        return 0;
    }
    return -1;
}

// ====== main ======

int main() {
    // 1. Alpha blending math.
    uint32_t opaque = voidos::blend_argb(0xFF000000U, voidos::Color::rgba(0x12, 0x34, 0x56, 255U));
    assert(opaque == 0xFF123456U);
    uint32_t transparent = voidos::blend_argb(0xFF112233U, voidos::Color::rgba(0xFF, 0xFF, 0xFF, 0U));
    assert(transparent == 0xFF112233U);
    uint32_t half = voidos::blend_argb(0xFF000000U, voidos::Color::rgba(200U, 100U, 50U, 128U));
    uint8_t hr = static_cast<uint8_t>((half >> 16) & 0xFFU);
    assert(hr >= 99U && hr <= 101U);

    // 2. Canvas clipping against negative, out-of-bounds, and INT32_MAX overflow coordinates.
    constexpr uint32_t W = 32U;
    constexpr uint32_t H = 32U;
    uint32_t pixels[W * H];
    voidos::Canvas canvas(pixels, W, H, W);
    canvas.clear(voidos::Color::rgba(0x10, 0x20, 0x30));
    assert(pixels[0] == 0xFF102030U);
    assert(pixels[W * H - 1U] == 0xFF102030U);

    canvas.put_pixel(-1, 0, voidos::Color::rgba(0xFF, 0x00, 0x00));
    canvas.put_pixel(W, H, voidos::Color::rgba(0xFF, 0x00, 0x00));
    canvas.fill_rect({INT32_MIN, INT32_MIN, 10, 10}, voidos::Color::rgba(0xFF, 0x00, 0x00));
    canvas.fill_rect({INT32_MAX, INT32_MAX, INT32_MAX, INT32_MAX}, voidos::Color::rgba(0xFF, 0x00, 0x00));
    canvas.fill_rect({0, 0, 0, 10}, voidos::Color::rgba(0xFF, 0x00, 0x00));
    canvas.fill_rect({0, 0, 10, -5}, voidos::Color::rgba(0xFF, 0x00, 0x00));
    assert(pixels[0] == 0xFF102030U);

    // 3. stroke_rect overflow protection (thickness = INT32_MAX fills rect cleanly without overflow).
    canvas.stroke_rect({4, 4, 8, 8}, INT32_MAX, voidos::Color::rgba(0xAA, 0xBB, 0xCC));
    assert(pixels[4 * W + 4] == 0xFFAABBCCU);
    assert(pixels[7 * W + 7] == 0xFFAABBCCU);
    assert(pixels[3 * W + 4] == 0xFF102030U);

    // 4. fill_rounded_rect leaves outer corner untouched when radius > 1.
    canvas.clear(voidos::Color::rgba(0x00, 0x00, 0x00));
    canvas.fill_rounded_rect({2, 2, 20, 20}, 6, voidos::Color::rgba(0xFF, 0xFF, 0xFF));
    assert(pixels[2 * W + 2] == 0xFF000000U);
    assert(pixels[12 * W + 12] == 0xFFFFFFFFU);

    // 5. blit partially off-screen (top-left negative and bottom-right clipped).
    uint32_t sprite[4] = {0xFF111111U, 0xFF222222U, 0xFF333333U, 0xFF444444U};
    canvas.clear(voidos::Color::rgba(0x00, 0x00, 0x00));
    canvas.blit(-1, -1, sprite, 2U, 2U, 2U);
    assert(pixels[0] == 0xFF444444U);
    assert(pixels[1] == 0xFF000000U);

    // 6. Surface RAII move semantics + guaranteed unmap on destruction.
    {
        voidos::Surface s1;
        assert(s1.create(0U, 64U) == false);
        assert(s1.create(9000U, 64U) == false);
        assert(s1.create(32U, 32U) == true);
        assert(s1.valid());
        voidos::Surface s2 = static_cast<voidos::Surface &&>(s1);
        assert(!s1.valid());
        assert(s2.valid());
        assert(s2.publish());
    }
    assert(g_unmap_calls == 1ULL);

    printf("PASS: userspace_libc_gui_host (alpha blend, extreme clipping, stroke overflow, rounded rect, blit, Surface RAII)\n");
    return 0;
}
