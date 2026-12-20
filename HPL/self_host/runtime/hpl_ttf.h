#ifndef HPL_TTF_H
#define HPL_TTF_H

#include <stddef.h>
#include <stdint.h>

#define HPL_TTF_MAX_FILE_BYTES (8u * 1024u * 1024u)
#define HPL_TTF_MAX_CONTOURS 128
#define HPL_TTF_MAX_POINTS 2048
#define HPL_TTF_MAX_EDGES 4096
#define HPL_TTF_MAX_GLYPH_PX 256

typedef struct {
    const uint8_t *data;
    size_t size;
    uint32_t head_off;
    uint32_t head_len;
    uint32_t hhea_off;
    uint32_t hhea_len;
    uint32_t maxp_off;
    uint32_t maxp_len;
    uint32_t hmtx_off;
    uint32_t hmtx_len;
    uint32_t loca_off;
    uint32_t loca_len;
    uint32_t cmap_off;
    uint32_t cmap_len;
    uint32_t glyf_off;
    uint32_t glyf_len;
    uint32_t kern_off;
    uint32_t kern_len;
    uint32_t kern0_off;
    uint16_t kern0_pairs;
    uint32_t cmap4_off;
    uint16_t units_per_em;
    uint16_t num_glyphs;
    uint16_t num_hmetrics;
    int16_t loca_format;
    int16_t ascender;
    int16_t descender;
    int16_t line_gap;
    int valid;
} HplTtfFont;

typedef struct {
    int32_t weight;
    int italic;
    int underline;
    int strikeout;
} HplTtfStyle;

typedef void (*HplTtfBlendFn)(int32_t x, int32_t y, uint32_t rgb, uint32_t alpha, void *user);

int hpl_ttf_load(HplTtfFont *font, const uint8_t *data, size_t size);
int hpl_ttf_line_height(const HplTtfFont *font, int32_t pixel_height);
int hpl_ttf_measure_text(const HplTtfFont *font, const char *text, int32_t pixel_height);
void hpl_ttf_draw_text(
    const HplTtfFont *font,
    int32_t x, int32_t y, int32_t max_w,
    const char *text,
    int32_t pixel_height,
    uint32_t rgb,
    HplTtfBlendFn blend,
    void *user
);
void hpl_ttf_draw_text_styled(
    const HplTtfFont *font,
    int32_t x, int32_t y, int32_t max_w,
    const char *text,
    int32_t pixel_height,
    uint32_t rgb,
    HplTtfStyle style,
    HplTtfBlendFn blend,
    void *user
);

#endif
