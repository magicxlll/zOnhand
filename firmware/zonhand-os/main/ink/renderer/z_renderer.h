/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../platform/z_display_port.h"
#include "../platform/z_display_profile.h"
#include "../platform/z_refresh_sched.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Design tokens (4-bit E-Ink grayscale levels 0..15, mapped cleanly to 1bpp threshold too) */
#define Z_INK_PAPER      15u  /* #E7E2D8 / paper white */
#define Z_INK_SOFT       14u  /* soft stone wash */
#define Z_INK_FADED      10u  /* #A6A49D / muted ink */
#define Z_INK_RULE        8u  /* #76746E / hairline */
#define Z_INK_FERN        7u  /* #5F6B5B + dot */
#define Z_INK_SECONDARY   5u  /* #555954 */
#define Z_INK_LIB_BLUE    3u  /* #304751 + hatch */
#define Z_INK_SEAL_OXIDE  2u  /* #8A4540 + cross-hatch */
#define Z_INK_PRIMARY     0u  /* #222522 / solid ink */

typedef enum {
    Z_HATCH_DIAGONAL_4PX = 0,
    Z_HATCH_DIAGONAL_2PX = 1,
    Z_HATCH_CROSS_4PX    = 2,
    Z_HATCH_HORIZ_4PX    = 3,
} z_hatch_pattern_t;

typedef enum {
    Z_DOT_SPARSE_4X4 = 0,
    Z_DOT_MEDIUM_2X2 = 1,
} z_dot_pattern_t;

typedef enum {
    Z_ALIGN_LEFT   = 0,
    Z_ALIGN_CENTER = 1,
    Z_ALIGN_RIGHT  = 2,
} z_text_align_t;

typedef struct {
    int x;
    int y;
} z_point_t;

typedef enum {
    Z_CANVAS_1BPP_PACKED = 0,
    Z_CANVAS_EPDIY_4BPP  = 1,
} z_canvas_kind_t;

typedef struct {
    uint8_t *buf;
    int width;
    int height;
    int stride_bytes;
    int rotation;           /* EpdRotation when Z_CANVAS_EPDIY_4BPP */
    z_canvas_kind_t kind;
    z_rect_t clip;
    z_refresh_sched_t *sched;
} z_canvas_t;

/* Initialize canvas on packed 1bpp buffer (stride >= (w+7)/8, zero heap alloc) */
void z_canvas_init_1bpp(z_canvas_t *c, uint8_t *buf, int width, int height,
                        int stride_bytes, z_refresh_sched_t *sched);

/* Initialize canvas directly on EPDiy 4bpp framebuffer (1216x684 physical, logical 684x1216) */
void z_canvas_init_epdiy(z_canvas_t *c, uint8_t *fb_4bpp, int rotation, z_refresh_sched_t *sched);

/* Clipping */
void z_canvas_clip_rect(z_canvas_t *c, z_rect_t rect);
void z_canvas_reset_clip(z_canvas_t *c);

/* Core integer-pixel drawing primitives (zero heap allocation in hot path) */
void z_canvas_clear(z_canvas_t *c, uint8_t ink4);
void z_canvas_set_pixel(z_canvas_t *c, int x, int y, uint8_t ink4);
uint8_t z_canvas_get_pixel(const z_canvas_t *c, int x, int y);
void z_canvas_draw_line(z_canvas_t *c, int x0, int y0, int x1, int y1, int stroke, uint8_t ink4);
void z_canvas_draw_rect(z_canvas_t *c, z_rect_t rect, int stroke, uint8_t ink4);
void z_canvas_fill_rect(z_canvas_t *c, z_rect_t rect, uint8_t ink4);
void z_canvas_draw_polygon(z_canvas_t *c, const z_point_t *pts, int count,
                           bool fill, int stroke, uint8_t ink4);
void z_canvas_draw_bitmap_1bpp(z_canvas_t *c, int x, int y, int w, int h,
                               int stride_bytes, const uint8_t *bits,
                               uint8_t fg_ink4, uint8_t bg_ink4, bool transparent_bg);
void z_canvas_draw_bitmap_native_format(z_canvas_t *c, int x, int y, int w, int h,
                                        int stride_bytes, z_pixel_format_t fmt, const uint8_t *pixels);
void z_canvas_hatch_fill(z_canvas_t *c, z_rect_t rect, z_hatch_pattern_t pattern, uint8_t ink4);
void z_canvas_dot_fill(z_canvas_t *c, z_rect_t rect, z_dot_pattern_t pattern, uint8_t ink4);
void z_canvas_invert_rect(z_canvas_t *c, z_rect_t rect);

/* Dirty rect tracking & submission */
void z_canvas_mark_dirty(z_canvas_t *c, z_rect_t rect);
z_port_status_t z_canvas_submit_dirty_rects(z_canvas_t *c, z_display_port_t *port, z_refresh_mode_t mode);

/* Text convenience API (delegates to z_font_service with canvas clipping + dirty tracking) */
typedef struct {
    int width_px;
    int height_px;
    int ascent_px;
    int descent_px;
} z_text_metrics_t;

typedef struct {
    uint16_t byte_start;
    uint16_t byte_len;
} z_line_range_t;

void z_canvas_draw_text_utf8(z_canvas_t *c, int x, int baseline_y, int px_size,
                             const char *utf8, z_text_align_t align,
                             uint8_t fg_ink4, bool serif);
z_text_metrics_t z_canvas_measure_text(const char *utf8, int px_size, bool serif);
int z_canvas_wrap_utf8(const char *utf8, int max_width_px, int px_size, bool serif,
                       z_line_range_t *out_ranges, int max_lines);

#ifdef __cplusplus
}
#endif
