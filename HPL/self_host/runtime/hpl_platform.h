#ifndef HPL_PLATFORM_H
#define HPL_PLATFORM_H

#include <stdint.h>

typedef struct {
    int32_t width;
    int32_t height;
    int32_t mouse_x;
    int32_t mouse_y;
    int32_t mouse_down;
    int32_t mouse_clicked;
    int32_t should_close;
} HplPlatformEvent;

int32_t hpl_platform_open(const char *title, int32_t width, int32_t height, uint32_t **out_pixels);
int32_t hpl_platform_poll_event(HplPlatformEvent *out_event);
uint64_t hpl_platform_now_ms(void);
void hpl_platform_present(const uint32_t *pixels, int32_t width, int32_t height);
void hpl_platform_close(void);

#endif
