/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "../core/z_luck_engine.h"
#include "../renderer/z_renderer.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int mode;         /* 0 = 100 Vật phẩm (5 chủ đề), 1 = 6 Huy chương */
    int theme_idx;    /* 0..4 */
    int page;         /* 0..2 (8 items per page -> 8 + 8 + 4 = 20 per theme) */
    int equip_slot;   /* 0..3 */
    char notice[80];
} z_gallery_ui_state_t;

typedef enum {
    Z_LUCK_STAGE_SEALED = 0,
    Z_LUCK_STAGE_REVEALING = 1,
    Z_LUCK_STAGE_REVEALED = 2,
} z_luck_stage_t;

typedef struct {
    z_luck_stage_t stage;
    z_luck_roll_result_t last_roll;
    uint8_t reveal_frame;
    int64_t next_frame_ms;
    int equip_slot;
    char notice[80];
} z_luck_ui_state_t;

void z_ink_gallery_render(z_canvas_t *c, const z_gallery_ui_state_t *ui);
bool z_ink_gallery_handle_tap(z_gallery_ui_state_t *ui, int x, int y,
                              uint64_t wall_ms, uint64_t mono_ms, bool *out_back);

void z_ink_luck_desk_render(z_canvas_t *c, const z_luck_ui_state_t *ui, bool power_saver);
bool z_ink_luck_desk_handle_tap(z_luck_ui_state_t *ui, int x, int y,
                                uint64_t wall_ms, uint64_t mono_ms,
                                bool power_saver, bool *out_back);

void z_ink_recovery_render_overlay(z_canvas_t *c);
bool z_ink_recovery_handle_tap(int x, int y, bool *out_reset_done);

#ifdef __cplusplus
}
#endif
