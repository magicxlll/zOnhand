/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int x;
    int y;
    int w;
    int h;
} z_rect_t;

typedef enum {
    Z_PIXEL_1BPP_MONO = 1,   /* 8 pixels/byte, MSB=left, 1=white, 0=black */
    Z_PIXEL_2BPP_GRAY4 = 2,  /* 4 pixels/byte, 0=black..3=white */
    Z_PIXEL_4BPP_EPDIY = 4,  /* 2 pixels/byte (MODE_PACKING_2PPB), 0x0=black..0xF=white */
} z_pixel_format_t;

typedef enum {
    Z_REFRESH_PARTIAL_DU = 0,
    Z_REFRESH_GRAY_GL16 = 1,
    Z_REFRESH_FULL_GC16 = 2,
} z_refresh_mode_t;

typedef struct {
    int width_px;
    int height_px;
    int ppi;
    int margin_left;
    int margin_top;
    int margin_right;
    int margin_bottom;
    int content_w;
    int nav_refresh_end_y;
    int col_align_px;
    int max_dirty_rects;
    int max_home_layers;
    int max_reveal_frames;
    bool supports_2bpp;
    bool reader_1bpp_only;
} z_display_profile_t;

static inline z_display_profile_t z_target_display_profile(void) {
    z_display_profile_t p = {
        .width_px = 684,
        .height_px = 1216,
        .ppi = 297,
        .margin_left = 24,
        .margin_top = 20,
        .margin_right = 24,
        .margin_bottom = 20,
        .content_w = 636,
        .nav_refresh_end_y = 1088, /* UI_NAV_REFRESH_END (32-col aligned) */
        .col_align_px = 32,
        .max_dirty_rects = 8,
        .max_home_layers = 6,
        .max_reveal_frames = 5,
        .supports_2bpp = false,    /* Gated off until physical panel validation */
        .reader_1bpp_only = true,
    };
    return p;
}

/* Native pixel layout contract (zOnhand-FW-SPEC.md §3.7 & §6.1, bounded above nav) */
static inline z_rect_t z_layout_safe_rect(void)         { return (z_rect_t){24, 20, 636, 1064}; }
static inline z_rect_t z_layout_masthead_rect(void)     { return (z_rect_t){24, 20, 636, 84}; }
static inline z_rect_t z_layout_hero_rect(void)         { return (z_rect_t){24, 114, 636, 512}; }
static inline z_rect_t z_layout_cover_rect(void)        { return (z_rect_t){32, 136, 252, 432}; }
static inline z_rect_t z_layout_hero_meta_rect(void)    { return (z_rect_t){316, 136, 336, 436}; }
static inline z_rect_t z_layout_reading_strip_rect(void){ return (z_rect_t){24, 642, 636, 86}; }
static inline z_rect_t z_layout_room_rect(void)         { return (z_rect_t){24, 742, 636, 340}; }
static inline z_rect_t z_layout_footer_rect(void)       { return (z_rect_t){24, 1096, 636, 112}; }

/* Ink Space feed cover thumbnail (88x128) */
#define Z_INK_SPACE_THUMB_W 88
#define Z_INK_SPACE_THUMB_H 128

static inline z_rect_t z_rect_clamp(z_rect_t r, int max_w, int max_h) {
    if (r.w <= 0 || r.h <= 0) return (z_rect_t){0, 0, 0, 0};
    int x0 = r.x < 0 ? 0 : r.x;
    int y0 = r.y < 0 ? 0 : r.y;
    int x1 = r.x + r.w;
    int y1 = r.y + r.h;
    if (x1 > max_w) x1 = max_w;
    if (y1 > max_h) y1 = max_h;
    if (x1 <= x0 || y1 <= y0) return (z_rect_t){0, 0, 0, 0};
    return (z_rect_t){x0, y0, x1 - x0, y1 - y0};
}

static inline bool z_rect_intersects(z_rect_t a, z_rect_t b) {
    if (a.w <= 0 || a.h <= 0 || b.w <= 0 || b.h <= 0) return false;
    return !(a.x + a.w <= b.x || b.x + b.w <= a.x ||
             a.y + a.h <= b.y || b.y + b.h <= a.y);
}

static inline z_rect_t z_rect_union(z_rect_t a, z_rect_t b) {
    if (a.w <= 0 || a.h <= 0) return b;
    if (b.w <= 0 || b.h <= 0) return a;
    int x0 = a.x < b.x ? a.x : b.x;
    int y0 = a.y < b.y ? a.y : b.y;
    int x1 = (a.x + a.w) > (b.x + b.w) ? (a.x + a.w) : (b.x + b.w);
    int y1 = (a.y + a.h) > (b.y + b.h) ? (a.y + a.h) : (b.y + b.h);
    return (z_rect_t){x0, y0, x1 - x0, y1 - y0};
}

#ifdef __cplusplus
}
#endif
