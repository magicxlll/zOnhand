/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 *
 * Z-Ecosystem Editorial Zen E-Ink Theme Helpers:
 * - 11-level text contrast LUT (-5..+5) for 4bpp grayscale framebuffers
 * - Auto Warm/Cool frontlight schedule (07:00-17:00 cool, 17:00-22:00 ramp, 22:00-06:00 warm)
 * - Editorial Zen E-Ink drawing primitives (hairline, pebble pill badge, 70/30 hero frame)
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "epdiy.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UI_ZEN_CONTRAST_MIN (-5)
#define UI_ZEN_CONTRAST_MAX 5

#define UI_ZEN_RADIUS_CARD 16
#define UI_ZEN_RADIUS_CHIP 10
#define UI_ZEN_HERO_GAP 12

/* Semantic 8-bit grayscale tokens for epdiy graphics primitives (high nibble active) */
#define UI_ZEN_PAPER_WHITE   0xFFu
#define UI_ZEN_STONE_SOFT    0xE0u
#define UI_ZEN_STONE_LIGHT   0xC0u
#define UI_ZEN_INK_MUTED     0x70u
#define UI_ZEN_INK_SECONDARY 0x50u
#define UI_ZEN_INK_BLACK     0x00u

/// Map a 4-bit grayscale pixel (0=black .. 15=white) through the 11-level LUT (-5..+5).
/// Preserves pure black (0) and pure white (15) endpoints cleanly.
uint8_t ui_zen_contrast_pixel(uint8_t gray4, int level);

/// Apply the 11-level contrast LUT (-5..+5) in-place to a logical rectangle in a 4bpp framebuffer.
/// Level 0 is a fast no-op.
void ui_zen_apply_contrast_rect(uint8_t *fb, EpdRect rect, int level);

/// Compute recommended frontlight brightness (0..100%) and warmth (0..100%) for local hour/minute:
/// - 07:00 - 17:00: crisp daylight cool (warmth ~18%, brightness ~60%)
/// - 17:00 - 22:00: progressive amber warm (warmth 18% -> 92%, brightness 60% -> 38%)
/// - 22:00 - 06:00: gentle night warm (warmth ~92%, brightness ~28%)
/// - 06:00 - 07:00: smooth dawn transition back to daylight cool
void ui_zen_compute_frontlight_schedule(int hour, int minute, uint8_t *brightness, uint8_t *warmth);

/// Read current local wall-clock hour/minute (from system time / PCF8563 PMU RTC)
/// and compute frontlight schedule. Returns true if valid RTC time was available.
bool ui_zen_compute_frontlight_now(uint8_t *brightness, uint8_t *warmth);

/// Draw a crisp 1px horizontal editorial hairline divider.
void ui_zen_draw_hairline(uint8_t *fb, int x, int y, int width);

/// Draw a Zen Pebble pill badge (e.g. "[EPUB]", "[CBZ]", "[DRIVE]", "[Z-HUB]", "[LAN]").
/// When `active` is true, fills solid ink with crisp white text; otherwise white paper + 1-2px ink border.
void ui_zen_draw_pebble_badge(uint8_t *fb, EpdRect rect, const char *label, bool active);

/// Split a card rectangle into a 70% primary hero region and 30% quick-action region.
void ui_zen_hero_split(EpdRect card, int gap, EpdRect *left_70, EpdRect *right_30);

/// Draw an Editorial Zen 70/30 Hero card frame (squircle border, zero shadow, zero blur).
void ui_zen_draw_hero_card(uint8_t *fb, EpdRect rect, bool selected);

/// Draw a clean squircle list card frame (zero shadow/blur) with optional selected inset ring.
void ui_zen_draw_card(uint8_t *fb, EpdRect rect, int radius, bool selected);

#ifdef __cplusplus
}
#endif
