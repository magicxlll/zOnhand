/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ui_zen_theme.h"

#include <stddef.h>
#include <time.h>

#include "read_pico_pmu.h"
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

    /* Daylight cool targets vs night amber warm targets */
    const int day_bri = 60, day_warm = 18;
    const int night_bri = 28, night_warm = 92;

    uint8_t out_bri = day_bri;
    uint8_t out_warm = day_warm;

    if (mins >= t_0700 && mins < t_1700) {
        /* 07:00 - 17:00: crisp daylight cool */
        out_bri = day_bri;
        out_warm = day_warm;
    } else if (mins >= t_1700 && mins < t_2200) {
        /* 17:00 - 22:00: progressive amber warm */
        int elapsed = mins - t_1700;
        int span = t_2200 - t_1700;
        out_bri = lerp_u8(day_bri, night_bri, elapsed, span);
        out_warm = lerp_u8(day_warm, night_warm, elapsed, span);
    } else if (mins >= t_0600 && mins < t_0700) {
        /* 06:00 - 07:00: gentle dawn transition */
        int elapsed = mins - t_0600;
        int span = t_0700 - t_0600;
        out_bri = lerp_u8(night_bri, day_bri, elapsed, span);
        out_warm = lerp_u8(night_warm, day_warm, elapsed, span);
    } else {
        /* 22:00 - 06:00: gentle night warm */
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
    /* Fallback to UTC+7 (Vietnam) if TZ is unset on firmware */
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
    ui_hairline(fb, y, x, width, UI_ZEN_STONE_LIGHT);
}

void ui_zen_draw_pebble_badge(uint8_t *fb, EpdRect rect, const char *label, bool active) {
    if (!fb || rect.width < 12 || rect.height < 12) return;
    int radius = rect.height / 2;
    if (active) {
        ui_fill_round_rect(fb, rect, radius, UI_ZEN_INK_BLACK);
    } else {
        ui_fill_round_rect(fb, rect, radius, UI_ZEN_PAPER_WHITE);
        ui_draw_round_rect(fb, rect, radius, UI_ZEN_INK_BLACK);
    }
    if (label && label[0]) {
        int px = rect.height >= 44 ? 22 : rect.height >= 34 ? 19 : 16;
        ui_text_fixed_vc(fb, rect.x + rect.width / 2, rect.y + rect.height / 2,
                         px, label, EPD_DRAW_ALIGN_CENTER, active);
    }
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
        epd_draw_vline(div_x, rect.y + 12, rect.height - 24, UI_ZEN_STONE_LIGHT, fb);
    }
}

void ui_zen_draw_card(uint8_t *fb, EpdRect rect, int radius, bool selected) {
    if (!fb || rect.width <= 0 || rect.height <= 0) return;
    ui_fill_round_rect(fb, rect, radius, UI_ZEN_PAPER_WHITE);
    if (selected) {
        ui_draw_selected_round_rect(fb, rect, radius);
    } else {
        ui_draw_round_rect(fb, rect, radius, UI_ZEN_INK_BLACK);
    }
}
