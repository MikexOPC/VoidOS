#include "hpl_ttf.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    float x0, y0;
    float x1, y1;
    int dir;
} TtfEdge;

typedef struct {
    int32_t x;
    int32_t y;
    uint8_t on_curve;
} TtfPoint;

typedef struct {
    TtfEdge  edges[HPL_TTF_MAX_EDGES];
    TtfPoint points[HPL_TTF_MAX_POINTS];
    uint8_t  flags[HPL_TTF_MAX_POINTS];
    uint16_t ends[HPL_TTF_MAX_CONTOURS];
} TtfScratch;

// ====== ttf_in_bounds ====== //
static int ttf_in_bounds(size_t size, size_t off, size_t len) {
    return off <= size && len <= (size - off);
}

// ====== ttf_u16 ====== //
static int ttf_u16(const uint8_t *d, size_t sz, size_t off, uint16_t *out) {
    if (!ttf_in_bounds(sz, off, 2u)) return 0;
    *out = (uint16_t)(((uint16_t)d[off] << 8) | (uint16_t)d[off + 1u]);
    return 1;
}

// ====== ttf_i16 ====== //
static int ttf_i16(const uint8_t *d, size_t sz, size_t off, int16_t *out) {
    uint16_t u = 0;
    if (!ttf_u16(d, sz, off, &u)) return 0;
    *out = (int16_t)u;
    return 1;
}

// ====== ttf_u32 ====== //
static int ttf_u32(const uint8_t *d, size_t sz, size_t off, uint32_t *out) {
    if (!ttf_in_bounds(sz, off, 4u)) return 0;
    *out = ((uint32_t)d[off] << 24)
         | ((uint32_t)d[off + 1u] << 16)
         | ((uint32_t)d[off + 2u] << 8)
         | (uint32_t)d[off + 3u];
    return 1;
}

// ====== ttf_find_table ====== //
static int ttf_find_table(const uint8_t *d, size_t sz, const char tag[4], uint32_t *off, uint32_t *len) {
    uint16_t num_tables = 0;
    if (!ttf_u16(d, sz, 4u, &num_tables) || num_tables > 64u) return 0;
    for (uint16_t i = 0; i < num_tables; i++) {
        size_t rec = 12u + (size_t)i * 16u;
        if (!ttf_in_bounds(sz, rec, 16u)) return 0;
        if (d[rec] == (uint8_t)tag[0] && d[rec + 1u] == (uint8_t)tag[1]
            && d[rec + 2u] == (uint8_t)tag[2] && d[rec + 3u] == (uint8_t)tag[3]) {
            uint32_t toff = 0, tlen = 0;
            if (!ttf_u32(d, sz, rec + 8u, &toff) || !ttf_u32(d, sz, rec + 12u, &tlen)) return 0;
            if (!ttf_in_bounds(sz, toff, tlen)) return 0;
            *off = toff;
            *len = tlen;
            return 1;
        }
    }
    return 0;
}

// ====== ttf_find_cmap4 ====== //
static int ttf_find_cmap4(HplTtfFont *font) {
    uint16_t num_enc = 0;
    if (!ttf_u16(font->data, font->size, font->cmap_off + 2u, &num_enc) || num_enc > 64u) return 0;
    uint32_t best_off = 0;
    for (uint16_t i = 0; i < num_enc; i++) {
        size_t rec = (size_t)font->cmap_off + 4u + (size_t)i * 8u;
        uint16_t pid = 0, eid = 0;
        uint32_t sub = 0;
        if (!ttf_u16(font->data, font->size, rec, &pid)
            || !ttf_u16(font->data, font->size, rec + 2u, &eid)
            || !ttf_u32(font->data, font->size, rec + 4u, &sub)) {
            return 0;
        }
        if (sub >= font->cmap_len) continue;
        uint32_t abs_sub = font->cmap_off + sub;
        uint16_t fmt = 0;
        if (!ttf_u16(font->data, font->size, abs_sub, &fmt) || fmt != 4u) continue;
        if (pid == 3u && (eid == 1u || eid == 10u)) {
            font->cmap4_off = abs_sub;
            return 1;
        }
        if (pid == 0u && best_off == 0u) {
            best_off = abs_sub;
        }
    }
    if (best_off != 0u) {
        font->cmap4_off = best_off;
        return 1;
    }
    return 0;
}

// ====== hpl_ttf_load ====== //
int hpl_ttf_load(HplTtfFont *font, const uint8_t *data, size_t size) {
    if (!font) return 0;
    memset(font, 0, sizeof(*font));
    if (!data || size < 12u || size > HPL_TTF_MAX_FILE_BYTES) return 0;
    uint32_t sfnt = 0;
    if (!ttf_u32(data, size, 0u, &sfnt)) return 0;
    if (sfnt != 0x00010000u && sfnt != 0x74727565u) return 0;

    font->data = data;
    font->size = size;
    if (!ttf_find_table(data, size, "head", &font->head_off, &font->head_len)
        || !ttf_find_table(data, size, "hhea", &font->hhea_off, &font->hhea_len)
        || !ttf_find_table(data, size, "maxp", &font->maxp_off, &font->maxp_len)
        || !ttf_find_table(data, size, "hmtx", &font->hmtx_off, &font->hmtx_len)
        || !ttf_find_table(data, size, "loca", &font->loca_off, &font->loca_len)
        || !ttf_find_table(data, size, "cmap", &font->cmap_off, &font->cmap_len)
        || !ttf_find_table(data, size, "glyf", &font->glyf_off, &font->glyf_len)) {
        return 0;
    }
    if (!ttf_u16(data, size, font->head_off + 18u, &font->units_per_em)
        || font->units_per_em < 16u || font->units_per_em > 16384u) {
        return 0;
    }
    if (!ttf_i16(data, size, font->head_off + 50u, &font->loca_format)
        || (font->loca_format != 0 && font->loca_format != 1)) {
        return 0;
    }
    if (!ttf_i16(data, size, font->hhea_off + 4u, &font->ascender)
        || !ttf_i16(data, size, font->hhea_off + 6u, &font->descender)
        || !ttf_i16(data, size, font->hhea_off + 8u, &font->line_gap)
        || !ttf_u16(data, size, font->hhea_off + 34u, &font->num_hmetrics)
        || !ttf_u16(data, size, font->maxp_off + 4u, &font->num_glyphs)
        || font->num_glyphs == 0u || font->num_hmetrics == 0u) {
        return 0;
    }
    if (ttf_find_table(data, size, "kern", &font->kern_off, &font->kern_len) && font->kern_len >= 18u) {
        uint16_t kver = 0, knt = 0;
        if (ttf_u16(data, size, font->kern_off, &kver) && kver == 0u
            && ttf_u16(data, size, font->kern_off + 2u, &knt) && knt > 0u) {
            uint16_t sub_ver = 0, sub_len = 0, sub_cov = 0, n_pairs = 0;
            size_t sub_off = (size_t)font->kern_off + 4u;
            if (ttf_u16(data, size, sub_off, &sub_ver)
                && ttf_u16(data, size, sub_off + 2u, &sub_len)
                && ttf_u16(data, size, sub_off + 4u, &sub_cov)
                && (sub_cov & 0xFF00u) == 0u && (sub_cov & 0x0001u) != 0u
                && ttf_u16(data, size, sub_off + 6u, &n_pairs)
                && ttf_in_bounds(size, sub_off + 14u, (size_t)n_pairs * 6u)) {
                font->kern0_off = (uint32_t)(sub_off + 14u);
                font->kern0_pairs = n_pairs;
            }
        }
    }
    if (!ttf_find_cmap4(font)) return 0;
    font->valid = 1;
    return 1;
}

// ====== ttf_kern_advance ====== //
static int32_t ttf_kern_advance(const HplTtfFont *font, uint16_t left_gid, uint16_t right_gid) {
    if (font->kern0_pairs == 0u) return 0;
    uint32_t key = ((uint32_t)left_gid << 16) | (uint32_t)right_gid;
    int lo = 0;
    int hi = (int)font->kern0_pairs - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        size_t off = (size_t)font->kern0_off + (size_t)mid * 6u;
        uint32_t pair = 0;
        if (!ttf_u32(font->data, font->size, off, &pair)) return 0;
        if (pair == key) {
            int16_t val = 0;
            if (!ttf_i16(font->data, font->size, off + 4u, &val)) return 0;
            return (int32_t)val;
        }
        if (pair < key) lo = mid + 1;
        else hi = mid - 1;
    }
    return 0;
}

static uint16_t ttf_ascii_gid[128];
static uint16_t ttf_ascii_adv[128];
static const uint8_t *ttf_ascii_font_data = NULL;
static size_t ttf_ascii_font_size = 0u;

// ====== ttf_glyph_index_uncached ====== //
static uint16_t ttf_glyph_index_uncached(const HplTtfFont *font, uint32_t codepoint) {
    if (!font->valid || codepoint > 0xFFFFu) return 0u;
    uint16_t seg_count_x2 = 0;
    uint32_t base = font->cmap4_off;
    if (!ttf_u16(font->data, font->size, base + 6u, &seg_count_x2) || seg_count_x2 < 2u) return 0u;
    uint32_t seg_count = seg_count_x2 / 2u;
    uint32_t end_base = base + 14u;
    uint32_t start_base = end_base + seg_count_x2 + 2u;
    uint32_t delta_base = start_base + seg_count_x2;
    uint32_t range_base = delta_base + seg_count_x2;

    for (uint32_t i = 0; i < seg_count; i++) {
        uint16_t end_c = 0, start_c = 0, range_off = 0;
        int16_t delta = 0;
        if (!ttf_u16(font->data, font->size, end_base + i * 2u, &end_c)) return 0u;
        if (codepoint > end_c) continue;
        if (!ttf_u16(font->data, font->size, start_base + i * 2u, &start_c)) return 0u;
        if (codepoint < start_c) return 0u;
        if (!ttf_i16(font->data, font->size, delta_base + i * 2u, &delta)) return 0u;
        if (!ttf_u16(font->data, font->size, range_base + i * 2u, &range_off)) return 0u;
        if (range_off == 0u) {
            return (uint16_t)((codepoint + (uint32_t)(int32_t)delta) & 0xFFFFu);
        }
        size_t glyph_id_off = (size_t)range_base + i * 2u + (size_t)range_off + (codepoint - start_c) * 2u;
        uint16_t gid = 0;
        if (!ttf_u16(font->data, font->size, glyph_id_off, &gid) || gid == 0u) return 0u;
        return (uint16_t)((gid + (uint32_t)(int32_t)delta) & 0xFFFFu);
    }
    return 0u;
}

// ====== ttf_glyph_advance ====== //
static int32_t ttf_glyph_advance(const HplTtfFont *font, uint16_t gid) {
    uint16_t idx = gid < font->num_hmetrics ? gid : (uint16_t)(font->num_hmetrics - 1u);
    uint16_t adv = 0;
    if (!ttf_u16(font->data, font->size, (size_t)font->hmtx_off + (size_t)idx * 4u, &adv)) return 0;
    return (int32_t)adv;
}

// ====== ttf_ascii_sync ====== //
static void ttf_ascii_sync(const HplTtfFont *font) {
    if (font->data == ttf_ascii_font_data && font->size == ttf_ascii_font_size) {
        return;
    }
    ttf_ascii_font_data = font->data;
    ttf_ascii_font_size = font->size;
    for (uint32_t cp = 0u; cp < 128u; cp++) {
        uint16_t gid = ttf_glyph_index_uncached(font, cp);
        ttf_ascii_gid[cp] = gid;
        ttf_ascii_adv[cp] = (uint16_t)ttf_glyph_advance(font, gid);
    }
}

// ====== ttf_glyph_index ====== //
static uint16_t ttf_glyph_index(const HplTtfFont *font, uint32_t codepoint) {
    if (!font->valid || codepoint > 0xFFFFu) return 0u;
    if (codepoint < 128u) {
        ttf_ascii_sync(font);
        return ttf_ascii_gid[codepoint];
    }
    return ttf_glyph_index_uncached(font, codepoint);
}

// ====== ttf_glyph_range ====== //
static int ttf_glyph_range(const HplTtfFont *font, uint16_t gid, uint32_t *out_off, uint32_t *out_len) {
    if (gid >= font->num_glyphs) return 0;
    uint32_t g0 = 0, g1 = 0;
    if (font->loca_format == 0) {
        uint16_t a = 0, b = 0;
        if (!ttf_u16(font->data, font->size, font->loca_off + (size_t)gid * 2u, &a)) return 0;
        if (!ttf_u16(font->data, font->size, font->loca_off + (size_t)(gid + 1u) * 2u, &b)) return 0;
        g0 = (uint32_t)a * 2u;
        g1 = (uint32_t)b * 2u;
    } else {
        if (!ttf_u32(font->data, font->size, font->loca_off + (size_t)gid * 4u, &g0)) return 0;
        if (!ttf_u32(font->data, font->size, font->loca_off + (size_t)(gid + 1u) * 4u, &g1)) return 0;
    }
    if (g1 < g0 || g1 > font->glyf_len) return 0;
    *out_off = font->glyf_off + g0;
    *out_len = g1 - g0;
    return 1;
}

// ====== ttf_push_edge ====== //
static void ttf_push_edge(TtfEdge *edges, int *count, float x0, float y0, float x1, float y1) {
    if (*count >= HPL_TTF_MAX_EDGES || y0 == y1) return;
    TtfEdge *e = &edges[(*count)++];
    if (y0 < y1) {
        e->x0 = x0; e->y0 = y0;
        e->x1 = x1; e->y1 = y1;
        e->dir = 1;
    } else {
        e->x0 = x1; e->y0 = y1;
        e->x1 = x0; e->y1 = y0;
        e->dir = -1;
    }
}

// ====== ttf_push_quad ====== //
static void ttf_push_quad(TtfEdge *edges, int *count, float x0, float y0, float cx, float cy, float x1, float y1) {
    float mx = (x0 + 2.0f * cx + x1) * 0.25f;
    float my = (y0 + 2.0f * cy + y1) * 0.25f;
    float lx = (x0 + x1) * 0.5f;
    float ly = (y0 + y1) * 0.5f;
    float err = (mx > lx ? mx - lx : lx - mx) + (my > ly ? my - ly : ly - my);
    int steps = (int)(err * 2.5f) + 2;
    if (steps < 2) steps = 2;
    if (steps > 16) steps = 16;
    float px = x0, py = y0;
    for (int i = 1; i <= steps; i++) {
        float t = (float)i / (float)steps;
        float mt = 1.0f - t;
        float nx = mt * mt * x0 + 2.0f * mt * t * cx + t * t * x1;
        float ny = mt * mt * y0 + 2.0f * mt * t * cy + t * t * y1;
        ttf_push_edge(edges, count, px, py, nx, ny);
        px = nx;
        py = ny;
    }
}

#define HPL_TTF_CACHE_SLOTS 128u
#define HPL_TTF_CACHE_ATLAS (128u * 1024u)

typedef struct {
    const uint8_t *font_data;
    size_t font_size;
    uint32_t offset;
    uint16_t gid;
    int16_t pixel_height;
    int16_t ix0;
    int16_t iy0;
    int16_t gw;
    int16_t gh;
    uint8_t italic;
    uint8_t valid;
} TtfGlyphCacheEntry;

static TtfGlyphCacheEntry ttf_cache_entries[HPL_TTF_CACHE_SLOTS];
static uint8_t ttf_cache_atlas[HPL_TTF_CACHE_ATLAS];
static uint32_t ttf_cache_used = 0u;
static const uint8_t *ttf_cache_font_data = NULL;
static size_t ttf_cache_font_size = 0u;

// ====== ttf_cache_reset ====== //
static void ttf_cache_reset(const HplTtfFont *font) {
    memset(ttf_cache_entries, 0, sizeof(ttf_cache_entries));
    ttf_cache_used = 0u;
    ttf_cache_font_data = font ? font->data : NULL;
    ttf_cache_font_size = font ? font->size : 0u;
}

// ====== ttf_cache_slot ====== //
static uint32_t ttf_cache_slot(uint16_t gid, int32_t pixel_height, int italic) {
    uint32_t h = (uint32_t)gid * 2654435761u;
    h ^= (uint32_t)pixel_height * 40503u;
    h ^= (uint32_t)(italic ? 1u : 0u) * 12289u;
    return h & (HPL_TTF_CACHE_SLOTS - 1u);
}

// ====== ttf_cache_find ====== //
static const TtfGlyphCacheEntry *ttf_cache_find(
    const HplTtfFont *font,
    uint16_t gid,
    int32_t pixel_height,
    int italic
) {
    if (font->data != ttf_cache_font_data || font->size != ttf_cache_font_size) {
        ttf_cache_reset(font);
        return NULL;
    }
    const TtfGlyphCacheEntry *e = &ttf_cache_entries[ttf_cache_slot(gid, pixel_height, italic)];
    if (!e->valid
        || e->font_data != font->data
        || e->font_size != font->size
        || e->gid != gid
        || e->pixel_height != (int16_t)pixel_height
        || e->italic != (uint8_t)(italic ? 1u : 0u)) {
        return NULL;
    }
    return e;
}

// ====== ttf_blit_row ====== //
static void ttf_blit_row(
    const uint8_t *cov,
    int32_t gw,
    int32_t origin_x,
    int32_t ix0,
    int32_t baseline_y,
    int32_t py,
    uint32_t rgb,
    HplTtfStyle style,
    HplTtfBlendFn blend,
    void *user
) {
    float shear = style.italic ? 0.21f : 0.0f;
    int32_t slant_dx = (int32_t)((float)(-py) * shear);
    int32_t py_out = baseline_y + py;
    for (int32_t dx = 0; dx < gw; dx++) {
        uint32_t a = cov[dx];
        if (a == 0u) continue;
        if (style.weight > 0 && style.weight <= 300) {
            a = (a * 198u) / 255u;
        }
        int32_t px = origin_x + ix0 + dx + slant_dx;
        blend(px, py_out, rgb, a, user);
        if (style.weight >= 500) {
            uint32_t extra = style.weight >= 700 ? a : (style.weight >= 600 ? (a * 168u) / 255u : (a * 96u) / 255u);
            if (extra > 0u) {
                blend(px + 1, py_out, rgb, extra, user);
            }
        }
        if (style.weight >= 800) {
            uint32_t extra2 = (a * 150u) / 255u;
            if (extra2 > 0u) {
                blend(px + 2, py_out, rgb, extra2, user);
            }
        }
    }
}

// ====== ttf_rasterize_glyph ====== //
static void ttf_rasterize_glyph(
    const HplTtfFont *font,
    uint16_t gid,
    int32_t origin_x,
    int32_t baseline_y,
    float scale,
    uint32_t rgb,
    HplTtfStyle style,
    HplTtfBlendFn blend,
    void *user,
    TtfScratch *scratch,
    int depth
) {
    if (depth > 4) return;
    int32_t pixel_height = (int32_t)(scale * (float)font->units_per_em + 0.5f);
    if (pixel_height > 0 && pixel_height <= HPL_TTF_MAX_GLYPH_PX) {
        const TtfGlyphCacheEntry *hit = ttf_cache_find(font, gid, pixel_height, style.italic);
        if (hit) {
            const uint8_t *base = ttf_cache_atlas + hit->offset;
            for (int32_t ry = 0; ry < hit->gh; ry++) {
                ttf_blit_row(
                    base + (size_t)ry * (size_t)hit->gw,
                    hit->gw,
                    origin_x,
                    hit->ix0,
                    baseline_y,
                    hit->iy0 + ry,
                    rgb,
                    style,
                    blend,
                    user
                );
            }
            return;
        }
    }
    uint32_t goff = 0, glen = 0;
    if (!ttf_glyph_range(font, gid, &goff, &glen) || glen < 10u) return;
    int16_t num_contours = 0;
    if (!ttf_i16(font->data, font->size, goff, &num_contours)) return;
    if (num_contours < 0) {
        size_t cur = (size_t)goff + 10u;
        for (int comp = 0; comp < 16; comp++) {
            uint16_t cflags = 0, cgid = 0;
            if (!ttf_u16(font->data, font->size, cur, &cflags)
                || !ttf_u16(font->data, font->size, cur + 2u, &cgid)) {
                return;
            }
            cur += 4u;
            int32_t dx = 0, dy = 0;
            if (cflags & 0x0001u) {
                int16_t a = 0, b = 0;
                if (!ttf_i16(font->data, font->size, cur, &a)
                    || !ttf_i16(font->data, font->size, cur + 2u, &b)) {
                    return;
                }
                cur += 4u;
                if (cflags & 0x0002u) { dx = a; dy = b; }
            } else {
                if (!ttf_in_bounds(font->size, cur, 2u)) return;
                int8_t a = (int8_t)font->data[cur];
                int8_t b = (int8_t)font->data[cur + 1u];
                cur += 2u;
                if (cflags & 0x0002u) { dx = a; dy = b; }
            }
            size_t skip = 0u;
            if (cflags & 0x0008u) { skip = 2u; }
            else if (cflags & 0x0040u) { skip = 4u; }
            else if (cflags & 0x0080u) { skip = 8u; }
            if (!ttf_in_bounds(font->size, cur, skip)) return;
            cur += skip;
            int32_t cx = origin_x + (int32_t)((float)dx * scale + (dx >= 0 ? 0.5f : -0.5f));
            int32_t cy = baseline_y - (int32_t)((float)dy * scale + (dy >= 0 ? 0.5f : -0.5f));
            ttf_rasterize_glyph(font, cgid, cx, cy, scale, rgb, style, blend, user, scratch, depth + 1);
            if (!(cflags & 0x0020u)) break;
        }
        return;
    }
    if (num_contours == 0 || num_contours > HPL_TTF_MAX_CONTOURS) return;

    uint16_t *end_pts = scratch->ends;
    size_t cur = (size_t)goff + 10u;
    for (int c = 0; c < num_contours; c++) {
        if (!ttf_u16(font->data, font->size, cur, &end_pts[c])) return;
        cur += 2u;
    }
    int num_pts = (int)end_pts[num_contours - 1] + 1;
    if (num_pts <= 0 || num_pts > HPL_TTF_MAX_POINTS) return;

    uint16_t instr_len = 0;
    if (!ttf_u16(font->data, font->size, cur, &instr_len)) return;
    cur += 2u + (size_t)instr_len;
    if (!ttf_in_bounds(font->size, cur, 1u)) return;

    uint8_t *flags = scratch->flags;
    TtfPoint *pts = scratch->points;
    for (int i = 0; i < num_pts; ) {
        if (!ttf_in_bounds(font->size, cur, 1u)) return;
        uint8_t f = font->data[cur++];
        flags[i++] = f;
        if (f & 0x08u) {
            if (!ttf_in_bounds(font->size, cur, 1u)) return;
            uint8_t rep = font->data[cur++];
            for (uint8_t r = 0; r < rep && i < num_pts; r++) {
                flags[i++] = f;
            }
        }
    }

    int32_t x = 0;
    for (int i = 0; i < num_pts; i++) {
        uint8_t f = flags[i];
        if (f & 0x02u) {
            if (!ttf_in_bounds(font->size, cur, 1u)) return;
            int32_t dx = (int32_t)font->data[cur++];
            x += (f & 0x10u) ? dx : -dx;
        } else if (!(f & 0x10u)) {
            int16_t dx = 0;
            if (!ttf_i16(font->data, font->size, cur, &dx)) return;
            cur += 2u;
            x += dx;
        }
        pts[i].x = x;
        pts[i].on_curve = (uint8_t)(f & 0x01u);
    }

    int32_t y = 0;
    for (int i = 0; i < num_pts; i++) {
        uint8_t f = flags[i];
        if (f & 0x04u) {
            if (!ttf_in_bounds(font->size, cur, 1u)) return;
            int32_t dy = (int32_t)font->data[cur++];
            y += (f & 0x20u) ? dy : -dy;
        } else if (!(f & 0x20u)) {
            int16_t dy = 0;
            if (!ttf_i16(font->data, font->size, cur, &dy)) return;
            cur += 2u;
            y += dy;
        }
        pts[i].y = y;
    }

    TtfEdge *edges = scratch->edges;
    int edge_count = 0;
    int start = 0;
    float min_x = 1e9f, max_x = -1e9f, min_y = 1e9f, max_y = -1e9f;

    for (int c = 0; c < num_contours; c++) {
        int end = (int)end_pts[c];
        if (end < start || end >= num_pts) return;
        int n = end - start + 1;
        TtfPoint first = pts[start];
        TtfPoint last = pts[end];
        float sx = first.on_curve
            ? (float)first.x * scale
            : (last.on_curve ? (float)last.x * scale : ((float)(last.x + first.x) * 0.5f) * scale);
        float sy = first.on_curve
            ? -(float)first.y * scale
            : (last.on_curve ? -(float)last.y * scale : -((float)(last.y + first.y) * 0.5f) * scale);
        float px = sx, py = sy;
        int idx0 = first.on_curve ? 1 : 0;

        for (int k = idx0; k < n; k++) {
            TtfPoint p = pts[start + k];
            float pfx = (float)p.x * scale;
            float pfy = -(float)p.y * scale;
            if (p.on_curve) {
                ttf_push_edge(edges, &edge_count, px, py, pfx, pfy);
                px = pfx; py = pfy;
            } else {
                TtfPoint nxt = pts[start + ((k + 1) % n)];
                float nfx = (float)nxt.x * scale;
                float nfy = -(float)nxt.y * scale;
                if (nxt.on_curve) {
                    ttf_push_quad(edges, &edge_count, px, py, pfx, pfy, nfx, nfy);
                    px = nfx; py = nfy;
                    k++;
                } else {
                    float mx = (pfx + nfx) * 0.5f;
                    float my = (pfy + nfy) * 0.5f;
                    ttf_push_quad(edges, &edge_count, px, py, pfx, pfy, mx, my);
                    px = mx; py = my;
                }
            }
        }
        if (px != sx || py != sy) {
            ttf_push_edge(edges, &edge_count, px, py, sx, sy);
        }
        start = end + 1;
    }

    for (int i = 0; i < edge_count; i++) {
        if (edges[i].x0 < min_x) min_x = edges[i].x0;
        if (edges[i].x1 < min_x) min_x = edges[i].x1;
        if (edges[i].x0 > max_x) max_x = edges[i].x0;
        if (edges[i].x1 > max_x) max_x = edges[i].x1;
        if (edges[i].y0 < min_y) min_y = edges[i].y0;
        if (edges[i].y1 > max_y) max_y = edges[i].y1;
    }
    if (edge_count == 0) return;

    int32_t ix0 = (int32_t)min_x - 1;
    int32_t ix1 = (int32_t)max_x + 2;
    int32_t iy0 = (int32_t)min_y - 1;
    int32_t iy1 = (int32_t)max_y + 2;
    if (ix1 - ix0 > HPL_TTF_MAX_GLYPH_PX || iy1 - iy0 > HPL_TTF_MAX_GLYPH_PX) return;

    int32_t gw = ix1 - ix0;
    int32_t gh = iy1 - iy0;
    TtfGlyphCacheEntry *cache_slot = NULL;
    uint8_t *cache_dst = NULL;
    if (pixel_height > 0 && pixel_height <= HPL_TTF_MAX_GLYPH_PX && gw > 0 && gh > 0) {
        uint32_t need = (uint32_t)gw * (uint32_t)gh;
        if (need <= HPL_TTF_CACHE_ATLAS) {
            if (need > HPL_TTF_CACHE_ATLAS - ttf_cache_used) {
                ttf_cache_reset(font);
            }
            uint32_t slot = ttf_cache_slot(gid, pixel_height, style.italic);
            cache_slot = &ttf_cache_entries[slot];
            cache_dst = ttf_cache_atlas + ttf_cache_used;
            cache_slot->font_data = font->data;
            cache_slot->font_size = font->size;
            cache_slot->offset = ttf_cache_used;
            cache_slot->gid = gid;
            cache_slot->pixel_height = (int16_t)pixel_height;
            cache_slot->ix0 = (int16_t)ix0;
            cache_slot->iy0 = (int16_t)iy0;
            cache_slot->gw = (int16_t)gw;
            cache_slot->gh = (int16_t)gh;
            cache_slot->italic = (uint8_t)(style.italic ? 1u : 0u);
            cache_slot->valid = 1u;
            ttf_cache_used += need;
        }
    }
    float xs[256];
    for (int32_t py = iy0; py < iy1; py++) {
        uint8_t cov[HPL_TTF_MAX_GLYPH_PX];
        uint8_t *row_cov = cache_dst ? (cache_dst + (size_t)(py - iy0) * (size_t)gw) : cov;
        memset(row_cov, 0, (size_t)gw);
        for (int sy = 0; sy < 4; sy++) {
            float sample_y = (float)py + ((float)sy + 0.5f) * 0.25f;
            int n_xs = 0;
            for (int i = 0; i < edge_count && n_xs < 256; i++) {
                TtfEdge *e = &edges[i];
                if (sample_y >= e->y0 && sample_y < e->y1) {
                    float t = (sample_y - e->y0) / (e->y1 - e->y0);
                    xs[n_xs++] = e->x0 + t * (e->x1 - e->x0);
                }
            }
            if (n_xs < 2) continue;
            for (int i = 1; i < n_xs; i++) {
                float key = xs[i];
                int j = i - 1;
                while (j >= 0 && xs[j] > key) {
                    xs[j + 1] = xs[j];
                    j--;
                }
                xs[j + 1] = key;
            }
            for (int k = 0; k + 1 < n_xs; k += 2) {
                float a = xs[k];
                float b = xs[k + 1];
                int32_t pa = (int32_t)a;
                int32_t pb = (int32_t)b;
                for (int32_t px = pa; px <= pb; px++) {
                    if (px < ix0 || px >= ix1) continue;
                    float seg_a = a > (float)px ? a : (float)px;
                    float seg_b = b < (float)(px + 1) ? b : (float)(px + 1);
                    if (seg_b > seg_a) {
                        int add = (int)((seg_b - seg_a) * 64.0f + 0.5f);
                        int v = (int)row_cov[px - ix0] + add;
                        row_cov[px - ix0] = (uint8_t)(v > 255 ? 255 : v);
                    }
                }
            }
        }
        ttf_blit_row(row_cov, gw, origin_x, ix0, baseline_y, py, rgb, style, blend, user);
    }
}

// ====== ttf_next_utf8 ====== //
static uint32_t ttf_next_utf8(const char **p) {
    const unsigned char *s = (const unsigned char *)*p;
    if (*s == 0u) return 0u;
    if (s[0] < 0x80u) { *p += 1; return s[0]; }
    if ((s[0] & 0xE0u) == 0xC0u && (s[1] & 0xC0u) == 0x80u) {
        *p += 2;
        return ((uint32_t)(s[0] & 0x1Fu) << 6) | (uint32_t)(s[1] & 0x3Fu);
    }
    if ((s[0] & 0xF0u) == 0xE0u && (s[1] & 0xC0u) == 0x80u && (s[2] & 0xC0u) == 0x80u) {
        *p += 3;
        return ((uint32_t)(s[0] & 0x0Fu) << 12)
             | ((uint32_t)(s[1] & 0x3Fu) << 6)
             | (uint32_t)(s[2] & 0x3Fu);
    }
    *p += 1;
    return '?';
}

// ====== hpl_ttf_line_height ====== //
int hpl_ttf_line_height(const HplTtfFont *font, int32_t pixel_height) {
    if (!font || !font->valid || pixel_height <= 0) return 0;
    float scale = (float)pixel_height / (float)font->units_per_em;
    int32_t em_h = (int32_t)font->ascender - (int32_t)font->descender + (int32_t)font->line_gap;
    return (int)((float)em_h * scale + 0.5f);
}

// ====== hpl_ttf_measure_text ====== //
int hpl_ttf_measure_text(const HplTtfFont *font, const char *text, int32_t pixel_height) {
    if (!font || !font->valid || !text || pixel_height <= 0) return 0;
    float scale = (float)pixel_height / (float)font->units_per_em;
    float width = 0.0f;
    uint16_t prev_gid = 0u;
    int has_prev = 0;
    const char *p = text;
    while (*p != '\0') {
        uint32_t cp = ttf_next_utf8(&p);
        uint16_t gid = ttf_glyph_index(font, cp);
        int32_t raw_adv = cp < 128u ? (int32_t)ttf_ascii_adv[cp] : ttf_glyph_advance(font, gid);
        if (has_prev) {
            width += (float)ttf_kern_advance(font, prev_gid, gid) * scale;
        }
        width += (float)raw_adv * scale;
        prev_gid = gid;
        has_prev = 1;
    }
    return (int)(width + 0.5f);
}

// ====== hpl_ttf_draw_text_styled ====== //
void hpl_ttf_draw_text_styled(
    const HplTtfFont *font,
    int32_t x, int32_t y, int32_t max_w,
    const char *text,
    int32_t pixel_height,
    uint32_t rgb,
    HplTtfStyle style,
    HplTtfBlendFn blend,
    void *user
) {
    if (!font || !font->valid || !text || !blend || pixel_height <= 0 || max_w <= 0) return;
    if (pixel_height > HPL_TTF_MAX_GLYPH_PX) pixel_height = HPL_TTF_MAX_GLYPH_PX;
    float scale = (float)pixel_height / (float)font->units_per_em;
    int32_t baseline_y = y + (int32_t)((float)font->ascender * scale + 0.5f);
    TtfScratch *scratch = (TtfScratch *)malloc(sizeof(TtfScratch));
    if (!scratch) {
        return;
    }
    float pen_x = (float)x;
    uint16_t prev_gid = 0u;
    int has_prev = 0;
    const char *p = text;
    while (*p != '\0') {
        uint32_t cp = ttf_next_utf8(&p);
        uint16_t gid = ttf_glyph_index(font, cp);
        int32_t raw_adv = cp < 128u ? (int32_t)ttf_ascii_adv[cp] : ttf_glyph_advance(font, gid);
        if (has_prev) {
            pen_x += (float)ttf_kern_advance(font, prev_gid, gid) * scale;
        }
        int32_t adv = (int32_t)((float)raw_adv * scale + 0.5f);
        if ((int32_t)(pen_x - (float)x) + adv > max_w) break;
        ttf_rasterize_glyph(font, gid, (int32_t)(pen_x + 0.5f), baseline_y, scale, rgb, style, blend, user, scratch, 0);
        pen_x += (float)raw_adv * scale;
        prev_gid = gid;
        has_prev = 1;
    }
    free(scratch);
    int32_t drawn_w = (int32_t)(pen_x - (float)x + 0.5f);
    int32_t thick = pixel_height >= 28 ? 2 : 1;
    if (style.underline && drawn_w > 0) {
        int32_t uy = baseline_y + (pixel_height >= 24 ? 3 : 2);
        for (int32_t t = 0; t < thick; t++) {
            for (int32_t lx = 0; lx < drawn_w; lx++) {
                blend(x + lx, uy + t, rgb, 235u, user);
            }
        }
    }
    if (style.strikeout && drawn_w > 0) {
        int32_t sy = baseline_y - (int32_t)((float)pixel_height * 0.28f);
        for (int32_t t = 0; t < thick; t++) {
            for (int32_t lx = 0; lx < drawn_w; lx++) {
                blend(x + lx, sy + t, rgb, 225u, user);
            }
        }
    }
}

// ====== hpl_ttf_draw_text ====== //
void hpl_ttf_draw_text(
    const HplTtfFont *font,
    int32_t x, int32_t y, int32_t max_w,
    const char *text,
    int32_t pixel_height,
    uint32_t rgb,
    HplTtfBlendFn blend,
    void *user
) {
    HplTtfStyle def = { 400, 0, 0, 0 };
    hpl_ttf_draw_text_styled(font, x, y, max_w, text, pixel_height, rgb, def, blend, user);
}
