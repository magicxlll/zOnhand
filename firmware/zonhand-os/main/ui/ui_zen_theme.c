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
#include "settings.h"
#include "ttf_font.h"
#include "ui_font.h"
#include "ui_kit.h"
#include "zbadges_100_pack.h"
#include "zpack_manager.h"

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM) && !defined(ZONHAND_HOST_TEST)
#include "esp_attr.h"
#endif
#ifndef EXT_RAM_BSS_ATTR
#define EXT_RAM_BSS_ATTR
#endif

static EXT_RAM_BSS_ATTR uint8_t s_ext_sprite_buf[ZPACK_RAW_2BPP_BYTES];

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
    ui_hairline(fb, y, x, width, UI_PRESS_RULE_LIGHT);
}

void ui_zen_draw_pebble_badge(uint8_t *fb, EpdRect rect, const char *label, bool active) {
    ui_press_draw_btn(fb, rect, label, UI_PRESS_ICON_NONE, active);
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
        epd_draw_vline(div_x, rect.y + 14, rect.height - 28, UI_PRESS_BORDER, fb);
    }
}

void ui_zen_draw_card(uint8_t *fb, EpdRect rect, int radius, bool selected) {
    if (!fb || rect.width <= 0 || rect.height <= 0) return;
    ui_press_draw_folio_card(fb, rect,
                             selected ? UI_PRESS_WASH : UI_PRESS_PAPER,
                             selected ? UI_PRESS_INK : UI_PRESS_BORDER);
    if (selected && !ui_theme_is_tactile()) {
        ui_draw_selected_round_rect(fb, rect, radius);
    }
}

/* =========================================================================
 * Geometric & Vector Primitives (16-Gray E-Ink)
 * ========================================================================= */

static inline void press_put_px(uint8_t *fb, int x, int y, int clip_top, int clip_bottom, uint8_t gray) {
    if (x < 0 || x >= UI_LOCK_WIDTH || y < clip_top || y >= clip_bottom) return;
    epd_draw_pixel(x, y, gray, fb);
}

static void press_draw_thick_line(uint8_t *fb, int x0, int y0, int x1, int y1,
                                  int thickness, int clip_top, int clip_bottom, uint8_t gray) {
    int dx = x1 - x0;
    int dy = y1 - y0;
    int steps = (abs(dx) > abs(dy)) ? abs(dx) : abs(dy);
    if (steps <= 0) {
        for (int oy = 0; oy < thickness; ++oy) press_put_px(fb, x0, y0 + oy, clip_top, clip_bottom, gray);
        return;
    }
    for (int s = 0; s <= steps; ++s) {
        int px = x0 + (dx * s) / steps;
        int py = y0 + (dy * s) / steps;
        for (int oy = -(thickness / 2); oy <= (thickness - 1) / 2; ++oy) {
            for (int ox = -(thickness / 2); ox <= (thickness - 1) / 2; ++ox) {
                press_put_px(fb, px + ox, py + oy, clip_top, clip_bottom, gray);
            }
        }
    }
}

void ui_press_fill_circle_clipped(uint8_t *fb, int cx, int cy, int r, int clip_top, uint8_t gray) {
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

void ui_press_draw_ring_clipped(uint8_t *fb, int cx, int cy, int r, int thickness, int clip_top, uint8_t gray) {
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

void ui_press_draw_arrow_right(uint8_t *fb, int x, int cy, int len, uint8_t gray) {
    if (!fb || len < 10) return;
    int x_end = x + len;
    ui_fill_rect_fast((EpdRect){ x, cy - 1, len, 2 }, gray, fb);
    press_draw_thick_line(fb, x_end - 8, cy - 7, x_end, cy, 2, 0, UI_LOCK_HEIGHT, gray);
    press_draw_thick_line(fb, x_end - 8, cy + 7, x_end, cy, 2, 0, UI_LOCK_HEIGHT, gray);
}

void ui_press_draw_search_icon(uint8_t *fb, int cx, int cy, int r, uint8_t gray) {
    if (!fb || r < 4) return;
    int gx = cx - 2;
    int gy = cy - 2;
    ui_press_draw_ring_clipped(fb, gx, gy, r, 2, 0, gray);
    int s0 = (r * 7) / 10;
    int s1 = s0 + (r >= 10 ? 7 : 5);
    press_draw_thick_line(fb, gx + s0, gy + s0, gx + s1, gy + s1, 3, 0, UI_LOCK_HEIGHT, gray);
}

void ui_press_draw_plus_icon(uint8_t *fb, int cx, int cy, int half, uint8_t gray) {
    if (!fb || half < 3) return;
    ui_fill_rect_fast((EpdRect){ cx - half, cy - 1, half * 2 + 1, 3 }, gray, fb);
    ui_fill_rect_fast((EpdRect){ cx - 1, cy - half, 3, half * 2 + 1 }, gray, fb);
}

uint32_t ui_press_hash_str(const char *s) {
    uint32_t h = 2166136261u;
    if (!s) return h;
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        h ^= *p;
        h *= 16777619u;
    }
    return h;
}

void ui_press_sanitize_cover_title(char *buf, size_t cap) {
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

static void press_fit_line_ellipsis(char *line, size_t cap, int px, int max_w) {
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

/* ---- Dual-Theme Primitives ("Mực Giấy" & "Phím Nổi") ---- */

bool ui_theme_is_tactile(void) {
    return app_settings_ui_theme() == APP_UI_THEME_TACTILE_DECK;
}

static int button_label_px(int h) {
    return h >= 64 ? UI_TYPE_BODY : h >= 52 ? UI_TYPE_CAPTION : UI_TYPE_MICRO;
}

static int draw_centered_icon_and_text(uint8_t *fb, EpdRect rect, const char *label, int icon_id, bool solid_dark) {
    int px = button_label_px(rect.height);
    uint8_t fg = solid_dark ? UI_PRESS_PAPER : UI_PRESS_INK;
    bool has_lbl = (label && label[0] != '\0');
    int span_w = 0;

    if (icon_id >= 0 && icon_id < UI_ICON_COUNT) {
        int isz = rect.height >= 52 ? UI_ICON_SZ_SM : 36;
        if (has_lbl) {
            int tw = ui_text_fixed_width_px(px, label);
            int max_tw = rect.width - isz - 14;
            if (max_tw < 20) max_tw = 20;
            while (tw > max_tw && px > 22) {
                --px;
                tw = ui_text_fixed_width_px(px, label);
            }
            int total_w = isz + 6 + tw;
            int sx = rect.x + (rect.width - total_w) / 2;
            ui_draw_icon(fb, sx + isz / 2, rect.y + rect.height / 2, isz, (ui_icon_t)icon_id, fg);
            ui_text_fixed_vc(fb, sx + isz + 6, rect.y + rect.height / 2, px, label, EPD_DRAW_ALIGN_LEFT, solid_dark);
            span_w = total_w;
        } else {
            ui_draw_icon(fb, rect.x + rect.width / 2, rect.y + rect.height / 2, isz, (ui_icon_t)icon_id, fg);
            span_w = isz;
        }
    } else if (has_lbl) {
        char buf[96];
        snprintf(buf, sizeof(buf), "%s", label);
        int max_w = rect.width - 12;
        while (buf[0] && ui_text_fixed_width_px(px, buf) > max_w) {
            if (px > 22) {
                --px;
            } else {
                size_t n = strlen(buf) - 1;
                while (n && ((unsigned char)buf[n] & 0xC0u) == 0x80u) --n;
                buf[n] = '\0';
            }
        }
        ui_text_fixed_vc(fb, rect.x + rect.width / 2, rect.y + rect.height / 2,
                         px, buf, EPD_DRAW_ALIGN_CENTER, solid_dark);
        span_w = ui_text_fixed_width_px(px, buf);
    }
    return span_w;
}

void ui_tactile_draw_shadow_box(uint8_t *fb, EpdRect rect, int radius, uint8_t fill_gray,
                                int shadow_dx, int shadow_dy, bool stippled_shadow) {
    if (!fb || rect.width <= 0 || rect.height <= 0) return;
    if (radius > rect.height / 2) radius = rect.height / 2;
    if (radius > rect.width / 2) radius = rect.width / 2;
    if (radius < 0) radius = 0;

    if (shadow_dx > 0 || shadow_dy > 0) {
        EpdRect sh = { rect.x + shadow_dx, rect.y + shadow_dy, rect.width, rect.height };
        if (stippled_shadow) {
            /* Checkerboard 2x2 stipple survives 1-bit monochrome cleanly without crushing to solid ink */
            int x0 = sh.x < 0 ? 0 : sh.x;
            int y0 = sh.y < 0 ? 0 : sh.y;
            int x1 = sh.x + sh.width;
            int y1 = sh.y + sh.height;
            if (x1 > UI_LOCK_WIDTH) x1 = UI_LOCK_WIDTH;
            if (y1 > UI_LOCK_HEIGHT) y1 = UI_LOCK_HEIGHT;
            for (int y = y0; y < y1; ++y) {
                for (int x = x0; x < x1; ++x) {
                    if (x >= rect.x && x < rect.x + rect.width &&
                        y >= rect.y && y < rect.y + rect.height) {
                        continue;
                    }
                    if (((x + y) & 1) == 0) {
                        epd_draw_pixel(x, y, UI_TACTILE_INK, fb);
                    }
                }
            }
        } else {
            ui_fill_round_rect(fb, sh, radius, UI_TACTILE_SHADOW);
        }
    }

    ui_fill_round_rect(fb, rect, radius, fill_gray);
    ui_draw_control_frame(fb, rect, radius, UI_TACTILE_INK);
}

void ui_tactile_draw_keycap_btn(uint8_t *fb, EpdRect rect, const char *label, int icon_id,
                                bool primary, bool pressed) {
    if (!fb || rect.width < 16 || rect.height < 16) return;
    EpdRect cap = rect;
    int dx = primary ? 3 : 2;
    int dy = primary ? 3 : 2;
    if (pressed) {
        cap.x += 2;
        cap.y += 2;
        dx = 0;
        dy = 0;
    }
    uint8_t bg = primary ? UI_TACTILE_INK : UI_TACTILE_PAPER;
    ui_tactile_draw_shadow_box(fb, cap, UI_TACTILE_RADIUS_MD, bg, dx, dy, false);
    draw_centered_icon_and_text(fb, cap, label, icon_id, primary);
    if (primary && !pressed && label && label[0] != '\0') {
        EpdRect shift = { cap.x + 1, cap.y, cap.width, cap.height };
        int px = button_label_px(cap.height);
        if (icon_id >= 0 && icon_id < UI_ICON_COUNT) {
            int isz = cap.height >= 52 ? UI_ICON_SZ_SM : 36;
            int tw = ui_text_fixed_width_px(px, label);
            int max_tw = cap.width - isz - 14;
            if (max_tw < 20) max_tw = 20;
            while (tw > max_tw && px > 22) {
                --px;
                tw = ui_text_fixed_width_px(px, label);
            }
            int total_w = isz + 6 + tw;
            int sx = shift.x + (shift.width - total_w) / 2;
            ui_text_fixed_vc(fb, sx + isz + 6, shift.y + shift.height / 2, px, label, EPD_DRAW_ALIGN_LEFT, true);
        } else {
            draw_centered_icon_and_text(fb, shift, label, UI_PRESS_ICON_NONE, true);
        }
    }
}

void ui_tactile_draw_diagonal_stripes(uint8_t *fb, EpdRect rect, int step, uint8_t gray) {
    if (!fb || rect.width <= 0 || rect.height <= 0) return;
    if (step < 4) step = 4;
    int x0 = rect.x < 0 ? 0 : rect.x;
    int y0 = rect.y < 0 ? 0 : rect.y;
    int x1 = rect.x + rect.width;
    int y1 = rect.y + rect.height;
    if (x1 > UI_LOCK_WIDTH) x1 = UI_LOCK_WIDTH;
    if (y1 > UI_LOCK_HEIGHT) y1 = UI_LOCK_HEIGHT;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            int m = (x + y) % step;
            if (m < 2) epd_draw_pixel(x, y, gray, fb);
        }
    }
}

void ui_tactile_draw_progress_gauge(uint8_t *fb, EpdRect track, unsigned pct) {
    if (!fb || track.width < 24 || track.height < 8) return;
    if (pct > 100u) pct = 100u;
    ui_fill_round_rect(fb, track, 3, UI_TACTILE_CANVAS);
    ui_draw_control_frame(fb, track, 3, UI_TACTILE_INK);

    int inner_w = track.width - 4;
    int fill_w = (int)((unsigned)inner_w * pct / 100u);
    if (fill_w > 0) {
        ui_fill_rect_fast((EpdRect){ track.x + 2, track.y + 2, fill_w, track.height - 4 }, UI_TACTILE_INK, fb);
    }

    int knob_w = 14;
    int knob_h = track.height + 6;
    int kx = track.x + 2 + fill_w - knob_w / 2;
    if (kx < track.x) kx = track.x;
    if (kx > track.x + track.width - knob_w) kx = track.x + track.width - knob_w;
    EpdRect knob = { kx, track.y - 3, knob_w, knob_h };
    ui_fill_round_rect(fb, knob, 3, UI_TACTILE_PAPER);
    ui_draw_control_frame(fb, knob, 3, UI_TACTILE_INK);
}

void ui_tactile_draw_section_header(uint8_t *fb, int x, int y, int width,
                                    const char *title, const char *right_badge) {
    if (!fb || width < 60) return;
    int tw = 0;
    if (title && title[0]) {
        ui_text_fixed_ink_vc(fb, x, y, UI_TYPE_MICRO, title, EPD_DRAW_ALIGN_LEFT, UI_TACTILE_INK);
        tw = ui_text_fixed_width_px(UI_TYPE_MICRO, title) + 16;
    }
    int bw = 0;
    if (right_badge && right_badge[0]) {
        ui_text_fixed_ink_vc(fb, x + width, y, 28, right_badge, EPD_DRAW_ALIGN_RIGHT, UI_TACTILE_INK);
        bw = ui_text_fixed_width_px(28, right_badge) + 14;
    }
    int rule_w = width - tw - bw;
    if (rule_w > 12) {
        ui_fill_rect_fast((EpdRect){ x + tw, y - 1, rule_w, 2 }, UI_TACTILE_INK, fb);
    }
}

void ui_tactile_draw_kbd_chip(uint8_t *fb, EpdRect rect, const char *text, bool inverted) {
    if (!fb || rect.width < 16 || rect.height < 16) return;
    ui_tactile_draw_shadow_box(fb, rect, UI_TACTILE_RADIUS_SM,
                               inverted ? UI_TACTILE_INK : UI_TACTILE_PAPER,
                               2, 2, false);
    if (text && text[0]) {
        int px = rect.height >= 34 ? 28 : 25;
        while (px > 18 && ui_text_fixed_width_px(px, text) > rect.width - 8) --px;
        ui_text_fixed_ink_vc(fb, rect.x + rect.width / 2, rect.y + rect.height / 2,
                             px, text, EPD_DRAW_ALIGN_CENTER,
                             inverted ? UI_TACTILE_PAPER : UI_TACTILE_INK);
    }
}

void ui_press_draw_double_rule(uint8_t *fb, int x, int y, int width) {
    if (!fb || width <= 0) return;
    if (ui_theme_is_tactile()) {
        ui_fill_rect_fast((EpdRect){ x, y, width, 2 }, UI_TACTILE_INK, fb);
        return;
    }
    ui_fill_rect_fast((EpdRect){ x, y, width, 2 }, UI_PRESS_INK, fb);
    ui_fill_rect_fast((EpdRect){ x, y + 5, width, 1 }, UI_PRESS_MUTED, fb);
}

void ui_press_draw_masthead(uint8_t *fb, const char *eyebrow, const char *title, const char *right_meta, int rule_y) {
    if (!fb) return;
    if (eyebrow && eyebrow[0]) {
        ui_text_fixed_ink_vc(fb, 36, 80, 28, eyebrow, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    }
    if (title && title[0]) {
        ui_text_fixed_vc(fb, 36, 122, UI_TYPE_TITLE, title, EPD_DRAW_ALIGN_LEFT, false);
    }
    if (right_meta && right_meta[0]) {
        ui_text_fixed_ink_vc(fb, UI_LOCK_WIDTH - 36, 124, UI_TYPE_MICRO, right_meta, EPD_DRAW_ALIGN_RIGHT, UI_PRESS_MUTED);
    }
    ui_press_draw_double_rule(fb, 36, rule_y, UI_LOCK_WIDTH - 72);
}

void ui_press_draw_folio_card(uint8_t *fb, EpdRect rect, uint8_t fill_gray, uint8_t border_gray) {
    if (!fb || rect.width <= 0 || rect.height <= 0) return;
    if (ui_theme_is_tactile()) {
        ui_tactile_draw_shadow_box(fb, rect, UI_TACTILE_RADIUS_LG, fill_gray, 3, 3, false);
        return;
    }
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

void ui_press_draw_action_btn(uint8_t *fb, EpdRect rect, const char *label, int icon_id, bool primary) {
    if (!fb || rect.width < 20 || rect.height < 20) return;
    if (ui_theme_is_tactile()) {
        ui_tactile_draw_keycap_btn(fb, rect, label, icon_id, primary, false);
        return;
    }
    /* Theme 0 ("Mực Giấy"): completely borderless, backgroundless virtual touch zone */
    int span_w = draw_centered_icon_and_text(fb, rect, label, icon_id, false);
    if (primary) {
        if (label && label[0] != '\0') {
            EpdRect bold_shift = { rect.x + 1, rect.y, rect.width, rect.height };
            if (icon_id >= 0 && icon_id < UI_ICON_COUNT) {
                int px = button_label_px(rect.height);
                int isz = rect.height >= 52 ? UI_ICON_SZ_SM : 36;
                int tw = ui_text_fixed_width_px(px, label);
                int max_tw = rect.width - isz - 14;
                if (max_tw < 20) max_tw = 20;
                while (tw > max_tw && px > 22) {
                    --px;
                    tw = ui_text_fixed_width_px(px, label);
                }
                int total_w = isz + 6 + tw;
                int sx = bold_shift.x + (bold_shift.width - total_w) / 2;
                ui_text_fixed_vc(fb, sx + isz + 6, bold_shift.y + bold_shift.height / 2, px, label, EPD_DRAW_ALIGN_LEFT, false);
            } else {
                draw_centered_icon_and_text(fb, bold_shift, label, UI_PRESS_ICON_NONE, false);
            }
        }
        int uw = span_w > 18 ? span_w : (rect.width / 2);
        if (uw > rect.width - 12) uw = rect.width - 12;
        if (uw > 8) {
            int ux = rect.x + (rect.width - uw) / 2;
            int uy = rect.y + rect.height - 6;
            ui_fill_rect_fast((EpdRect){ ux, uy, uw, 2 }, UI_PRESS_INK, fb);
        }
    }
}

void ui_press_draw_btn(uint8_t *fb, EpdRect rect, const char *label, int icon_id, bool solid_dark) {
    if (!fb || rect.width < 12 || rect.height < 12) return;
    if (ui_theme_is_tactile()) {
        ui_tactile_draw_keycap_btn(fb, rect, label, icon_id, solid_dark, false);
        return;
    }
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
    bool tactile = ui_theme_is_tactile();
    if (tactile) {
        ui_tactile_draw_shadow_box(fb, rect, UI_TACTILE_RADIUS_MD,
                                   solid_dark ? UI_TACTILE_INK : UI_TACTILE_PAPER,
                                   2, 2, false);
    }
    /* Theme 0 ("Mực Giấy") leaves border & fill completely absent inside invisible hitbox */
    int cx = rect.x + rect.width / 2;
    int cy = rect.y + rect.height / 2;
    int sz = (rect.width < rect.height ? rect.width : rect.height) / 2;
    uint8_t fg = (tactile && solid_dark) ? UI_TACTILE_PAPER : UI_PRESS_INK;
    if (icon_id == UI_PRESS_ICON_PLUS) {
        ui_press_draw_plus_icon(fb, cx, cy, sz / 2 + 4, fg);
    } else if (icon_id == UI_PRESS_ICON_SEARCH) {
        ui_press_draw_search_icon(fb, cx, cy, sz / 2 + 1, fg);
    } else if (icon_id >= 0 && icon_id < UI_ICON_COUNT) {
        int isz = (sz * 3) / 2;
        if (isz < 34) isz = 34;
        if (isz > 48) isz = 48;
        ui_draw_icon(fb, cx, cy, isz, (ui_icon_t)icon_id, fg);
    }
    if (!tactile && solid_dark) {
        int uw = rect.width > 24 ? 22 : rect.width - 6;
        ui_fill_rect_fast((EpdRect){ cx - uw / 2, rect.y + rect.height - 5, uw, 2 }, UI_PRESS_INK, fb);
    }
}

void ui_press_draw_tab_strip(uint8_t *fb, EpdRect bar, const char *const labels[], int count, int active_idx) {
    if (!fb || !labels || count <= 0 || bar.width < 60) return;
    bool tactile = ui_theme_is_tactile();
    if (tactile) {
        ui_tactile_draw_shadow_box(fb, bar, UI_TACTILE_RADIUS_MD, UI_TACTILE_PAPER, 3, 3, false);
    } else {
        ui_fill_round_rect(fb, bar, UI_PRESS_RADIUS_MD, UI_PRESS_PAPER);
        ui_draw_round_rect(fb, bar, UI_PRESS_RADIUS_MD, UI_PRESS_BORDER);
    }

    int pad = tactile ? 3 : 4;
    int seg_w = (bar.width - pad * 2) / count;
    int px = bar.height >= 50 ? UI_TYPE_CAPTION : UI_TYPE_MICRO;
    for (int i = 0; i < count; ++i) {
        EpdRect seg = {
            .x = bar.x + pad + i * seg_w,
            .y = bar.y + pad,
            .width = (i == count - 1) ? (bar.x + bar.width - pad - (bar.x + pad + i * seg_w)) : seg_w,
            .height = bar.height - pad * 2,
        };
        if (i > 0 && (tactile || (i != active_idx && (i - 1) != active_idx))) {
            ui_fill_rect_fast((EpdRect){ seg.x, bar.y + (tactile ? 2 : 8), tactile ? 2 : 1, bar.height - (tactile ? 4 : 16) },
                              tactile ? UI_TACTILE_INK : UI_PRESS_RULE_LIGHT, fb);
        }
        bool active = (i == active_idx);
        if (active) {
            if (tactile) {
                ui_fill_rect_fast(seg, UI_TACTILE_INK, fb);
            } else {
                ui_fill_round_rect(fb, seg, UI_PRESS_RADIUS_SM, UI_PRESS_CHARCOAL);
            }
        }
        char buf[64];
        snprintf(buf, sizeof(buf), "%s", labels[i] ? labels[i] : "");
        int cur_px = px;
        while (buf[0] && ui_text_fixed_width_px(cur_px, buf) > seg.width - 10) {
            if (cur_px > 22) --cur_px;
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
    bool tactile = ui_theme_is_tactile();
    if (tactile) {
        ui_tactile_draw_shadow_box(fb, rect, UI_TACTILE_RADIUS_MD, UI_TACTILE_PAPER, 2, 2, false);
    } else {
        ui_fill_round_rect(fb, rect, UI_PRESS_RADIUS_MD, UI_PRESS_WASH);
        ui_draw_round_rect(fb, rect, UI_PRESS_RADIUS_MD, UI_PRESS_BORDER);
    }
    ui_press_draw_search_icon(fb, rect.x + 28, rect.y + rect.height / 2, 12,
                              is_placeholder ? UI_PRESS_MUTED : UI_PRESS_INK);
    if (text && text[0]) {
        char buf[128];
        snprintf(buf, sizeof(buf), "%s", text);
        int px = rect.height >= 44 ? UI_TYPE_CAPTION : UI_TYPE_MICRO;
        int max_w = rect.width - (tactile ? 132 : 70);
        while (buf[0] && ui_text_fixed_width_px(px, buf) > max_w) {
            size_t n = strlen(buf) - 1;
            while (n && ((unsigned char)buf[n] & 0xC0u) == 0x80u) --n;
            buf[n] = '\0';
        }
        ui_text_fixed_ink_vc(fb, rect.x + 54, rect.y + rect.height / 2, px, buf,
                             EPD_DRAW_ALIGN_LEFT,
                             is_placeholder ? UI_PRESS_MUTED : UI_PRESS_INK);
    }
    if (tactile && rect.width >= 200) {
        ui_tactile_draw_kbd_chip(fb, (EpdRect){ rect.x + rect.width - 70, rect.y + (rect.height - 32) / 2, 58, 32 },
                                 "TÌM", false);
    }
}

void ui_press_draw_quote_glyph(uint8_t *fb, int x, int y, uint8_t gray) {
    if (!fb) return;
    /* Editorial opening quotation mark “ : curved stem top-right down into heavy lower ink drop */
    for (int i = 0; i < 2; ++i) {
        int qx = x + i * 9;
        ui_fill_rect_fast((EpdRect){ qx, y + 6, 6, 7 }, gray, fb);
        press_draw_thick_line(fb, qx + 1, y + 7, qx + 5, y, 2, 0, UI_LOCK_HEIGHT, gray);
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
    uint32_t variant = (seed ? seed : ui_press_hash_str(title)) % 3u;
    bool dark_cover = (variant == 1u);
    uint8_t bg = dark_cover ? UI_PRESS_CHARCOAL : (variant == 2u ? UI_PRESS_WASH : UI_PRESS_PAPER);

    ui_fill_round_rect(fb, box, UI_PRESS_RADIUS_SM, bg);

    int cx = box.x + box.width / 2;
    int text_w = box.width - 20;
    if (text_w < 24) text_w = box.width - 8;
    int title_px = box.width >= 150 ? 32 : box.width >= 100 ? 27 : 23;
    char tbuf[80];
    snprintf(tbuf, sizeof(tbuf), "%s", (title && title[0]) ? title : "Sách");
    char *dot = strrchr(tbuf, '.');
    if (dot && dot != tbuf && (!strcmp(dot, ".epub") || !strcmp(dot, ".txt") || !strcmp(dot, ".cbz"))) *dot = '\0';
    ui_press_sanitize_cover_title(tbuf, sizeof(tbuf));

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

    bool has_meta = (meta && meta[0] && box.width >= 136 && box.height >= 168);
    bool two_lines = (line2[0] != '\0');
    if (!two_lines && (line1_truncated || p[l1])) {
        press_fit_line_ellipsis(line1, sizeof(line1), title_px, text_w);
    } else if (two_lines && line2_clipped) {
        press_fit_line_ellipsis(line2, sizeof(line2), title_px, text_w);
    }

    int line_step = title_px + 6;
    int mid_y = box.y + box.height / 2 - (has_meta ? 12 : 0);
    if (two_lines) {
        ui_text_fixed_vc(fb, cx, mid_y - line_step / 2, title_px, line1, EPD_DRAW_ALIGN_CENTER, dark_cover);
        ui_text_fixed_vc(fb, cx, mid_y + line_step / 2, title_px, line2, EPD_DRAW_ALIGN_CENTER, dark_cover);
    } else if (line1[0]) {
        ui_text_fixed_vc(fb, cx, mid_y, title_px, line1, EPD_DRAW_ALIGN_CENTER, dark_cover);
    }

    if (has_meta) {
        char mbuf[36];
        snprintf(mbuf, sizeof(mbuf), "%s", meta);
        ui_press_sanitize_cover_title(mbuf, sizeof(mbuf));
        while (mbuf[0] && ui_text_fixed_width_px(24, mbuf) > text_w) {
            size_t n = strlen(mbuf) - 1;
            while (n && ((unsigned char)mbuf[n] & 0xC0u) == 0x80u) --n;
            mbuf[n] = '\0';
        }
        int meta_y = mid_y + (two_lines ? line_step + 18 : 30);
        if (dark_cover) {
            ui_text_fixed_vc(fb, cx, meta_y, 24, mbuf, EPD_DRAW_ALIGN_CENTER, true);
        } else {
            ui_text_fixed_ink_vc(fb, cx, meta_y, 24, mbuf, EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
        }
    }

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
        press_put_px(fb, px, py, 0, UI_LOCK_HEIGHT, gray);
    }
}

void ui_press_draw_raw2bpp_64(uint8_t *fb, int cx, int cy, int draw_size,
                              const uint8_t *raw_1024, bool is_unique,
                              bool locked, bool inverted) {
    if (!fb || !raw_1024 || draw_size < 12) return;

    /* Unique #20 sprites bake in an obsidian dark tile; avoid double-inverting back to white. */
    bool eff_inv = inverted && !is_unique;
    bool opaque_white = (!locked && is_unique);

    static const uint8_t lut_norm[4]   = { 0x00u, 0x55u, 0xAAu, 0xFFu };
    static const uint8_t lut_inv[4]    = { 0xFFu, 0xAAu, 0x55u, 0x00u };
    static const uint8_t lut_locked[4] = { 0x88u, 0xA8u, 0xC8u, 0xFFu };
    const uint8_t *lut = locked ? lut_locked : (eff_inv ? lut_inv : lut_norm);

    int x0 = cx - draw_size / 2;
    int y0 = cy - draw_size / 2;

    for (int dy = 0; dy < draw_size; ++dy) {
        int sy = (dy * (int)ZBADGE_DIM) / draw_size;
        int row_off = sy * (int)ZBADGE_DIM;
        for (int dx = 0; dx < draw_size; ++dx) {
            int sx = (dx * (int)ZBADGE_DIM) / draw_size;
            uint8_t byte = raw_1024[(row_off + sx) >> 2];
            uint8_t q = (uint8_t)((byte >> (6 - 2 * (sx & 3))) & 3u);
            if (!opaque_white && q == 3u) continue;
            press_put_px(fb, x0 + dx, y0 + dy, 0, UI_LOCK_HEIGHT, lut[q]);
        }
    }

    if (is_unique && !locked && inverted) {
        ui_draw_round_rect(fb, (EpdRect){ x0 - 1, y0 - 1, draw_size + 2, draw_size + 2 }, 3, UI_PRESS_PAPER);
    }
}

void ui_press_draw_badge_100(uint8_t *fb, int cx, int cy, int draw_size,
                             uint8_t badge_id, bool locked, bool inverted) {
    if (!fb || draw_size < 12) return;
    if (badge_id >= ZBADGE_COUNT) {
        press_draw_dashed_circle(fb, cx, cy, draw_size / 2, UI_PRESS_MUTED);
        ui_text_fixed_ink_vc(fb, cx, cy, draw_size >= 40 ? 20 : 14, "?", EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
        return;
    }

    const zbadge_meta_t *meta = &zbadges_100_meta[badge_id];
    uint8_t raw[ZBADGE_RAW_BYTES];
    memset(raw, 0xFF, sizeof(raw));

    const uint8_t *src = &zbadges_100_rle_blob[meta->offset];
    uint16_t in_i = 0u;
    uint16_t out_i = 0u;
    while (in_i < meta->len && out_i < ZBADGE_RAW_BYTES) {
        uint8_t ctrl = src[in_i++];
        if (ctrl & 0x80u) {
            uint16_t run = (uint16_t)(ctrl & 0x7Fu) + 3u;
            if (in_i >= meta->len) break;
            uint8_t v = src[in_i++];
            for (uint16_t k = 0u; k < run && out_i < ZBADGE_RAW_BYTES; ++k) {
                raw[out_i++] = v;
            }
        } else {
            uint16_t lit = (uint16_t)ctrl + 1u;
            for (uint16_t k = 0u; k < lit && in_i < meta->len && out_i < ZBADGE_RAW_BYTES; ++k) {
                raw[out_i++] = src[in_i++];
            }
        }
    }

    ui_press_draw_raw2bpp_64(fb, cx, cy, draw_size, raw,
                             meta->rarity == ZBADGE_RARITY_UNIQUE, locked, inverted);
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

    if (seal_id < ZBADGE_COUNT) {
        uint8_t ink = inverted ? UI_PRESS_PAPER : UI_PRESS_INK;
        uint8_t mid = inverted ? UI_PRESS_RULE_LIGHT : UI_PRESS_BORDER;
        uint8_t bg  = inverted ? UI_PRESS_INK : UI_PRESS_PAPER;
        ui_press_fill_circle_clipped(fb, cx, cy, r, 0, bg);
        ui_press_draw_ring_clipped(fb, cx, cy, r, 2, 0, ink);
        ui_press_draw_ring_clipped(fb, cx, cy, r - 3, 1, 0, mid);
        int sz = (r * 130) / 100;
        if (sz < 16) sz = 16;
        ui_press_draw_badge_100(fb, cx, cy, sz, seal_id, false, inverted);
        return;
    }

    uint8_t ink = inverted ? UI_PRESS_PAPER : UI_PRESS_INK;
    uint8_t mid = inverted ? UI_PRESS_RULE_LIGHT : UI_PRESS_BORDER;
    uint8_t bg  = inverted ? UI_PRESS_INK : UI_PRESS_PAPER;

    ui_press_fill_circle_clipped(fb, cx, cy, r, 0, bg);
    ui_press_draw_ring_clipped(fb, cx, cy, r, 2, 0, ink);
    ui_press_draw_ring_clipped(fb, cx, cy, r - 4, 1, 0, mid);

    int s = (r * 58) / 100;
    if (s < 5) s = 5;

    switch (seal_id % 12u) {
        case 0: /* Mầm Giấy Non: arched sprout stem + twin leaves */
            press_draw_thick_line(fb, cx, cy + s, cx, cy - s / 4, 2, 0, UI_LOCK_HEIGHT, ink);
            press_draw_thick_line(fb, cx, cy, cx - (s * 4) / 5, cy - (s * 2) / 3, 3, 0, UI_LOCK_HEIGHT, ink);
            press_draw_thick_line(fb, cx, cy - s / 4, cx + (s * 4) / 5, cy - (s * 3) / 4, 3, 0, UI_LOCK_HEIGHT, ink);
            break;
        case 1: /* Chiếc Bút Mực: angled fountain nib diamond + ink slit */
            press_draw_thick_line(fb, cx, cy - s, cx - s / 2, cy + s / 3, 2, 0, UI_LOCK_HEIGHT, ink);
            press_draw_thick_line(fb, cx, cy - s, cx + s / 2, cy + s / 3, 2, 0, UI_LOCK_HEIGHT, ink);
            press_draw_thick_line(fb, cx - s / 2, cy + s / 3, cx - s / 3, cy + s, 2, 0, UI_LOCK_HEIGHT, ink);
            press_draw_thick_line(fb, cx + s / 2, cy + s / 3, cx + s / 3, cy + s, 2, 0, UI_LOCK_HEIGHT, ink);
            ui_fill_rect_fast((EpdRect){ cx - s / 3, cy + s - 1, (s * 2) / 3 + 1, 2 }, ink, fb);
            press_draw_thick_line(fb, cx, cy - s / 2, cx, cy + s / 3, 1, 0, UI_LOCK_HEIGHT, mid);
            break;
        case 2: /* Tách Trà Ấm: classic cup + saucer + rising steam lines */
            ui_fill_rect_fast((EpdRect){ cx - s / 2, cy, s, (s * 3) / 5 }, ink, fb);
            ui_fill_rect_fast((EpdRect){ cx - (s * 3) / 4, cy + (s * 2) / 3, (s * 3) / 2, 2 }, ink, fb);
            ui_press_draw_ring_clipped(fb, cx + s / 2 + 2, cy + s / 4, s / 4, 2, 0, ink);
            press_draw_thick_line(fb, cx - s / 4, cy - s / 5, cx - s / 6, cy - (s * 3) / 4, 1, 0, UI_LOCK_HEIGHT, mid);
            press_draw_thick_line(fb, cx + s / 5, cy - s / 5, cx + s / 4, cy - (s * 3) / 4, 1, 0, UI_LOCK_HEIGHT, mid);
            break;
        case 3: /* Kính Lúp Cổ: crisp lens circle + 45deg brass handle */
            ui_press_draw_ring_clipped(fb, cx - s / 5, cy - s / 5, (s * 3) / 5, 2, 0, ink);
            press_draw_thick_line(fb, cx + s / 5, cy + s / 5, cx + (s * 4) / 5, cy + (s * 4) / 5, 3, 0, UI_LOCK_HEIGHT, ink);
            break;
        case 4: /* Cú Đêm Cổ Điển: perched owl silhouette + wide eyes + beak */
            ui_press_fill_circle_clipped(fb, cx, cy + s / 4, (s * 3) / 5, 0, ink);
            ui_press_fill_circle_clipped(fb, cx, cy - s / 4, s / 2, 0, ink);
            ui_press_fill_circle_clipped(fb, cx - s / 4, cy - s / 4, s / 5, 0, bg);
            ui_press_fill_circle_clipped(fb, cx + s / 4, cy - s / 4, s / 5, 0, bg);
            press_draw_thick_line(fb, cx - s / 2, cy - (s * 2) / 3, cx - s / 5, cy - s / 3, 2, 0, UI_LOCK_HEIGHT, ink);
            press_draw_thick_line(fb, cx + s / 2, cy - (s * 2) / 3, cx + s / 5, cy - s / 3, 2, 0, UI_LOCK_HEIGHT, ink);
            break;
        case 5: /* Hạc Giấy Thiền: origami geometric crane wings & crest */
            press_draw_thick_line(fb, cx - s, cy + s / 4, cx, cy - (s * 3) / 4, 2, 0, UI_LOCK_HEIGHT, ink);
            press_draw_thick_line(fb, cx, cy - (s * 3) / 4, cx + s, cy + s / 4, 2, 0, UI_LOCK_HEIGHT, ink);
            press_draw_thick_line(fb, cx - s, cy + s / 4, cx + (s * 2) / 3, cy + s / 3, 2, 0, UI_LOCK_HEIGHT, ink);
            press_draw_thick_line(fb, cx - s / 3, cy + s / 3, cx + s / 3, cy + (s * 3) / 4, 2, 0, UI_LOCK_HEIGHT, ink);
            press_draw_thick_line(fb, cx + s / 3, cy + (s * 3) / 4, cx + s, cy - s / 2, 2, 0, UI_LOCK_HEIGHT, ink);
            break;
        case 6: /* La Bàn Gió Bắc: 8-point compass rose star */
            press_draw_thick_line(fb, cx, cy - s, cx, cy + s, 2, 0, UI_LOCK_HEIGHT, ink);
            press_draw_thick_line(fb, cx - s, cy, cx + s, cy, 2, 0, UI_LOCK_HEIGHT, ink);
            press_draw_thick_line(fb, cx - (s * 2) / 3, cy - (s * 2) / 3, cx + (s * 2) / 3, cy + (s * 2) / 3, 1, 0, UI_LOCK_HEIGHT, mid);
            press_draw_thick_line(fb, cx - (s * 2) / 3, cy + (s * 2) / 3, cx + (s * 2) / 3, cy - (s * 2) / 3, 1, 0, UI_LOCK_HEIGHT, mid);
            ui_press_fill_circle_clipped(fb, cx, cy, s / 4, 0, ink);
            break;
        case 7: /* Hải Đăng Sương: lighthouse tower + sweeping twin light beams */
            ui_fill_rect_fast((EpdRect){ cx - s / 5, cy - s / 2, (s * 2) / 5 + 1, (s * 5) / 4 }, ink, fb);
            ui_fill_rect_fast((EpdRect){ cx - s / 3, cy + (s * 3) / 5, (s * 2) / 3 + 1, s / 4 }, ink, fb);
            press_draw_thick_line(fb, cx - s / 6, cy - s / 2, cx - s, cy - (s * 4) / 5, 2, 0, UI_LOCK_HEIGHT, ink);
            press_draw_thick_line(fb, cx - s / 6, cy - s / 2, cx - s, cy - s / 5, 1, 0, UI_LOCK_HEIGHT, mid);
            press_draw_thick_line(fb, cx + s / 6, cy - s / 2, cx + s, cy - (s * 4) / 5, 2, 0, UI_LOCK_HEIGHT, ink);
            press_draw_thick_line(fb, cx + s / 6, cy - s / 2, cx + s, cy - s / 5, 1, 0, UI_LOCK_HEIGHT, mid);
            break;
        case 8: /* Bướm Đêm Tàng Thư: symmetric twin upper & lower wings */
            ui_fill_rect_fast((EpdRect){ cx - 1, cy - (s * 3) / 5, 3, (s * 6) / 5 }, ink, fb);
            ui_press_fill_circle_clipped(fb, cx - s / 2, cy - s / 4, s / 2, 0, ink);
            ui_press_fill_circle_clipped(fb, cx + s / 2, cy - s / 4, s / 2, 0, ink);
            ui_press_fill_circle_clipped(fb, cx - s / 3, cy + (s * 2) / 5, s / 3, 0, mid);
            ui_press_fill_circle_clipped(fb, cx + s / 3, cy + (s * 2) / 5, s / 3, 0, mid);
            ui_press_fill_circle_clipped(fb, cx - s / 2, cy - s / 4, s / 6, 0, bg);
            ui_press_fill_circle_clipped(fb, cx + s / 2, cy - s / 4, s / 6, 0, bg);
            break;
        case 9: /* Nhật Thực Kim Ấn (SSR): black eclipse disc + corona ring + 16 radial rays */
            for (int k = 0; k < 16; ++k) {
                float a = (6.2831853f * (float)k) / 16.0f;
                int x0 = cx + (int)lroundf(cosf(a) * (float)(s / 2));
                int y0 = cy + (int)lroundf(sinf(a) * (float)(s / 2));
                int x1 = cx + (int)lroundf(cosf(a) * (float)s);
                int y1 = cy + (int)lroundf(sinf(a) * (float)s);
                press_draw_thick_line(fb, x0, y0, x1, y1, (k % 2 == 0) ? 2 : 1, 0, UI_LOCK_HEIGHT, ink);
            }
            ui_press_fill_circle_clipped(fb, cx, cy, (s * 3) / 5, 0, bg);
            ui_press_fill_circle_clipped(fb, cx, cy, s / 2, 0, ink);
            ui_press_fill_circle_clipped(fb, cx - s / 5, cy - s / 6, s / 3, 0, bg);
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
            ui_press_fill_circle_clipped(fb, cx, cy, s / 3, 0, ink);
            break;
    }
}

void ui_press_draw_medal_badge(uint8_t *fb, int cx, int cy, int r, uint8_t medal_id, uint8_t tier) {
    if (!fb || r < 14) return;
    static const char *const romans[7] = { "0", "I", "II", "III", "IV", "V", "VI" };
    if (tier == 0u) {
        press_draw_dashed_circle(fb, cx, cy, r, UI_PRESS_MUTED);
        press_draw_dashed_circle(fb, cx, cy, r - 4, UI_PRESS_RULE_LIGHT);
        ui_text_fixed_ink_vc(fb, cx, cy, r >= 24 ? 18 : 14, "—", EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
        (void)medal_id;
        return;
    }
    if (tier > 6u) tier = 6u;

    /* Two short ceremonial ribbon tails beneath medallion */
    int rib_y = cy + r - 3;
    ui_fill_rect_fast((EpdRect){ cx - 9, rib_y, 7, 13 }, UI_PRESS_BORDER, fb);
    ui_fill_rect_fast((EpdRect){ cx + 2, rib_y, 7, 13 }, UI_PRESS_BORDER, fb);

    if (tier == 6u) {
        /* Kỳ Tích: obsidian dark seal + radial sunburst ticks + white double ring */
        for (int k = 0; k < 12; ++k) {
            float a = (6.2831853f * (float)k) / 12.0f;
            int x0 = cx + (int)lroundf(cosf(a) * (float)(r - 1));
            int y0 = cy + (int)lroundf(sinf(a) * (float)(r - 1));
            int x1 = cx + (int)lroundf(cosf(a) * (float)(r + 4));
            int y1 = cy + (int)lroundf(sinf(a) * (float)(r + 4));
            press_draw_thick_line(fb, x0, y0, x1, y1, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        }
        ui_press_fill_circle_clipped(fb, cx, cy, r, 0, UI_PRESS_INK);
        ui_press_draw_ring_clipped(fb, cx, cy, r - 4, 2, 0, UI_PRESS_PAPER);
        ui_text_fixed_vc(fb, cx, cy, r >= 24 ? 19 : 14, romans[6], EPD_DRAW_ALIGN_CENTER, true);
    } else if (tier == 5u) {
        /* Bạch Kim: solid dark obsidian seal with white ring */
        ui_press_fill_circle_clipped(fb, cx, cy, r, 0, UI_PRESS_INK);
        ui_press_draw_ring_clipped(fb, cx, cy, r - 4, 2, 0, UI_PRESS_PAPER);
        ui_text_fixed_vc(fb, cx, cy, r >= 24 ? 20 : 15, romans[5], EPD_DRAW_ALIGN_CENTER, true);
    } else if (tier == 4u) {
        /* Vàng: radial sunburst ticks + double ink border */
        for (int k = 0; k < 12; ++k) {
            float a = (6.2831853f * (float)k) / 12.0f;
            int x0 = cx + (int)lroundf(cosf(a) * (float)(r - 1));
            int y0 = cy + (int)lroundf(sinf(a) * (float)(r - 1));
            int x1 = cx + (int)lroundf(cosf(a) * (float)(r + 4));
            int y1 = cy + (int)lroundf(sinf(a) * (float)(r + 4));
            press_draw_thick_line(fb, x0, y0, x1, y1, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        }
        ui_press_fill_circle_clipped(fb, cx, cy, r, 0, UI_PRESS_WASH);
        ui_press_draw_ring_clipped(fb, cx, cy, r, 2, 0, UI_PRESS_INK);
        ui_press_draw_ring_clipped(fb, cx, cy, r - 5, 1, 0, UI_PRESS_CHARCOAL);
        ui_text_fixed_ink_vc(fb, cx, cy, r >= 24 ? 19 : 14, romans[4], EPD_DRAW_ALIGN_CENTER, UI_PRESS_INK);
    } else if (tier == 3u) {
        /* Bạc: crisp double ring border */
        ui_press_fill_circle_clipped(fb, cx, cy, r, 0, UI_PRESS_PAPER);
        ui_press_draw_ring_clipped(fb, cx, cy, r, 2, 0, UI_PRESS_INK);
        ui_press_draw_ring_clipped(fb, cx, cy, r - 4, 1, 0, UI_PRESS_BORDER);
        ui_text_fixed_ink_vc(fb, cx, cy, r >= 24 ? 19 : 14, romans[3], EPD_DRAW_ALIGN_CENTER, UI_PRESS_INK);
    } else if (tier == 2u) {
        /* Đồng: classic single press ring */
        ui_press_fill_circle_clipped(fb, cx, cy, r, 0, UI_PRESS_PAPER);
        ui_press_draw_ring_clipped(fb, cx, cy, r, 2, 0, UI_PRESS_CHARCOAL);
        ui_text_fixed_ink_vc(fb, cx, cy, r >= 24 ? 20 : 15, romans[2], EPD_DRAW_ALIGN_CENTER, UI_PRESS_CHARCOAL);
    } else {
        /* Sơ Ấn: light inner hairline ring */
        ui_press_fill_circle_clipped(fb, cx, cy, r, 0, UI_PRESS_PAPER);
        ui_press_draw_ring_clipped(fb, cx, cy, r, 1, 0, UI_PRESS_MUTED);
        ui_press_draw_ring_clipped(fb, cx, cy, r - 4, 1, 0, UI_PRESS_RULE_LIGHT);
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
        ui_text_fixed_ink_vc(fb, 36, 76, 24, kicker_left, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    }
    if (kicker_right && kicker_right[0]) {
        ui_text_fixed_ink_vc(fb, 648, 76, 24, kicker_right, EPD_DRAW_ALIGN_RIGHT, UI_PRESS_CHARCOAL);
    }
    ui_fill_rect_fast((EpdRect){ 36, 92, 612, 1 }, UI_PRESS_BORDER, fb);

    /* 2. Left magazine ear block */
    if (ear_top && ear_top[0]) {
        ui_text_fixed_ink_vc(fb, 36, 110, 24, ear_top, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    }
    ui_fill_rect_fast((EpdRect){ 36, 122, 72, 1 }, UI_PRESS_RULE_LIGHT, fb);
    if (ear_bot && ear_bot[0]) {
        ui_text_fixed_ink_vc(fb, 36, 134, 24, ear_bot, EPD_DRAW_ALIGN_LEFT, UI_PRESS_CHARCOAL);
    }

    /* 3. Center broadsheet headline (faux bold double strike for high-impact magazine masthead) */
    if (headline && headline[0]) {
        int hpx = UI_TYPE_TITLE;
        while (hpx > 36 && ui_text_fixed_width_px(hpx, headline) > 400) --hpx;
        ui_text_fixed_vc(fb, 342, 120, hpx, headline, EPD_DRAW_ALIGN_CENTER, false);
        ui_text_fixed_vc(fb, 343, 120, hpx, headline, EPD_DRAW_ALIGN_CENTER, false);
    }

    /* 4. Right magazine ear: equipped Ex-Libris seal or bespoke "Z" colophon stamp */
    if (equipped_seal_id < ZBADGE_COUNT) {
        ui_press_draw_ex_libris_seal(fb, 622, 120, 24, equipped_seal_id, false, false);
    } else {
        EpdRect badge = { 598, 96, 50, 48 };
        ui_fill_round_rect(fb, badge, 4, UI_PRESS_INK);
        ui_draw_round_rect(fb, (EpdRect){ badge.x + 3, badge.y + 3, badge.width - 6, badge.height - 6 },
                           2, UI_PRESS_PAPER);
        ui_text_fixed_vc(fb, badge.x + badge.width / 2, badge.y + badge.height / 2,
                         32, "Z", EPD_DRAW_ALIGN_CENTER, true);
    }

    ui_press_draw_double_rule(fb, 36, 146, 612);
}

void ui_press_draw_hero_collector_frame(uint8_t *fb, EpdRect cov_box, uint8_t frame_style, uint8_t equipped_seal_id) {
    if (!fb || cov_box.width <= 0 || cov_box.height <= 0 || frame_style == 0u) return;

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
        bool ext_uniq = false;
        if (zpack_has_equipped_item(NULL, 0u, NULL, 0u) &&
            zpack_get_equipped_sprite(s_ext_sprite_buf, &ext_uniq)) {
            int cx = cov_box.x + cov_box.width - 6;
            int cy = cov_box.y + cov_box.height - 6;
            ui_press_fill_circle_clipped(fb, cx, cy, 15, 0, UI_PRESS_PAPER);
            ui_press_draw_ring_clipped(fb, cx, cy, 15, 2, 0, UI_PRESS_INK);
            ui_press_draw_raw2bpp_64(fb, cx, cy, 20, s_ext_sprite_buf, ext_uniq, false, false);
        } else if (equipped_seal_id < ZBADGE_COUNT) {
            ui_press_draw_ex_libris_seal(fb, cov_box.x + cov_box.width - 6,
                                         cov_box.y + cov_box.height - 6, 15, equipped_seal_id, false, false);
        }
    }
}

static void press_draw_sharp_rect(uint8_t *fb, EpdRect r, uint8_t gray) {
    if (!fb || r.width <= 0 || r.height <= 0) return;
    ui_fill_rect_fast((EpdRect){ r.x, r.y, r.width, 1 }, gray, fb);
    ui_fill_rect_fast((EpdRect){ r.x, r.y + r.height - 1, r.width, 1 }, gray, fb);
    ui_fill_rect_fast((EpdRect){ r.x, r.y, 1, r.height }, gray, fb);
    ui_fill_rect_fast((EpdRect){ r.x + r.width - 1, r.y, 1, r.height }, gray, fb);
}

static void press_fill_triangle_horiz_v(uint8_t *fb, int lx, int rx, int top_y, int apex_x, int apex_y, uint8_t gray) {
    if (!fb || rx <= lx || apex_y == top_y) return;
    int y_min = top_y < apex_y ? top_y : apex_y;
    int y_max = top_y > apex_y ? top_y : apex_y;
    int dy_total = apex_y - top_y;
    for (int y = y_min; y <= y_max; ++y) {
        if (y < 0 || y >= UI_LOCK_HEIGHT) continue;
        int num = y - top_y;
        int x_left = lx + ((apex_x - lx) * num) / dy_total;
        int x_right = rx + ((apex_x - rx) * num) / dy_total;
        if (x_left > x_right) { int t = x_left; x_left = x_right; x_right = t; }
        if (x_left < 0) x_left = 0;
        if (x_right >= UI_LOCK_WIDTH) x_right = UI_LOCK_WIDTH - 1;
        if (x_right >= x_left) {
            ui_fill_rect_fast((EpdRect){ x_left, y, x_right - x_left + 1, 1 }, gray, fb);
        }
    }
}

static void press_draw_wax_crest(uint8_t *fb, int cx, int cy, int r_seal, bool broken) {
    /* Poured scalloped wax puddle shadow */
    for (int i = 0; i < 12; ++i) {
        double ang = (double)i * (6.2831853 / 12.0);
        int lx = cx + 2 + (int)lround(cos(ang) * (double)(r_seal - 3));
        int ly = cy + 3 + (int)lround(sin(ang) * (double)(r_seal - 3));
        ui_press_fill_circle_clipped(fb, lx, ly, r_seal / 4 + 2, 0, UI_PRESS_BORDER);
    }
    ui_press_fill_circle_clipped(fb, cx + 2, cy + 3, r_seal, 0, UI_PRESS_BORDER);

    /* Organic scalloped dark sealing wax puddle */
    for (int i = 0; i < 12; ++i) {
        double ang = (double)i * (6.2831853 / 12.0);
        int lx = cx + (int)lround(cos(ang) * (double)(r_seal - 4));
        int ly = cy + (int)lround(sin(ang) * (double)(r_seal - 4));
        ui_press_fill_circle_clipped(fb, lx, ly, r_seal / 4 + 2, 0, 0x10);
    }
    ui_press_fill_circle_clipped(fb, cx, cy, r_seal, 0, 0x10);

    /* Raised embossed inner rim + stamp basin */
    int r_rim = (r_seal * 76) / 100;
    int r_in  = (r_seal * 66) / 100;
    if (r_rim >= 6) {
        ui_press_draw_ring_clipped(fb, cx, cy, r_rim, 2, 0, 0x88);
        ui_press_fill_circle_clipped(fb, cx, cy, r_in, 0, 0x08);
        ui_press_draw_ring_clipped(fb, cx, cy, r_in - 2, 1, 0, 0xC8);
    }

    if (broken) {
        press_draw_thick_line(fb, cx - r_in, cy - r_in / 2, cx + r_in, cy + r_in / 2,
                              2, 0, UI_LOCK_HEIGHT, UI_PRESS_PAPER);
        return;
    }

    /* Crisp European heraldic open-book + fleur diamond inside the wax matrix */
    int bw = (r_seal * 34) / 100;
    int bh = (r_seal * 24) / 100;
    if (bw >= 6) {
        int by = cy + bh / 4;
        press_draw_thick_line(fb, cx - bw, by - bh, cx, by - bh / 3, 2, 0, UI_LOCK_HEIGHT, 0xF0);
        press_draw_thick_line(fb, cx + bw, by - bh, cx, by - bh / 3, 2, 0, UI_LOCK_HEIGHT, 0xF0);
        press_draw_thick_line(fb, cx - bw, by + bh, cx, by + (bh * 3) / 2, 2, 0, UI_LOCK_HEIGHT, 0xF0);
        press_draw_thick_line(fb, cx + bw, by + bh, cx, by + (bh * 3) / 2, 2, 0, UI_LOCK_HEIGHT, 0xF0);
        press_draw_thick_line(fb, cx - bw, by - bh, cx - bw, by + bh, 2, 0, UI_LOCK_HEIGHT, 0xF0);
        press_draw_thick_line(fb, cx + bw, by - bh, cx + bw, by + bh, 2, 0, UI_LOCK_HEIGHT, 0xF0);
        press_draw_thick_line(fb, cx, by - bh / 3, cx, by + (bh * 3) / 2, 1, 0, UI_LOCK_HEIGHT, 0xD8);
        /* Tiny upper crown diamond */
        int cy_cr = by - bh - 4;
        for (int dy = -3; dy <= 3; ++dy) {
            int sp = 3 - (dy < 0 ? -dy : dy);
            ui_fill_rect_fast((EpdRect){ cx - sp, cy_cr + dy, sp * 2 + 1, 1 }, 0xF0, fb);
        }
    }
}

void ui_press_draw_blind_bag(uint8_t *fb, EpdRect bag_box, bool tearing) {
    if (!fb || bag_box.width < 160 || bag_box.height < 140) return;

    int ew = bag_box.width < 388 ? bag_box.width : 388;
    int eh = 240;
    if (eh > bag_box.height - 16) eh = bag_box.height - 16;
    int ex = bag_box.x + (bag_box.width - ew) / 2;
    int ey = bag_box.y + (bag_box.height - eh) / 2 + (tearing ? 14 : 0);
    int cx = ex + ew / 2;

    /* Two-tier soft European paper shadow */
    ui_fill_round_rect(fb, (EpdRect){ ex + 6, ey + 7, ew, eh }, 4, 0xD8);
    ui_fill_round_rect(fb, (EpdRect){ ex + 3, ey + 3, ew, eh }, 4, 0xB8);

    /* Parchment envelope base body */
    EpdRect body = { ex, ey, ew, eh };
    ui_fill_rect_fast(body, 0xEC, fb);

    /* Shaded bottom triangular stationery fold */
    int fold_apex_y = ey + (eh * 46) / 100;
    press_fill_triangle_horiz_v(fb, ex + 2, ex + ew - 3, ey + eh - 2, cx, fold_apex_y, 0xE2);

    /* Diagonal side-fold creases */
    press_draw_thick_line(fb, ex + 2, ey + eh - 2, cx - 18, fold_apex_y + 10, 1, 0, UI_LOCK_HEIGHT, 0x98);
    press_draw_thick_line(fb, ex + ew - 3, ey + eh - 2, cx + 18, fold_apex_y + 10, 1, 0, UI_LOCK_HEIGHT, 0x98);

    /* Recessed European double-fillet trim + subtle lower brass corner rosettes */
    press_draw_sharp_rect(fb, body, 0x18);
    press_draw_sharp_rect(fb, (EpdRect){ ex + 1, ey + 1, ew - 2, eh - 2 }, 0x18);
    press_draw_sharp_rect(fb, (EpdRect){ ex + 9, ey + 9, ew - 18, eh - 18 }, 0xA8);
    static const int d_off[2][2] = { { 14, -17 }, { -17, -17 } };
    for (int k = 0; k < 2; ++k) {
        int rx = (d_off[k][0] >= 0) ? (ex + d_off[k][0]) : (ex + ew + d_off[k][0]);
        int ry = (d_off[k][1] >= 0) ? (ey + d_off[k][1]) : (ey + eh + d_off[k][1]);
        ui_fill_rect_fast((EpdRect){ rx, ry, 3, 3 }, 0x80, fb);
    }

    if (tearing) {
        /* Opened inner cream stationery card + upward open V-flap + light rays */
        EpdRect slip = { ex + 24, ey - 18, ew - 48, 36 };
        ui_fill_rect_fast(slip, 0xFA, fb);
        press_draw_sharp_rect(fb, slip, 0x38);
        press_fill_triangle_horiz_v(fb, ex + 2, ex + ew - 3, ey, cx, ey - 58, 0xF6);
        press_draw_thick_line(fb, ex + 1, ey, cx, ey - 58, 2, 0, UI_LOCK_HEIGHT, 0x20);
        press_draw_thick_line(fb, ex + ew - 2, ey, cx, ey - 58, 2, 0, UI_LOCK_HEIGHT, 0x20);
        for (int k = -2; k <= 2; ++k) {
            if (k == 0) continue;
            press_draw_thick_line(fb, cx + k * 28, ey - 42, cx + k * 42, ey - 66,
                                  1, 0, UI_LOCK_HEIGHT, 0x48);
        }
        press_draw_wax_crest(fb, cx, ey + (eh * 58) / 100, 32, true);
    } else {
        /* Closed European pointed V-flap with soft cast edge shadow */
        int flap_apex_y = ey + (eh * 56) / 100;
        press_fill_triangle_horiz_v(fb, ex + 3, ex + ew - 4, ey + 5, cx, flap_apex_y + 5, 0xC0);
        press_fill_triangle_horiz_v(fb, ex + 2, ex + ew - 3, ey + 2, cx, flap_apex_y, 0xF8);
        /* Fine inner piping parallel to flap V-edges */
        press_draw_thick_line(fb, ex + 16, ey + 2, cx, flap_apex_y - 10, 1, 0, UI_LOCK_HEIGHT, 0xA8);
        press_draw_thick_line(fb, ex + ew - 17, ey + 2, cx, flap_apex_y - 10, 1, 0, UI_LOCK_HEIGHT, 0xA8);
        /* Crisp 2px outer charcoal V-flap border */
        press_draw_thick_line(fb, ex + 1, ey + 1, cx, flap_apex_y, 2, 0, UI_LOCK_HEIGHT, 0x20);
        press_draw_thick_line(fb, ex + ew - 2, ey + 1, cx, flap_apex_y, 2, 0, UI_LOCK_HEIGHT, 0x20);
        /* Heraldic European wax signet seal stamped directly at flap apex */
        press_draw_wax_crest(fb, cx, flap_apex_y - 4, 34, false);
    }
}

void ui_press_draw_mystery_envelope(uint8_t *fb, int cx, int cy, int size, bool is_unique, bool inverted) {
    if (!fb || size < 24) return;
    int ew = (size * 114) / 100;
    int eh = (size * 76) / 100;
    int ex = cx - ew / 2;
    int ey = cy - eh / 2;

    uint8_t body_g = inverted ? 0x28 : 0xEC;
    uint8_t flap_g = inverted ? 0x38 : 0xFA;
    uint8_t edge_g = inverted ? 0xE8 : 0x20;
    uint8_t fold_g = inverted ? 0x60 : 0xA4;
    uint8_t seal_g = inverted ? 0xF0 : 0x10;
    uint8_t ring_g = inverted ? 0x18 : 0xD8;

    ui_fill_rect_fast((EpdRect){ ex + 2, ey + 2, ew, eh }, inverted ? 0x08 : 0xC0, fb);
    EpdRect box = { ex, ey, ew, eh };
    ui_fill_rect_fast(box, body_g, fb);

    int apex_y = cy + eh / 10;
    press_fill_triangle_horiz_v(fb, ex + 1, ex + ew - 2, ey + 1, cx, apex_y, flap_g);
    press_draw_sharp_rect(fb, box, edge_g);
    press_draw_sharp_rect(fb, (EpdRect){ ex + 3, ey + 3, ew - 6, eh - 6 }, fold_g);

    press_draw_thick_line(fb, ex + 1, ey + eh - 2, cx - 3, apex_y - 1, 1, 0, UI_LOCK_HEIGHT, fold_g);
    press_draw_thick_line(fb, ex + ew - 2, ey + eh - 2, cx + 3, apex_y - 1, 1, 0, UI_LOCK_HEIGHT, fold_g);
    press_draw_thick_line(fb, ex + 1, ey + 1, cx, apex_y, 2, 0, UI_LOCK_HEIGHT, edge_g);
    press_draw_thick_line(fb, ex + ew - 2, ey + 1, cx, apex_y, 2, 0, UI_LOCK_HEIGHT, edge_g);

    int sr = size / 7;
    if (sr < 5) sr = 5;
    ui_press_fill_circle_clipped(fb, cx, apex_y - 1, sr, 0, seal_g);
    ui_press_draw_ring_clipped(fb, cx, apex_y - 1, sr - 2, 1, 0, ring_g);

    if (is_unique) {
        /* Twin subtle corner diamond accents for sealed #20 Unique spotlight */
        for (int s = -1; s <= 1; s += 2) {
            int dx = cx + s * (ew / 2 + 7);
            for (int dy = -3; dy <= 3; ++dy) {
                int sp = 3 - (dy < 0 ? -dy : dy);
                ui_fill_rect_fast((EpdRect){ dx - sp, cy + dy, sp * 2 + 1, 1 }, edge_g, fb);
            }
        }
    }
}

void ui_press_draw_time_sky_emblem(uint8_t *fb, int cx, int cy, int hour, uint8_t canvas_bg) {
    if (!fb) return;
    int h = ((hour % 24) + 24) % 24;
    bool is_night = (h >= 19 || h < 5);
    bool is_sunset = (h >= 16 && h <= 18);
    bool is_noon = (h >= 11 && h <= 15);

    /* Back subtle cloud puff peeking above/right behind orb for natural depth */
    ui_press_fill_circle_clipped(fb, cx + 12, cy + 2, 7, 0, 0xD8);
    ui_press_fill_circle_clipped(fb, cx + 19, cy + 4, 5, 0, 0xD8);

    if (is_night) {
        /* Crescent moon upper-left tucked cleanly behind foreground cloud */
        int mx = cx - 7;
        int my = cy - 6;
        ui_press_fill_circle_clipped(fb, mx, my, 11, 0, 0x24);
        ui_press_fill_circle_clipped(fb, mx + 5, my - 3, 9, 0, canvas_bg);
        /* One tiny 4-point evening star in open right sky */
        int stx = cx + 14;
        int sty = cy - 11;
        ui_fill_rect_fast((EpdRect){ stx - 3, sty, 7, 1 }, 0x38, fb);
        ui_fill_rect_fast((EpdRect){ stx, sty - 3, 1, 7 }, 0x38, fb);
    } else {
        /* Sun disc nested seamlessly behind foreground cloud */
        int sx = cx - 7;
        int sy = is_sunset ? (cy - 3) : (cy - 7);
        int sr = 10;
        uint8_t sun_fill = is_noon ? 0xEC : (is_sunset ? 0x90 : 0xBC);
        if (is_noon) {
            /* Subtle minimal outer ticks on upper sun rim only */
            static const int ray_dx[4] = { -11, -5, 4, 10 };
            static const int ray_dy[4] = { -6, -12, -12, -7 };
            for (int r = 0; r < 4; ++r) {
                ui_fill_rect_fast((EpdRect){ sx + ray_dx[r], sy + ray_dy[r], 2, 2 }, 0x38, fb);
            }
        }
        ui_press_fill_circle_clipped(fb, sx, sy, sr, 0, sun_fill);
        ui_press_draw_ring_clipped(fb, sx, sy, sr, 1, 0, 0x28);
    }

    /* Sculpted foreground paper-filled cloud overlapping bottom-right of sun/moon ("lồng vào nhau") */
    static const int puffs[3][3] = {
        { -10, 7, 7 },
        {  -1, 4, 9 },
        {   9, 7, 6 },
    };
    /* Crisp outer cloud stroke outline */
    for (int i = 0; i < 3; ++i) {
        ui_press_fill_circle_clipped(fb, cx + puffs[i][0], cy + puffs[i][1], puffs[i][2] + 2, 0, 0x28);
    }
    ui_fill_rect_fast((EpdRect){ cx - 10, cy + 5, 20, 10 }, 0x28, fb);
    /* Crisp paper interior masking the tucked lower-right orb */
    for (int i = 0; i < 3; ++i) {
        ui_press_fill_circle_clipped(fb, cx + puffs[i][0], cy + puffs[i][1], puffs[i][2], 0, canvas_bg);
    }
    ui_fill_rect_fast((EpdRect){ cx - 10, cy + 5, 20, 8 }, canvas_bg, fb);
    /* Soft lower cloud shade band for subtle 3D layer separation */
    ui_fill_rect_fast((EpdRect){ cx - 11, cy + 10, 22, 3 }, 0xDC, fb);
}

void ui_press_draw_home_crest(uint8_t *fb, int cx, int cy, int r, uint8_t equipped_seal_id, bool ready_to_open) {
    if (!fb || r < 14) return;
    bool ext_uniq = false;
    if (zpack_has_equipped_item(NULL, 0u, NULL, 0u) &&
        zpack_get_equipped_sprite(s_ext_sprite_buf, &ext_uniq)) {
        ui_press_fill_circle_clipped(fb, cx, cy, r, 0, UI_PRESS_PAPER);
        ui_press_draw_ring_clipped(fb, cx, cy, r, 2, 0, UI_PRESS_INK);
        ui_press_draw_ring_clipped(fb, cx, cy, r - 3, 1, 0, UI_PRESS_BORDER);
        int sz = (r * 130) / 100;
        if (sz < 16) sz = 16;
        ui_press_draw_raw2bpp_64(fb, cx, cy, sz, s_ext_sprite_buf, ext_uniq, false, false);
    } else if (equipped_seal_id < ZBADGE_COUNT) {
        ui_press_draw_ex_libris_seal(fb, cx, cy, r, equipped_seal_id, false, false);
    } else {
        /* Bespoke Heraldic Open-Book + Crown Star Collector Crest */
        ui_press_fill_circle_clipped(fb, cx, cy, r, 0, UI_PRESS_PAPER);
        ui_press_draw_ring_clipped(fb, cx, cy, r, 2, 0, UI_PRESS_INK);
        ui_press_draw_ring_clipped(fb, cx, cy, r - 5, 1, 0, UI_PRESS_BORDER);

        int bw = (r * 62) / 100;
        int bh = (r * 46) / 100;
        /* Open book spread silhouette */
        press_draw_thick_line(fb, cx - bw, cy - bh / 3, cx, cy - bh / 8, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        press_draw_thick_line(fb, cx + bw, cy - bh / 3, cx, cy - bh / 8, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        press_draw_thick_line(fb, cx - bw, cy + bh / 2, cx, cy + (bh * 3) / 4, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        press_draw_thick_line(fb, cx + bw, cy + bh / 2, cx, cy + (bh * 3) / 4, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        press_draw_thick_line(fb, cx - bw, cy - bh / 3, cx - bw, cy + bh / 2, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        press_draw_thick_line(fb, cx + bw, cy - bh / 3, cx + bw, cy + bh / 2, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        press_draw_thick_line(fb, cx, cy - bh / 8, cx, cy + (bh * 3) / 4, 2, 0, UI_LOCK_HEIGHT, UI_PRESS_INK);
        /* Tiny quill dot floating above open book */
        for (int dy = -4; dy <= 4; ++dy) {
            int span = 4 - (dy < 0 ? -dy : dy);
            ui_fill_rect_fast((EpdRect){ cx - span, cy - (r * 48) / 100 + dy, span * 2 + 1, 1 }, UI_PRESS_INK, fb);
        }
    }

    if (ready_to_open) {
        int bx = cx + r - 5;
        int by = cy - r + 5;
        ui_press_fill_circle_clipped(fb, bx, by, 14, 0, UI_PRESS_PAPER);
        ui_press_fill_circle_clipped(fb, bx, by, 12, 0, UI_PRESS_INK);
        ui_text_fixed_vc(fb, bx, by, 22, "!", EPD_DRAW_ALIGN_CENTER, true);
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
