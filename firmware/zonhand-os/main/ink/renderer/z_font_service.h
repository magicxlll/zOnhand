/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "z_renderer.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Native type scale tokens (zOnhand-FW-SPEC.md §2.2, clamped >= 13px for crisp 4bpp strokes) */
#define Z_TYPE_DISPLAY  28
#define Z_TYPE_TITLE    22
#define Z_TYPE_SECTION  18
#define Z_TYPE_BODY     17
#define Z_TYPE_BUTTON   16
#define Z_TYPE_META     15
#define Z_TYPE_CAPTION  13

typedef enum {
    Z_FONT_SANS  = 0, /* Be Vietnam Pro / Noto Sans VN builtin subset */
    Z_FONT_SERIF = 1, /* Literata / Bitter editorial serif for short hero/headings */
} z_font_id_t;

/* Set optional Large Text accessibility scaling (100 = 1.0x, 125 = 1.25x, clamped) */
void z_font_service_set_large_text(bool large_text);
bool z_font_service_large_text(void);

/* Bounded UTF-8 codepoint decoder & validator; never returns partial surrogate or invalid bytes */
uint32_t z_utf8_next_cp(const char **p, const char *end);
size_t z_utf8_codepoint_count(const char *utf8, size_t max_bytes);

/* True when codepoint is a Unicode combining mark (e.g. U+0300..U+036F) that must stay attached */
bool z_utf8_is_combining(uint32_t cp);

/* Step backward to safe UTF-8 + combining cluster boundary */
size_t z_utf8_cluster_truncate(char *buf, size_t max_codepoints);

/* Spec §3.8 FontService contract */
z_text_metrics_t z_font_measure_utf8(const char *text, z_font_id_t font_id, int px_size);
void z_font_draw_utf8(z_canvas_t *canvas, int x, int baseline_y, const char *text,
                      z_font_id_t font_id, int px_size, uint8_t fg_ink4, z_text_align_t align);
int z_font_wrap_utf8(const char *text, int max_width_px, z_font_id_t font_id, int px_size,
                     z_line_range_t *out_ranges, int max_lines);

/* Inspect bounded glyph cache usage */
size_t z_font_service_cache_bytes(void);

#ifdef __cplusplus
}
#endif
