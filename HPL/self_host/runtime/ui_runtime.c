#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hpl_ttf.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

extern void hpl_trap(void);

#define HPL_MAX_ANIM_SLOTS 64
#define HPL_MAX_BUTTON_HOVER 64
#define HPL_KEY_QUEUE_SIZE 16
#define HPL_FONT_CACHE_SLOTS 8
#define HPL_MAX_UI_DIM 4096
#define HPL_MAX_HEADLESS_FRAMES 10000
/* Single-line UI text inputs per window (32 slots x 256 bytes = 8 KiB). */
#define HPL_MAX_TEXT_INPUTS 32
#define HPL_TEXT_INPUT_CAP 256
#define HPL_MAX_CLIP_STACK 16
#define HPL_MAX_SCROLL_SLOTS 32

typedef struct {
    char face[64];
    int32_t size;
    int32_t weight;
    void *handle;
} HplFontEntry;

typedef struct {
    int32_t width;
    int32_t height;
    int32_t maximized_width;
    int32_t maximized_height;
    uint32_t *pixels;
    int owns_heap_pixels;
    int running;
    int headless_remaining;
    int mouse_x;
    int mouse_y;
    int press_x;
    int press_y;
    int mouse_down;
    int mouse_clicked;
    int hovered_button;
    int any_hovered;
    int key_queue[HPL_KEY_QUEUE_SIZE];
    int key_head;
    int key_tail;
    int32_t focused_input;
    int click_consumed_by_input;
    char input_buf[HPL_MAX_TEXT_INPUTS][HPL_TEXT_INPUT_CAP];
    int32_t input_len[HPL_MAX_TEXT_INPUTS];
    int32_t wheel_delta;
    int32_t clip_stack[HPL_MAX_CLIP_STACK][4];
    int32_t clip_depth;
    int32_t scroll_y[HPL_MAX_SCROLL_SLOTS];
    uint64_t frame_ms;
    float hover_t[HPL_MAX_BUTTON_HOVER];
    HplFontEntry font_cache[HPL_FONT_CACHE_SLOTS];
    int font_cache_next;
    HplTtfFont ttf;
#ifdef _WIN32
    HWND hwnd;
    HDC hdc;
    HDC mem_dc;
    HBITMAP dib_bitmap;
    HBITMAP old_bitmap;
    BITMAPINFO bmi;
#endif
} HplUiState;

static HplUiState hpl_ui = {0};

typedef struct {
    int32_t current;
    int32_t from;
    int32_t to;
    uint64_t start_ms;
    int32_t duration_ms;
    int active;
} HplAnimSlot;

static HplAnimSlot hpl_anims[HPL_MAX_ANIM_SLOTS] = {0};

static void hpl_ui_push_key(int32_t ch) {
    if (ch <= 0 || ch > 127) {
        return;
    }
    int next = (hpl_ui.key_head + 1) % HPL_KEY_QUEUE_SIZE;
    if (next == hpl_ui.key_tail) {
        return;
    }
    hpl_ui.key_queue[hpl_ui.key_head] = ch;
    hpl_ui.key_head = next;
}

int32_t hpl_ui_poll_key(void) {
    if (hpl_ui.key_head == hpl_ui.key_tail) {
        return 0;
    }
    int32_t ch = hpl_ui.key_queue[hpl_ui.key_tail];
    hpl_ui.key_tail = (hpl_ui.key_tail + 1) % HPL_KEY_QUEUE_SIZE;
    return ch;
}

static uint64_t hpl_ui_now_ms(void) {
    if (hpl_ui.frame_ms > 0u) {
        return hpl_ui.frame_ms;
    }
#ifdef _WIN32
    return (uint64_t)GetTickCount64();
#else
    return 0u;
#endif
}

void hpl_ui_anim_init(int32_t slot, int32_t initial_value) {
    if (slot < 0 || slot >= HPL_MAX_ANIM_SLOTS) return;
    hpl_anims[slot].current = initial_value;
    hpl_anims[slot].from = initial_value;
    hpl_anims[slot].to = initial_value;
    hpl_anims[slot].start_ms = 0u;
    hpl_anims[slot].duration_ms = 0;
    hpl_anims[slot].active = 0;
}

int32_t hpl_ui_anim_get(int32_t slot) {
    if (slot < 0 || slot >= HPL_MAX_ANIM_SLOTS) return 0;
    HplAnimSlot *a = &hpl_anims[slot];
    if (!a->active) {
        return a->current;
    }
    uint64_t now = hpl_ui_now_ms();
    if (a->duration_ms <= 0 || now >= a->start_ms + (uint64_t)a->duration_ms) {
        a->current = a->to;
        a->active = 0;
        return a->current;
    }
    double t = (double)(now - a->start_ms) / (double)a->duration_ms;
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;
    double inv = 1.0 - t;
    double eased = 1.0 - inv * inv * inv;
    double val = (double)a->from + ((double)(a->to - a->from) * eased);
    a->current = (int32_t)(val >= 0.0 ? (val + 0.5) : (val - 0.5));
    return a->current;
}

void hpl_ui_anim_start(int32_t slot, int32_t target_value, int32_t duration_ms) {
    if (slot < 0 || slot >= HPL_MAX_ANIM_SLOTS) return;
    int32_t cur = hpl_ui_anim_get(slot);
    HplAnimSlot *a = &hpl_anims[slot];
    a->from = cur;
    a->to = target_value;
    a->start_ms = hpl_ui_now_ms();
    a->duration_ms = duration_ms > 0 ? duration_ms : 1;
    a->active = 1;
}

#ifdef _WIN32
static void hpl_ui_recreate_dib(int32_t width, int32_t height) {
    if (!hpl_ui.mem_dc || width <= 0 || height <= 0 || width > 4096 || height > 4096) {
        return;
    }
    if (hpl_ui.old_bitmap) {
        SelectObject(hpl_ui.mem_dc, hpl_ui.old_bitmap);
        hpl_ui.old_bitmap = NULL;
    }
    if (hpl_ui.dib_bitmap) {
        DeleteObject(hpl_ui.dib_bitmap);
        hpl_ui.dib_bitmap = NULL;
    }
    hpl_ui.width = width;
    hpl_ui.height = height;
    hpl_ui.bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    hpl_ui.bmi.bmiHeader.biWidth = width;
    hpl_ui.bmi.bmiHeader.biHeight = -height;
    hpl_ui.bmi.bmiHeader.biPlanes = 1;
    hpl_ui.bmi.bmiHeader.biBitCount = 32;
    hpl_ui.bmi.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    hpl_ui.dib_bitmap = CreateDIBSection(
        hpl_ui.mem_dc, &hpl_ui.bmi, DIB_RGB_COLORS, &bits, NULL, 0
    );
    if (!hpl_ui.dib_bitmap || !bits) {
        hpl_trap();
    }
    hpl_ui.old_bitmap = (HBITMAP)SelectObject(hpl_ui.mem_dc, hpl_ui.dib_bitmap);
    hpl_ui.pixels = (uint32_t *)bits;
}

static void hpl_ui_enable_dark_titlebar(HWND hwnd) {
    HMODULE dwm = LoadLibraryExA("dwmapi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dwm) return;
    typedef HRESULT (WINAPI *DwmSetAttrFn)(HWND, DWORD, LPCVOID, DWORD);
    DwmSetAttrFn fn = (DwmSetAttrFn)(void *)GetProcAddress(dwm, "DwmSetWindowAttribute");
    if (fn) {
        BOOL dark = TRUE;
        fn(hwnd, 20, &dark, sizeof(dark));
        fn(hwnd, 19, &dark, sizeof(dark));
    }
    FreeLibrary(dwm);
}

// ====== hpl_ui_blit ====== //
static void hpl_ui_blit(HDC target) {
    RECT client;
    if (!GetClientRect(hpl_ui.hwnd, &client) || client.right <= 0 || client.bottom <= 0) return;
    if (client.right == hpl_ui.width && client.bottom == hpl_ui.height) {
        BitBlt(target, 0, 0, hpl_ui.width, hpl_ui.height, hpl_ui.mem_dc, 0, 0, SRCCOPY);
        return;
    }
    StretchBlt(target, 0, 0, client.right, client.bottom, hpl_ui.mem_dc,
        0, 0, hpl_ui.width, hpl_ui.height, SRCCOPY);
}

// ====== hpl_ui_update_mouse ====== //
static void hpl_ui_update_mouse(int x, int y) {
    RECT client;
    if (!GetClientRect(hpl_ui.hwnd, &client) || client.right <= 0 || client.bottom <= 0) return;
    hpl_ui.mouse_x = (int)((int64_t)x * hpl_ui.width / client.right);
    hpl_ui.mouse_y = (int)((int64_t)y * hpl_ui.height / client.bottom);
}

static LRESULT CALLBACK hpl_ui_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            SetCursor(LoadCursorA(NULL, hpl_ui.any_hovered ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        return DefWindowProcA(hwnd, msg, wp, lp);
    case WM_SIZE: {
        int32_t nw = (int32_t)LOWORD(lp);
        int32_t nh = (int32_t)HIWORD(lp);
        if (nw > 0 && nh > 0) {
            if (wp == SIZE_MAXIMIZED && hpl_ui.maximized_width > 0) {
                nw = hpl_ui.maximized_width;
                nh = hpl_ui.maximized_height;
            }
            if (nw > HPL_MAX_UI_DIM) nw = HPL_MAX_UI_DIM;
            if (nh > HPL_MAX_UI_DIM) nh = HPL_MAX_UI_DIM;
            if (nw != hpl_ui.width || nh != hpl_ui.height) {
                hpl_ui_recreate_dib(nw, nh);
            }
        }
        return 0;
    }
    case WM_CLOSE:
    case WM_DESTROY:
        hpl_ui.running = 0;
        PostQuitMessage(0);
        return 0;
    case WM_MOUSEMOVE:
        hpl_ui_update_mouse((int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
        return 0;
    case WM_LBUTTONDOWN:
        hpl_ui_update_mouse((int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
        hpl_ui.press_x = hpl_ui.mouse_x;
        hpl_ui.press_y = hpl_ui.mouse_y;
        hpl_ui.mouse_down = 1;
        return 0;
    case WM_LBUTTONUP:
        hpl_ui_update_mouse((int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
        if (hpl_ui.mouse_down) {
            hpl_ui.mouse_clicked = 1;
        }
        hpl_ui.mouse_down = 0;
        return 0;
    case WM_MOUSEWHEEL: {
        int32_t d = (int32_t)(short)HIWORD(wp);
        hpl_ui.wheel_delta += (d / 120) * 32;
        return 0;
    }
    case WM_CHAR:
        if (wp >= 32 && wp <= 126) {
            hpl_ui_push_key((int32_t)wp);
        }
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_BACK) {
            hpl_ui_push_key(8);
        } else if (wp == VK_RETURN) {
            hpl_ui_push_key(13);
        } else if (wp == VK_ESCAPE || wp == VK_DELETE) {
            hpl_ui_push_key(27);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        if (hpl_ui.mem_dc) {
            hpl_ui_blit(dc);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    default:
        return DefWindowProcA(hwnd, msg, wp, lp);
    }
}
#endif

static uint32_t hpl_ui_lerp_rgb(uint32_t a, uint32_t b, float t) {
    if (t <= 0.0f) return a;
    if (t >= 1.0f) return b;
    float ar = (float)((a >> 16) & 0xFFu);
    float ag = (float)((a >> 8) & 0xFFu);
    float ab = (float)(a & 0xFFu);
    float br = (float)((b >> 16) & 0xFFu);
    float bg = (float)((b >> 8) & 0xFFu);
    float bb = (float)(b & 0xFFu);
    uint32_t r = (uint32_t)(ar + (br - ar) * t + 0.5f);
    uint32_t g = (uint32_t)(ag + (bg - ag) * t + 0.5f);
    uint32_t bl = (uint32_t)(ab + (bb - ab) * t + 0.5f);
    return (r << 16) | (g << 8) | bl;
}

static int hpl_ui_point_in_clip(int32_t x, int32_t y) {
    if (hpl_ui.clip_depth <= 0) {
        return x >= 0 && y >= 0 && x < hpl_ui.width && y < hpl_ui.height;
    }
    int32_t *c = hpl_ui.clip_stack[hpl_ui.clip_depth - 1];
    return x >= c[0] && y >= c[1] && x < c[2] && y < c[3];
}

static void hpl_ui_apply_gdi_clip(void) {
#ifdef _WIN32
    if (!hpl_ui.mem_dc) return;
    if (hpl_ui.clip_depth <= 0) {
        SelectClipRgn(hpl_ui.mem_dc, NULL);
        return;
    }
    int32_t *c = hpl_ui.clip_stack[hpl_ui.clip_depth - 1];
    HRGN rgn = CreateRectRgn(c[0], c[1], c[2], c[3]);
    SelectClipRgn(hpl_ui.mem_dc, rgn);
    DeleteObject(rgn);
#endif
}

void hpl_ui_clip_push(int32_t x, int32_t y, int32_t w, int32_t h) {
    if (hpl_ui.clip_depth >= HPL_MAX_CLIP_STACK) return;
    int32_t x0 = x < 0 ? 0 : x;
    int32_t y0 = y < 0 ? 0 : y;
    int32_t x1 = (x + w > hpl_ui.width) ? hpl_ui.width : (x + w);
    int32_t y1 = (y + h > hpl_ui.height) ? hpl_ui.height : (y + h);
    if (hpl_ui.clip_depth > 0) {
        int32_t *p = hpl_ui.clip_stack[hpl_ui.clip_depth - 1];
        if (x0 < p[0]) x0 = p[0];
        if (y0 < p[1]) y0 = p[1];
        if (x1 > p[2]) x1 = p[2];
        if (y1 > p[3]) y1 = p[3];
    }
    if (x1 < x0) x1 = x0;
    if (y1 < y0) y1 = y0;
    int32_t *dst = hpl_ui.clip_stack[hpl_ui.clip_depth++];
    dst[0] = x0; dst[1] = y0; dst[2] = x1; dst[3] = y1;
    hpl_ui_apply_gdi_clip();
}

void hpl_ui_clip_pop(void) {
    if (hpl_ui.clip_depth > 0) {
        hpl_ui.clip_depth--;
        hpl_ui_apply_gdi_clip();
    }
}

int32_t hpl_ui_scroll_get(int32_t id) {
    return (id >= 0 && id < HPL_MAX_SCROLL_SLOTS) ? hpl_ui.scroll_y[id] : 0;
}

void hpl_ui_scroll_set(int32_t id, int32_t offset) {
    if (id < 0 || id >= HPL_MAX_SCROLL_SLOTS) return;
    hpl_ui.scroll_y[id] = offset < 0 ? 0 : offset;
}

static void hpl_ui_blend_pixel(int32_t x, int32_t y, uint32_t rgb, uint32_t alpha) {
    if (!hpl_ui.pixels || !hpl_ui_point_in_clip(x, y)) {
        return;
    }
    size_t idx = (size_t)y * (size_t)hpl_ui.width + (size_t)x;
    if (alpha >= 255u) {
        hpl_ui.pixels[idx] = rgb & 0x00FFFFFFu;
        return;
    }
    if (alpha == 0u) {
        return;
    }
    uint32_t dst = hpl_ui.pixels[idx];
    uint32_t inv = 255u - alpha;
    uint32_t r = (((rgb >> 16) & 0xFFu) * alpha + ((dst >> 16) & 0xFFu) * inv) / 255u;
    uint32_t g = (((rgb >> 8) & 0xFFu) * alpha + ((dst >> 8) & 0xFFu) * inv) / 255u;
    uint32_t b = ((rgb & 0xFFu) * alpha + (dst & 0xFFu) * inv) / 255u;
    hpl_ui.pixels[idx] = (r << 16) | (g << 8) | b;
}

static uint32_t hpl_ui_corner_coverage(int32_t px, int32_t py, int32_t w, int32_t h, int32_t r) {
    if (r <= 0) {
        return 255u;
    }
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    double cx = -1.0, cy = -1.0;
    if (px < r && py < r) { cx = (double)r; cy = (double)r; }
    else if (px >= w - r && py < r) { cx = (double)(w - r); cy = (double)r; }
    else if (px < r && py >= h - r) { cx = (double)r; cy = (double)(h - r); }
    else if (px >= w - r && py >= h - r) { cx = (double)(w - r); cy = (double)(h - r); }
    if (cx < 0.0) {
        return 255u;
    }
    double r2 = (double)r * (double)r;
    uint32_t inside = 0u;
    for (int sy = 0; sy < 4; sy++) {
        double y = (double)py + ((double)sy + 0.5) * 0.25 - cy;
        for (int sx = 0; sx < 4; sx++) {
            double x = (double)px + ((double)sx + 0.5) * 0.25 - cx;
            if (x * x + y * y <= r2) {
                inside++;
            }
        }
    }
    return (inside * 255u) / 16u;
}

int32_t hpl_ui_width(void) {
    return hpl_ui.width;
}

int32_t hpl_ui_height(void) {
    return hpl_ui.height;
}

void hpl_ui_open(const char *title, int32_t width, int32_t height) {
    if (width <= 0 || height <= 0 || width > 4096 || height > 4096) {
        hpl_trap();
    }
    memset(&hpl_ui, 0, sizeof(hpl_ui));
    hpl_ui.width = width;
    hpl_ui.height = height;
    hpl_ui.running = 1;
    hpl_ui.focused_input = -1;

    const char *headless_keys = getenv("HPL_UI_HEADLESS_KEYS");
    if (headless_keys && headless_keys[0] != '\0') {
        for (size_t i = 0; headless_keys[i] != '\0'; i++) {
            unsigned char ch = (unsigned char)headless_keys[i];
            if (ch == '\n' || ch == '\r') {
                hpl_ui_push_key(13);
            } else if (ch == '\b') {
                hpl_ui_push_key(8);
            } else if (ch >= 32u && ch <= 126u) {
                hpl_ui_push_key((int32_t)ch);
            }
        }
    }

    const char *headless_scroll = getenv("HPL_UI_HEADLESS_SCROLL");
    if (headless_scroll && headless_scroll[0] != '\0') {
        hpl_ui.wheel_delta = (int32_t)strtol(headless_scroll, NULL, 10) * 32;
    }

    const char *headless = getenv("HPL_UI_HEADLESS_FRAMES");
    if (headless && headless[0] != '\0') {
        char *endp = NULL;
        long parsed = strtol(headless, &endp, 10);
        if (endp == headless || parsed < 1) {
            parsed = 1;
        }
        if (parsed > HPL_MAX_HEADLESS_FRAMES) {
            parsed = HPL_MAX_HEADLESS_FRAMES;
        }
        hpl_ui.pixels = (uint32_t *)calloc((size_t)width * (size_t)height, sizeof(uint32_t));
        if (!hpl_ui.pixels) {
            hpl_trap();
        }
        hpl_ui.owns_heap_pixels = 1;
        hpl_ui.headless_remaining = (int)parsed;
        return;
    }

#ifdef _WIN32
    SetProcessDPIAware();
    WNDCLASSA wc = {0};
    wc.lpfnWndProc = hpl_ui_wndproc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.lpszClassName = "HplUiWindowClass";
    RegisterClassA(&wc);

    RECT rc = {0, 0, width, height};
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    hpl_ui.hwnd = CreateWindowExA(
        0, "HplUiWindowClass", title ? title : "HPL",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        NULL, NULL, wc.hInstance, NULL
    );
    if (!hpl_ui.hwnd) {
        hpl_trap();
    }
    hpl_ui_enable_dark_titlebar(hpl_ui.hwnd);
    hpl_ui.hdc = GetDC(hpl_ui.hwnd);
    hpl_ui.mem_dc = CreateCompatibleDC(hpl_ui.hdc);
    hpl_ui_recreate_dib(width, height);
#else
    (void)title;
    hpl_ui.pixels = (uint32_t *)calloc((size_t)width * (size_t)height, sizeof(uint32_t));
    hpl_ui.owns_heap_pixels = 1;
#endif
}

// ====== hpl_ui_maximized_size ====== //
void hpl_ui_maximized_size(int32_t width, int32_t height) {
    if (width <= 0 || height <= 0 || width > 4096 || height > 4096) hpl_trap();
    hpl_ui.maximized_width = width;
    hpl_ui.maximized_height = height;
#ifdef _WIN32
    if (hpl_ui.hwnd && IsZoomed(hpl_ui.hwnd)) {
        hpl_ui_recreate_dib(width, height);
    }
#endif
}

int32_t hpl_ui_frame(void) {
    hpl_ui.mouse_clicked = 0;
    hpl_ui.any_hovered = 0;
    hpl_ui.click_consumed_by_input = 0;
    hpl_ui.clip_depth = 0;
    if (hpl_ui.headless_remaining > 0) {
        hpl_ui.headless_remaining--;
        hpl_ui.frame_ms += 16u;
        return 1;
    }
    hpl_ui.wheel_delta = 0;
    if (getenv("HPL_UI_HEADLESS_FRAMES") != NULL) {
        hpl_ui.running = 0;
        return 0;
    }
#ifdef _WIN32
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            hpl_ui.running = 0;
            return 0;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
#endif
    return hpl_ui.running;
}

void hpl_ui_clear(uint32_t rgb) {
    if (!hpl_ui.pixels) return;
    uint32_t color = rgb & 0x00FFFFFFu;
    size_t count = (size_t)hpl_ui.width * (size_t)hpl_ui.height;
    for (size_t i = 0; i < count; i++) {
        hpl_ui.pixels[i] = color;
    }
}

void hpl_ui_shadow(int32_t x, int32_t y, int32_t w, int32_t h, int32_t radius, int32_t blur) {
    if (!hpl_ui.pixels || w <= 0 || h <= 0 || blur <= 0) return;
    if (blur > 32) blur = 32;
    if (radius < 0) radius = 0;
    int32_t offset_y = blur / 3;
    int64_t min_x = (int64_t)x - blur;
    int64_t min_y = (int64_t)y + offset_y - blur;
    int64_t max_x = (int64_t)x + w + blur;
    int64_t max_y = (int64_t)y + offset_y + h + blur;
    if (min_x < 0) min_x = 0;
    if (min_y < 0) min_y = 0;
    if (max_x > hpl_ui.width) max_x = hpl_ui.width;
    if (max_y > hpl_ui.height) max_y = hpl_ui.height;
    if (min_x >= max_x || min_y >= max_y) return;
    int32_t eff_r = radius;
    if (eff_r > w / 2) eff_r = w / 2;
    if (eff_r > h / 2) eff_r = h / 2;
    double half_w = (double)w * 0.5 - (double)eff_r;
    double half_h = (double)h * 0.5 - (double)eff_r;
    double cx = (double)x + (double)w * 0.5;
    double cy = (double)(y + offset_y) + (double)h * 0.5;
    double inv_blur = 1.0 / (double)blur;

    for (int32_t py = (int32_t)min_y; py < (int32_t)max_y; py++) {
        double qy = fabs((double)py + 0.5 - cy) - half_h;
        for (int32_t px = (int32_t)min_x; px < (int32_t)max_x; px++) {
            double qx = fabs((double)px + 0.5 - cx) - half_w;
            double dx = qx > 0.0 ? qx : 0.0;
            double dy = qy > 0.0 ? qy : 0.0;
            double dist = sqrt(dx * dx + dy * dy) - (double)eff_r;
            if (dist <= 0.0) {
                hpl_ui_blend_pixel(px, py, 0x000000u, 80u);
            } else if (dist < (double)blur) {
                double f = 1.0 - dist * inv_blur;
                uint32_t alpha = (uint32_t)(80.0 * f * f);
                hpl_ui_blend_pixel(px, py, 0x000000u, alpha);
            }
        }
    }
}

void hpl_ui_rect(
    int32_t x, int32_t y, int32_t w, int32_t h,
    uint32_t bg, int32_t border, uint32_t border_color, int32_t radius
) {
    if (!hpl_ui.pixels || w <= 0 || h <= 0) return;
    if (border < 0) border = 0;
    if (radius < 0) radius = 0;
    if (radius > w / 2) radius = w / 2;
    if (radius > h / 2) radius = h / 2;
    int64_t x0 = (int64_t)x < 0 ? 0 : (int64_t)x;
    int64_t y0 = (int64_t)y < 0 ? 0 : (int64_t)y;
    int64_t x1 = (int64_t)x + w > hpl_ui.width ? hpl_ui.width : (int64_t)x + w;
    int64_t y1 = (int64_t)y + h > hpl_ui.height ? hpl_ui.height : (int64_t)y + h;
    if (x0 >= x1 || y0 >= y1) return;
    int32_t inner_r = radius - border;
    if (inner_r < 0) inner_r = 0;
    int32_t py_start = (int32_t)(y0 - y);
    int32_t py_end = (int32_t)(y1 - y);
    int32_t px_start = (int32_t)(x0 - x);
    int32_t px_end = (int32_t)(x1 - x);
    for (int32_t py = py_start; py < py_end; py++) {
        for (int32_t px = px_start; px < px_end; px++) {
            uint32_t outer_cov = hpl_ui_corner_coverage(px, py, w, h, radius);
            if (outer_cov == 0u) {
                continue;
            }
            if (border > 0) {
                int in_box = px >= border && py >= border && px < w - border && py < h - border;
                uint32_t inner_cov = in_box
                    ? hpl_ui_corner_coverage(px - border, py - border, w - border * 2, h - border * 2, inner_r)
                    : 0u;
                if (inner_cov == 255u) {
                    hpl_ui_blend_pixel(x + px, y + py, bg, outer_cov);
                } else if (inner_cov == 0u) {
                    hpl_ui_blend_pixel(x + px, y + py, border_color, outer_cov);
                } else {
                    hpl_ui_blend_pixel(x + px, y + py, border_color, outer_cov);
                    hpl_ui_blend_pixel(x + px, y + py, bg, (inner_cov * outer_cov) / 255u);
                }
            } else {
                hpl_ui_blend_pixel(x + px, y + py, bg, outer_cov);
            }
        }
    }
}

int32_t hpl_ui_button(
    int32_t id, int32_t x, int32_t y, int32_t w, int32_t h,
    uint32_t bg, uint32_t hover_bg, int32_t border, uint32_t border_color,
    uint32_t hover_border_color, int32_t radius
) {
    int inside = hpl_ui_point_in_clip(hpl_ui.mouse_x, hpl_ui.mouse_y)
              && hpl_ui.mouse_x >= x && hpl_ui.mouse_x < x + w
              && hpl_ui.mouse_y >= y && hpl_ui.mouse_y < y + h;
    int pressed_inside = hpl_ui.press_x >= x && hpl_ui.press_x < x + w
                      && hpl_ui.press_y >= y && hpl_ui.press_y < y + h;
    float t = 0.0f;
    if (id >= 0 && id < HPL_MAX_BUTTON_HOVER) {
        float target = inside ? 1.0f : 0.0f;
        float cur = hpl_ui.hover_t[id];
        cur += (target - cur) * 0.28f;
        if (fabsf(target - cur) < 0.01f) cur = target;
        hpl_ui.hover_t[id] = cur;
        t = cur;
    } else if (inside) {
        t = 1.0f;
    }
    uint32_t draw_bg = hpl_ui_lerp_rgb(bg, hover_bg, t);
    uint32_t draw_bc = hpl_ui_lerp_rgb(border_color, hover_border_color, t);
    int32_t press_y = 0;
    if (inside) {
        hpl_ui.hovered_button = id;
        hpl_ui.any_hovered = 1;
        if (hpl_ui.mouse_down && pressed_inside) {
            draw_bg = hpl_ui_lerp_rgb(draw_bg, 0x000000u, 0.14f);
            press_y = 1;
        }
    }
    hpl_ui_rect(x, y + press_y, w, h, draw_bg, border, draw_bc, radius);
    return (inside && pressed_inside && hpl_ui.mouse_clicked) ? 1 : 0;
}

#ifdef _WIN32
static HFONT hpl_ui_get_cached_font(const char *face, int32_t size, int32_t weight) {
    for (int i = 0; i < HPL_FONT_CACHE_SLOTS; i++) {
        HplFontEntry *e = &hpl_ui.font_cache[i];
        if (e->handle && e->size == size && e->weight == weight && strcmp(e->face, face) == 0) {
            return (HFONT)e->handle;
        }
    }
    int slot = hpl_ui.font_cache_next % HPL_FONT_CACHE_SLOTS;
    hpl_ui.font_cache_next = (slot + 1) % HPL_FONT_CACHE_SLOTS;
    HplFontEntry *dst = &hpl_ui.font_cache[slot];
    if (dst->handle) {
        DeleteObject((HFONT)dst->handle);
        dst->handle = NULL;
    }
    HFONT font = CreateFontA(
        -size, 0, 0, 0, weight, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face
    );
    strncpy(dst->face, face, sizeof(dst->face) - 1);
    dst->face[sizeof(dst->face) - 1] = '\0';
    dst->size = size;
    dst->weight = weight;
    dst->handle = font;
    return font;
}
#endif

static const uint8_t hpl_font5x7[96][5] = {
    {0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x5F,0x00,0x00}, {0x00,0x07,0x00,0x07,0x00}, {0x14,0x7F,0x14,0x7F,0x14},
    {0x24,0x2A,0x7F,0x2A,0x12}, {0x23,0x13,0x08,0x64,0x62}, {0x36,0x49,0x55,0x22,0x50}, {0x00,0x05,0x03,0x00,0x00},
    {0x00,0x1C,0x22,0x41,0x00}, {0x00,0x41,0x22,0x1C,0x00}, {0x14,0x08,0x3E,0x08,0x14}, {0x08,0x08,0x3E,0x08,0x08},
    {0x00,0x50,0x30,0x00,0x00}, {0x08,0x08,0x08,0x08,0x08}, {0x00,0x60,0x60,0x00,0x00}, {0x20,0x10,0x08,0x04,0x02},
    {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00}, {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31},
    {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39}, {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E}, {0x00,0x36,0x36,0x00,0x00}, {0x00,0x56,0x36,0x00,0x00},
    {0x08,0x14,0x22,0x41,0x00}, {0x14,0x14,0x14,0x14,0x14}, {0x00,0x41,0x22,0x14,0x08}, {0x02,0x01,0x51,0x09,0x06},
    {0x32,0x49,0x79,0x41,0x3E}, {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x22,0x1C}, {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01}, {0x3E,0x41,0x49,0x49,0x7A},
    {0x7F,0x08,0x08,0x08,0x7F}, {0x00,0x41,0x7F,0x41,0x00}, {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41},
    {0x7F,0x40,0x40,0x40,0x40}, {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06}, {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46}, {0x46,0x49,0x49,0x49,0x31},
    {0x01,0x01,0x7F,0x01,0x01}, {0x3F,0x40,0x40,0x40,0x3F}, {0x1F,0x20,0x40,0x20,0x1F}, {0x3F,0x40,0x38,0x40,0x3F},
    {0x63,0x14,0x08,0x14,0x63}, {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43}, {0x00,0x7F,0x41,0x41,0x00},
    {0x02,0x04,0x08,0x10,0x20}, {0x00,0x41,0x41,0x7F,0x00}, {0x04,0x02,0x01,0x02,0x04}, {0x40,0x40,0x40,0x40,0x40},
    {0x00,0x01,0x02,0x04,0x00}, {0x20,0x54,0x54,0x54,0x78}, {0x7F,0x48,0x44,0x44,0x38}, {0x38,0x44,0x44,0x44,0x20},
    {0x38,0x44,0x44,0x48,0x7F}, {0x38,0x54,0x54,0x54,0x18}, {0x08,0x7E,0x09,0x01,0x02}, {0x0C,0x52,0x52,0x52,0x3E},
    {0x7F,0x08,0x04,0x04,0x78}, {0x00,0x44,0x7D,0x40,0x00}, {0x20,0x40,0x44,0x3D,0x00}, {0x7F,0x10,0x28,0x44,0x00},
    {0x00,0x41,0x7F,0x40,0x00}, {0x7C,0x04,0x18,0x04,0x78}, {0x7C,0x08,0x04,0x04,0x78}, {0x38,0x44,0x44,0x44,0x38},
    {0x7C,0x14,0x14,0x14,0x08}, {0x08,0x14,0x14,0x18,0x7C}, {0x7C,0x08,0x04,0x04,0x08}, {0x48,0x54,0x54,0x54,0x20},
    {0x04,0x3F,0x44,0x40,0x20}, {0x3C,0x40,0x40,0x20,0x7C}, {0x1C,0x20,0x40,0x20,0x1C}, {0x3C,0x40,0x30,0x40,0x3C},
    {0x44,0x28,0x10,0x28,0x44}, {0x0C,0x50,0x50,0x50,0x3C}, {0x44,0x64,0x54,0x4C,0x44}, {0x00,0x08,0x36,0x41,0x00},
    {0x00,0x00,0x7F,0x00,0x00}, {0x00,0x41,0x36,0x08,0x00}, {0x08,0x04,0x08,0x10,0x08}, {0x00,0x00,0x00,0x00,0x00}
};

static void hpl_ui_draw_bitmap_text(
    int32_t x, int32_t y, int32_t w, int32_t h,
    const char *text, uint32_t color, int32_t align, int32_t font_size
) {
    if (!hpl_ui.pixels || !text || w <= 2 || h <= 2) return;
    int32_t scale = font_size >= 24 ? 3 : (font_size >= 14 ? 2 : 1);
    int32_t adv = 6 * scale;
    int32_t gh = 7 * scale;
    size_t len = strlen(text);
    int32_t max_chars = (w - 8) / adv;
    if (max_chars <= 0) return;
    if ((int32_t)len > max_chars) len = (size_t)max_chars;
    int32_t tw = (int32_t)len * adv;
    int32_t ox = x + 8;
    if (align == 1) ox = x + (w - tw) / 2;
    else if (align == 2) ox = x + w - 8 - tw;
    int32_t oy = y + (h - gh) / 2;
    for (size_t i = 0u; i < len; i++) {
        unsigned char c = (unsigned char)text[i];
        uint32_t idx = (c >= 32u && c <= 126u) ? (uint32_t)(c - 32u) : 31u;
        int32_t gx = ox + (int32_t)i * adv;
        for (int32_t col = 0; col < 5; col++) {
            uint8_t bits = hpl_font5x7[idx][col];
            for (int32_t row = 0; row < 7; row++) {
                if ((bits >> row) & 1u) {
                    for (int32_t sy = 0; sy < scale; sy++) {
                        for (int32_t sx = 0; sx < scale; sx++) {
                            hpl_ui_blend_pixel(gx + col * scale + sx, oy + row * scale + sy, color, 255u);
                        }
                    }
                }
            }
        }
    }
}

static void hpl_ui_ttf_blend_cb(int32_t x, int32_t y, uint32_t rgb, uint32_t alpha, void *user) {
    (void)user;
    hpl_ui_blend_pixel(x, y, rgb, alpha);
}

int hpl_ui_set_ttf(const uint8_t *data, size_t size) {
    return hpl_ttf_load(&hpl_ui.ttf, data, size);
}

void hpl_ui_text(
    int32_t x, int32_t y, int32_t w, int32_t h,
    const char *text, uint32_t color, int32_t align,
    const char *font_name, int32_t font_size, int32_t font_weight
) {
    if (!text || w <= 2 || h <= 2) return;
#ifdef _WIN32
    if (hpl_ui.mem_dc) {
        int32_t size = font_size > 0 ? font_size : 16;
        if (size < 6) size = 6;
        if (size > 128) size = 128;
        int32_t weight = font_weight > 0 ? font_weight : 400;
        if (weight < 100) weight = 100;
        if (weight > 900) weight = 900;
        const char *face = (font_name && font_name[0] != '\0') ? font_name : "Segoe UI";
        HFONT font = hpl_ui_get_cached_font(face, size, weight);
        HFONT old_font = (HFONT)SelectObject(hpl_ui.mem_dc, font);
        SetBkMode(hpl_ui.mem_dc, TRANSPARENT);
        COLORREF cref = RGB((color >> 16) & 0xFFu, (color >> 8) & 0xFFu, color & 0xFFu);
        SetTextColor(hpl_ui.mem_dc, cref);
        int32_t pad_x = w >= 20 ? 8 : (w / 4);
        RECT rc = { x + pad_x, y, x + w - pad_x, y + h };
        if (rc.right <= rc.left || rc.bottom <= rc.top) {
            SelectObject(hpl_ui.mem_dc, old_font);
            return;
        }
        UINT flags = DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX;
        if (align == 1) flags |= DT_CENTER;
        else if (align == 2) flags |= DT_RIGHT;
        else flags |= DT_LEFT;

        wchar_t wide[512];
        int wlen = MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, 512);
        if (wlen > 1) {
            DrawTextW(hpl_ui.mem_dc, wide, wlen - 1, &rc, flags);
        }
        SelectObject(hpl_ui.mem_dc, old_font);
        return;
    }
#endif
    (void)font_name;
    if (hpl_ui.ttf.valid) {
        int32_t size = font_size > 0 ? font_size : 16;
        if (size < 6) size = 6;
        if (size > 128) size = 128;
        int32_t tw = hpl_ttf_measure_text(&hpl_ui.ttf, text, size);
        int32_t pad_x = w >= 20 ? 8 : (w / 4);
        int32_t ox = x + pad_x;
        if (align == 1) ox = x + (w - tw) / 2;
        else if (align == 2) ox = x + w - pad_x - tw;
        int32_t oy = y + (h - size) / 2;
        HplTtfStyle st = { font_weight > 0 ? font_weight : 400, 0, 0, 0 };
        hpl_ttf_draw_text_styled(&hpl_ui.ttf, ox, oy, w - pad_x * 2, text, size, color, st, hpl_ui_ttf_blend_cb, NULL);
        return;
    }
    hpl_ui_draw_bitmap_text(x, y, w, h, text, color, align, font_size);
}

void hpl_ui_text_int(
    int32_t x, int32_t y, int32_t w, int32_t h,
    const char *fmt, int32_t value, uint32_t color, int32_t align,
    const char *font_name, int32_t font_size, int32_t font_weight
) {
    if (!fmt) return;
    char out[512];
    size_t out_i = 0u;
    int replaced = 0;
    for (size_t i = 0u; fmt[i] != '\0' && out_i + 1u < sizeof(out); i++) {
        if (fmt[i] == '%' && fmt[i + 1u] == '%') {
            out[out_i++] = '%';
            i++;
            continue;
        }
        if (!replaced && fmt[i] == '%' && fmt[i + 1u] == 'd') {
            char num[32];
            int n = snprintf(num, sizeof(num), "%d", (int)value);
            if (n > 0) {
                for (int k = 0; k < n && out_i + 1u < sizeof(out); k++) {
                    out[out_i++] = num[k];
                }
            }
            replaced = 1;
            i++;
            continue;
        }
        out[out_i++] = fmt[i];
    }
    out[out_i] = '\0';
    hpl_ui_text(x, y, w, h, out, color, align, font_name, font_size, font_weight);
}

const char *hpl_ui_input_get(int32_t id) {
    if (id < 0 || id >= HPL_MAX_TEXT_INPUTS) {
        return "";
    }
    return hpl_ui.input_buf[id];
}

void hpl_ui_input_set(int32_t id, const char *text) {
    if (id < 0 || id >= HPL_MAX_TEXT_INPUTS) {
        return;
    }
    if (!text) {
        hpl_ui.input_buf[id][0] = '\0';
        hpl_ui.input_len[id] = 0;
        return;
    }
    int32_t n = 0;
    while (text[n] != '\0' && n + 1 < HPL_TEXT_INPUT_CAP) {
        hpl_ui.input_buf[id][n] = text[n];
        n++;
    }
    hpl_ui.input_buf[id][n] = '\0';
    hpl_ui.input_len[id] = n;
}

int32_t hpl_ui_input_focused(int32_t id) {
    if (id < 0 || id >= HPL_MAX_TEXT_INPUTS) {
        return 0;
    }
    return hpl_ui.focused_input == id ? 1 : 0;
}

int32_t hpl_ui_text_input(
    int32_t id, int32_t x, int32_t y, int32_t w, int32_t h,
    uint32_t bg, uint32_t focus_bg, int32_t border, uint32_t border_color,
    uint32_t focus_border_color, int32_t radius,
    const char *placeholder, uint32_t text_color, uint32_t placeholder_color,
    const char *font_name, int32_t font_size, int32_t font_weight
) {
    int32_t flags = 0;
    int inside = hpl_ui_point_in_clip(hpl_ui.mouse_x, hpl_ui.mouse_y)
              && hpl_ui.mouse_x >= x && hpl_ui.mouse_x < x + w
              && hpl_ui.mouse_y >= y && hpl_ui.mouse_y < y + h;
    if (inside) {
        hpl_ui.any_hovered = 1;
    }
    if (id >= 0 && id < HPL_MAX_TEXT_INPUTS) {
        if (inside && hpl_ui.mouse_clicked) {
            hpl_ui.focused_input = id;
            hpl_ui.click_consumed_by_input = 1;
        }
        if (hpl_ui.focused_input == id) {
            int32_t k = 0;
            while ((k = hpl_ui_poll_key()) != 0) {
                if (k == 27) {
                    hpl_ui.focused_input = -1;
                    break;
                } else if (k == 13 || k == 10) {
                    flags |= 2;
                } else if (k == 8) {
                    if (hpl_ui.input_len[id] > 0) {
                        hpl_ui.input_len[id]--;
                        hpl_ui.input_buf[id][hpl_ui.input_len[id]] = '\0';
                        flags |= 1;
                    }
                } else if (k >= 32 && k <= 126) {
                    if (hpl_ui.input_len[id] + 1 < HPL_TEXT_INPUT_CAP) {
                        hpl_ui.input_buf[id][hpl_ui.input_len[id]] = (char)k;
                        hpl_ui.input_len[id]++;
                        hpl_ui.input_buf[id][hpl_ui.input_len[id]] = '\0';
                        flags |= 1;
                    }
                }
            }
        }
    }
    int focused = (id >= 0 && id < HPL_MAX_TEXT_INPUTS && hpl_ui.focused_input == id);
    uint32_t draw_bg = focused ? focus_bg : bg;
    uint32_t draw_bc = focused ? focus_border_color : border_color;
    int32_t draw_bd = focused && border < 2 ? 2 : border;
    hpl_ui_rect(x, y, w, h, draw_bg, draw_bd, draw_bc, radius);

    const char *text = (id >= 0 && id < HPL_MAX_TEXT_INPUTS) ? hpl_ui.input_buf[id] : "";
    int has_text = text[0] != '\0';
    const char *shown = has_text ? text : (placeholder ? placeholder : "");
    uint32_t col = has_text ? text_color : placeholder_color;
    int32_t fsize = font_size > 0 ? font_size : 16;
    if (shown[0] != '\0') {
        hpl_ui_text(x, y, w, h, shown, col, 0, font_name, fsize, font_weight);
    }
    if (focused && (((hpl_ui_now_ms() / 500u) & 1u) == 0u)) {
        int32_t pad_x = w >= 20 ? 8 : (w / 4);
        int32_t tw = 0;
        if (has_text) {
            if (hpl_ui.ttf.valid) {
                tw = hpl_ttf_measure_text(&hpl_ui.ttf, text, fsize);
            } else {
                tw = (int32_t)strlen(text) * (fsize > 12 ? (fsize * 5 / 9) : 7);
            }
        }
        int32_t cx = x + pad_x + tw + 1;
        int32_t max_cx = x + w - pad_x;
        if (cx > max_cx) cx = max_cx;
        int32_t ch = fsize + 2;
        if (ch > h - 6) ch = h - 6;
        if (ch > 2) {
            int32_t cy = y + (h - ch) / 2;
            hpl_ui_rect(cx, cy, 2, ch, text_color, 0, text_color, 0);
        }
    }
    return flags;
}

int32_t hpl_ui_scroll_begin(int32_t id, int32_t x, int32_t y, int32_t w, int32_t h, int32_t content_h) {
    int32_t max_scroll = content_h > h ? (content_h - h) : 0;
    int32_t off = 0;
    if (id >= 0 && id < HPL_MAX_SCROLL_SLOTS) {
        int inside = hpl_ui.mouse_x >= x && hpl_ui.mouse_x < x + w
                  && hpl_ui.mouse_y >= y && hpl_ui.mouse_y < y + h;
        if (hpl_ui.wheel_delta != 0 && (inside || hpl_ui.owns_heap_pixels)) {
            hpl_ui.scroll_y[id] -= hpl_ui.wheel_delta;
            hpl_ui.wheel_delta = 0;
        }
        if (hpl_ui.scroll_y[id] < 0) hpl_ui.scroll_y[id] = 0;
        if (hpl_ui.scroll_y[id] > max_scroll) hpl_ui.scroll_y[id] = max_scroll;
        off = hpl_ui.scroll_y[id];
    }
    hpl_ui_clip_push(x, y, w, h);
    return off;
}

void hpl_ui_scroll_end(int32_t id, int32_t x, int32_t y, int32_t w, int32_t h, int32_t content_h) {
    hpl_ui_clip_pop();
    if (content_h <= h || w < 10 || h < 12) return;
    int32_t max_scroll = content_h - h;
    int32_t off = (id >= 0 && id < HPL_MAX_SCROLL_SLOTS) ? hpl_ui.scroll_y[id] : 0;
    int32_t thumb_h = (int32_t)((int64_t)h * h / content_h);
    if (thumb_h < 20) thumb_h = 20;
    if (thumb_h > h) thumb_h = h;
    int32_t track = h - thumb_h;
    int32_t thumb_y = y + (max_scroll > 0 ? (int32_t)((int64_t)off * track / max_scroll) : 0);
    hpl_ui_rect(x + w - 7, thumb_y, 5, thumb_h, 0x94A3B8u, 0, 0x94A3B8u, 2);
}

void hpl_ui_present(void) {
    if (hpl_ui.mouse_clicked && !hpl_ui.click_consumed_by_input) {
        hpl_ui.focused_input = -1;
    }
#ifdef _WIN32
    if (hpl_ui.hwnd && hpl_ui.hdc && hpl_ui.mem_dc) {
        hpl_ui_blit(hpl_ui.hdc);
        Sleep(16);
    }
#endif
}

void hpl_ui_close(void) {
#ifdef _WIN32
    for (int i = 0; i < HPL_FONT_CACHE_SLOTS; i++) {
        if (hpl_ui.font_cache[i].handle) {
            DeleteObject((HFONT)hpl_ui.font_cache[i].handle);
            hpl_ui.font_cache[i].handle = NULL;
        }
    }
    if (hpl_ui.mem_dc) {
        if (hpl_ui.old_bitmap) {
            SelectObject(hpl_ui.mem_dc, hpl_ui.old_bitmap);
        }
        if (hpl_ui.dib_bitmap) {
            DeleteObject(hpl_ui.dib_bitmap);
        }
        DeleteDC(hpl_ui.mem_dc);
    }
    if (hpl_ui.hwnd && hpl_ui.hdc) {
        ReleaseDC(hpl_ui.hwnd, hpl_ui.hdc);
        DestroyWindow(hpl_ui.hwnd);
    }
#endif
    if (hpl_ui.owns_heap_pixels) {
        free(hpl_ui.pixels);
    }
    memset(&hpl_ui, 0, sizeof(hpl_ui));
}
