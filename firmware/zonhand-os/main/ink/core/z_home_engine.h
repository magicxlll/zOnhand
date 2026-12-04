/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "../platform/z_display_profile.h"
#include "../renderer/z_renderer.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    Z_HERO_EMPTY_INVITATION = 0,
    Z_HERO_ACTIVE_BOOK,
    Z_HERO_PINNED_BOOK,
    Z_HERO_RECENT_OPENED,
    Z_HERO_RECENT_COMPLETED,
} z_hero_source_t;

typedef struct {
    char path[288];
    char title[128];
    char author[128];
    uint8_t progress_pct;
    uint16_t chapter_num;
    bool completed;
    bool active;
    bool pinned;
    const uint8_t *cover_4bpp; /* Optional preprocessed 4bpp cover pixels (cover_w x cover_h) */
    int cover_w;
    int cover_h;
} z_book_summary_t;

typedef struct {
    z_hero_source_t source;
    z_book_summary_t book;
    const char *status_label;
} z_hero_selection_t;

typedef struct {
    bool quiet_mode;
    bool power_saver;
    bool reduced_motion;
    bool has_pending_pack;
    bool has_ink_space_new;
    char clock_str[8];
    char status_note[48];
} z_home_render_opts_t;

/* Select hero strictly per Spec §6.3: active -> pinned -> most_recent_opened -> most_recent_completed -> empty */
z_hero_selection_t z_home_select_hero(const z_book_summary_t *books, int count,
                                      const char *active_path, const char *pinned_path);

/* CoverPipeline helper (outside Reader): grayscale + 4x4 ordered Bayer dither into packed 1bpp or 4bpp */
void z_cover_pipeline_dither_gray_to_4bpp(const uint8_t *src_gray8, int src_w, int src_h,
                                          uint8_t *dst_4bpp, int dst_w, int dst_h);

/* Draw Hero cover with 2px bookplate frame & offset hatch shadow; NEVER overlays text on artwork covers */
void z_home_draw_hero_cover(z_canvas_t *c, z_rect_t cover_rect,
                            const z_book_summary_t *book, bool has_artwork);

/* Resolve fixed room slot rects (4 item slots + 2 badge slots) within ROOM rect */
void z_home_resolve_room_slots(z_rect_t room_rect, z_rect_t item_slots[4], z_rect_t badge_slots[2]);

/* Draw full Spec §6 684x1216 Home screen onto canvas (bounded <= 6 layers, safe above nav) */
void z_home_render(z_canvas_t *c, const z_hero_selection_t *hero, const z_home_render_opts_t *opts);

#ifdef __cplusplus
}
#endif
