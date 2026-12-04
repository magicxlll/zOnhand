/* SPDX-License-Identifier: Apache-2.0 */
#include "z_renderer.h"
#include "z_font_service.h"

#include <stdlib.h>
#include <string.h>

#define Z_POLY_MAX_VERTS 32
#define Z_POLY_MAX_NODES 32

void z_canvas_init_1bpp(z_canvas_t *c, uint8_t *buf, int width, int height,
                        int stride_bytes, z_refresh_sched_t *sched) {
    if (!c) return;
    c->buf = buf;
    c->width = width;
    c->height = height;
    c->stride_bytes = stride_bytes;
    c->rotation = 1;
    c->kind = Z_CANVAS_1BPP_PACKED;
    c->clip = (z_rect_t){0, 0, width, height};
    c->sched = sched;
}

void z_canvas_init_epdiy(z_canvas_t *c, uint8_t *fb_4bpp, int rotation, z_refresh_sched_t *sched) {
    if (!c) return;
    z_display_profile_t p = z_target_display_profile();
    c->buf = fb_4bpp;
    c->width = p.width_px;
    c->height = p.height_px;
    c->stride_bytes = 608; /* 1216 / 2 physical bytes */
    c->rotation = rotation;
    c->kind = Z_CANVAS_EPDIY_4BPP;
    c->clip = (z_rect_t){0, 0, p.width_px, p.height_px};
    c->sched = sched;
}

void z_canvas_clip_rect(z_canvas_t *c, z_rect_t rect) {
    if (!c) return;
    c->clip = z_rect_clamp(rect, c->width, c->height);
}

void z_canvas_reset_clip(z_canvas_t *c) {
    if (!c) return;
    c->clip = (z_rect_t){0, 0, c->width, c->height};
}

static inline bool point_in_clip(const z_canvas_t *c, int x, int y) {
    return x >= c->clip.x && x < (c->clip.x + c->clip.w) &&
           y >= c->clip.y && y < (c->clip.y + c->clip.h);
}

static inline void epdiy_xy_map(int x, int y, int rot, int *px, int *py) {
    if (rot == 1) { /* PORTRAIT */
        *px = 1216 - y - 1;
        *py = x;
    } else if (rot == 3) { /* INVERTED_PORTRAIT */
        *px = y;
        *py = 684 - x - 1;
    } else if (rot == 2) { /* INVERTED_LANDSCAPE */
        *px = 1216 - x - 1;
        *py = 684 - y - 1;
    } else {
        *px = x;
        *py = y;
    }
}

static inline void set_pixel_raw(z_canvas_t *c, int x, int y, uint8_t ink4) {
    ink4 &= 0x0Fu;
    if (c->kind == Z_CANVAS_1BPP_PACKED) {
        uint8_t *b = c->buf + y * c->stride_bytes + (x >> 3);
        uint8_t mask = (uint8_t)(0x80u >> (x & 7));
        if (ink4 >= 8u) *b |= mask;  /* 1 = white */
        else *b &= (uint8_t)~mask;   /* 0 = black */
    } else {
        int px = 0, py = 0;
        epdiy_xy_map(x, y, c->rotation, &px, &py);
        if ((unsigned)px >= 1216u || (unsigned)py >= 684u) return;
        uint8_t *out = c->buf + py * 608 + (px >> 1);
        if (px & 1) *out = (uint8_t)((*out & 0x0Fu) | (ink4 << 4));
        else *out = (uint8_t)((*out & 0xF0u) | ink4);
    }
}

void z_canvas_set_pixel(z_canvas_t *c, int x, int y, uint8_t ink4) {
    if (!c || !c->buf || !point_in_clip(c, x, y)) return;
    set_pixel_raw(c, x, y, ink4);
}

uint8_t z_canvas_get_pixel(const z_canvas_t *c, int x, int y) {
    if (!c || !c->buf || x < 0 || x >= c->width || y < 0 || y >= c->height) return Z_INK_PRIMARY;
    if (c->kind == Z_CANVAS_1BPP_PACKED) {
        uint8_t bit = (c->buf[y * c->stride_bytes + (x >> 3)] >> (7 - (x & 7))) & 1u;
        return bit ? Z_INK_PAPER : Z_INK_PRIMARY;
    }
    int px = 0, py = 0;
    epdiy_xy_map(x, y, c->rotation, &px, &py);
    if ((unsigned)px >= 1216u || (unsigned)py >= 684u) return Z_INK_PRIMARY;
    uint8_t b = c->buf[py * 608 + (px >> 1)];
    return (px & 1) ? (uint8_t)(b >> 4) : (uint8_t)(b & 0x0Fu);
}

void z_canvas_clear(z_canvas_t *c, uint8_t ink4) {
    if (!c || !c->buf) return;
    ink4 &= 0x0Fu;
    if (c->kind == Z_CANVAS_1BPP_PACKED) {
        uint8_t fill = (ink4 >= 8u) ? 0xFFu : 0x00u;
        memset(c->buf, fill, (size_t)c->stride_bytes * (size_t)c->height);
    } else {
        uint8_t fill = (uint8_t)((ink4 << 4) | ink4);
        memset(c->buf, fill, (size_t)(1216 * 684 / 2));
    }
    z_canvas_mark_dirty(c, (z_rect_t){0, 0, c->width, c->height});
}

void z_canvas_fill_rect(z_canvas_t *c, z_rect_t rect, uint8_t ink4) {
    if (!c || !c->buf || rect.w <= 0 || rect.h <= 0) return;
    int x0 = rect.x < c->clip.x ? c->clip.x : rect.x;
    int y0 = rect.y < c->clip.y ? c->clip.y : rect.y;
    int x1 = (rect.x + rect.w) > (c->clip.x + c->clip.w) ? (c->clip.x + c->clip.w) : (rect.x + rect.w);
    int y1 = (rect.y + rect.h) > (c->clip.y + c->clip.h) ? (c->clip.y + c->clip.h) : (rect.y + rect.h);
    if (x1 <= x0 || y1 <= y0) return;

    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            set_pixel_raw(c, x, y, ink4);
        }
    }
    z_canvas_mark_dirty(c, (z_rect_t){x0, y0, x1 - x0, y1 - y0});
}

void z_canvas_draw_rect(z_canvas_t *c, z_rect_t rect, int stroke, uint8_t ink4) {
    if (!c || !c->buf || rect.w <= 0 || rect.h <= 0 || stroke <= 0) return;
    if (stroke * 2 >= rect.w || stroke * 2 >= rect.h) {
        z_canvas_fill_rect(c, rect, ink4);
        return;
    }
    z_canvas_fill_rect(c, (z_rect_t){rect.x, rect.y, rect.w, stroke}, ink4);
    z_canvas_fill_rect(c, (z_rect_t){rect.x, rect.y + rect.h - stroke, rect.w, stroke}, ink4);
    z_canvas_fill_rect(c, (z_rect_t){rect.x, rect.y + stroke, stroke, rect.h - 2 * stroke}, ink4);
    z_canvas_fill_rect(c, (z_rect_t){rect.x + rect.w - stroke, rect.y + stroke, stroke, rect.h - 2 * stroke}, ink4);
}

static void draw_thick_dot(z_canvas_t *c, int cx, int cy, int stroke, uint8_t ink4) {
    if (stroke <= 1) {
        z_canvas_set_pixel(c, cx, cy, ink4);
        return;
    }
    int r0 = -(stroke - 1) / 2;
    int r1 = stroke / 2;
    for (int dy = r0; dy <= r1; ++dy) {
        for (int dx = r0; dx <= r1; ++dx) {
            z_canvas_set_pixel(c, cx + dx, cy + dy, ink4);
        }
    }
}

void z_canvas_draw_line(z_canvas_t *c, int x0, int y0, int x1, int y1, int stroke, uint8_t ink4) {
    if (!c || !c->buf || stroke <= 0) return;
    if (y0 == y1) {
        int lx = x0 < x1 ? x0 : x1;
        int lw = abs(x1 - x0) + 1;
        z_canvas_fill_rect(c, (z_rect_t){lx, y0 - (stroke - 1) / 2, lw, stroke}, ink4);
        return;
    }
    if (x0 == x1) {
        int ly = y0 < y1 ? y0 : y1;
        int lh = abs(y1 - y0) + 1;
        z_canvas_fill_rect(c, (z_rect_t){x0 - (stroke - 1) / 2, ly, stroke, lh}, ink4);
        return;
    }

    int min_x = x0 < x1 ? x0 : x1;
    int min_y = y0 < y1 ? y0 : y1;
    int max_x = x0 > x1 ? x0 : x1;
    int max_y = y0 > y1 ? y0 : y1;

    int dx = abs(x1 - x0);
    int sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0);
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;

    for (;;) {
        draw_thick_dot(c, x0, y0, stroke, ink4);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
    z_canvas_mark_dirty(c, (z_rect_t){min_x - stroke, min_y - stroke,
                                      max_x - min_x + 1 + 2 * stroke,
                                      max_y - min_y + 1 + 2 * stroke});
}

void z_canvas_draw_polygon(z_canvas_t *c, const z_point_t *pts, int count,
                           bool fill, int stroke, uint8_t ink4) {
    if (!c || !c->buf || !pts || count < 3) return;
    if (count > Z_POLY_MAX_VERTS) count = Z_POLY_MAX_VERTS;

    int min_x = pts[0].x, max_x = pts[0].x;
    int min_y = pts[0].y, max_y = pts[0].y;
    for (int i = 1; i < count; ++i) {
        if (pts[i].x < min_x) min_x = pts[i].x;
        if (pts[i].x > max_x) max_x = pts[i].x;
        if (pts[i].y < min_y) min_y = pts[i].y;
        if (pts[i].y > max_y) max_y = pts[i].y;
    }

    if (fill) {
        int y_start = min_y < c->clip.y ? c->clip.y : min_y;
        int y_end = max_y >= c->clip.y + c->clip.h ? c->clip.y + c->clip.h - 1 : max_y;
        int nodes[Z_POLY_MAX_NODES];
        for (int y = y_start; y <= y_end; ++y) {
            int n = 0;
            int j = count - 1;
            for (int i = 0; i < count; ++i) {
                int yi = pts[i].y, yj = pts[j].y;
                if (((yi < y && yj >= y) || (yj < y && yi >= y)) && n < Z_POLY_MAX_NODES) {
                    int xi = pts[i].x, xj = pts[j].x;
                    nodes[n++] = xi + ((y - yi) * (xj - xi)) / (yj - yi);
                }
                j = i;
            }
            for (int a = 0; a < n - 1; ++a) {
                for (int b = a + 1; b < n; ++b) {
                    if (nodes[b] < nodes[a]) {
                        int tmp = nodes[a]; nodes[a] = nodes[b]; nodes[b] = tmp;
                    }
                }
            }
            for (int i = 0; i + 1 < n; i += 2) {
                int sx = nodes[i] < c->clip.x ? c->clip.x : nodes[i];
                int ex = nodes[i + 1] >= c->clip.x + c->clip.w ? c->clip.x + c->clip.w - 1 : nodes[i + 1];
                for (int x = sx; x <= ex; ++x) set_pixel_raw(c, x, y, ink4);
            }
        }
        z_canvas_mark_dirty(c, (z_rect_t){min_x, min_y, max_x - min_x + 1, max_y - min_y + 1});
    }

    if (stroke > 0) {
        for (int i = 0; i < count; ++i) {
            int next = (i + 1) % count;
            z_canvas_draw_line(c, pts[i].x, pts[i].y, pts[next].x, pts[next].y, stroke, ink4);
        }
    }
}

void z_canvas_draw_bitmap_1bpp(z_canvas_t *c, int x, int y, int w, int h,
                               int stride_bytes, const uint8_t *bits,
                               uint8_t fg_ink4, uint8_t bg_ink4, bool transparent_bg) {
    if (!c || !c->buf || !bits || w <= 0 || h <= 0) return;
    int x0 = x < c->clip.x ? c->clip.x : x;
    int y0 = y < c->clip.y ? c->clip.y : y;
    int x1 = (x + w) > (c->clip.x + c->clip.w) ? (c->clip.x + c->clip.w) : (x + w);
    int y1 = (y + h) > (c->clip.y + c->clip.h) ? (c->clip.y + c->clip.h) : (y + h);
    if (x1 <= x0 || y1 <= y0) return;

    for (int py = y0; py < y1; ++py) {
        const uint8_t *row = bits + (py - y) * stride_bytes;
        for (int px = x0; px < x1; ++px) {
            int sx = px - x;
            bool is_fg = ((row[sx >> 3] >> (7 - (sx & 7))) & 1u) == 0u; /* 0 bit = ink, 1 bit = paper */
            if (is_fg) set_pixel_raw(c, px, py, fg_ink4);
            else if (!transparent_bg) set_pixel_raw(c, px, py, bg_ink4);
        }
    }
    z_canvas_mark_dirty(c, (z_rect_t){x0, y0, x1 - x0, y1 - y0});
}

void z_canvas_draw_bitmap_native_format(z_canvas_t *c, int x, int y, int w, int h,
                                        int stride_bytes, z_pixel_format_t fmt, const uint8_t *pixels) {
    if (!c || !c->buf || !pixels || w <= 0 || h <= 0) return;
    if (fmt == Z_PIXEL_1BPP_MONO) {
        z_canvas_draw_bitmap_1bpp(c, x, y, w, h, stride_bytes, pixels, Z_INK_PRIMARY, Z_INK_PAPER, false);
        return;
    }
    int x0 = x < c->clip.x ? c->clip.x : x;
    int y0 = y < c->clip.y ? c->clip.y : y;
    int x1 = (x + w) > (c->clip.x + c->clip.w) ? (c->clip.x + c->clip.w) : (x + w);
    int y1 = (y + h) > (c->clip.y + c->clip.h) ? (c->clip.y + c->clip.h) : (y + h);
    if (x1 <= x0 || y1 <= y0) return;

    for (int py = y0; py < y1; ++py) {
        const uint8_t *row = pixels + (py - y) * stride_bytes;
        for (int px = x0; px < x1; ++px) {
            int sx = px - x;
            uint8_t ink = Z_INK_PAPER;
            if (fmt == Z_PIXEL_2BPP_GRAY4) {
                uint8_t q = (row[sx >> 2] >> (6 - (sx & 3) * 2)) & 0x03u;
                ink = (uint8_t)(q * 5u); /* 0, 5, 10, 15 */
            } else {
                uint8_t b = row[sx >> 1];
                ink = (sx & 1) ? (uint8_t)(b & 0x0Fu) : (uint8_t)(b >> 4);
            }
            set_pixel_raw(c, px, py, ink);
        }
    }
    z_canvas_mark_dirty(c, (z_rect_t){x0, y0, x1 - x0, y1 - y0});
}

void z_canvas_hatch_fill(z_canvas_t *c, z_rect_t rect, z_hatch_pattern_t pattern, uint8_t ink4) {
    if (!c || !c->buf || rect.w <= 0 || rect.h <= 0) return;
    int x0 = rect.x < c->clip.x ? c->clip.x : rect.x;
    int y0 = rect.y < c->clip.y ? c->clip.y : rect.y;
    int x1 = (rect.x + rect.w) > (c->clip.x + c->clip.w) ? (c->clip.x + c->clip.w) : (rect.x + rect.w);
    int y1 = (rect.y + rect.h) > (c->clip.y + c->clip.h) ? (c->clip.y + c->clip.h) : (rect.y + rect.h);
    if (x1 <= x0 || y1 <= y0) return;

    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            bool hit = false;
            if (pattern == Z_HATCH_DIAGONAL_4PX) hit = ((x + y) & 3) == 0;
            else if (pattern == Z_HATCH_DIAGONAL_2PX) hit = ((x + y) & 1) == 0;
            else if (pattern == Z_HATCH_CROSS_4PX) hit = ((x + y) & 3) == 0 || (((x - y) & 3) == 0);
            else if (pattern == Z_HATCH_HORIZ_4PX) hit = (y & 3) == 0;
            if (hit) set_pixel_raw(c, x, y, ink4);
        }
    }
    z_canvas_mark_dirty(c, (z_rect_t){x0, y0, x1 - x0, y1 - y0});
}

void z_canvas_dot_fill(z_canvas_t *c, z_rect_t rect, z_dot_pattern_t pattern, uint8_t ink4) {
    if (!c || !c->buf || rect.w <= 0 || rect.h <= 0) return;
    int x0 = rect.x < c->clip.x ? c->clip.x : rect.x;
    int y0 = rect.y < c->clip.y ? c->clip.y : rect.y;
    int x1 = (rect.x + rect.w) > (c->clip.x + c->clip.w) ? (c->clip.x + c->clip.w) : (rect.x + rect.w);
    int y1 = (rect.y + rect.h) > (c->clip.y + c->clip.h) ? (c->clip.y + c->clip.h) : (rect.y + rect.h);
    if (x1 <= x0 || y1 <= y0) return;

    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            bool hit = false;
            if (pattern == Z_DOT_SPARSE_4X4) hit = (x & 3) == 0 && (y & 3) == 0;
            else hit = (x & 1) == 0 && (y & 1) == 0;
            if (hit) set_pixel_raw(c, x, y, ink4);
        }
    }
    z_canvas_mark_dirty(c, (z_rect_t){x0, y0, x1 - x0, y1 - y0});
}

void z_canvas_invert_rect(z_canvas_t *c, z_rect_t rect) {
    if (!c || !c->buf || rect.w <= 0 || rect.h <= 0) return;
    int x0 = rect.x < c->clip.x ? c->clip.x : rect.x;
    int y0 = rect.y < c->clip.y ? c->clip.y : rect.y;
    int x1 = (rect.x + rect.w) > (c->clip.x + c->clip.w) ? (c->clip.x + c->clip.w) : (rect.x + rect.w);
    int y1 = (rect.y + rect.h) > (c->clip.y + c->clip.h) ? (c->clip.y + c->clip.h) : (rect.y + rect.h);
    if (x1 <= x0 || y1 <= y0) return;

    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            uint8_t cur = z_canvas_get_pixel(c, x, y);
            set_pixel_raw(c, x, y, (uint8_t)(15u - cur));
        }
    }
    z_canvas_mark_dirty(c, (z_rect_t){x0, y0, x1 - x0, y1 - y0});
}

void z_canvas_mark_dirty(z_canvas_t *c, z_rect_t rect) {
    if (!c || !c->sched) return;
    z_refresh_sched_add_dirty(c->sched, rect);
}

z_port_status_t z_canvas_submit_dirty_rects(z_canvas_t *c, z_display_port_t *port, z_refresh_mode_t mode) {
    if (!c || !c->sched || !port) return Z_PORT_ERR_INVALID;
    z_display_frame_t frame = {
        .pixels = c->buf,
        .width_px = (uint32_t)c->width,
        .height_px = (uint32_t)c->height,
        .stride_bytes = (uint32_t)c->stride_bytes,
        .format = (c->kind == Z_CANVAS_1BPP_PACKED) ? Z_PIXEL_1BPP_MONO : Z_PIXEL_4BPP_EPDIY,
        .dirty = c->clip,
    };
    return z_refresh_sched_flush(c->sched, port, &frame, mode);
}

void z_canvas_draw_text_utf8(z_canvas_t *c, int x, int baseline_y, int px_size,
                             const char *utf8, z_text_align_t align,
                             uint8_t fg_ink4, bool serif) {
    z_font_draw_utf8(c, x, baseline_y, utf8, serif ? Z_FONT_SERIF : Z_FONT_SANS,
                     px_size, fg_ink4, align);
}

z_text_metrics_t z_canvas_measure_text(const char *utf8, int px_size, bool serif) {
    return z_font_measure_utf8(utf8, serif ? Z_FONT_SERIF : Z_FONT_SANS, px_size);
}

int z_canvas_wrap_utf8(const char *utf8, int max_width_px, int px_size, bool serif,
                       z_line_range_t *out_ranges, int max_lines) {
    return z_font_wrap_utf8(utf8, max_width_px, serif ? Z_FONT_SERIF : Z_FONT_SANS,
                            px_size, out_ranges, max_lines);
}
