/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 *
 * zOnhand Dual-Theme E-Ink Design System ("Mực Giấy" & "Phím Nổi"):
 * - 16-tone grayscale E-Ink tokens (Paper 0xFF .. Ink 0x00, monochrome threshold-safe <= 0x60)
 * - "Mực Giấy": minimalist broadsheet, borderless virtual-hit action icons & typography
 * - "Phím Nổi": tactile mechanical keycaps, hard-offset shadows, gauge tracks & bento grids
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

/* Editorial Ink-Folio Tokens ("Mực Giấy") */
#define UI_PRESS_PAPER       0xFFu
#define UI_PRESS_WASH        0xF0u
#define UI_PRESS_SURFACE     0xF0u
#define UI_PRESS_TRACK       0xD0u
#define UI_PRESS_RULE_LIGHT  0xC0u
#define UI_PRESS_MUTED       0x60u
#define UI_PRESS_BORDER      0x40u
#define UI_PRESS_CHARCOAL    0x20u
#define UI_PRESS_INK         0x00u

/* Tactile Mechanical Deck Tokens ("Phím Nổi") */
#define UI_TACTILE_PAPER     0xFFu
#define UI_TACTILE_CANVAS    0xF0u
#define UI_TACTILE_BADGE     0xE0u
#define UI_TACTILE_HATCH     0xC0u
#define UI_TACTILE_MUTED     0x60u
#define UI_TACTILE_BORDER    0x00u
#define UI_TACTILE_SHADOW    0x20u
#define UI_TACTILE_INK       0x00u

#define UI_PRESS_RADIUS_SM   6
#define UI_PRESS_RADIUS_MD   8
#define UI_PRESS_RADIUS_LG   10

#define UI_TACTILE_RADIUS_SM 4
#define UI_TACTILE_RADIUS_MD 6
#define UI_TACTILE_RADIUS_LG 8

#define UI_PRESS_ICON_PLUS   (-1)
#define UI_PRESS_ICON_SEARCH (-2)
#define UI_PRESS_ICON_NONE   (-3)

/* Locked 4.7" (~297 PPI) Ergonomic Typography & Icon Scale Tokens (Hallmark v0.0.12 = unified parent/child ~x1.2) */
#define UI_TYPE_MICRO        30
#define UI_TYPE_CAPTION      34
#define UI_TYPE_BODY         40
#define UI_TYPE_SUBHEAD      46
#define UI_TYPE_TITLE        54
#define UI_TYPE_DISPLAY      66

#define UI_ICON_SZ_SM        40
#define UI_ICON_SZ_MD        48
#define UI_ICON_SZ_LG        60
#define UI_ICON_SZ_NAV       60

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

/* ---- Geometric & Typography Helpers (16-Gray E-Ink) ---- */

/// Bounds-checked filled circle clipped to y >= clip_top (never overwrites status bar).
void ui_press_fill_circle_clipped(uint8_t *fb, int cx, int cy, int r, int clip_top, uint8_t gray);

/// Bounds-checked circular ring clipped to y >= clip_top.
void ui_press_draw_ring_clipped(uint8_t *fb, int cx, int cy, int r, int thickness, int clip_top, uint8_t gray);

/// Clean horizontal right-pointing editorial arrow (->).
void ui_press_draw_arrow_right(uint8_t *fb, int x, int cy, int len, uint8_t gray);

/// Crisp procedural magnifying glass icon (circle + 45deg stem).
void ui_press_draw_search_icon(uint8_t *fb, int cx, int cy, int r, uint8_t gray);

/// Crisp procedural '+' icon.
void ui_press_draw_plus_icon(uint8_t *fb, int cx, int cy, int half, uint8_t gray);

/// Deterministic FNV-1a string hash for procedural book cover variants.
uint32_t ui_press_hash_str(const char *s);

/* ---- zOnhand Dual-Theme Primitives ("Mực Giấy" & "Phím Nổi") ---- */

/// Returns true when user selected Theme 1 ("Phím Nổi"), false for Theme 0 ("Mực Giấy").
bool ui_theme_is_tactile(void);

/// Double press horizontal rule ("Mực Giấy") or solid 2px structural bar ("Phím Nổi").
void ui_press_draw_double_rule(uint8_t *fb, int x, int y, int width);

/// Editorial broadsheet masthead: vertical eyebrow + bold roman title + optional right metadata + rule.
void ui_press_draw_masthead(uint8_t *fb, const char *eyebrow, const char *title, const char *right_meta, int rule_y);

/// Crisp folio card ("Mực Giấy": r=10 flat 1px border; "Phím Nổi": hard-offset shadow + 2px ink border).
void ui_press_draw_folio_card(uint8_t *fb, EpdRect rect, uint8_t fill_gray, uint8_t border_gray);

/// Crisp corner register ticks around Hero Cover collector frames.
void ui_press_draw_corner_ticks(uint8_t *fb, EpdRect rect, int len, uint8_t gray);

/// Theme-aware action button:
/// - "Mực Giấy": pure borderless & backgroundless icon + label inside generous virtual hitbox (+ underline if primary).
/// - "Phím Nổi": raised mechanical keycap with hard-offset shadow and 2px black border.
void ui_press_draw_action_btn(uint8_t *fb, EpdRect rect, const char *label, int icon_id, bool primary);

/// Rectangular CTA button (flat press card in "Mực Giấy", raised tactile keycap in "Phím Nổi").
void ui_press_draw_btn(uint8_t *fb, EpdRect rect, const char *label, int icon_id, bool solid_dark);

/// Icon button (borderless & backgroundless virtual hit zone in "Mực Giấy", raised keycap in "Phím Nổi").
void ui_press_draw_icon_stamp(uint8_t *fb, EpdRect rect, int icon_id, bool solid_dark);

/// Theme-aware horizontal tab switcher bar.
void ui_press_draw_tab_strip(uint8_t *fb, EpdRect bar, const char *const labels[], int count, int active_idx);

/// Theme-aware search field.
void ui_press_draw_search_field(uint8_t *fb, EpdRect rect, const char *text, bool is_placeholder);

/* ---- Tactile Mechanical Primitives ("Phím Nổi") ---- */

/// Raised card/keycap with crisp 2px ink border and hard-offset E-Ink shadow (+dx, +dy).
void ui_tactile_draw_shadow_box(uint8_t *fb, EpdRect rect, int radius, uint8_t fill_gray,
                                int shadow_dx, int shadow_dy, bool stippled_shadow);

/// Raised keycap button (pressed shifts +2,+2 with shadow dropped for physical click detent).
void ui_tactile_draw_keycap_btn(uint8_t *fb, EpdRect rect, const char *label, int icon_id,
                                bool primary, bool pressed);

/// Clean 45-degree diagonal hatch pattern clipped inside rect.
void ui_tactile_draw_diagonal_stripes(uint8_t *fb, EpdRect rect, int step, uint8_t gray);

/// Recessed bordered progress gauge track + solid fill + physical square thumb block.
void ui_tactile_draw_progress_gauge(uint8_t *fb, EpdRect track, unsigned pct);

/// Workbench section rule header: uppercase bold title + continuous 2px rule + optional right badge.
void ui_tactile_draw_section_header(uint8_t *fb, int x, int y, int width,
                                    const char *title, const char *right_badge);

/// Tiny raised hardware keycap badge/chip.
void ui_tactile_draw_kbd_chip(uint8_t *fb, EpdRect rect, const char *text, bool inverted);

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

/// Shared 2bpp 64x64 E-Ink raster blitter used by both Core 100 badges and External .zpk sprites.
void ui_press_draw_raw2bpp_64(uint8_t *fb, int cx, int cy, int draw_size,
                              const uint8_t *raw_1024, bool is_unique,
                              bool locked, bool inverted);

/// Bespoke 100-badge PackBits 2bpp E-Ink raster blitter (supports scaling, locked ghost, and safe inversion).
void ui_press_draw_badge_100(uint8_t *fb, int cx, int cy, int draw_size,
                             uint8_t badge_id, bool locked, bool inverted);

/// Bespoke 100-badge vector/sprite Ex-Libris seal/frame emblem (dashed '?' if locked).
void ui_press_draw_ex_libris_seal(uint8_t *fb, int cx, int cy, int r, uint8_t seal_id, bool locked, bool inverted);

/// Bespoke tiered medal badge with ribbon tails and Đồng/Bạc/Vàng/Bạch Kim engraving.
void ui_press_draw_medal_badge(uint8_t *fb, int cx, int cy, int r, uint8_t medal_id, uint8_t tier);

/// Magazine broadsheet masthead: issue kicker bar, giant faux-bold headline, ear notes & equipped seal.
void ui_press_draw_magazine_masthead(uint8_t *fb, const char *kicker_left, const char *kicker_right,
                                     const char *headline, const char *ear_top, const char *ear_bot,
                                     uint8_t equipped_seal_id);

/// Equippable Hero Cover collector frame (0=corner ticks, 1=SR brass double frame, 2=SSR museum mat + seal).
void ui_press_draw_hero_collector_frame(uint8_t *fb, EpdRect cov_box, uint8_t frame_style, uint8_t equipped_seal_id);

/// Artisanal European wax-sealed envelope ("Phong Bì Khai Ấn") in sealed or tearing state.
void ui_press_draw_blind_bag(uint8_t *fb, EpdRect bag_box, bool tearing);

/// Compact unopened vintage wax-sealed envelope hiding locked/unrevealed collection items.
void ui_press_draw_mystery_envelope(uint8_t *fb, int cx, int cy, int size, bool is_unique, bool inverted);

/// Poetic layered sky illustration (sun / crescent moon / overlapping clouds by hour).
void ui_press_draw_time_sky_emblem(uint8_t *fb, int cx, int cy, int hour, uint8_t canvas_bg);

/// Clickable Home heraldic reader crest (equipped Ex-Libris seal or open-book crest + optional '+1' wax dot).
void ui_press_draw_home_crest(uint8_t *fb, int cx, int cy, int r, uint8_t equipped_seal_id, bool ready_to_open);

/// Realistic 3D page-block edge & cast depth shadow along right edge of equal-height bookshelf covers.
void ui_press_draw_bookshelf_edge(uint8_t *fb, EpdRect book_rect, int page_edge_w,
                                  uint8_t border_gray, uint8_t shadow_gray);

#ifdef __cplusplus
}
#endif
