/* SPDX-License-Identifier: Apache-2.0 */
#include "z_font_service.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef ZONHAND_INK_HOST_TEST
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "stb_truetype.h"
#pragma GCC diagnostic pop
#else
#include "ui_font.h"
#include "ttf_font.h"
#endif

static bool s_large_text = false;

void z_font_service_set_large_text(bool large_text) {
    s_large_text = large_text;
}

bool z_font_service_large_text(void) {
    return s_large_text;
}

static int effective_px(int px) {
    if (s_large_text) px = (px * 5 + 2) / 4; /* 1.25x integer rounded */
    if (px < 10) px = 10; /* Spec §2.2: never < 10px on panel */
    if (px > 72) px = 72;
    return px;
}

bool z_utf8_is_combining(uint32_t cp) {
    return (cp >= 0x0300u && cp <= 0x036Fu) ||
           (cp >= 0x1AB0u && cp <= 0x1AFFu) ||
           (cp >= 0x1DC0u && cp <= 0x1DFFu) ||
           (cp >= 0x20D0u && cp <= 0x20FFu) ||
           (cp >= 0xFE20u && cp <= 0xFE2Fu);
}

uint32_t z_utf8_next_cp(const char **p, const char *end) {
    if (!p || !*p || (*p >= end) || !**p) return 0;
    const unsigned char *s = (const unsigned char *)*p;
    const unsigned char *e = (const unsigned char *)end;
    uint32_t c0 = s[0];
    if (c0 < 0x80u) {
        *p = (const char *)(s + 1);
        return c0;
    }
    int extra = (c0 >= 0xC2u && c0 <= 0xDFu) ? 1 :
                (c0 >= 0xE0u && c0 <= 0xEFu) ? 2 :
                (c0 >= 0xF0u && c0 <= 0xF4u) ? 3 : 0;
    if (extra == 0 || (s + 1 + extra) > e) {
        *p = (const char *)(s + 1);
        return '?';
    }
    uint32_t cp = c0 & (uint32_t)((1u << (6 - extra)) - 1u);
    for (int i = 1; i <= extra; ++i) {
        if ((s[i] & 0xC0u) != 0x80u) {
            *p = (const char *)(s + 1);
            return '?';
        }
        cp = (cp << 6) | (uint32_t)(s[i] & 0x3Fu);
    }
    /* Reject overlong encodings and UTF-16 surrogates */
    if ((extra == 1 && cp < 0x80u) ||
        (extra == 2 && cp < 0x800u) ||
        (extra == 3 && (cp < 0x10000u || cp > 0x10FFFFu)) ||
        (cp >= 0xD800u && cp <= 0xDFFFu)) {
        *p = (const char *)(s + 1 + extra);
        return '?';
    }
    *p = (const char *)(s + 1 + extra);
    return cp;
}

size_t z_utf8_codepoint_count(const char *utf8, size_t max_bytes) {
    if (!utf8) return 0;
    const char *p = utf8;
    const char *end = utf8 + strnlen(utf8, max_bytes);
    size_t count = 0;
    while (p < end && *p) {
        (void)z_utf8_next_cp(&p, end);
        count++;
    }
    return count;
}

size_t z_utf8_cluster_truncate(char *buf, size_t max_codepoints) {
    if (!buf || max_codepoints == 0) {
        if (buf) buf[0] = '\0';
        return 0;
    }
    const char *end = buf + strlen(buf);
    const char *p = buf;
    const char *last_cluster_end = buf;
    size_t count = 0;
    while (p < end && *p) {
        const char *prev = p;
        uint32_t cp = z_utf8_next_cp(&p, end);
        if (!z_utf8_is_combining(cp)) {
            if (count >= max_codepoints) {
                size_t cut = (size_t)(prev - buf);
                buf[cut] = '\0';
                return count;
            }
            count++;
        }
        last_cluster_end = p;
    }
    (void)last_cluster_end;
    return count;
}

#ifdef ZONHAND_INK_HOST_TEST
/* Standalone bounded host font backend using embedded asset file on disk */
#define Z_HOST_GLYPH_CAP 256
typedef struct {
    uint32_t cp;
    uint16_t px;
    uint8_t font_id;
    int16_t x0, y0, w, h, adv;
    uint32_t age;
    uint8_t *bmp;
    size_t bytes;
    bool used;
} z_host_glyph_t;

static stbtt_fontinfo s_host_fonts[2];
static uint8_t *s_host_ttf_buf[2];
static bool s_host_ready[2];
static bool s_host_tried[2];
static z_host_glyph_t s_host_glyphs[Z_HOST_GLYPH_CAP];
static size_t s_host_cache_bytes = 0;
static uint32_t s_host_age = 0;

static void host_ensure_font(z_font_id_t fid) {
    int idx = (fid == Z_FONT_SERIF) ? 1 : 0;
    if (s_host_tried[idx]) return;
    s_host_tried[idx] = true;

    const char *candidates[2][3] = {
        {
            "firmware/zonhand-os/main/assets/builtin.ttf",
            "main/assets/builtin.ttf",
            "../main/assets/builtin.ttf"
        },
        {
            "firmware/zonhand-os/main/assets/Bitter-Medium.ttf",
            "main/assets/Bitter-Medium.ttf",
            "../main/assets/Bitter-Medium.ttf"
        }
    };
    FILE *f = NULL;
    for (int i = 0; i < 3; ++i) {
        f = fopen(candidates[idx][i], "rb");
        if (f) break;
    }
    if (!f && idx == 1) {
        host_ensure_font(Z_FONT_SANS);
        s_host_fonts[1] = s_host_fonts[0];
        s_host_ready[1] = s_host_ready[0];
        return;
    }
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 2 * 1024 * 1024) { fclose(f); return; }
    s_host_ttf_buf[idx] = (uint8_t *)malloc((size_t)sz);
    if (!s_host_ttf_buf[idx]) { fclose(f); return; }
    if (fread(s_host_ttf_buf[idx], 1, (size_t)sz, f) != (size_t)sz) {
        fclose(f);
        free(s_host_ttf_buf[idx]);
        s_host_ttf_buf[idx] = NULL;
        return;
    }
    fclose(f);
    int off = stbtt_GetFontOffsetForIndex(s_host_ttf_buf[idx], 0);
    s_host_ready[idx] = off >= 0 && stbtt_InitFont(&s_host_fonts[idx], s_host_ttf_buf[idx], off);
}

static z_host_glyph_t *host_get_glyph(z_font_id_t fid, uint32_t cp, int px) {
    int idx = (fid == Z_FONT_SERIF) ? 1 : 0;
    host_ensure_font(fid);
    if (!s_host_ready[idx]) return NULL;
    for (int i = 0; i < Z_HOST_GLYPH_CAP; ++i) {
        if (s_host_glyphs[i].used && s_host_glyphs[i].cp == cp &&
            s_host_glyphs[i].px == (uint16_t)px && s_host_glyphs[i].font_id == (uint8_t)idx) {
            s_host_glyphs[i].age = ++s_host_age;
            return &s_host_glyphs[i];
        }
    }
    int slot = 0;
    for (int i = 0; i < Z_HOST_GLYPH_CAP; ++i) {
        if (!s_host_glyphs[i].used) { slot = i; break; }
        if (s_host_glyphs[i].age < s_host_glyphs[slot].age) slot = i;
    }
    z_host_glyph_t *g = &s_host_glyphs[slot];
    if (g->used) {
        free(g->bmp);
        s_host_cache_bytes -= g->bytes;
        memset(g, 0, sizeof(*g));
    }
    if (!stbtt_FindGlyphIndex(&s_host_fonts[idx], (int)cp)) {
        if (idx == 1) {
            host_ensure_font(Z_FONT_SANS);
            if (s_host_ready[0] && stbtt_FindGlyphIndex(&s_host_fonts[0], (int)cp)) idx = 0;
            else cp = '?';
        } else {
            cp = '?';
        }
    }
    float scale = stbtt_ScaleForPixelHeight(&s_host_fonts[idx], (float)px);
    int adv = 0, lsb = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    stbtt_GetCodepointHMetrics(&s_host_fonts[idx], (int)cp, &adv, &lsb);
    stbtt_GetCodepointBitmapBox(&s_host_fonts[idx], (int)cp, scale, scale, &x0, &y0, &x1, &y1);
    g->cp = cp;
    g->px = (uint16_t)px;
    g->font_id = (uint8_t)((fid == Z_FONT_SERIF) ? 1 : 0);
    g->x0 = (int16_t)x0;
    g->y0 = (int16_t)y0;
    g->w = (int16_t)(x1 - x0);
    g->h = (int16_t)(y1 - y0);
    g->adv = (int16_t)lroundf((float)adv * scale);
    g->age = ++s_host_age;
    g->used = true;
    if (g->w > 0 && g->h > 0) {
        g->bytes = (size_t)g->w * (size_t)g->h;
        g->bmp = (uint8_t *)malloc(g->bytes);
        if (g->bmp) {
            stbtt_MakeCodepointBitmap(&s_host_fonts[idx], g->bmp, g->w, g->h, g->w, scale, scale, (int)cp);
            s_host_cache_bytes += g->bytes;
        } else {
            g->bytes = 0;
        }
    }
    return g;
}

size_t z_font_service_cache_bytes(void) { return s_host_cache_bytes; }

z_text_metrics_t z_font_measure_utf8(const char *text, z_font_id_t font_id, int px_size) {
    int px = effective_px(px_size);
    z_text_metrics_t m = {0, px, (px * 4) / 5, px / 5};
    if (!text) return m;
    int idx = (font_id == Z_FONT_SERIF) ? 1 : 0;
    host_ensure_font(font_id);
    if (s_host_ready[idx]) {
        int asc = 0, desc = 0, gap = 0;
        stbtt_GetFontVMetrics(&s_host_fonts[idx], &asc, &desc, &gap);
        float sc = stbtt_ScaleForPixelHeight(&s_host_fonts[idx], (float)px);
        m.ascent_px = (int)lroundf((float)asc * sc);
        m.descent_px = (int)lroundf((float)(-desc) * sc);
        m.height_px = m.ascent_px + m.descent_px;
    }
    const char *p = text;
    const char *end = text + strnlen(text, 4096);
    while (p < end && *p) {
        uint32_t cp = z_utf8_next_cp(&p, end);
        z_host_glyph_t *g = host_get_glyph(font_id, cp, px);
        if (g) m.width_px += g->adv;
    }
    return m;
}

void z_font_draw_utf8(z_canvas_t *canvas, int x, int baseline_y, const char *text,
                      z_font_id_t font_id, int px_size, uint8_t fg_ink4, z_text_align_t align) {
    if (!canvas || !canvas->buf || !text || !text[0]) return;
    int px = effective_px(px_size);
    int cur_x = x;
    if (align != Z_ALIGN_LEFT) {
        z_text_metrics_t m = z_font_measure_utf8(text, font_id, px_size);
        if (align == Z_ALIGN_CENTER) cur_x -= m.width_px / 2;
        else if (align == Z_ALIGN_RIGHT) cur_x -= m.width_px;
    }
    const char *p = text;
    const char *end = text + strnlen(text, 4096);
    int min_x = cur_x, max_x = cur_x;
    while (p < end && *p) {
        uint32_t cp = z_utf8_next_cp(&p, end);
        z_host_glyph_t *g = host_get_glyph(font_id, cp, px);
        if (!g) continue;
        if (g->bmp) {
            for (int yy = 0; yy < g->h; ++yy) {
                for (int xx = 0; xx < g->w; ++xx) {
                    uint8_t alpha = g->bmp[yy * g->w + xx];
                    if (alpha >= 112u) { /* crisp integer E-Ink threshold, zero runtime blur */
                        z_canvas_set_pixel(canvas, cur_x + g->x0 + xx, baseline_y + g->y0 + yy, fg_ink4);
                    }
                }
            }
        }
        cur_x += g->adv;
        if (cur_x > max_x) max_x = cur_x;
    }
    z_canvas_mark_dirty(canvas, (z_rect_t){min_x - 2, baseline_y - px, (max_x - min_x) + 6, px + px / 3});
}

#else /* Firmware / Simulator backend via ui_font */

size_t z_font_service_cache_bytes(void) {
    return 512u * 1024u; /* Bounded by UI_GLYPH_LIMIT in ui_font.c */
}

z_text_metrics_t z_font_measure_utf8(const char *text, z_font_id_t font_id, int px_size) {
    (void)font_id;
    int px = effective_px(px_size);
    z_text_metrics_t m = {0, px, (px * 4) / 5, px / 5};
    if (!text || !text[0]) return m;
    int above = 0, below = 0;
    ui_font_measure_line_px(px, text, &above, &below);
    if (above > 0) m.ascent_px = above;
    if (below > 0) m.descent_px = below;
    m.height_px = m.ascent_px + m.descent_px;
    m.width_px = ui_font_text_width_px(px, text);
    return m;
}

void z_font_draw_utf8(z_canvas_t *canvas, int x, int baseline_y, const char *text,
                      z_font_id_t font_id, int px_size, uint8_t fg_ink4, z_text_align_t align) {
    (void)font_id;
    if (!canvas || !canvas->buf || !text || !text[0]) return;
    int px = effective_px(px_size);
    enum EpdFontFlags fl = EPD_DRAW_ALIGN_LEFT;
    if (align == Z_ALIGN_CENTER) fl = EPD_DRAW_ALIGN_CENTER;
    else if (align == Z_ALIGN_RIGHT) fl = EPD_DRAW_ALIGN_RIGHT;

    if (canvas->kind == Z_CANVAS_EPDIY_4BPP) {
        z_text_metrics_t m = z_font_measure_utf8(text, font_id, px_size);
        uint8_t fg = fg_ink4 & 0x0Fu;
        uint8_t bg = (fg >= 8u) ? 0u : 15u;
        ui_font_draw_text_px(canvas->buf, x, baseline_y, px, text, fl, fg, bg, false);
        int rx = x;
        if (align == Z_ALIGN_CENTER) rx -= m.width_px / 2;
        else if (align == Z_ALIGN_RIGHT) rx -= m.width_px;
        z_canvas_mark_dirty(canvas, (z_rect_t){rx - 2, baseline_y - m.ascent_px - 2,
                                               m.width_px + 4, m.height_px + 4});
    } else {
        /* 1bpp canvas path: measure and stamp per-pixel from 4bpp scratch line? Not needed on target;
           on target/sim we always render to EPDiy 4bpp framebuffer. */
    }
}
#endif

int z_font_wrap_utf8(const char *text, int max_width_px, z_font_id_t font_id, int px_size,
                     z_line_range_t *out_ranges, int max_lines) {
    if (!text || !text[0] || max_width_px <= 0 || !out_ranges || max_lines <= 0) return 0;
    size_t total_len = strnlen(text, 8192);
    const char *end = text + total_len;
    const char *line_start = text;
    int line_count = 0;

    while (line_start < end && *line_start && line_count < max_lines) {
        if (*line_start == '\n') {
            out_ranges[line_count++] = (z_line_range_t){(uint16_t)(line_start - text), 0};
            line_start++;
            continue;
        }
        const char *p = line_start;
        const char *last_space = NULL;
        const char *fit_end = line_start;
        char probe[512];

        while (p < end && *p && *p != '\n') {
            const char *cluster_end = p;
            uint32_t cp = z_utf8_next_cp(&cluster_end, end);
            while (cluster_end < end && *cluster_end) {
                const char *peek = cluster_end;
                uint32_t ncp = z_utf8_next_cp(&peek, end);
                if (!z_utf8_is_combining(ncp)) break;
                cluster_end = peek;
            }

            size_t seg_len = (size_t)(cluster_end - line_start);
            if (seg_len >= sizeof(probe)) break;
            memcpy(probe, line_start, seg_len);
            probe[seg_len] = '\0';

            z_text_metrics_t m = z_font_measure_utf8(probe, font_id, px_size);
            if (m.width_px > max_width_px && fit_end > line_start) {
                break;
            }
            fit_end = cluster_end;
            if (cp == ' ' || cp == '\t') {
                last_space = cluster_end;
            }
            p = cluster_end;
        }

        const char *next_start = fit_end;
        const char *line_end = fit_end;
        if (fit_end < end && *fit_end && *fit_end != '\n' && last_space && last_space > line_start) {
            line_end = last_space;
            while (line_end > line_start && (*(line_end - 1) == ' ' || *(line_end - 1) == '\t')) {
                line_end--;
            }
            next_start = last_space;
        }
        if (line_end == line_start && fit_end > line_start) {
            line_end = fit_end;
            next_start = fit_end;
        }
        out_ranges[line_count++] = (z_line_range_t){
            (uint16_t)(line_start - text),
            (uint16_t)(line_end - line_start)
        };
        if (next_start < end && *next_start == '\n') next_start++;
        while (next_start < end && *next_start == ' ') next_start++;
        line_start = next_start;
    }
    return line_count;
}
