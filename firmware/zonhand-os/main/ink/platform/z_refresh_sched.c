/* SPDX-License-Identifier: Apache-2.0 */
#include "z_refresh_sched.h"

#include <string.h>

void z_refresh_sched_init(z_refresh_sched_t *sched) {
    if (!sched) return;
    memset(sched, 0, sizeof(*sched));
    sched->full_threshold = 6;
    sched->min_partial_area_px = 64; /* tiny <8x8 overhead merges or promotes cleanly */
}

void z_refresh_sched_set_policy(z_refresh_sched_t *sched, bool power_saver, bool reduced_motion) {
    if (!sched) return;
    sched->power_saver = power_saver;
    sched->reduced_motion = reduced_motion;
}

void z_refresh_sched_set_reader_active(z_refresh_sched_t *sched, bool reader_active) {
    if (!sched) return;
    sched->reader_active = reader_active;
}

z_rect_t z_refresh_sched_align_epdiy(z_rect_t r, int col_align_px, int max_w, int max_h) {
    if (r.w <= 0 || r.h <= 0) return (z_rect_t){0, 0, 0, 0};
    if (col_align_px <= 1) col_align_px = 1;
    int x0 = (r.x / col_align_px) * col_align_px;
    int x1 = ((r.x + r.w + col_align_px - 1) / col_align_px) * col_align_px;
    z_rect_t out = {x0, r.y, x1 - x0, r.h};
    return z_rect_clamp(out, max_w, max_h);
}

void z_refresh_sched_add_dirty(z_refresh_sched_t *sched, z_rect_t rect) {
    if (!sched || rect.w <= 0 || rect.h <= 0) return;
    z_display_profile_t p = z_target_display_profile();
    /* Expand 1px for contour per spec §3.9 */
    z_rect_t expanded = {rect.x - 1, rect.y - 1, rect.w + 2, rect.h + 2};
    expanded = z_rect_clamp(expanded, p.width_px, p.height_px);
    if (expanded.w <= 0 || expanded.h <= 0) return;

    /* Merge with any intersecting existing rect, then collapse cascading intersections */
    for (int i = 0; i < sched->count; ++i) {
        if (z_rect_intersects(sched->rects[i], expanded)) {
            expanded = z_rect_union(sched->rects[i], expanded);
            sched->rects[i] = sched->rects[sched->count - 1];
            sched->count--;
            i = -1;
        }
    }

    if (sched->count < Z_MAX_DIRTY_RECTS) {
        sched->rects[sched->count++] = expanded;
    } else {
        /* Cap reached: fold into slot 0 union */
        sched->rects[0] = z_rect_union(sched->rects[0], expanded);
    }
}

void z_refresh_sched_clear_dirty(z_refresh_sched_t *sched) {
    if (!sched) return;
    sched->count = 0;
}

z_port_status_t z_refresh_sched_flush(z_refresh_sched_t *sched, z_display_port_t *port,
                                      const z_display_frame_t *frame, z_refresh_mode_t requested_mode) {
    if (!sched || !port || !frame || !port->submit_frame) return Z_PORT_ERR_INVALID;
    if (sched->count == 0) return Z_PORT_OK;

    z_display_caps_t caps = port->capabilities(port);
    z_rect_t combined = sched->rects[0];
    for (int i = 1; i < sched->count; ++i) {
        combined = z_rect_union(combined, sched->rects[i]);
    }
    combined = z_refresh_sched_align_epdiy(combined, caps.col_align_px, caps.width_px, caps.height_px);

    z_refresh_mode_t mode = requested_mode;
    if (!caps.supports_partial) {
        mode = Z_REFRESH_FULL_GC16;
    } else if (mode != Z_REFRESH_FULL_GC16) {
        int area = combined.w * combined.h;
        if (area < sched->min_partial_area_px && sched->partial_since_full > 0) {
            /* Tiny rect below overhead threshold: wait/promote if due */
            if (sched->partial_since_full >= sched->full_threshold) {
                mode = Z_REFRESH_FULL_GC16;
            }
        }
        if (sched->partial_since_full >= sched->full_threshold) {
            mode = Z_REFRESH_FULL_GC16;
        }
    }

    z_display_frame_t sub = *frame;
    sub.dirty = (mode == Z_REFRESH_FULL_GC16) ? (z_rect_t){0, 0, caps.width_px, caps.height_px} : combined;

    z_port_status_t st = Z_PORT_OK;
    if (port->begin_frame) st = port->begin_frame(port, sub.dirty, mode);
    if (st == Z_PORT_OK) st = port->submit_frame(port, &sub, mode);
    if (st == Z_PORT_OK && port->wait_ready) st = port->wait_ready(port, 4000u);

    if (st == Z_PORT_OK) {
        if (mode == Z_REFRESH_FULL_GC16) sched->partial_since_full = 0;
        else sched->partial_since_full++;
    }
    sched->count = 0;
    return st;
}

bool z_refresh_sched_should_skip_reveal_frames(const z_refresh_sched_t *sched) {
    if (!sched) return true;
    return sched->power_saver || sched->reduced_motion ||
           sched->partial_since_full >= sched->full_threshold;
}
