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

/* Locked BookMuse Legacy E-Ink Tokens (preserved for compile compatibility) */
#define UI_MUSE_PAPER        0xFFu
#define UI_MUSE_SURFACE      0xF0u
#define UI_MUSE_SURFACE_ALT  0xE0u
#define UI_MUSE_BORDER_LIGHT 0xC0u
#define UI_MUSE_BORDER       0x40u
#define UI_MUSE_INK_MUTED    0x60u
#define UI_MUSE_INK_CHARCOAL 0x20u
#define UI_MUSE_INK_BLACK    0x00u

/* Locked zOnhand Editorial Press Bespoke Tokens (design.md v2.1) */
#define UI_PRESS_PAPER       0xFFu
#define UI_PRESS_WASH        0xF0u
#define UI_PRESS_SURFACE     0xF0u
#define UI_PRESS_TRACK       0xD0u
#define UI_PRESS_RULE_LIGHT  0xC0u
#define UI_PRESS_MUTED       0x60u
#define UI_PRESS_BORDER      0x40u
#define UI_PRESS_CHARCOAL    0x20u
#define UI_PRESS_INK         0x00u

#define UI_PRESS_RADIUS_SM   6
#define UI_PRESS_RADIUS_MD   8
#define UI_PRESS_RADIUS_LG   10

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

/* ---- zOnhand Editorial Press Bespoke Primitives (design.md v2.1) ---- */

/// Signature double press horizontal rule (2px solid ink + 3px gap + 1px muted hairline).
void ui_press_draw_double_rule(uint8_t *fb, int x, int y, int width);

/// Editorial broadsheet masthead: vertical eyebrow + bold roman title + optional right metadata + double rule.
void ui_press_draw_masthead(uint8_t *fb, const char *eyebrow, const char *title, const char *right_meta, int rule_y);

/// Crisp architectural folio container (r=10px flat fill + sharp 1px border surviving monochrome binarize).
void ui_press_draw_folio_card(uint8_t *fb, EpdRect rect, uint8_t fill_gray, uint8_t border_gray);

/// Crisp corner register ticks around Hero Cover banners.
void ui_press_draw_corner_ticks(uint8_t *fb, EpdRect rect, int len, uint8_t gray);

/// Rectangular architectural press CTA button (r=8px, centered icon+label or label).
void ui_press_draw_btn(uint8_t *fb, EpdRect rect, const char *label, int icon_id, bool solid_dark);

/// Square architectural icon stamp (r=8px, supports UI_MUSE_ICON_PLUS/SEARCH or ui_icon_t).
void ui_press_draw_icon_stamp(uint8_t *fb, EpdRect rect, int icon_id, bool solid_dark);

/// Flat horizontal press switcher bar with crisp top/bottom rules and inverted active segment.
void ui_press_draw_tab_strip(uint8_t *fb, EpdRect bar, const char *const labels[], int count, int active_idx);

/// Architectural search bar (r=8px, 0xF0 wash, 1px 0x40 border, magnifying glass).
void ui_press_draw_search_field(uint8_t *fb, EpdRect rect, const char *text, bool is_placeholder);

/// Engraved editorial opening quotation mark glyph (vector commas, zero emoji).
void ui_press_draw_quote_glyph(uint8_t *fb, int x, int y, uint8_t gray);

/// Press colophon diamond mark framed by horizontal hairlines (-- <> --).
void ui_press_draw_diamond_mark(uint8_t *fb, int cx, int cy, int r, uint8_t gray);

/// Bespoke zOnhand architectural/woodblock book cover (3 clean unadorned variants).
void ui_press_draw_book_cover(uint8_t *fb, EpdRect box, const char *title, const char *meta, uint32_t seed);

/// Strip unsupported non-Latin glyphs and normalize underscores for clean E-Ink cover typography.
void ui_press_sanitize_cover_title(char *buf, size_t cap);

/* ---- Magazine Masthead, Collector Seals, Medals & Blind-Bag Primitives (v2.2) ---- */

/// Crisp physical cover drop shadow (down + right offset in soft 16-gray ink).
void ui_press_draw_cover_shadow(uint8_t *fb, EpdRect box, int offset);

/// Bespoke 12-relic vector Ex-Libris seal/frame emblem (dashed '?' if locked).
void ui_press_draw_ex_libris_seal(uint8_t *fb, int cx, int cy, int r, uint8_t seal_id, bool locked, bool inverted);

/// Bespoke tiered medal badge with ribbon tails and Đồng/Bạc/Vàng/Bạch Kim engraving.
void ui_press_draw_medal_badge(uint8_t *fb, int cx, int cy, int r, uint8_t medal_id, uint8_t tier);

/// Magazine broadsheet masthead: issue kicker bar, giant faux-bold headline, ear notes & equipped seal.
void ui_press_draw_magazine_masthead(uint8_t *fb, const char *kicker_left, const char *kicker_right,
                                     const char *headline, const char *ear_top, const char *ear_bot,
                                     uint8_t equipped_seal_id);

/// Equippable Hero Cover collector frame (0=corner ticks, 1=SR brass double frame, 2=SSR museum mat + seal).
void ui_press_draw_hero_collector_frame(uint8_t *fb, EpdRect cov_box, uint8_t frame_style, uint8_t equipped_seal_id);

/// Artisanal paper Blind Bag ("Phong Bì Tàng Thư") in sealed or tearing state.
void ui_press_draw_blind_bag(uint8_t *fb, EpdRect bag_box, bool tearing);

/// Clickable Home heraldic reader crest (equipped Ex-Libris seal or open-book crest + optional '+1' wax dot).
void ui_press_draw_home_crest(uint8_t *fb, int cx, int cy, int r, uint8_t equipped_seal_id, bool ready_to_open);

/// Realistic 3D page-block edge & cast depth shadow along right edge of equal-height bookshelf covers.
void ui_press_draw_bookshelf_edge(uint8_t *fb, EpdRect book_rect, int page_edge_w,
                                  uint8_t border_gray, uint8_t shadow_gray);

#ifdef __cplusplus
}
#endif
