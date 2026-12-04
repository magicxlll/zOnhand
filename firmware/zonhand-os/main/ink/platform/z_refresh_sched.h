/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "z_display_port.h"
#include "z_display_profile.h"

#ifdef __cplusplus
extern "C" {
#endif

#define Z_MAX_DIRTY_RECTS 8

typedef struct {
    z_rect_t rects[Z_MAX_DIRTY_RECTS];
    int count;
    int partial_since_full;
    int full_threshold;
    int min_partial_area_px;
    bool power_saver;
    bool reduced_motion;
    bool reader_active;
} z_refresh_sched_t;

void z_refresh_sched_init(z_refresh_sched_t *sched);
void z_refresh_sched_set_policy(z_refresh_sched_t *sched, bool power_saver, bool reduced_motion);
void z_refresh_sched_set_reader_active(z_refresh_sched_t *sched, bool reader_active);

/* Add dirty rect: expands 1px for contour, clamps to screen, unions overlapping rects, caps at 8 */
void z_refresh_sched_add_dirty(z_refresh_sched_t *sched, z_rect_t rect);
void z_refresh_sched_clear_dirty(z_refresh_sched_t *sched);

/* Align a rect to EPDiy column boundary (32px) */
z_rect_t z_refresh_sched_align_epdiy(z_rect_t r, int col_align_px, int max_w, int max_h);

/* Decide mode and submit accumulated dirty rects through port; resets pending dirty list */
z_port_status_t z_refresh_sched_flush(z_refresh_sched_t *sched, z_display_port_t *port,
                                      const z_display_frame_t *frame, z_refresh_mode_t requested_mode);

/* Should multi-frame reveal skip directly to fallback_final_frame? */
bool z_refresh_sched_should_skip_reveal_frames(const z_refresh_sched_t *sched);

#ifdef __cplusplus
}
#endif
