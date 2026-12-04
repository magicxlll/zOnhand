/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 *
 * BookMuse Studied-DNA + Z-Ecosystem Editorial Zen E-Ink Theme Helpers:
 * - 16-tone grayscale E-Ink tokens (Paper 0xFF .. Ink 0x00)
 * - BookMuse Bauhaus primitives: clipped circles, orbital rings, halftone dot matrix,
 *   4-line sine wave motif, circular badges, floating pill bars, procedural geometric covers
 * - 11-level text contrast LUT (-5..+5) for 4bpp grayscale framebuffers
 * - Auto Warm/Cool frontlight schedule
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

#define UI_ZEN_RADIUS_CARD 24
#define UI_ZEN_RADIUS_CHIP 16
#define UI_ZEN_HERO_GAP 12

/* Legacy Editorial Zen aliases */
#define UI_ZEN_PAPER_WHITE   0xFFu
#define UI_ZEN_STONE_SOFT    0xF0u
#define UI_ZEN_STONE_LIGHT   0xC0u
#define UI_ZEN_INK_MUTED     0x60u
#define UI_ZEN_INK_SECONDARY 0x40u
#define UI_ZEN_INK_BLACK     0x00u

/* Locked BookMuse E-Ink 16-Grayscale Design Tokens (design.md) */
#define UI_MUSE_PAPER        0xFFu
#define UI_MUSE_SURFACE      0xF0u
#define UI_MUSE_SURFACE_ALT  0xE0u
#define UI_MUSE_BORDER_LIGHT 0xC0u
#define UI_MUSE_BORDER       0x40u
#define UI_MUSE_INK_MUTED    0x60u
#define UI_MUSE_INK_CHARCOAL 0x20u
#define UI_MUSE_INK_BLACK    0x00u

#define UI_MUSE_ICON_PLUS    (-1)
#define UI_MUSE_ICON_SEARCH  (-2)
#define UI_MUSE_ICON_NONE    (-3)

/* ---- Existing Zen Contrasts, Schedule & Helpers (Preserved) ---- */
uint8_t ui_zen_contrast_pixel(uint8_t gray4, int level);
void ui_zen_apply_contrast_rect(uint8_t *fb, EpdRect rect, int level);
void ui_zen_compute_frontlight_schedule(int hour, int minute, uint8_t *brightness, uint8_t *warmth);
bool ui_zen_compute_frontlight_now(uint8_t *brightness, uint8_t *warmth);
void ui_zen_draw_hairline(uint8_t *fb, int x, int y, int width);
void ui_zen_draw_pebble_badge(uint8_t *fb, EpdRect rect, const char *label, bool active);
void ui_zen_hero_split(EpdRect card, int gap, EpdRect *left_70, EpdRect *right_30);
void ui_zen_draw_hero_card(uint8_t *fb, EpdRect rect, bool selected);
void ui_zen_draw_card(uint8_t *fb, EpdRect rect, int radius, bool selected);

/* ---- BookMuse Studied-DNA Geometric Primitives (16-Gray E-Ink) ---- */

/// Bounds-checked filled circle clipped to y >= clip_top (never overwrites status bar).
void ui_muse_fill_circle_clipped(uint8_t *fb, int cx, int cy, int r, int clip_top, uint8_t gray);

/// Bounds-checked circular ring clipped to y >= clip_top.
void ui_muse_draw_ring_clipped(uint8_t *fb, int cx, int cy, int r, int thickness, int clip_top, uint8_t gray);

/// Bauhaus halftone dot cluster clipped to y >= clip_top.
void ui_muse_draw_halftone_dots(uint8_t *fb, int cx, int cy, int radius, int spacing, int clip_top, uint8_t gray);

/// Signature BookMuse 4-line sine wave motif.
void ui_muse_draw_wave_motif(uint8_t *fb, int cx, int cy, int width, int lines, uint8_t gray);

/// Clean horizontal right-pointing editorial arrow (->).
void ui_muse_draw_arrow_right(uint8_t *fb, int x, int cy, int len, uint8_t gray);

/// Crisp procedural magnifying glass icon (circle + 45deg stem).
void ui_muse_draw_search_icon(uint8_t *fb, int cx, int cy, int r, uint8_t gray);

/// Crisp procedural '+' icon.
void ui_muse_draw_plus_icon(uint8_t *fb, int cx, int cy, int half, uint8_t gray);

/// BookMuse signature circular '...' badge for book covers.
void ui_muse_draw_dots_badge(uint8_t *fb, int cx, int cy, int r);

/// Flat editorial rounded card (fill_gray + crisp 2px border_gray).
void ui_muse_draw_card(uint8_t *fb, EpdRect rect, int radius, uint8_t fill_gray, uint8_t border_gray);

/// Full-radius BookMuse pill CTA button with optional icon (or UI_MUSE_ICON_NONE).
void ui_muse_draw_pill_btn(uint8_t *fb, EpdRect rect, const char *label, int icon_id, bool solid_dark);

/// Circular BookMuse icon button (supports UI_MUSE_ICON_PLUS, UI_MUSE_ICON_SEARCH, or ui_icon_t >= 0).
void ui_muse_draw_circle_btn(uint8_t *fb, int cx, int cy, int r, int icon_id, bool solid_dark);

/// Full-width 2- or 3-segment pill switcher matching BookMuse Feed tabs.
void ui_muse_draw_segmented_pills(uint8_t *fb, EpdRect bar, const char *const labels[], int count, int active_idx);

/// BookMuse pill search input bar with left magnifying glass icon.
void ui_muse_draw_search_bar(uint8_t *fb, EpdRect rect, const char *text, bool is_placeholder);

/// Deterministic FNV-1a string hash for selecting procedural book cover variants.
uint32_t ui_muse_hash_str(const char *s);

/// Procedural minimalist Bauhaus editorial book cover (4 distinct geometric compositions).
void ui_muse_draw_geometric_cover(uint8_t *fb, EpdRect box, const char *title, const char *meta, uint32_t seed);

#ifdef __cplusplus
}
#endif
