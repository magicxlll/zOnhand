/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "z_renderer.h"
#include "../core/z_content_pack.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Draw a deterministic PrimitiveAsset item into rect (no heap allocation, no randomness) */
void z_prim_draw_item(z_canvas_t *c, z_rect_t rect, const z_item_def_t *item, bool owned);

/* Draw unowned catalogue silhouette + pattern */
void z_prim_draw_item_silhouette(z_canvas_t *c, z_rect_t rect, const z_item_def_t *item);

/* Draw reveal frame (frame_idx 0..item->reveal_frames-1); final frame = reveal_frames-1 */
void z_prim_draw_reveal_frame(z_canvas_t *c, z_rect_t rect, const z_item_def_t *item,
                              uint8_t frame_idx, bool power_saver_final);

/* Draw achievement badge (48x48 or 64x64) */
void z_prim_draw_badge(z_canvas_t *c, z_rect_t rect, uint8_t badge_id,
                       uint8_t tier, const char *label_num);

/* Draw a clean editorial 5-theme room backdrop (background + structure layers) */
void z_prim_draw_room_backdrop(z_canvas_t *c, z_rect_t room_rect, uint8_t theme_index, bool has_unique);

#ifdef __cplusplus
}
#endif
