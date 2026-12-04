/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ui_zen_theme.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "read_pico_pmu.h"
#include "ttf_font.h"
#include "ui_font.h"
#include "ui_kit.h"

static const uint8_t s_contrast_lut[11][16] = {
    /* -5 */ {0, 4, 6, 8, 9, 10, 11, 12, 13, 13, 14, 14, 14, 15, 15, 15},
    /* -4 */ {0, 3, 5, 7, 8,  9, 10, 11, 12, 13, 13, 14, 14, 14, 15, 15},
    /* -3 */ {0, 2, 4, 6, 7,  8,  9, 10, 11, 12, 13, 13, 14, 14, 14, 15},
    /* -2 */ {0, 2, 3, 5, 6,  7,  8,  9, 10, 11, 12, 13, 13, 14, 14, 15},
    /* -1 */ {0, 1, 3, 4, 5,  6,  7,  8,  9, 10, 11, 12, 13, 13, 14, 15},
    /*  0 */ {0, 1, 2, 3, 4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15},
    /* +1 */ {0, 1, 1, 2, 3,  4,  5,  6,  7,  8,  9, 10, 11, 13, 14, 15},
    /* +2 */ {0, 1, 1, 2, 2,  3,  4,  5,  6,  7,  8, 10, 11, 12, 14, 15},
    /* +3 */ {0, 0, 1, 1, 2,  3,  3,  4,  5,  6,  8,  9, 10, 12, 13, 15},
    /* +4 */ {0, 0, 1, 1, 1,  2,  3,  3,  4,  5,  7,  8, 10, 11, 13, 15},
    /* +5 */ {0, 0, 0, 1, 1,  2,  2,  3,  4,  5,  6,  7,  9, 11, 13, 15},
};

static int clamp_contrast_level(int level) {
    if (level < UI_ZEN_CONTRAST_MIN) return UI_ZEN_CONTRAST_MIN;
    if (level > UI_ZEN_CONTRAST_MAX) return UI_ZEN_CONTRAST_MAX;
    return level;
}

uint8_t ui_zen_contrast_pixel(uint8_t gray4, int level) {
    uint8_t g = gray4 & 0x0Fu;
    int idx = clamp_contrast_level(level) - UI_ZEN_CONTRAST_MIN;
    return s_contrast_lut[idx][g];
}

void ui_zen_apply_contrast_rect(uint8_t *fb, EpdRect rect, int level) {
    level = clamp_contrast_level(level);
    if (!fb || level == 0 || rect.width <= 0 || rect.height <= 0) return;

    const int log_w = epd_rotated_display_width();
    const int log_h = epd_rotated_display_height();
    int x0 = rect.x < 0 ? 0 : rect.x;
    int y0 = rect.y < 0 ? 0 : rect.y;
    int64_t x1_64 = (int64_t)rect.x + rect.width;
    int64_t y1_64 = (int64_t)rect.y + rect.height;
    int x1 = x1_64 > log_w ? log_w : (int)x1_64;
    int y1 = y1_64 > log_h ? log_h : (int)y1_64;
    if (x0 >= x1 || y0 >= y1) return;

    EpdRect clipped = { .x = x0, .y = y0, .width = x1 - x0, .height = y1 - y0 };
    EpdRect phys = ui_rotate_rect_to_fb(clipped);
    const int pw = epd_width();
    const int ph = epd_height();
    if (phys.x < 0) { phys.width += phys.x; phys.x = 0; }
    if (phys.y < 0) { phys.height += phys.y; phys.y = 0; }
    if (phys.x + phys.width > pw) phys.width = pw - phys.x;
    if (phys.y + phys.height > ph) phys.height = ph - phys.y;
    if (phys.width <= 0 || phys.height <= 0) return;

    const uint8_t *lut = s_contrast_lut[level - UI_ZEN_CONTRAST_MIN];
    uint8_t byte_lut[256];
    for (int i = 0; i < 256; ++i) {
        uint8_t lo = lut[i & 0x0F];
        uint8_t hi = lut[(i >> 4) & 0x0F];
        byte_lut[i] = (uint8_t)((hi << 4) | lo);
    }

    const size_t stride = (size_t)pw / 2u;
    const int px_start = phys.x;
    const int px_end = phys.x + phys.width;
    for (int y = phys.y; y < phys.y + phys.height; ++y) {
        uint8_t *row = fb + (size_t)y * stride;
        int x = px_start;
        if (x & 1) {
            uint8_t b = row[x / 2];
            uint8_t hi = lut[(b >> 4) & 0x0F];
            row[x / 2] = (uint8_t)((b & 0x0F) | (hi << 4));
            ++x;
        }
        const int pairs = (px_end - x) / 2;
        uint8_t *p = row + x / 2;
        for (int i = 0; i < pairs; ++i) {
            p[i] = byte_lut[p[i]];
        }
        x += pairs * 2;
        if (x < px_end) {
            uint8_t b = row[x / 2];
            uint8_t lo = lut[b & 0x0F];
            row[x / 2] = (uint8_t)((b & 0xF0) | lo);
        }
    }
}

static uint8_t lerp_u8(int a, int b, int num, int den) {
    if (den <= 0) return (uint8_t)b;
    if (num <= 0) return (uint8_t)a;
    if (num >= den) return (uint8_t)b;
    int val = a + ((b - a) * num + den / 2) / den;
    if (val < 0) val = 0;
    if (val > 100) val = 100;
    return (uint8_t)val;
}

void ui_zen_compute_frontlight_schedule(int hour, int minute, uint8_t *brightness, uint8_t *warmth) {
    if (hour < 0) hour = 0;
    if (hour > 23) hour %= 24;
    if (minute < 0) minute = 0;
    if (minute > 59) minute %= 60;

    const int mins = hour * 60 + minute;
    const int t_0600 = 6 * 60;
    const int t_0700 = 7 * 60;
    const int t_1700 = 17 * 60;
    const int t_2200 = 22 * 60;

    const int day_bri = 60, day_warm = 18;
    const int night_bri = 28, night_warm = 92;

    uint8_t out_bri = day_bri;
    uint8_t out_warm = day_warm;

    if (mins >= t_0700 && mins < t_1700) {
        out_bri = day_bri;
        out_warm = day_warm;
    } else if (mins >= t_1700 && mins < t_2200) {
        int elapsed = mins - t_1700;
        int span = t_2200 - t_1700;
        out_bri = lerp_u8(day_bri, night_bri, elapsed, span);
        out_warm = lerp_u8(day_warm, night_warm, elapsed, span);
    } else if (mins >= t_0600 && mins < t_0700) {
        int elapsed = mins - t_0600;
        int span = t_0700 - t_0600;
        out_bri = lerp_u8(night_bri, day_bri, elapsed, span);
        out_warm = lerp_u8(night_warm, day_warm, elapsed, span);
    } else {
        out_bri = night_bri;
        out_warm = night_warm;
    }

    if (brightness) *brightness = out_bri;
    if (warmth) *warmth = out_warm;
}

bool ui_zen_compute_frontlight_now(uint8_t *brightness, uint8_t *warmth) {
    time_t now = time(NULL);
    const pmu_snapshot_t *pmu = read_pico_pmu_get();
    if (now < 1704067200 && pmu && pmu->time_synced && pmu->unix_sec >= 1704067200) {
        now = (time_t)pmu->unix_sec;
    }
    if (now < 1704067200) {
        ui_zen_compute_frontlight_schedule(12, 0, brightness, warmth);
        return false;
    }
    struct tm local_tm;
#if defined(ZONHAND_SIM) || !defined(ESP_PLATFORM)
    if (localtime_r(&now, &local_tm)) {
        ui_zen_compute_frontlight_schedule(local_tm.tm_hour, local_tm.tm_min, brightness, warmth);
        return true;
    }
#endif
    time_t vn_time = now + 7 * 3600;
    if (gmtime_r(&vn_time, &local_tm)) {
        ui_zen_compute_frontlight_schedule(local_tm.tm_hour, local_tm.tm_min, brightness, warmth);
        return true;
    }
    ui_zen_compute_frontlight_schedule(12, 0, brightness, warmth);
    return false;
}

void ui_zen_draw_hairline(uint8_t *fb, int x, int y, int width) {
    if (!fb || width <= 0) return;
    ui_hairline(fb, y, x, width, UI_MUSE_BORDER_LIGHT);
}

void ui_zen_draw_pebble_badge(uint8_t *fb, EpdRect rect, const char *label, bool active) {
    ui_muse_draw_pill_btn(fb, rect, label, UI_MUSE_ICON_NONE, active);
}

void ui_zen_hero_split(EpdRect card, int gap, EpdRect *left_70, EpdRect *right_30) {
    if (gap < 0) gap = 0;
    int avail = card.width - gap;
    if (avail < 0) avail = 0;
    int w_left = (avail * 70) / 100;
    int w_right = avail - w_left;
    if (left_70) {
        *left_70 = (EpdRect){ .x = card.x, .y = card.y, .width = w_left, .height = card.height };
    }
    if (right_30) {
        *right_30 = (EpdRect){ .x = card.x + w_left + gap, .y = card.y, .width = w_right, .height = card.height };
    }
}

void ui_zen_draw_hero_card(uint8_t *fb, EpdRect rect, bool selected) {
    if (!fb || rect.width <= 0 || rect.height <= 0) return;
    ui_zen_draw_card(fb, rect, UI_ZEN_RADIUS_CARD, selected);
    EpdRect left_70, right_30;
    ui_zen_hero_split(ui_inset_rect(rect, 10), UI_ZEN_HERO_GAP, &left_70, &right_30);
    if (right_30.x > rect.x + 12 && right_30.height > 24) {
        int div_x = right_30.x - UI_ZEN_HERO_GAP / 2;
        epd_draw_vline(div_x, rect.y + 14, rect.height - 28, UI_MUSE_BORDER_LIGHT, fb);
    }
}

void ui_zen_draw_card(uint8_t *fb, EpdRect rect, int radius, bool selected) {
    if (!fb || rect.width <= 0 || rect.height <= 0) return;
    ui_muse_draw_card(fb, rect, radius,
                      selected ? UI_MUSE_SURFACE : UI_MUSE_PAPER,
                      selected ? UI_MUSE_INK_BLACK : UI_MUSE_BORDER);
    if (selected) {
        ui_draw_selected_round_rect(fb, rect, radius);
    }
}

/* =========================================================================
 * BookMuse Studied-DNA Geometric & Editorial Primitives (16-Gray E-Ink)
 * ========================================================================= */

static inline void muse_put_px(uint8_t *fb, int x, int y, int clip_top, int clip_bottom, uint8_t gray) {
    if (x < 0 || x >= UI_LOCK_WIDTH || y < clip_top || y >= clip_bottom) return;
    epd_draw_pixel(x, y, gray, fb);
}

static void muse_draw_thick_line(uint8_t *fb, int x0, int y0, int x1, int y1,
                                 int thickness, int clip_top, int clip_bottom, uint8_t gray) {
    int dx = x1 - x0;
    int dy = y1 - y0;
    int steps = (abs(dx) > abs(dy)) ? abs(dx) : abs(dy);
    if (steps <= 0) {
        for (int oy = 0; oy < thickness; ++oy) muse_put_px(fb, x0, y0 + oy, clip_top, clip_bottom, gray);
        return;
    }
    for (int s = 0; s <= steps; ++s) {
        int px = x0 + (dx * s) / steps;
        int py = y0 + (dy * s) / steps;
        for (int oy = -(thickness / 2); oy <= (thickness - 1) / 2; ++oy) {
            for (int ox = -(thickness / 2); ox <= (thickness - 1) / 2; ++ox) {
                muse_put_px(fb, px + ox, py + oy, clip_top, clip_bottom, gray);
            }
        }
    }
}

void ui_muse_fill_circle_clipped(uint8_t *fb, int cx, int cy, int r, int clip_top, uint8_t gray) {
    if (!fb || r <= 0) return;
    if (clip_top < 0) clip_top = 0;
    int r2 = r * r;
    int y_min = cy - r;
    int y_max = cy + r;
    if (y_min < clip_top) y_min = clip_top;
    if (y_max >= UI_LOCK_HEIGHT) y_max = UI_LOCK_HEIGHT - 1;
    int half = 0;
    for (int y = y_min; y <= y_max; ++y) {
        int dy = y - cy;
        int dy2 = dy * dy;
        while ((half + 1) * (half + 1) + dy2 <= r2) ++half;
        while (half > 0 && half * half + dy2 > r2) --half;
        int x0 = cx - half;
        int x1 = cx + half;
        if (x0 < 0) x0 = 0;
        if (x1 >= UI_LOCK_WIDTH) x1 = UI_LOCK_WIDTH - 1;
        if (x0 <= x1) {
            ui_fill_rect_fast((EpdRect){ x0, y, x1 - x0 + 1, 1 }, gray, fb);
        }
    }
}

void ui_muse_draw_ring_clipped(uint8_t *fb, int cx, int cy, int r, int thickness, int clip_top, uint8_t gray) {
    if (!fb || r <= 0 || thickness <= 0) return;
    if (clip_top < 0) clip_top = 0;
    int r_out = r;
    int r_in = r - thickness;
    if (r_in < 0) r_in = 0;
    int r_out2 = r_out * r_out;
    int r_in2 = r_in * r_in;

    int y0 = cy - r_out;
    int y1 = cy + r_out;
    if (y0 < clip_top) y0 = clip_top;
    if (y1 >= UI_LOCK_HEIGHT) y1 = UI_LOCK_HEIGHT - 1;
    int x0 = cx - r_out;
    int x1 = cx + r_out;
    if (x0 < 0) x0 = 0;
    if (x1 >= UI_LOCK_WIDTH) x1 = UI_LOCK_WIDTH - 1;

    for (int y = y0; y <= y1; ++y) {
        int dy = y - cy;
        int dy2 = dy * dy;
        for (int x = x0; x <= x1; ++x) {
            int dx = x - cx;
            int d2 = dx * dx + dy2;
            if (d2 <= r_out2 && d2 >= r_in2) {
                epd_draw_pixel(x, y, gray, fb);
            }
        }
    }
}

void ui_muse_draw_halftone_dots(uint8_t *fb, int cx, int cy, int radius, int spacing, int clip_top, uint8_t gray) {
    if (!fb || radius <= 0 || spacing < 4) return;
    if (clip_top < 0) clip_top = 0;
    for (int dy = -radius; dy <= radius; dy += spacing) {
        for (int dx = -radius; dx <= radius; dx += spacing) {
            int dist2 = dx * dx + dy * dy;
            if (dist2 > radius * radius) continue;
            int dot_r = (dist2 < (radius * radius) / 3) ? 3 : 2;
            ui_muse_fill_circle_clipped(fb, cx + dx, cy + dy, dot_r, clip_top, gray);
        }
    }
}

void ui_muse_draw_wave_motif(uint8_t *fb, int cx, int cy, int width, int lines, uint8_t gray) {
    if (!fb || width < 16 || lines < 1) return;
    const int x0 = cx - width / 2;
    const int row_gap = 8;
    const int y_start = cy - ((lines - 1) * row_gap) / 2;
    const float amp = 3.0f;
    const float freq = 6.2831853f * 2.5f / (float)width;

    for (int l = 0; l < lines; ++l) {
        int base_y = y_start + l * row_gap;
        for (int x = 0; x < width; ++x) {
            float s = sinf((float)x * freq);
            int py = base_y + (int)lroundf(amp * s);
            muse_put_px(fb, x0 + x, py, 0, UI_LOCK_HEIGHT, gray);
            muse_put_px(fb, x0 + x, py + 1, 0, UI_LOCK_HEIGHT, gray);
        }
    }
}

void ui_muse_draw_arrow_right(uint8_t *fb, int x, int cy, int len, uint8_t gray) {
    if (!fb || len < 10) return;
    int x_end = x + len;
    ui_fill_rect_fast((EpdRect){ x, cy - 1, len, 2 }, gray, fb);
    muse_draw_thick_line(fb, x_end - 8, cy - 7, x_end, cy, 2, 0, UI_LOCK_HEIGHT, gray);
    muse_draw_thick_line(fb, x_end - 8, cy + 7, x_end, cy, 2, 0, UI_LOCK_HEIGHT, gray);
}

void ui_muse_draw_search_icon(uint8_t *fb, int cx, int cy, int r, uint8_t gray) {
    if (!fb || r < 4) return;
    int gx = cx - 2;
    int gy = cy - 2;
    ui_muse_draw_ring_clipped(fb, gx, gy, r, 2, 0, gray);
    int s0 = (r * 7) / 10;
    int s1 = s0 + (r >= 10 ? 7 : 5);
    muse_draw_thick_line(fb, gx + s0, gy + s0, gx + s1, gy + s1, 3, 0, UI_LOCK_HEIGHT, gray);
}

void ui_muse_draw_plus_icon(uint8_t *fb, int cx, int cy, int half, uint8_t gray) {
    if (!fb || half < 3) return;
    ui_fill_rect_fast((EpdRect){ cx - half, cy - 1, half * 2 + 1, 3 }, gray, fb);
    ui_fill_rect_fast((EpdRect){ cx - 1, cy - half, 3, half * 2 + 1 }, gray, fb);
}

void ui_muse_draw_dots_badge(uint8_t *fb, int cx, int cy, int r) {
    if (!fb || r < 8) return;
    ui_muse_fill_circle_clipped(fb, cx, cy, r, 0, UI_MUSE_INK_CHARCOAL);
    ui_muse_draw_ring_clipped(fb, cx, cy, r, 1, 0, UI_MUSE_PAPER);
    int sp = r >= 16 ? 7 : 5;
    int dr = r >= 16 ? 2 : 1;
    ui_muse_fill_circle_clipped(fb, cx - sp, cy, dr, 0, UI_MUSE_PAPER);
    ui_muse_fill_circle_clipped(fb, cx, cy, dr, 0, UI_MUSE_PAPER);
    ui_muse_fill_circle_clipped(fb, cx + sp, cy, dr, 0, UI_MUSE_PAPER);
}

void ui_muse_draw_card(uint8_t *fb, EpdRect rect, int radius, uint8_t fill_gray, uint8_t border_gray) {
    if (!fb || rect.width <= 0 || rect.height <= 0) return;
    if (radius > rect.height / 2) radius = rect.height / 2;
    if (radius > rect.width / 2) radius = rect.width / 2;
    ui_fill_round_rect(fb, rect, radius, fill_gray);
    ui_draw_round_rect(fb, rect, radius, border_gray);
    if (rect.width > 4 && rect.height > 4) {
        ui_draw_round_rect(fb, ui_inset_rect(rect, 1), radius > 1 ? radius - 1 : 0, border_gray);
    }
}

void ui_muse_draw_pill_btn(uint8_t *fb, EpdRect rect, const char *label, int icon_id, bool solid_dark) {
    if (!fb || rect.width < 12 || rect.height < 12) return;
    int r = rect.height / 2;
    if (solid_dark) {
        ui_fill_round_rect(fb, rect, r, UI_MUSE_INK_CHARCOAL);
        ui_draw_round_rect(fb, rect, r, UI_MUSE_INK_BLACK);
    } else {
        ui_fill_round_rect(fb, rect, r, UI_MUSE_PAPER);
        ui_draw_round_rect(fb, rect, r, UI_MUSE_BORDER);
        ui_draw_round_rect(fb, ui_inset_rect(rect, 1), r > 1 ? r - 1 : 0, UI_MUSE_BORDER);
    }

    int px = rect.height >= 52 ? 23 : rect.height >= 42 ? 20 : rect.height >= 34 ? 18 : 16;
    uint8_t fg = solid_dark ? UI_MUSE_PAPER : UI_MUSE_INK_BLACK;
    bool has_lbl = (label && label[0] != '\0');

    if (icon_id >= 0 && icon_id < UI_ICON_COUNT) {
        int isz = rect.height >= 48 ? 26 : 22;
        if (has_lbl) {
            int tw = ui_text_fixed_width_px(px, label);
            int max_tw = rect.width - isz - 26;
            if (max_tw < 20) max_tw = 20;
            while (tw > max_tw && px > 14) {
                --px;
                tw = ui_text_fixed_width_px(px, label);
            }
            int total_w = isz + 8 + tw;
            int sx = rect.x + (rect.width - total_w) / 2;
            ui_draw_icon(fb, sx + isz / 2, rect.y + rect.height / 2, isz, (ui_icon_t)icon_id, fg);
            ui_text_fixed_vc(fb, sx + isz + 8, rect.y + rect.height / 2, px, label, EPD_DRAW_ALIGN_LEFT, solid_dark);
        } else {
            ui_draw_icon(fb, rect.x + rect.width / 2, rect.y + rect.height / 2, isz, (ui_icon_t)icon_id, fg);
        }
    } else if (has_lbl) {
        char buf[96];
        snprintf(buf, sizeof(buf), "%s", label);
        int max_w = rect.width - 20;
        while (buf[0] && ui_text_fixed_width_px(px, buf) > max_w) {
            if (px > 14) {
                --px;
            } else {
                size_t n = strlen(buf) - 1;
                while (n && ((unsigned char)buf[n] & 0xC0u) == 0x80u) --n;
                buf[n] = '\0';
            }
        }
        ui_text_fixed_vc(fb, rect.x + rect.width / 2, rect.y + rect.height / 2,
                         px, buf, EPD_DRAW_ALIGN_CENTER, solid_dark);
    }
}

void ui_muse_draw_circle_btn(uint8_t *fb, int cx, int cy, int r, int icon_id, bool solid_dark) {
    if (!fb || r < 10) return;
    if (solid_dark) {
        ui_muse_fill_circle_clipped(fb, cx, cy, r, 0, UI_MUSE_INK_CHARCOAL);
        ui_muse_draw_ring_clipped(fb, cx, cy, r, 1, 0, UI_MUSE_INK_BLACK);
    } else {
        ui_muse_fill_circle_clipped(fb, cx, cy, r, 0, UI_MUSE_PAPER);
        ui_muse_draw_ring_clipped(fb, cx, cy, r, 2, 0, UI_MUSE_BORDER);
    }
    uint8_t fg = solid_dark ? UI_MUSE_PAPER : UI_MUSE_INK_BLACK;
    if (icon_id == UI_MUSE_ICON_PLUS) {
        ui_muse_draw_plus_icon(fb, cx, cy, r / 2 - 2, fg);
    } else if (icon_id == UI_MUSE_ICON_SEARCH) {
        ui_muse_draw_search_icon(fb, cx, cy, r / 2 - 4, fg);
    } else if (icon_id >= 0 && icon_id < UI_ICON_COUNT) {
        int isz = (r * 11) / 10;
        if (isz < 20) isz = 20;
        if (isz > 32) isz = 32;
        ui_draw_icon(fb, cx, cy, isz, (ui_icon_t)icon_id, fg);
    }
}

void ui_muse_draw_segmented_pills(uint8_t *fb, EpdRect bar, const char *const labels[], int count, int active_idx) {
    if (!fb || !labels || count <= 0 || bar.width < 60) return;
    int r = bar.height / 2;
    ui_fill_round_rect(fb, bar, r, UI_MUSE_SURFACE);
    ui_draw_round_rect(fb, bar, r, UI_MUSE_BORDER);

    int pad = 4;
    int seg_w = (bar.width - pad * 2) / count;
    int px = bar.height >= 48 ? 20 : 18;
    for (int i = 0; i < count; ++i) {
        EpdRect seg = {
            .x = bar.x + pad + i * seg_w,
            .y = bar.y + pad,
            .width = (i == count - 1) ? (bar.x + bar.width - pad - (bar.x + pad + i * seg_w)) : seg_w,
            .height = bar.height - pad * 2,
        };
        bool active = (i == active_idx);
        if (active) {
            ui_fill_round_rect(fb, seg, seg.height / 2, UI_MUSE_INK_CHARCOAL);
        }
        char buf[64];
        snprintf(buf, sizeof(buf), "%s", labels[i] ? labels[i] : "");
        int cur_px = px;
        while (buf[0] && ui_text_fixed_width_px(cur_px, buf) > seg.width - 14) {
            if (cur_px > 14) --cur_px;
            else {
                size_t n = strlen(buf) - 1;
                while (n && ((unsigned char)buf[n] & 0xC0u) == 0x80u) --n;
                buf[n] = '\0';
            }
        }
        ui_text_fixed_vc(fb, seg.x + seg.width / 2, seg.y + seg.height / 2,
                         cur_px, buf, EPD_DRAW_ALIGN_CENTER, active);
    }
}

void ui_muse_draw_search_bar(uint8_t *fb, EpdRect rect, const char *text, bool is_placeholder) {
    if (!fb || rect.width < 80 || rect.height < 36) return;
    int r = rect.height / 2;
    ui_fill_round_rect(fb, rect, r, UI_MUSE_PAPER);
    ui_draw_round_rect(fb, rect, r, UI_MUSE_BORDER);
    ui_muse_draw_search_icon(fb, rect.x + 28, rect.y + rect.height / 2, 10,
                             is_placeholder ? UI_MUSE_INK_MUTED : UI_MUSE_INK_BLACK);
    if (text && text[0]) {
        char buf[128];
        snprintf(buf, sizeof(buf), "%s", text);
        int px = 21;
        int max_w = rect.width - 68;
        while (buf[0] && ui_text_fixed_width_px(px, buf) > max_w) {
            size_t n = strlen(buf) - 1;
            while (n && ((unsigned char)buf[n] & 0xC0u) == 0x80u) --n;
            buf[n] = '\0';
        }
        ui_text_fixed_ink_vc(fb, rect.x + 52, rect.y + rect.height / 2, px, buf,
                             EPD_DRAW_ALIGN_LEFT,
                             is_placeholder ? UI_MUSE_INK_MUTED : UI_MUSE_INK_BLACK);
    }
}

uint32_t ui_muse_hash_str(const char *s) {
    uint32_t h = 2166136261u;
    if (!s) return h;
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        h ^= *p;
        h *= 16777619u;
    }
    return h;
}

static void muse_sanitize_cover_title(char *buf, size_t cap) {
    if (!buf || !buf[0]) return;
    /* Strip non-Latin glyphs when only Latin/VI builtin TTF is loaded, and normalize '_' to ' ' for clean wrapping. */
    char clean[80];
    size_t out = 0;
    const unsigned char *p = (const unsigned char *)buf;
    bool full_font = ui_font_has_text(buf) || ttf_font_slot_has_text(TTF_FONT_SLOT_SYSTEM, buf);
    while (*p && out + 4 < sizeof(clean)) {
        if (*p < 0x80) {
            if (*p >= 0x20 && *p <= 0x7E) clean[out++] = (*p == '_') ? ' ' : (char)*p;
            ++p;
        } else {
            size_t cb = (*p & 0xE0) == 0xC0 ? 2 : (*p & 0xF0) == 0xE0 ? 3 : 4;
            if (strnlen((const char *)p, cb) < cb) break;
            char cp[5] = {0};
            memcpy(cp, p, cb);
            if (full_font || ui_font_has_text(cp) || ttf_font_slot_has_text(TTF_FONT_SLOT_SYSTEM, cp)) {
                memcpy(clean + out, cp, cb);
                out += cb;
            }
            p += cb;
        }
    }
    clean[out] = '\0';
    const char *s = clean;
    while (*s == ' ' || *s == '-' || *s == '.') ++s;
    if (*s) {
        snprintf(buf, cap, "%s", s);
    } else {
        snprintf(buf, cap, "Ebook");
    }
}

static void muse_fit_line_ellipsis(char *line, size_t cap, int px, int max_w) {
    if (!line || !line[0]) return;
    int ew = ui_text_fixed_width_px(px, "...");
    while (line[0] && ui_text_fixed_width_px(px, line) + ew > max_w) {
        size_t n = strlen(line) - 1;
        while (n && ((unsigned char)line[n] & 0xC0u) == 0x80u) --n;
        line[n] = '\0';
    }
    size_t n = strlen(line);
    while (n > 0 && (line[n - 1] == ' ' || line[n - 1] == '(' || line[n - 1] == '[')) {
        line[--n] = '\0';
    }
    if (!line[0]) {
        snprintf(line, cap, "...");
    } else if (n + 4 <= cap) {
        strcat(line, "...");
    }
}

void ui_muse_draw_geometric_cover(uint8_t *fb, EpdRect box, const char *title, const char *meta, uint32_t seed) {
    if (!fb || box.width < 48 || box.height < 64) return;
    int radius = box.width >= 140 ? 14 : 10;
    ui_fill_round_rect(fb, box, radius, UI_MUSE_PAPER);

    /* Clip artwork cleanly inside the inset cover canvas */
    int art_x = box.x + 8;
    int art_y = box.y + 8;
    int art_w = box.width - 16;
    int art_h = box.height < 165 ? (box.height * 48) / 100 : (box.height * 58) / 100;
    int art_cx = art_x + art_w / 2 + (box.width <= 120 ? 3 : 0);
    int art_cy = art_y + art_h / 2 + (box.width <= 120 ? 3 : 0);
    uint32_t variant = (seed ? seed : ui_muse_hash_str(title)) % 4u;

    /* Upper canvas background tint (paper / soft warm stone) */
    ui_fill_rect_fast((EpdRect){ art_x, art_y, art_w, art_h }, UI_MUSE_SURFACE, fb);

    if (variant == 0) {
        /* Archetype 0: Justice / Orbital Sphere + Wave Horizon */
        int r_sphere = (art_w < art_h ? art_w : art_h) * 28 / 100;
        if (r_sphere < 11) r_sphere = 11;
        ui_muse_fill_circle_clipped(fb, art_cx, art_cy - 4, r_sphere, art_y, UI_MUSE_BORDER_LIGHT);
        ui_muse_draw_ring_clipped(fb, art_cx, art_cy - 4, r_sphere + 7, 1, art_y, UI_MUSE_INK_MUTED);
        int wing = (art_w * 30) / 100;
        ui_fill_rect_fast((EpdRect){ art_cx - wing, art_cy - 8, wing * 2, 3 }, UI_MUSE_INK_CHARCOAL, fb);
        ui_muse_fill_circle_clipped(fb, art_cx - wing + 4, art_cy + 5, 7, art_y, UI_MUSE_INK_CHARCOAL);
        ui_muse_fill_circle_clipped(fb, art_cx + wing - 4, art_cy + 5, 7, art_y, UI_MUSE_INK_BLACK);
        int hor_y = art_y + (art_h * 74) / 100;
        ui_fill_rect_fast((EpdRect){ art_x, hor_y, art_w, (art_y + art_h) - hor_y }, UI_MUSE_INK_MUTED, fb);
        ui_fill_rect_fast((EpdRect){ art_x, hor_y + 9, art_w, (art_y + art_h) - (hor_y + 9) }, UI_MUSE_INK_CHARCOAL, fb);
    } else if (variant == 1) {
        /* Archetype 1: What If / Sun + Dotted Trajectory + Tiny Reader Silhouette */
        int sun_r = (art_w < art_h ? art_w : art_h) * 26 / 100;
        if (sun_r < 10) sun_r = 10;
        int sx = art_x + (art_w * 68) / 100;
        int sy = art_y + (art_h * 34) / 100;
        ui_muse_fill_circle_clipped(fb, sx, sy, sun_r, art_y, UI_MUSE_INK_CHARCOAL);
        for (int s = 0; s <= 12; s += 2) {
            int px = art_x + (art_w * 20) / 100 + ((sx - (art_x + (art_w * 20) / 100)) * s) / 12;
            int py = art_y + (art_h * 78) / 100 + ((sy - (art_y + (art_h * 78) / 100)) * s) / 12;
            if (py >= art_y && py < art_y + art_h) epd_draw_pixel(px, py, UI_MUSE_INK_BLACK, fb);
        }
        int fx = art_x + (art_w * 20) / 100;
        int fy = art_y + (art_h * 84) / 100;
        ui_fill_rect_fast((EpdRect){ fx - 3, fy - 12, 6, 12 }, UI_MUSE_INK_BLACK, fb);
        ui_muse_fill_circle_clipped(fb, fx, fy - 16, 3, art_y, UI_MUSE_INK_BLACK);
    } else if (variant == 2) {
        /* Archetype 2: Atomic Habits / Orbit Rings + Diagonal Stepped Curve */
        int bars = 7;
        int bw = (art_w - 8) / bars;
        if (bw < 4) bw = 4;
        for (int b = 0; b < bars; ++b) {
            int bh = ((b + 1) * (art_h * 55) / 100) / bars;
            ui_fill_rect_fast((EpdRect){ art_x + 4 + b * bw, art_y + art_h - bh, bw - 2, bh },
                              (b % 2 == 0) ? UI_MUSE_BORDER_LIGHT : UI_MUSE_INK_MUTED, fb);
        }
        ui_muse_draw_ring_clipped(fb, art_cx, art_y + (art_h * 36) / 100, art_w / 4, 2, art_y, UI_MUSE_INK_CHARCOAL);
        ui_muse_fill_circle_clipped(fb, art_cx + 6, art_y + (art_h * 36) / 100 - 4, 7, art_y, UI_MUSE_INK_BLACK);
    } else {
        /* Archetype 3: Laws / Eclipse Concentric Arcs */
        int er = (art_w < art_h ? art_w : art_h) * 30 / 100;
        if (er < 11) er = 11;
        ui_muse_fill_circle_clipped(fb, art_cx + 7, art_cy, er, art_y, UI_MUSE_INK_MUTED);
        ui_muse_fill_circle_clipped(fb, art_cx - 4, art_cy, er - 5, art_y, UI_MUSE_SURFACE);
        ui_muse_draw_ring_clipped(fb, art_cx + 2, art_cy, er + 5, 1, art_y, UI_MUSE_INK_CHARCOAL);
        ui_fill_rect_fast((EpdRect){ art_x + 8, art_y + art_h - 8, art_w - 16, 4 }, UI_MUSE_INK_CHARCOAL, fb);
    }

    /* Editorial Lower White Band: Word-wrapped Title + Ellipsis + Meta + Micro Arrow */
    int text_top = art_y + art_h + 6;
    int text_w = box.width - 18;
    int title_px = box.width >= 150 ? 18 : box.width >= 100 ? 15 : 13;
    char tbuf[80];
    snprintf(tbuf, sizeof(tbuf), "%s", (title && title[0]) ? title : "Sách");
    char *dot = strrchr(tbuf, '.');
    if (dot && dot != tbuf && (!strcmp(dot, ".epub") || !strcmp(dot, ".txt") || !strcmp(dot, ".cbz"))) *dot = '\0';
    muse_sanitize_cover_title(tbuf, sizeof(tbuf));

    char line1[64] = {0}, line2[64] = {0};
    const char *p = tbuf;
    size_t l1 = 0, last_space_pos = 0, last_space_src = 0;
    bool line1_truncated = false;
    while (p[l1] && l1 + 5 < sizeof(line1)) {
        unsigned char lead = (unsigned char)p[l1];
        size_t cb = lead < 0x80 ? 1 : ((lead & 0xE0) == 0xC0) ? 2 : ((lead & 0xF0) == 0xE0) ? 3 : 4;
        if (l1 + cb >= sizeof(line1) || strnlen(p + l1, cb) < cb) break;
        memcpy(line1 + l1, p + l1, cb);
        line1[l1 + cb] = '\0';
        if (ui_text_fixed_width_px(title_px, line1) > text_w && l1 > 0) {
            if (last_space_pos > 0) {
                line1[last_space_pos] = '\0';
                l1 = last_space_src;
            } else {
                line1[l1] = '\0';
            }
            line1_truncated = true;
            break;
        }
        if (cb == 1 && p[l1] == ' ') {
            last_space_pos = l1;
            last_space_src = l1 + 1;
        }
        l1 += cb;
    }
    bool line2_clipped = false;
    if (p[l1]) {
        const char *p2 = p + l1;
        while (*p2 == ' ') ++p2;
        snprintf(line2, sizeof(line2), "%s", p2);
        while (line2[0] && ui_text_fixed_width_px(title_px, line2) > text_w) {
            size_t n = strlen(line2) - 1;
            while (n && ((unsigned char)line2[n] & 0xC0u) == 0x80u) --n;
            line2[n] = '\0';
            line2_clipped = true;
        }
    }

    int foot_y = box.y + box.height - 14;
    int max_text_y = foot_y - 6;
    bool can_draw_line2 = (line2[0] && text_top + (title_px * 2) + 2 <= max_text_y);
    if (!can_draw_line2 && (line2[0] || line1_truncated || p[l1])) {
        muse_fit_line_ellipsis(line1, sizeof(line1), title_px, text_w);
    } else if (can_draw_line2 && line2_clipped) {
        muse_fit_line_ellipsis(line2, sizeof(line2), title_px, text_w);
    }

    if (line1[0] && text_top + title_px <= max_text_y) {
        ui_text_fixed(fb, box.x + 9, text_top, title_px, line1, EPD_DRAW_ALIGN_LEFT, false);
    }
    if (can_draw_line2) {
        ui_text_fixed(fb, box.x + 9, text_top + title_px + 2, title_px, line2, EPD_DRAW_ALIGN_LEFT, false);
    }

    if (meta && meta[0] && box.width >= 120) {
        char mbuf[36];
        snprintf(mbuf, sizeof(mbuf), "%s", meta);
        muse_sanitize_cover_title(mbuf, sizeof(mbuf));
        while (mbuf[0] && ui_text_fixed_width_px(13, mbuf) > box.width - 42) {
            size_t n = strlen(mbuf) - 1;
            while (n && ((unsigned char)mbuf[n] & 0xC0u) == 0x80u) --n;
            mbuf[n] = '\0';
        }
        ui_text_fixed_ink_vc(fb, box.x + 10, foot_y, 13, mbuf, EPD_DRAW_ALIGN_LEFT, UI_MUSE_INK_MUTED);
    }
    ui_muse_draw_arrow_right(fb, box.x + box.width - 24, foot_y, 14, UI_MUSE_INK_MUTED);

    /* Crisp cover border */
    ui_draw_round_rect(fb, box, radius, UI_MUSE_BORDER);
}

/* ---- zOnhand Editorial Press Bespoke Primitives (design.md v2.1) ---- */

static void draw_centered_icon_and_text(uint8_t *fb, EpdRect rect, const char *label, int icon_id, bool solid_dark) {
    int px = rect.height >= 50 ? 22 : rect.height >= 42 ? 19 : 17;
    uint8_t fg = solid_dark ? UI_PRESS_PAPER : UI_PRESS_INK;
    bool has_lbl = (label && label[0] != '\0');

    if (icon_id >= 0 && icon_id < UI_ICON_COUNT) {
        int isz = rect.height >= 46 ? 24 : 20;
        if (has_lbl) {
            int tw = ui_text_fixed_width_px(px, label);
            int max_tw = rect.width - isz - 22;
            if (max_tw < 20) max_tw = 20;
            while (tw > max_tw && px > 14) {
                --px;
                tw = ui_text_fixed_width_px(px, label);
            }
            int total_w = isz + 8 + tw;
            int sx = rect.x + (rect.width - total_w) / 2;
            ui_draw_icon(fb, sx + isz / 2, rect.y + rect.height / 2, isz, (ui_icon_t)icon_id, fg);
            ui_text_fixed_vc(fb, sx + isz + 8, rect.y + rect.height / 2, px, label, EPD_DRAW_ALIGN_LEFT, solid_dark);
        } else {
            ui_draw_icon(fb, rect.x + rect.width / 2, rect.y + rect.height / 2, isz, (ui_icon_t)icon_id, fg);
        }
    } else if (has_lbl) {
        char buf[96];
        snprintf(buf, sizeof(buf), "%s", label);
        int max_w = rect.width - 18;
        while (buf[0] && ui_text_fixed_width_px(px, buf) > max_w) {
            if (px > 14) {
                --px;
            } else {
                size_t n = strlen(buf) - 1;
                while (n && ((unsigned char)buf[n] & 0xC0u) == 0x80u) --n;
                buf[n] = '\0';
            }
        }
        ui_text_fixed_vc(fb, rect.x + rect.width / 2, rect.y + rect.height / 2,
                         px, buf, EPD_DRAW_ALIGN_CENTER, solid_dark);
    }
}

void ui_press_draw_double_rule(uint8_t *fb, int x, int y, int width) {
    if (!fb || width <= 0) return;
    ui_fill_rect_fast((EpdRect){ x, y, width, 2 }, UI_PRESS_INK, fb);
    ui_fill_rect_fast((EpdRect){ x, y + 5, width, 1 }, UI_PRESS_MUTED, fb);
}

void ui_press_draw_masthead(uint8_t *fb, const char *eyebrow, const char *title, const char *right_meta, int rule_y) {
    if (!fb) return;
    if (eyebrow && eyebrow[0]) {
        ui_text_fixed_ink_vc(fb, 36, 86, 16, eyebrow, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    }
    if (title && title[0]) {
        ui_text_fixed_vc(fb, 36, 122, 40, title, EPD_DRAW_ALIGN_LEFT, false);
    }
    if (right_meta && right_meta[0]) {
        ui_text_fixed_ink_vc(fb, UI_LOCK_WIDTH - 36, 126, 17, right_meta, EPD_DRAW_ALIGN_RIGHT, UI_PRESS_MUTED);
    }
    ui_press_draw_double_rule(fb, 36, rule_y, UI_LOCK_WIDTH - 72);
}

void ui_press_draw_folio_card(uint8_t *fb, EpdRect rect, uint8_t fill_gray, uint8_t border_gray) {
    if (!fb || rect.width <= 0 || rect.height <= 0) return;
    int r = UI_PRESS_RADIUS_LG;
    if (r > rect.height / 2) r = rect.height / 2;
    if (r > rect.width / 2) r = rect.width / 2;
    ui_fill_round_rect(fb, rect, r, fill_gray);
    ui_draw_round_rect(fb, rect, r, border_gray);
}

void ui_press_draw_corner_ticks(uint8_t *fb, EpdRect rect, int len, uint8_t gray) {
    if (!fb || len < 4 || rect.width <= 0 || rect.height <= 0) return;
    int x0 = rect.x - 4, y0 = rect.y - 4;
    int x1 = rect.x + rect.width + 3, y1 = rect.y + rect.height + 3;
    ui_fill_rect_fast((EpdRect){ x0, y0, len, 2 }, gray, fb);
    ui_fill_rect_fast((EpdRect){ x0, y0, 2, len }, gray, fb);
    ui_fill_rect_fast((EpdRect){ x1 - len + 1, y0, len, 2 }, gray, fb);
    ui_fill_rect_fast((EpdRect){ x1 - 1, y0, 2, len }, gray, fb);
    ui_fill_rect_fast((EpdRect){ x0, y1 - 1, len, 2 }, gray, fb);
    ui_fill_rect_fast((EpdRect){ x0, y1 - len + 1, 2, len }, gray, fb);
    ui_fill_rect_fast((EpdRect){ x1 - len + 1, y1 - 1, len, 2 }, gray, fb);
    ui_fill_rect_fast((EpdRect){ x1 - 1, y1 - len + 1, 2, len }, gray, fb);
}

void ui_press_draw_btn(uint8_t *fb, EpdRect rect, const char *label, int icon_id, bool solid_dark) {
    if (!fb || rect.width < 12 || rect.height < 12) return;
    int r = UI_PRESS_RADIUS_MD;
    if (r > rect.height / 2) r = rect.height / 2;
    if (solid_dark) {
        ui_fill_round_rect(fb, rect, r, UI_PRESS_CHARCOAL);
        ui_draw_round_rect(fb, rect, r, UI_PRESS_INK);
    } else {
        ui_fill_round_rect(fb, rect, r, UI_PRESS_PAPER);
        ui_draw_round_rect(fb, rect, r, UI_PRESS_BORDER);
    }
    draw_centered_icon_and_text(fb, rect, label, icon_id, solid_dark);
}

void ui_press_draw_icon_stamp(uint8_t *fb, EpdRect rect, int icon_id, bool solid_dark) {
    if (!fb || rect.width < 20 || rect.height < 20) return;
    int r = UI_PRESS_RADIUS_MD;
    if (solid_dark) {
        ui_fill_round_rect(fb, rect, r, UI_PRESS_CHARCOAL);
        ui_draw_round_rect(fb, rect, r, UI_PRESS_INK);
    } else {
        ui_fill_round_rect(fb, rect, r, UI_PRESS_PAPER);
        ui_draw_round_rect(fb, rect, r, UI_PRESS_BORDER);
    }
    int cx = rect.x + rect.width / 2;
    int cy = rect.y + rect.height / 2;
    int sz = (rect.width < rect.height ? rect.width : rect.height) / 2;
    uint8_t fg = solid_dark ? UI_PRESS_PAPER : UI_PRESS_INK;
    if (icon_id == UI_MUSE_ICON_PLUS) {
        ui_muse_draw_plus_icon(fb, cx, cy, sz / 2 + 2, fg);
    } else if (icon_id == UI_MUSE_ICON_SEARCH) {
        ui_muse_draw_search_icon(fb, cx, cy, sz / 2 - 1, fg);
    } else if (icon_id >= 0 && icon_id < UI_ICON_COUNT) {
        int isz = sz;
        if (isz < 20) isz = 20;
        if (isz > 28) isz = 28;
        ui_draw_icon(fb, cx, cy, isz, (ui_icon_t)icon_id, fg);
    }
}

void ui_press_draw_tab_strip(uint8_t *fb, EpdRect bar, const char *const labels[], int count, int active_idx) {
    if (!fb || !labels || count <= 0 || bar.width < 60) return;
    ui_fill_round_rect(fb, bar, UI_PRESS_RADIUS_MD, UI_PRESS_PAPER);
    ui_draw_round_rect(fb, bar, UI_PRESS_RADIUS_MD, UI_PRESS_BORDER);

    int pad = 4;
    int seg_w = (bar.width - pad * 2) / count;
    int px = bar.height >= 48 ? 20 : 18;
    for (int i = 0; i < count; ++i) {
        EpdRect seg = {
            .x = bar.x + pad + i * seg_w,
            .y = bar.y + pad,
            .width = (i == count - 1) ? (bar.x + bar.width - pad - (bar.x + pad + i * seg_w)) : seg_w,
            .height = bar.height - pad * 2,
        };
        if (i > 0 && i != active_idx && (i - 1) != active_idx) {
            ui_fill_rect_fast((EpdRect){ seg.x, bar.y + 8, 1, bar.height - 16 }, UI_PRESS_RULE_LIGHT, fb);
        }
        bool active = (i == active_idx);
        if (active) {
            ui_fill_round_rect(fb, seg, UI_PRESS_RADIUS_SM, UI_PRESS_CHARCOAL);
        }
        char buf[64];
        snprintf(buf, sizeof(buf), "%s", labels[i] ? labels[i] : "");
        int cur_px = px;
        while (buf[0] && ui_text_fixed_width_px(cur_px, buf) > seg.width - 14) {
            if (cur_px > 14) --cur_px;
            else {
                size_t n = strlen(buf) - 1;
                while (n && ((unsigned char)buf[n] & 0xC0u) == 0x80u) --n;
                buf[n] = '\0';
            }
        }
        ui_text_fixed_vc(fb, seg.x + seg.width / 2, seg.y + seg.height / 2,
                         cur_px, buf, EPD_DRAW_ALIGN_CENTER, active);
    }
}

void ui_press_draw_search_field(uint8_t *fb, EpdRect rect, const char *text, bool is_placeholder) {
    if (!fb || rect.width < 80 || rect.height < 34) return;
    ui_fill_round_rect(fb, rect, UI_PRESS_RADIUS_MD, UI_PRESS_WASH);
    ui_draw_round_rect(fb, rect, UI_PRESS_RADIUS_MD, UI_PRESS_BORDER);
    ui_muse_draw_search_icon(fb, rect.x + 26, rect.y + rect.height / 2, 9,
                             is_placeholder ? UI_PRESS_MUTED : UI_PRESS_INK);
    if (text && text[0]) {
        char buf[128];
        snprintf(buf, sizeof(buf), "%s", text);
        int px = 20;
        int max_w = rect.width - 64;
        while (buf[0] && ui_text_fixed_width_px(px, buf) > max_w) {
            size_t n = strlen(buf) - 1;
            while (n && ((unsigned char)buf[n] & 0xC0u) == 0x80u) --n;
            buf[n] = '\0';
        }
        ui_text_fixed_ink_vc(fb, rect.x + 50, rect.y + rect.height / 2, px, buf,
                             EPD_DRAW_ALIGN_LEFT,
                             is_placeholder ? UI_PRESS_MUTED : UI_PRESS_INK);
    }
}

void ui_press_draw_quote_glyph(uint8_t *fb, int x, int y, uint8_t gray) {
    if (!fb) return;
    /* Editorial opening quotation mark “ : curved stem top-right down into heavy lower ink drop */
    for (int i = 0; i < 2; ++i) {
        int qx = x + i * 9;
        ui_fill_rect_fast((EpdRect){ qx, y + 6, 6, 7 }, gray, fb);
        muse_draw_thick_line(fb, qx + 1, y + 7, qx + 5, y, 2, 0, UI_LOCK_HEIGHT, gray);
    }
}

void ui_press_draw_diamond_mark(uint8_t *fb, int cx, int cy, int r, uint8_t gray) {
    if (!fb || r < 4) return;
    int rule_w = r * 4;
    ui_fill_rect_fast((EpdRect){ cx - r - 6 - rule_w, cy, rule_w, 1 }, UI_PRESS_RULE_LIGHT, fb);
    ui_fill_rect_fast((EpdRect){ cx + r + 7, cy, rule_w, 1 }, UI_PRESS_RULE_LIGHT, fb);
    for (int dy = -r; dy <= r; ++dy) {
        int span = r - (dy < 0 ? -dy : dy);
        ui_fill_rect_fast((EpdRect){ cx - span, cy + dy, span * 2 + 1, 1 }, gray, fb);
    }
}

void ui_press_draw_book_cover(uint8_t *fb, EpdRect box, const char *title, const char *meta, uint32_t seed) {
    if (!fb || box.width < 48 || box.height < 64) return;
    uint32_t variant = (seed ? seed : ui_muse_hash_str(title)) % 4u;
    bool dark_cover = (variant == 1);
    uint8_t bg = dark_cover ? UI_PRESS_CHARCOAL : UI_PRESS_PAPER;
    uint8_t panel = dark_cover ? UI_PRESS_INK : UI_PRESS_WASH;
    uint8_t fg_accent = dark_cover ? UI_PRESS_PAPER : UI_PRESS_INK;

    ui_fill_round_rect(fb, box, UI_PRESS_RADIUS_SM, bg);

    /* Subtle literary spine binding groove */
    int spine_x = box.x + (box.width >= 140 ? 12 : 9);
    ui_fill_rect_fast((EpdRect){ spine_x, box.y + 4, 1, box.height - 8 },
                      dark_cover ? UI_PRESS_BORDER : UI_PRESS_RULE_LIGHT, fb);

    int cx0 = spine_x + 7;
    int cw = (box.x + box.width - 8) - cx0;
    if (cw < 24) { cx0 = box.x + 6; cw = box.width - 12; }

    if (variant == 0) {
        /* Woodblock Broadsheet Frame: upper etched horizon + architectural stepped columns */
        int art_h = (box.height * 46) / 100;
        ui_fill_rect_fast((EpdRect){ cx0, box.y + 10, cw, art_h }, panel, fb);
        ui_draw_round_rect(fb, (EpdRect){ cx0, box.y + 10, cw, art_h }, 2, UI_PRESS_BORDER);
        int mid_y = box.y + 10 + (art_h * 56) / 100;
        ui_fill_rect_fast((EpdRect){ cx0 + 4, mid_y, cw - 8, 2 }, UI_PRESS_INK, fb);
        int cols = 5;
        int col_w = (cw - 12) / cols;
        for (int c = 0; c < cols; ++c) {
            int ch = ((c % 2 == 0) ? 3 : 2) * (art_h / 6);
            ui_fill_rect_fast((EpdRect){ cx0 + 6 + c * col_w, box.y + 10 + art_h - ch, col_w - 3, ch },
                              (c == 2) ? UI_PRESS_CHARCOAL : UI_PRESS_BORDER, fb);
        }
    } else if (variant == 1) {
        /* Inked Night Monograph: sharp white double border inset + diamond press seal */
        ui_draw_round_rect(fb, (EpdRect){ cx0, box.y + 8, cw, box.height - 16 }, 3, UI_PRESS_PAPER);
        ui_fill_rect_fast((EpdRect){ cx0 + 6, box.y + 18, cw - 12, 1 }, UI_PRESS_RULE_LIGHT, fb);
        ui_press_draw_diamond_mark(fb, cx0 + cw / 2, box.y + (box.height * 30) / 100, 7, UI_PRESS_PAPER);
        ui_fill_rect_fast((EpdRect){ cx0 + 6, box.y + (box.height * 44) / 100, cw - 12, 1 }, UI_PRESS_RULE_LIGHT, fb);
    } else if (variant == 2) {
        /* Diagonal Ruled Press: crisp angled etching stripes in top band */
        int band_h = (box.height * 46) / 100;
        ui_fill_rect_fast((EpdRect){ cx0, box.y + 10, cw, band_h }, UI_PRESS_WASH, fb);
        for (int sx = -band_h; sx < cw; sx += 10) {
            int x_a = cx0 + sx, y_a = box.y + 10 + band_h;
            int x_b = x_a + band_h, y_b = box.y + 10;
            if (x_a < cx0) { y_a -= (cx0 - x_a); x_a = cx0; }
            if (x_b > cx0 + cw - 1) { y_b += (x_b - (cx0 + cw - 1)); x_b = cx0 + cw - 1; }
            if (x_a <= x_b && y_b < y_a) {
                muse_draw_thick_line(fb, x_a, y_a, x_b, y_b, 1, box.y + 10, box.y + 10 + band_h, UI_PRESS_MUTED);
            }
        }
        ui_draw_round_rect(fb, (EpdRect){ cx0, box.y + 10, cw, band_h }, 2, UI_PRESS_INK);
    } else {
        /* Swiss Ledger Folio: solid obsidian header plaque + crisp horizontal ink lines */
        int top_h = (box.height * 32) / 100;
        ui_fill_rect_fast((EpdRect){ cx0, box.y + 10, cw, top_h }, UI_PRESS_CHARCOAL, fb);
        ui_fill_rect_fast((EpdRect){ cx0, box.y + 10 + top_h + 5, cw, 2 }, UI_PRESS_INK, fb);
        ui_fill_rect_fast((EpdRect){ cx0, box.y + 10 + top_h + 11, (cw * 65) / 100, 1 }, UI_PRESS_MUTED, fb);
    }

    /* Typography Title Band */
    int text_top = box.y + (box.height * 54) / 100;
    int text_w = cw - 4;
    int title_px = box.width >= 150 ? 19 : box.width >= 100 ? 15 : 13;
    char tbuf[80];
    snprintf(tbuf, sizeof(tbuf), "%s", (title && title[0]) ? title : "Sách");
    char *dot = strrchr(tbuf, '.');
    if (dot && dot != tbuf && (!strcmp(dot, ".epub") || !strcmp(dot, ".txt") || !strcmp(dot, ".cbz"))) *dot = '\0';
    muse_sanitize_cover_title(tbuf, sizeof(tbuf));

    char line1[64] = {0}, line2[64] = {0};
    const char *p = tbuf;
    size_t l1 = 0, last_space_pos = 0, last_space_src = 0;
    bool line1_truncated = false;
    while (p[l1] && l1 + 5 < sizeof(line1)) {
        unsigned char lead = (unsigned char)p[l1];
        size_t cb = lead < 0x80 ? 1 : ((lead & 0xE0) == 0xC0) ? 2 : ((lead & 0xF0) == 0xE0) ? 3 : 4;
        if (l1 + cb >= sizeof(line1) || strnlen(p + l1, cb) < cb) break;
        memcpy(line1 + l1, p + l1, cb);
        line1[l1 + cb] = '\0';
        if (ui_text_fixed_width_px(title_px, line1) > text_w && l1 > 0) {
            if (last_space_pos > 0) {
                line1[last_space_pos] = '\0';
                l1 = last_space_src;
            } else {
                line1[l1] = '\0';
            }
            line1_truncated = true;
            break;
        }
        if (cb == 1 && p[l1] == ' ') {
            last_space_pos = l1;
            last_space_src = l1 + 1;
        }
        l1 += cb;
    }
    bool line2_clipped = false;
    if (p[l1]) {
        const char *p2 = p + l1;
        while (*p2 == ' ') ++p2;
        snprintf(line2, sizeof(line2), "%s", p2);
        while (line2[0] && ui_text_fixed_width_px(title_px, line2) > text_w) {
            size_t n = strlen(line2) - 1;
            while (n && ((unsigned char)line2[n] & 0xC0u) == 0x80u) --n;
            line2[n] = '\0';
            line2_clipped = true;
        }
    }

    int foot_y = box.y + box.height - 14;
    int max_text_y = foot_y - 6;
    bool can_draw_line2 = (line2[0] && text_top + (title_px * 2) + 2 <= max_text_y);
    if (!can_draw_line2 && (line2[0] || line1_truncated || p[l1])) {
        muse_fit_line_ellipsis(line1, sizeof(line1), title_px, text_w);
    } else if (can_draw_line2 && line2_clipped) {
        muse_fit_line_ellipsis(line2, sizeof(line2), title_px, text_w);
    }

    if (line1[0] && text_top + title_px <= max_text_y) {
        ui_text_fixed(fb, cx0 + 2, text_top, title_px, line1, EPD_DRAW_ALIGN_LEFT, dark_cover);
    }
    if (can_draw_line2) {
        ui_text_fixed(fb, cx0 + 2, text_top + title_px + 2, title_px, line2, EPD_DRAW_ALIGN_LEFT, dark_cover);
    }
    if (meta && meta[0] && box.width >= 120) {
        char mbuf[36];
        snprintf(mbuf, sizeof(mbuf), "%s", meta);
        muse_sanitize_cover_title(mbuf, sizeof(mbuf));
        while (mbuf[0] && ui_text_fixed_width_px(13, mbuf) > cw - 24) {
            size_t n = strlen(mbuf) - 1;
            while (n && ((unsigned char)mbuf[n] & 0xC0u) == 0x80u) --n;
            mbuf[n] = '\0';
        }
        ui_text_fixed_ink_vc(fb, cx0 + 2, foot_y, 13, mbuf, EPD_DRAW_ALIGN_LEFT,
                             dark_cover ? UI_PRESS_RULE_LIGHT : UI_PRESS_MUTED);
    }
    ui_muse_draw_arrow_right(fb, box.x + box.width - 24, foot_y, 14,
                             dark_cover ? fg_accent : UI_PRESS_MUTED);
    ui_draw_round_rect(fb, box, UI_PRESS_RADIUS_SM, UI_PRESS_BORDER);
}

/* =========================================================================
 * Magazine Masthead, Collector Seals, Medals & Blind-Bag Primitives (v2.2)
 * ========================================================================= */

void ui_press_draw_cover_shadow(uint8_t *fb, EpdRect box, int offset) {
    if (!fb || offset <= 0 || box.width <= 0 || box.height <= 0) return;
    ui_fill_rect_fast((EpdRect){ box.x + box.width, box.y + offset, offset, box.height }, 0xC0u, fb);
    ui_fill_rect_fast((EpdRect){ box.x + offset, box.y + box.height, box.width, offset }, 0xC0u, fb);
}

static void press_draw_dashed_circle(uint8_t *fb, int cx, int cy, int r, uint8_t gray) {
    if (!fb || r < 4) return;
    int steps = r * 5;
    if (steps < 24) steps = 24;
    for (int i = 0; i < steps; ++i) {
        if ((i / 3) % 2 != 0) continue;
        float a = (6.2831853f * (float)i) / (float)steps;
        int px = cx + (int)lroundf(cosf(a) * (float)r);
        int py = cy + (int)lroundf(sinf(a) * (float)r);
        muse_put_px(fb, px, py, 0, UI_LOCK_HEIGHT, gray);
    }
}

void ui_press_draw_ex_libris_seal(uint8_t *fb, int cx, int cy, int r, uint8_t seal_id, bool locked, bool inverted) {
    if (!fb || r < 10) return;
    if (locked) {
        press_draw_dashed_circle(fb, cx, cy, r, UI_PRESS_MUTED);
        press_draw_dashed_circle(fb, cx, cy, r - 3, UI_PRESS_RULE_LIGHT);
        int qpx = r >= 22 ? 20 : 14;
        ui_text_fixed_ink_vc(fb, cx, cy, qpx, "?", EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
        return;
    }

    uint8_t ink = inverted ? UI_PRESS_PAPER : UI_PRESS_INK;
    uint8_t mid = inverted ? UI_PRESS_RULE_LIGHT : UI_PRESS_BORDER;
    uint8_t bg  = inverted ? UI_PRESS_INK : UI_PRESS_PAPER;

    ui_muse_fill_circle_clipped(fb, cx, cy, r, 0, bg);
    ui_muse_draw_ring_clipped(fb, cx, cy, r, 2, 0, ink);
    ui_muse_draw_ring_clipped(fb, cx, cy, r - 4, 1, 0, mid);

    int s = (r * 58) / 100;
    if (s < 5) s = 5;

    switch (seal_id % 12u) {
        case 0: /* Mầm Giấy Non: arched sprout stem + twin leaves */
            muse_draw_thick_line(fb, cx, cy + s, cx, cy - s / 4, 2, 0, UI_LOCK_HEIGHT, ink);
            muse_draw_thick_line(fb, cx, cy, cx - (s * 4) / 5, cy - (s * 2) / 3, 3, 0, UI_LOCK_HEIGHT, ink);
            muse_draw_thick_line(fb, cx, cy - s / 4, cx + (s * 4) / 5, cy - (s * 3) / 4, 3, 0, UI_LOCK_HEIGHT, ink);
            break;
        case 1: /* Chiếc Bút Mực: angled fountain nib diamond + ink slit */
            muse_draw_thick_line(fb, cx, cy - s, cx - s / 2, cy + s / 3, 2, 0, UI_LOCK_HEIGHT, ink);
            muse_draw_thick_line(fb, cx, cy - s, cx + s / 2, cy + s / 3, 2, 0, UI_LOCK_HEIGHT, ink);
            muse_draw_thick_line(fb, cx - s / 2, cy + s / 3, cx - s / 3, cy + s, 2, 0, UI_LOCK_HEIGHT, ink);
            muse_draw_thick_line(fb, cx + s / 2, cy + s / 3, cx + s / 3, cy + s, 2, 0, UI_LOCK_HEIGHT, ink);
            ui_fill_rect_fast((EpdRect){ cx - s / 3, cy + s - 1, (s * 2) / 3 + 1, 2 }, ink, fb);
            muse_draw_thick_line(fb, cx, cy - s / 2, cx, cy + s / 3, 1, 0, UI_LOCK_HEIGHT, mid);
            break;
        case 2: /* Tách Trà Ấm: classic cup + saucer + rising steam lines */
            ui_fill_rect_fast((EpdRect){ cx - s / 2, cy, s, (s * 3) / 5 }, ink, fb);
            ui_fill_rect_fast((EpdRect){ cx - (s * 3) / 4, cy + (s * 2) / 3, (s * 3) / 2, 2 }, ink, fb);
            ui_muse_draw_ring_clipped(fb, cx + s / 2 + 2, cy + s / 4, s / 4, 2, 0, ink);
            muse_draw_thick_line(fb, cx - s / 4, cy - s / 5, cx - s / 6, cy - (s * 3) / 4, 1, 0, UI_LOCK_HEIGHT, mid);
            muse_draw_thick_line(fb, cx + s / 5, cy - s / 5, cx + s / 4, cy - (s * 3) / 4, 1, 0, UI_LOCK_HEIGHT, mid);
            break;
        case 3: /* Kính Lúp Cổ: crisp lens circle + 45deg brass handle */
            ui_muse_draw_ring_clipped(fb, cx - s / 5, cy - s / 5, (s * 3) / 5, 2, 0, ink);
            muse_draw_thick_line(fb, cx + s / 5, cy + s / 5, cx + (s * 4) / 5, cy + (s * 4) / 5, 3, 0, UI_LOCK_HEIGHT, ink);
            break;
        case 4: /* Cú Đêm Cổ Điển: perched owl silhouette + wide eyes + beak */
            ui_muse_fill_circle_clipped(fb, cx, cy + s / 4, (s * 3) / 5, 0, ink);
            ui_muse_fill_circle_clipped(fb, cx, cy - s / 4, s / 2, 0, ink);
            ui_muse_fill_circle_clipped(fb, cx - s / 4, cy - s / 4, s / 5, 0, bg);
            ui_muse_fill_circle_clipped(fb, cx + s / 4, cy - s / 4, s / 5, 0, bg);
            muse_draw_thick_line(fb, cx - s / 2, cy - (s * 2) / 3, cx - s / 5, cy - s / 3, 2, 0, UI_LOCK_HEIGHT, ink);
            muse_draw_thick_line(fb, cx + s / 2, cy - (s * 2) / 3, cx + s / 5, cy - s / 3, 2, 0, UI_LOCK_HEIGHT, ink);
            break;
        case 5: /* Hạc Giấy Thiền: origami geometric crane wings & crest */
            muse_draw_thick_line(fb, cx - s, cy + s / 4, cx, cy - (s * 3) / 4, 2, 0, UI_LOCK_HEIGHT, ink);
            muse_draw_thick_line(fb, cx, cy - (s * 3) / 4, cx + s, cy + s / 4, 2, 0, UI_LOCK_HEIGHT, ink);
            muse_draw_thick_line(fb, cx - s, cy + s / 4, cx + (s * 2) / 3, cy + s / 3, 2, 0, UI_LOCK_HEIGHT, ink);
            muse_draw_thick_line(fb, cx - s / 3, cy + s / 3, cx + s / 3, cy + (s * 3) / 4, 2, 0, UI_LOCK_HEIGHT, ink);
            muse_draw_thick_line(fb, cx + s / 3, cy + (s * 3) / 4, cx + s, cy - s / 2, 2, 0, UI_LOCK_HEIGHT, ink);
            break;
        case 6: /* La Bàn Gió Bắc: 8-point compass rose star */
            muse_draw_thick_line(fb, cx, cy - s, cx, cy + s, 2, 0, UI_LOCK_HEIGHT, ink);
            muse_draw_thick_line(fb, cx - s, cy, cx + s, cy, 2, 0, UI_LOCK_HEIGHT, ink);
            muse_draw_thick_line(fb, cx - (s * 2) / 3, cy - (s * 2) / 3, cx + (s * 2) / 3, cy + (s * 2) / 3, 1, 0, UI_LOCK_HEIGHT, mid);
            muse_draw_thick_line(fb, cx - (s * 2) / 3, cy + (s * 2) / 3, cx + (s * 2) / 3, cy - (s * 2) / 3, 1, 0, UI_LOCK_HEIGHT, mid);
            ui_muse_fill_circle_clipped(fb, cx, cy, s / 4, 0, ink);
            break;
        case 7: /* Hải Đăng Sương: lighthouse tower + sweeping twin light beams */
            ui_fill_rect_fast((EpdRect){ cx - s / 5, cy - s / 2, (s * 2) / 5 + 1, (s * 5) / 4 }, ink, fb);
            ui_fill_rect_fast((EpdRect){ cx - s / 3, cy + (s * 3) / 5, (s * 2) / 3 + 1, s / 4 }, ink, fb);
            muse_draw_thick_line(fb, cx - s / 6, cy - s / 2, cx - s, cy - (s * 4) / 5, 2, 0, UI_LOCK_HEIGHT, ink);
            muse_draw_thick_line(fb, cx - s / 6, cy - s / 2, cx - s, cy - s / 5, 1, 0, UI_LOCK_HEIGHT, mid);
            muse_draw_thick_line(fb, cx + s / 6, cy - s / 2, cx + s, cy - (s * 4) / 5, 2, 0, UI_LOCK_HEIGHT, ink);
            muse_draw_thick_line(fb, cx + s / 6, cy - s / 2, cx + s, cy - s / 5, 1, 0, UI_LOCK_HEIGHT, mid);
            break;
        case 8: /* Bướm Đêm Tàng Thư: symmetric twin upper & lower wings */
            ui_fill_rect_fast((EpdRect){ cx - 1, cy - (s * 3) / 5, 3, (s * 6) / 5 }, ink, fb);
            ui_muse_fill_circle_clipped(fb, cx - s / 2, cy - s / 4, s / 2, 0, ink);
            ui_muse_fill_circle_clipped(fb, cx + s / 2, cy - s / 4, s / 2, 0, ink);
            ui_muse_fill_circle_clipped(fb, cx - s / 3, cy + (s * 2) / 5, s / 3, 0, mid);
            ui_muse_fill_circle_clipped(fb, cx + s / 3, cy + (s * 2) / 5, s / 3, 0, mid);
            ui_muse_fill_circle_clipped(fb, cx - s / 2, cy - s / 4, s / 6, 0, bg);
            ui_muse_fill_circle_clipped(fb, cx + s / 2, cy - s / 4, s / 6, 0, bg);
            break;
        case 9: /* Nhật Thực Kim Ấn (SSR): black eclipse disc + corona ring + 16 radial rays */
            for (int k = 0; k < 16; ++k) {
                float a = (6.2831853f * (float)k) / 16.0f;
                int x0 = cx + (int)lroundf(cosf(a) * (float)(s / 2));
                int y0 = cy + (int)lroundf(sinf(a) * (float)(s / 2));
                int x1 = cx + (int)lroundf(cosf(a) * (float)s);
                int y1 = cy + (int)lroundf(sinf(a) * (float)s);
                muse_draw_thick_line(fb, x0, y0, x1, y1, (k % 2 == 0) ? 2 : 1, 0, UI_LOCK_HEIGHT, ink);
            }
            ui_muse_fill_circle_clipped(fb, cx, cy, (s * 3) / 5, 0, bg);
            ui_muse_fill_circle_clipped(fb, cx, cy, s / 2, 0, ink);
            ui_muse_fill_circle_clipped(fb, cx - s / 5, cy - s / 6, s / 3, 0, bg);
            break;
        case 10: /* Khung Khắc Đồng (SR Frame) */
            ui_draw_round_rect(fb, (EpdRect){ cx - s, cy - s, s * 2, s * 2 }, 2, ink);
            ui_draw_round_rect(fb, (EpdRect){ cx - s + 4, cy - s + 4, s * 2 - 8, s * 2 - 8 }, 1, mid);
            ui_press_draw_diamond_mark(fb, cx, cy, s / 3, ink);
            break;
        default: /* Khung Bảo Tàng (SSR Frame) */
            ui_draw_round_rect(fb, (EpdRect){ cx - s, cy - s, s * 2, s * 2 }, 3, ink);
            ui_draw_round_rect(fb, (EpdRect){ cx - s + 2, cy - s + 2, s * 2 - 4, s * 2 - 4 }, 2, ink);
            ui_fill_rect_fast((EpdRect){ cx - s + 6, cy - s + 6, s * 2 - 12, s * 2 - 12 }, inverted ? UI_PRESS_CHARCOAL : UI_PRESS_WASH, fb);
            ui_muse_fill_circle_clipped(fb, cx, cy, s / 3, 0, ink);
            break;
    }
}

void ui_press_draw_medal_badge(uint8_t *fb, int cx, int cy, int r, uint8_t medal_id, uint8_t tier) {
    if (!fb || r < 14) return;
    static const char *const romans[5] = { "0", "I", "II", "III", "IV" };
    if (tier == 0u) {
        press_draw_dashed_circle(fb, cx, cy, r, UI_PRESS_MUTED);
        press_draw_dashed_circle(fb, cx, cy, r - 4, UI_PRESS_RULE_LIGHT);
        ui_text_fixed_ink_vc(fb, cx, cy, r >= 24 ? 18 : 14, "—", EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
        (void)medal_id;
        return;
    }

    /* Two short ceremonial ribbon tails beneath medallion */
    int rib_y = cy + r - 3;
    ui_fill_rect_fast((EpdRect){ cx - 9, rib_y, 7, 13 }, UI_PRESS_BORDER, fb);
    ui_fill_rect_fast((EpdRect){ cx + 2, rib_y, 7, 13 }, UI_PRESS_BORDER, fb);

    if (tier >= 4u) {
        /* Bạch Kim: solid dark obsidian seal with white ring & gleaming core */
        ui_muse_fill_circle_clipped(fb, cx, cy, r, 0, UI_PRESS_INK);
        ui_muse_draw_ring_clipped(fb, cx, cy, r - 4, 2, 0, UI_PRESS_PAPER);
        ui_text_fixed_vc(fb, cx, cy, r >= 24 ? 20 : 15, romans[4], EPD_DRAW_ALIGN_CENTER, true);
    } else if (tier == 3u) {
        /* Vàng: radial sunburst ticks + double ink border */
        for (int k = 0; k < 12; ++k) {
            float a = (6.2831853f * (float)k) / 12.0f;
            int x0 = cx + (int)lroundf(cosf(a) * (float)(r - 1));
            int y0 = cy + (int)lroundf(sinf(a) * (float)(r - 1));
            int x1 = cx + (int)lroundf(cosf(a) * (float)(r + 4));
            int y1 = cy + (int)lroundf(sinf(a) * (float)(r + 4));
            muse_draw_thick_line(fb, x0, y0, x1, y1, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        }
        ui_muse_fill_circle_clipped(fb, cx, cy, r, 0, UI_PRESS_WASH);
        ui_muse_draw_ring_clipped(fb, cx, cy, r, 2, 0, UI_PRESS_INK);
        ui_muse_draw_ring_clipped(fb, cx, cy, r - 5, 1, 0, UI_PRESS_CHARCOAL);
        ui_text_fixed_ink_vc(fb, cx, cy, r >= 24 ? 20 : 15, romans[3], EPD_DRAW_ALIGN_CENTER, UI_PRESS_INK);
    } else if (tier == 2u) {
        /* Bạc: crisp double ring border */
        ui_muse_fill_circle_clipped(fb, cx, cy, r, 0, UI_PRESS_PAPER);
        ui_muse_draw_ring_clipped(fb, cx, cy, r, 2, 0, UI_PRESS_INK);
        ui_muse_draw_ring_clipped(fb, cx, cy, r - 4, 1, 0, UI_PRESS_BORDER);
        ui_text_fixed_ink_vc(fb, cx, cy, r >= 24 ? 20 : 15, romans[2], EPD_DRAW_ALIGN_CENTER, UI_PRESS_INK);
    } else {
        /* Đồng: classic single press ring */
        ui_muse_fill_circle_clipped(fb, cx, cy, r, 0, UI_PRESS_PAPER);
        ui_muse_draw_ring_clipped(fb, cx, cy, r, 2, 0, UI_PRESS_CHARCOAL);
        ui_text_fixed_ink_vc(fb, cx, cy, r >= 24 ? 20 : 15, romans[1], EPD_DRAW_ALIGN_CENTER, UI_PRESS_CHARCOAL);
    }
    (void)medal_id;
}

void ui_press_draw_magazine_masthead(uint8_t *fb, const char *kicker_left, const char *kicker_right,
                                     const char *headline, const char *ear_top, const char *ear_bot,
                                     uint8_t equipped_seal_id) {
    if (!fb) return;

    /* 1. Issue metadata ticker row + hairline rule */
    if (kicker_left && kicker_left[0]) {
        ui_text_fixed_ink_vc(fb, 36, 76, 13, kicker_left, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    }
    if (kicker_right && kicker_right[0]) {
        ui_text_fixed_ink_vc(fb, 648, 76, 13, kicker_right, EPD_DRAW_ALIGN_RIGHT, UI_PRESS_CHARCOAL);
    }
    ui_fill_rect_fast((EpdRect){ 36, 89, 612, 1 }, UI_PRESS_BORDER, fb);

    /* 2. Left magazine ear block */
    if (ear_top && ear_top[0]) {
        ui_text_fixed_ink_vc(fb, 36, 108, 12, ear_top, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    }
    ui_fill_rect_fast((EpdRect){ 36, 118, 62, 1 }, UI_PRESS_RULE_LIGHT, fb);
    if (ear_bot && ear_bot[0]) {
        ui_text_fixed_ink_vc(fb, 36, 129, 12, ear_bot, EPD_DRAW_ALIGN_LEFT, UI_PRESS_CHARCOAL);
    }

    /* 3. Center broadsheet headline (faux bold double strike for high-impact magazine masthead) */
    if (headline && headline[0]) {
        int hpx = 46;
        while (hpx > 30 && ui_text_fixed_width_px(hpx, headline) > 420) --hpx;
        ui_text_fixed_vc(fb, 342, 117, hpx, headline, EPD_DRAW_ALIGN_CENTER, false);
        ui_text_fixed_vc(fb, 343, 117, hpx, headline, EPD_DRAW_ALIGN_CENTER, false);
    }

    /* 4. Right magazine ear: equipped Ex-Libris seal or bespoke "Z" colophon stamp */
    if (equipped_seal_id < 10u) {
        ui_press_draw_ex_libris_seal(fb, 624, 118, 21, equipped_seal_id, false, false);
    } else {
        EpdRect badge = { 602, 96, 46, 44 };
        ui_fill_round_rect(fb, badge, 4, UI_PRESS_INK);
        ui_draw_round_rect(fb, (EpdRect){ badge.x + 3, badge.y + 3, badge.width - 6, badge.height - 6 },
                           2, UI_PRESS_PAPER);
        ui_text_fixed_vc(fb, badge.x + badge.width / 2, badge.y + badge.height / 2,
                         22, "Z", EPD_DRAW_ALIGN_CENTER, true);
    }

    ui_press_draw_double_rule(fb, 36, 146, 612);
}

void ui_press_draw_hero_collector_frame(uint8_t *fb, EpdRect cov_box, uint8_t frame_style, uint8_t equipped_seal_id) {
    if (!fb || cov_box.width <= 0 || cov_box.height <= 0) return;

    ui_press_draw_cover_shadow(fb, cov_box, 4);
    if (frame_style == 1u) {
        /* SR Khung Khắc Đồng: concentric double hairline frame + 4 midpoint diamonds */
        ui_draw_round_rect(fb, (EpdRect){ cov_box.x - 5, cov_box.y - 5, cov_box.width + 10, cov_box.height + 10 },
                           6, UI_PRESS_INK);
        ui_draw_round_rect(fb, (EpdRect){ cov_box.x - 9, cov_box.y - 9, cov_box.width + 18, cov_box.height + 18 },
                           8, UI_PRESS_BORDER);
        ui_press_draw_diamond_mark(fb, cov_box.x + cov_box.width / 2, cov_box.y - 7, 4, UI_PRESS_INK);
        ui_press_draw_diamond_mark(fb, cov_box.x + cov_box.width / 2, cov_box.y + cov_box.height + 7, 4, UI_PRESS_INK);
    } else if (frame_style >= 2u) {
        /* SSR Khung Bảo Tàng: double museum mat + obsidian corner L-brackets + optional mini Ex-Libris seal */
        ui_draw_round_rect(fb, (EpdRect){ cov_box.x - 7, cov_box.y - 7, cov_box.width + 14, cov_box.height + 14 },
                           4, UI_PRESS_INK);
        ui_draw_round_rect(fb, (EpdRect){ cov_box.x - 8, cov_box.y - 8, cov_box.width + 16, cov_box.height + 16 },
                           4, UI_PRESS_INK);
        ui_draw_round_rect(fb, (EpdRect){ cov_box.x - 12, cov_box.y - 12, cov_box.width + 24, cov_box.height + 24 },
                           2, UI_PRESS_BORDER);
        ui_press_draw_corner_ticks(fb, (EpdRect){ cov_box.x - 10, cov_box.y - 10, cov_box.width + 20, cov_box.height + 20 },
                                   16, UI_PRESS_INK);
        if (equipped_seal_id < 10u) {
            ui_press_draw_ex_libris_seal(fb, cov_box.x + cov_box.width - 6,
                                         cov_box.y + cov_box.height - 6, 15, equipped_seal_id, false, false);
        }
    } else {
        ui_press_draw_corner_ticks(fb, cov_box, 12, UI_PRESS_BORDER);
    }
}

void ui_press_draw_blind_bag(uint8_t *fb, EpdRect bag_box, bool tearing) {
    if (!fb || bag_box.width < 120 || bag_box.height < 160) return;

    int tear_y = bag_box.y + 48;
    /* Offset heavy ink shadow */
    ui_fill_round_rect(fb, (EpdRect){ bag_box.x + 6, bag_box.y + 6, bag_box.width, bag_box.height },
                       UI_PRESS_RADIUS_MD, UI_PRESS_RULE_LIGHT);

    /* Main archival paper packet body */
    EpdRect body = { bag_box.x, tear_y, bag_box.width, bag_box.height - 48 };
    ui_fill_round_rect(fb, body, UI_PRESS_RADIUS_SM, UI_PRESS_WASH);
    ui_draw_round_rect(fb, body, UI_PRESS_RADIUS_SM, UI_PRESS_INK);
    ui_draw_round_rect(fb, (EpdRect){ body.x + 1, body.y + 1, body.width - 2, body.height - 2 },
                       UI_PRESS_RADIUS_SM, UI_PRESS_INK);

    /* Subtle paper pleat vertical hairlines */
    ui_fill_rect_fast((EpdRect){ body.x + 18, body.y + 16, 1, body.height - 32 }, UI_PRESS_RULE_LIGHT, fb);
    ui_fill_rect_fast((EpdRect){ body.x + body.width - 19, body.y + 16, 1, body.height - 32 }, UI_PRESS_RULE_LIGHT, fb);

    /* Top flap (sealed vs lifted + sunburst rays when tearing) */
    int flap_y = tearing ? (bag_box.y - 12) : bag_box.y;
    EpdRect flap = { bag_box.x + (tearing ? 6 : 0), flap_y, bag_box.width - (tearing ? 12 : 0), 48 };
    ui_fill_round_rect(fb, flap, UI_PRESS_RADIUS_SM, tearing ? UI_PRESS_CHARCOAL : UI_PRESS_PAPER);
    ui_draw_round_rect(fb, flap, UI_PRESS_RADIUS_SM, UI_PRESS_INK);
    for (int x = flap.x + 8; x < flap.x + flap.width - 12; x += 14) {
        muse_draw_thick_line(fb, x, tear_y, x + 7, tear_y - 7, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        muse_draw_thick_line(fb, x + 7, tear_y - 7, x + 14, tear_y, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
    }

    if (tearing) {
        /* Dramatic woodblock sunburst rays erupting from torn seal */
        int rcx = body.x + body.width / 2;
        int rcy = tear_y;
        for (int k = 0; k < 7; ++k) {
            int dx = -120 + k * 40;
            muse_draw_thick_line(fb, rcx, rcy, rcx + dx, rcy - 44, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        }
    } else {
        ui_text_fixed_ink_vc(fb, flap.x + flap.width / 2, flap.y + 22, 14,
                             "BÓC NIÊM PHONG SÁP", EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
    }

    /* Inner collector label typography */
    int mid_x = body.x + body.width / 2;
    ui_text_fixed_ink_vc(fb, mid_x, body.y + 34, 15, "ẤN PHẨM NIÊM PHONG", EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
    ui_text_fixed_vc(fb, mid_x, body.y + 62, 24, "PHONG BÌ TÀNG THƯ", EPD_DRAW_ALIGN_CENTER, false);
    ui_press_draw_double_rule(fb, body.x + 28, body.y + 84, body.width - 56);

    /* Central dark wax seal emblem */
    int scx = mid_x;
    int scy = body.y + body.height / 2 + 12;
    ui_muse_fill_circle_clipped(fb, scx, scy, 44, 0, UI_PRESS_INK);
    ui_muse_draw_ring_clipped(fb, scx, scy, 38, 1, 0, UI_PRESS_PAPER);
    ui_text_fixed_vc(fb, scx, scy, tearing ? 22 : 40, tearing ? "..." : "?", EPD_DRAW_ALIGN_CENTER, true);

    ui_text_fixed_ink_vc(fb, mid_x, body.y + body.height - 52, 15,
                         tearing ? "ĐANG KHAI ẤN PHONG BÌ..." : "EX-LIBRIS · KHUNG BÌA · ĐỘC BẢN",
                         EPD_DRAW_ALIGN_CENTER, UI_PRESS_CHARCOAL);
    ui_press_draw_diamond_mark(fb, mid_x, body.y + body.height - 24, 5, UI_PRESS_BORDER);
}

void ui_press_draw_home_crest(uint8_t *fb, int cx, int cy, int r, uint8_t equipped_seal_id, bool ready_to_open) {
    if (!fb || r < 14) return;
    if (equipped_seal_id < 10u) {
        ui_press_draw_ex_libris_seal(fb, cx, cy, r, equipped_seal_id, false, false);
    } else {
        /* Bespoke Heraldic Open-Book + Crown Star Collector Crest */
        ui_muse_fill_circle_clipped(fb, cx, cy, r, 0, UI_PRESS_PAPER);
        ui_muse_draw_ring_clipped(fb, cx, cy, r, 2, 0, UI_PRESS_INK);
        ui_muse_draw_ring_clipped(fb, cx, cy, r - 5, 1, 0, UI_PRESS_BORDER);

        int bw = (r * 62) / 100;
        int bh = (r * 46) / 100;
        /* Open book spread silhouette */
        muse_draw_thick_line(fb, cx - bw, cy - bh / 3, cx, cy - bh / 8, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        muse_draw_thick_line(fb, cx + bw, cy - bh / 3, cx, cy - bh / 8, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        muse_draw_thick_line(fb, cx - bw, cy + bh / 2, cx, cy + (bh * 3) / 4, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        muse_draw_thick_line(fb, cx + bw, cy + bh / 2, cx, cy + (bh * 3) / 4, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        muse_draw_thick_line(fb, cx - bw, cy - bh / 3, cx - bw, cy + bh / 2, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        muse_draw_thick_line(fb, cx + bw, cy - bh / 3, cx + bw, cy + bh / 2, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        muse_draw_thick_line(fb, cx, cy - bh / 8, cx, cy + (bh * 3) / 4, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        /* Tiny quill dot floating above open book */
        for (int dy = -4; dy <= 4; ++dy) {
            int span = 4 - (dy < 0 ? -dy : dy);
            ui_fill_rect_fast((EpdRect){ cx - span, cy - (r * 48) / 100 + dy, span * 2 + 1, 1 }, UI_PRESS_INK, fb);
        }
    }

    if (ready_to_open) {
        int bx = cx + r - 5;
        int by = cy - r + 5;
        ui_muse_fill_circle_clipped(fb, bx, by, 12, 0, UI_PRESS_PAPER);
        ui_muse_fill_circle_clipped(fb, bx, by, 10, 0, UI_PRESS_INK);
        ui_text_fixed_vc(fb, bx, by, 12, "!", EPD_DRAW_ALIGN_CENTER, true);
    }
}

void ui_press_draw_bookshelf_edge(uint8_t *fb, EpdRect book_rect, int page_edge_w,
                                  uint8_t border_gray, uint8_t shadow_gray) {
    if (!fb || book_rect.width <= 0 || book_rect.height <= 0 || page_edge_w <= 0) return;

    int ex = book_rect.x + book_rect.width;
    int ey = book_rect.y + 3;
    int eh = book_rect.height - 6;
    if (eh <= 10) return;

    /* Standing page-block volume thickness on the right */
    ui_fill_rect_fast((EpdRect){ ex, ey, page_edge_w, eh }, UI_PRESS_WASH, fb);
    for (int lx = 1; lx < page_edge_w - 1; lx += 2) {
        ui_fill_rect_fast((EpdRect){ ex + lx, ey + 2, 1, eh - 4 }, UI_PRESS_RULE_LIGHT, fb);
    }
    /* Crisp bevel lines enclosing page block */
    ui_fill_rect_fast((EpdRect){ ex, ey, page_edge_w, 1 }, border_gray, fb);
    ui_fill_rect_fast((EpdRect){ ex, ey + eh - 1, page_edge_w, 1 }, border_gray, fb);
    ui_fill_rect_fast((EpdRect){ ex + page_edge_w - 1, ey, 1, eh }, border_gray, fb);

    /* Subtle cast shadow between this spine/edge and shelf to its right */
    ui_fill_rect_fast((EpdRect){ ex + page_edge_w, ey + 3, 4, eh - 3 }, shadow_gray, fb);
    ui_draw_round_rect(fb, book_rect, 6, border_gray);
}
