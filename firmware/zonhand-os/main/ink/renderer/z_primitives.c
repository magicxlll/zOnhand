/* SPDX-License-Identifier: Apache-2.0 */
#include "z_primitives.h"

#include <stdio.h>
#include <string.h>

/* Distinct geometric silhouette families mapped deterministically by item->slot + recipe_id */
typedef enum {
    SHAPE_BOOK_OPEN = 0,
    SHAPE_CUP_VESSEL,
    SHAPE_LAMP_LIGHT,
    SHAPE_CLOCK_GAUGE,
    SHAPE_WINDOW_FRAME,
    SHAPE_PEN_TOOL,
    SHAPE_LEAF_PLANT,
    SHAPE_CARD_STAMP,
    SHAPE_FURNITURE_SHELF,
    SHAPE_TRAIN_CASE,
} z_prim_shape_t;

static z_prim_shape_t shape_for_item(const z_item_def_t *item) {
    if (!item) return SHAPE_CARD_STAMP;
    const char *id = item->id ? item->id : "";
    if (strstr(id, "pencil") || strstr(id, "pen") || strstr(id, "ruler") || strstr(id, "shears"))
        return SHAPE_PEN_TOOL;
    if (strstr(id, "tea") || strstr(id, "cup") || strstr(id, "kettle") || strstr(id, "jar") ||
        strstr(id, "ink_bottle") || strstr(id, "pot") || strstr(id, "can"))
        return SHAPE_CUP_VESSEL;
    if (strstr(id, "lamp") || strstr(id, "umbrella") || strstr(id, "bell") || strstr(id, "fan"))
        return SHAPE_LAMP_LIGHT;
    if (strstr(id, "watch") || strstr(id, "clock") || strstr(id, "radio") || strstr(id, "magnifying") ||
        strstr(id, "glasses") || strstr(id, "register") || strstr(id, "vending"))
        return SHAPE_CLOCK_GAUGE;
    if (strstr(id, "window") || strstr(id, "platform") || strstr(id, "corridor") || strstr(id, "stop") ||
        strstr(id, "train_0017") || strstr(id, "library_that_stays_lit") || strstr(id, "garden_never"))
        return SHAPE_WINDOW_FRAME;
    if (strstr(id, "leaf") || strstr(id, "flower") || strstr(id, "tree") || strstr(id, "seed") ||
        strstr(id, "butterfly") || strstr(id, "nest"))
        return SHAPE_LEAF_PLANT;
    if (strstr(id, "chair") || strstr(id, "shelf") || strstr(id, "table") || strstr(id, "bookcase") ||
        strstr(id, "stool") || strstr(id, "bench") || strstr(id, "bridge") || strstr(id, "ladder") ||
        strstr(id, "seat") || strstr(id, "carriage") || strstr(id, "rack"))
        return SHAPE_FURNITURE_SHELF;
    if (strstr(id, "notebook") || strstr(id, "book") || strstr(id, "catalogue") || strstr(id, "ledger") ||
        strstr(id, "bookmark") || strstr(id, "typewriter") || strstr(id, "letterpress"))
        return SHAPE_BOOK_OPEN;
    if (strstr(id, "suitcase") || strstr(id, "coat") || strstr(id, "shoes") || strstr(id, "pillow") ||
        strstr(id, "blanket") || strstr(id, "scarf") || strstr(id, "tray"))
        return SHAPE_TRAIN_CASE;
    return SHAPE_CARD_STAMP;
}

static void draw_rarity_frame(z_canvas_t *c, z_rect_t r, z_rarity_t rarity, bool owned) {
    if (!owned) {
        z_canvas_draw_rect(c, r, 1, Z_INK_FADED);
        return;
    }
    switch (rarity) {
        case Z_RARITY_COMMON:
            z_canvas_draw_rect(c, r, 1, Z_INK_SECONDARY);
            break;
        case Z_RARITY_FINE:
            z_canvas_draw_rect(c, r, 2, Z_INK_PRIMARY);
            break;
        case Z_RARITY_RARE:
            z_canvas_draw_rect(c, r, 2, Z_INK_PRIMARY);
            z_canvas_draw_rect(c, (z_rect_t){r.x + 3, r.y + 3, r.w - 6, r.h - 6}, 1, Z_INK_SECONDARY);
            break;
        case Z_RARITY_HEIRLOOM:
        case Z_RARITY_UNIQUE: {
            /* Bookplate notched/bracketed frame (4px notch feel) + offset shadow */
            z_canvas_fill_rect(c, (z_rect_t){r.x + 2, r.y + r.h, r.w, 2}, Z_INK_PRIMARY);
            z_canvas_fill_rect(c, (z_rect_t){r.x + r.w, r.y + 2, 2, r.h}, Z_INK_PRIMARY);
            z_canvas_draw_rect(c, r, 2, Z_INK_PRIMARY);
            int cl = 8;
            z_canvas_fill_rect(c, (z_rect_t){r.x, r.y, cl, cl}, Z_INK_PRIMARY);
            z_canvas_fill_rect(c, (z_rect_t){r.x + r.w - cl, r.y, cl, cl}, Z_INK_PRIMARY);
            z_canvas_fill_rect(c, (z_rect_t){r.x, r.y + r.h - cl, cl, cl}, Z_INK_PRIMARY);
            z_canvas_fill_rect(c, (z_rect_t){r.x + r.w - cl, r.y + r.h - cl, cl, cl}, Z_INK_PRIMARY);
            if (rarity == Z_RARITY_UNIQUE) {
                z_canvas_draw_rect(c, (z_rect_t){r.x + 4, r.y + 4, r.w - 8, r.h - 8}, 1, Z_INK_PRIMARY);
            }
            break;
        }
    }
}

static void draw_shape_core(z_canvas_t *c, z_rect_t box, const z_item_def_t *item,
                            bool owned, uint8_t detail_stage) {
    int cx = box.x + box.w / 2;
    int cy = box.y + box.h / 2;
    int s = (box.w < box.h ? box.w : box.h) - 12;
    if (s < 18) s = 18;
    int h = s / 2;

    uint8_t fg = owned ? Z_INK_PRIMARY : Z_INK_SECONDARY;
    z_prim_shape_t shape = shape_for_item(item);

    if (!owned) {
        z_canvas_hatch_fill(c, (z_rect_t){cx - h, cy - h, s, s}, Z_HATCH_DIAGONAL_4PX, Z_INK_FADED);
    }

    switch (shape) {
        case SHAPE_BOOK_OPEN: {
            z_rect_t left_p = {cx - h, cy - (h * 3) / 4, h - 1, (s * 3) / 4};
            z_rect_t right_p = {cx + 1, cy - (h * 3) / 4, h - 1, (s * 3) / 4};
            if (!owned) {
                z_canvas_fill_rect(c, left_p, Z_INK_FADED);
                z_canvas_fill_rect(c, right_p, Z_INK_FADED);
            } else {
                z_canvas_fill_rect(c, left_p, Z_INK_PAPER);
                z_canvas_fill_rect(c, right_p, Z_INK_PAPER);
                z_canvas_draw_rect(c, left_p, 2, fg);
                z_canvas_draw_rect(c, right_p, 2, fg);
                if (detail_stage >= 1) {
                    z_canvas_draw_line(c, left_p.x + 4, cy - 4, left_p.x + left_p.w - 4, cy - 4, 1, fg);
                    z_canvas_draw_line(c, right_p.x + 4, cy, right_p.x + right_p.w - 4, cy, 1, fg);
                }
            }
            break;
        }
        case SHAPE_CUP_VESSEL: {
            z_point_t body[4] = {
                {cx - h / 2 - 4, cy - h / 3},
                {cx + h / 2 + 4, cy - h / 3},
                {cx + h / 2, cy + h / 2},
                {cx - h / 2, cy + h / 2},
            };
            z_canvas_draw_polygon(c, body, 4, !owned, 2, fg);
            z_canvas_draw_rect(c, (z_rect_t){cx + h / 2 + 2, cy - 4, 7, 12}, 2, fg);
            if (owned && detail_stage >= 1) {
                z_canvas_draw_line(c, cx - 4, cy - h / 3 - 8, cx - 2, cy - h / 3 - 3, 1, fg);
                z_canvas_draw_line(c, cx + 4, cy - h / 3 - 9, cx + 6, cy - h / 3 - 3, 1, fg);
            }
            break;
        }
        case SHAPE_LAMP_LIGHT: {
            z_point_t shade[4] = {
                {cx - h / 3, cy - h / 2},
                {cx + h / 3, cy - h / 2},
                {cx + (h * 2) / 3, cy},
                {cx - (h * 2) / 3, cy},
            };
            z_canvas_draw_polygon(c, shade, 4, !owned, 2, fg);
            z_canvas_draw_line(c, cx, cy, cx, cy + h / 2, 2, fg);
            z_canvas_fill_rect(c, (z_rect_t){cx - h / 2, cy + h / 2, s / 2, 3}, fg);
            if (owned && detail_stage >= 1) {
                z_canvas_dot_fill(c, (z_rect_t){cx - h / 2, cy + 2, s / 2, h / 2 - 3}, Z_DOT_SPARSE_4X4, Z_INK_SECONDARY);
            }
            break;
        }
        case SHAPE_CLOCK_GAUGE: {
            z_point_t oct[8] = {
                {cx - h / 3, cy - (h * 2) / 3}, {cx + h / 3, cy - (h * 2) / 3},
                {cx + (h * 2) / 3, cy - h / 3}, {cx + (h * 2) / 3, cy + h / 3},
                {cx + h / 3, cy + (h * 2) / 3}, {cx - h / 3, cy + (h * 2) / 3},
                {cx - (h * 2) / 3, cy + h / 3}, {cx - (h * 2) / 3, cy - h / 3},
            };
            z_canvas_draw_polygon(c, oct, 8, !owned, 2, fg);
            if (owned) {
                z_canvas_draw_line(c, cx, cy, cx, cy - h / 2 + 2, 2, fg);
                z_canvas_draw_line(c, cx, cy, cx + h / 3, cy + 2, 2, fg);
            }
            break;
        }
        case SHAPE_WINDOW_FRAME: {
            z_rect_t wbox = {cx - (h * 3) / 4, cy - (h * 3) / 4, (s * 3) / 4, (s * 3) / 4};
            if (!owned) {
                z_canvas_fill_rect(c, wbox, Z_INK_FADED);
            } else {
                z_canvas_draw_rect(c, wbox, 2, fg);
                z_canvas_draw_line(c, cx, wbox.y, cx, wbox.y + wbox.h - 1, 1, fg);
                z_canvas_draw_line(c, wbox.x, cy, wbox.x + wbox.w - 1, cy, 1, fg);
                if (detail_stage >= 1) {
                    z_canvas_hatch_fill(c, (z_rect_t){wbox.x + 2, wbox.y + 2, wbox.w / 2 - 3, wbox.h / 2 - 3},
                                        Z_HATCH_DIAGONAL_4PX, Z_INK_SECONDARY);
                }
            }
            break;
        }
        case SHAPE_PEN_TOOL: {
            z_point_t pen[4] = {
                {cx - h / 2, cy + h / 2},
                {cx + h / 3, cy - h / 2},
                {cx + h / 2, cy - h / 3},
                {cx - h / 3, cy + h / 2},
            };
            z_canvas_draw_polygon(c, pen, 4, true, 1, fg);
            if (owned && detail_stage >= 1) {
                z_canvas_draw_line(c, cx - h / 2, cy + h / 2 + 3, cx + h / 2, cy + h / 2 + 3, 1, fg);
            }
            break;
        }
        case SHAPE_LEAF_PLANT: {
            z_point_t leaf[4] = {
                {cx, cy - (h * 3) / 4},
                {cx + h / 2, cy},
                {cx, cy + (h * 2) / 3},
                {cx - h / 2, cy},
            };
            z_canvas_draw_polygon(c, leaf, 4, !owned, 2, fg);
            if (owned) {
                z_canvas_draw_line(c, cx, cy - h / 2, cx, cy + (h * 2) / 3 + 3, 1, fg);
                if (detail_stage >= 1) {
                    z_canvas_draw_line(c, cx, cy - 2, cx + h / 4, cy - 6, 1, fg);
                    z_canvas_draw_line(c, cx, cy + 3, cx - h / 4, cy - 1, 1, fg);
                }
            }
            break;
        }
        case SHAPE_FURNITURE_SHELF: {
            z_rect_t top = {cx - (h * 4) / 5, cy - h / 3, (s * 4) / 5, 6};
            z_canvas_fill_rect(c, top, fg);
            z_canvas_fill_rect(c, (z_rect_t){top.x + 4, top.y + 6, 4, h / 2 + 6}, fg);
            z_canvas_fill_rect(c, (z_rect_t){top.x + top.w - 8, top.y + 6, 4, h / 2 + 6}, fg);
            if (owned && detail_stage >= 1) {
                z_canvas_draw_rect(c, (z_rect_t){top.x + 10, top.y - 10, 8, 10}, 1, fg);
                z_canvas_draw_rect(c, (z_rect_t){top.x + 20, top.y - 12, 7, 12}, 1, fg);
            }
            break;
        }
        case SHAPE_TRAIN_CASE: {
            z_rect_t cbox = {cx - (h * 3) / 4, cy - h / 2, (s * 3) / 4, s / 2 + 2};
            if (!owned) {
                z_canvas_fill_rect(c, cbox, Z_INK_FADED);
            } else {
                z_canvas_draw_rect(c, cbox, 2, fg);
                z_canvas_draw_rect(c, (z_rect_t){cx - 8, cbox.y - 5, 16, 5}, 1, fg);
                if (detail_stage >= 1) {
                    z_canvas_draw_line(c, cbox.x + 6, cbox.y, cbox.x + 6, cbox.y + cbox.h - 1, 1, fg);
                    z_canvas_draw_line(c, cbox.x + cbox.w - 6, cbox.y, cbox.x + cbox.w - 6, cbox.y + cbox.h - 1, 1, fg);
                }
            }
            break;
        }
        case SHAPE_CARD_STAMP:
        default: {
            z_rect_t card = {cx - (h * 3) / 4, cy - h / 2, (s * 3) / 4, s / 2 + 4};
            if (!owned) {
                z_canvas_fill_rect(c, card, Z_INK_FADED);
            } else {
                z_canvas_draw_rect(c, card, 2, fg);
                z_canvas_draw_line(c, card.x + 5, card.y + 7, card.x + card.w - 5, card.y + 7, 1, fg);
                if (detail_stage >= 1) {
                    z_canvas_draw_line(c, card.x + 5, card.y + 13, card.x + card.w - 9, card.y + 13, 1, fg);
                }
            }
            break;
        }
    }

    /* Rarity texture layers (Spec §7.5) */
    if (owned) {
        if (item->rarity == Z_RARITY_COMMON) {
            z_canvas_hatch_fill(c, (z_rect_t){box.x + 4, box.y + box.h - 8, box.w - 8, 4},
                                Z_HATCH_DIAGONAL_4PX, Z_INK_SECONDARY);
        } else if (item->rarity == Z_RARITY_FINE) {
            z_canvas_hatch_fill(c, (z_rect_t){box.x + 4, box.y + box.h - 10, box.w - 8, 6},
                                Z_HATCH_DIAGONAL_4PX, Z_INK_SECONDARY);
        } else if (item->rarity >= Z_RARITY_RARE) {
            z_canvas_hatch_fill(c, (z_rect_t){box.x + 4, box.y + box.h - 10, (box.w - 10) / 2, 6},
                                Z_HATCH_CROSS_4PX, Z_INK_SECONDARY);
            z_canvas_dot_fill(c, (z_rect_t){box.x + box.w / 2, box.y + box.h - 10, (box.w - 10) / 2, 6},
                              Z_DOT_SPARSE_4X4, Z_INK_PRIMARY);
        }
    }
}

void z_prim_draw_item(z_canvas_t *c, z_rect_t rect, const z_item_def_t *item, bool owned) {
    if (!c || !item || rect.w <= 8 || rect.h <= 8) return;
    draw_rarity_frame(c, rect, item->rarity, owned);
    draw_shape_core(c, rect, item, owned, owned ? 2 : 0);
}

void z_prim_draw_item_silhouette(z_canvas_t *c, z_rect_t rect, const z_item_def_t *item) {
    z_prim_draw_item(c, rect, item, false);
}

void z_prim_draw_reveal_frame(z_canvas_t *c, z_rect_t rect, const z_item_def_t *item,
                              uint8_t frame_idx, bool power_saver_final) {
    if (!c || !item || rect.w <= 8 || rect.h <= 8) return;
    uint8_t max_frames = item->reveal_frames;
    if (max_frames < 2) max_frames = 2;
    if (max_frames > 5) max_frames = 5;
    uint8_t f = power_saver_final ? (uint8_t)(max_frames - 1u) : frame_idx;
    if (f >= max_frames) f = (uint8_t)(max_frames - 1u);

    z_canvas_fill_rect(c, rect, Z_INK_PAPER);
    if (f == 0) {
        /* Frame 0: sealed bookplate outline + diagonal hatch */
        z_canvas_draw_rect(c, rect, 2, Z_INK_PRIMARY);
        z_canvas_hatch_fill(c, (z_rect_t){rect.x + 6, rect.y + 6, rect.w - 12, rect.h - 12},
                            Z_HATCH_DIAGONAL_4PX, Z_INK_FADED);
        z_canvas_draw_rect(c, (z_rect_t){rect.x + rect.w / 2 - 10, rect.y + rect.h / 2 - 10, 20, 20}, 2, Z_INK_PRIMARY);
    } else if (f + 1u < max_frames) {
        /* Intermediate frames: silhouette emerges + border settles */
        draw_rarity_frame(c, rect, item->rarity, false);
        draw_shape_core(c, rect, item, f >= 2, (uint8_t)(f - 1));
    } else {
        /* Final settled frame */
        z_prim_draw_item(c, rect, item, true);
    }
}

void z_prim_draw_badge(z_canvas_t *c, z_rect_t rect, uint8_t badge_id,
                       uint8_t tier, const char *label_num) {
    if (!c || rect.w < 24 || rect.h < 24) return;
    (void)badge_id;
    bool unlocked = (tier > 0);
    z_canvas_fill_rect(c, rect, Z_INK_PAPER);
    z_canvas_draw_rect(c, rect, unlocked ? 2 : 1, unlocked ? Z_INK_PRIMARY : Z_INK_FADED);
    if (unlocked) {
        z_rect_t inner = {rect.x + 4, rect.y + 4, rect.w - 8, rect.h - 8};
        z_canvas_draw_rect(c, inner, 1, Z_INK_SECONDARY);
        if (tier >= 3) {
            z_canvas_hatch_fill(c, (z_rect_t){inner.x + 2, inner.y + 2, inner.w - 4, 6},
                                Z_HATCH_DIAGONAL_4PX, Z_INK_SECONDARY);
        }
    } else {
        z_canvas_dot_fill(c, (z_rect_t){rect.x + 4, rect.y + 4, rect.w - 8, rect.h - 8},
                          Z_DOT_SPARSE_4X4, Z_INK_FADED);
    }
    if (label_num && label_num[0]) {
        z_canvas_draw_text_utf8(c, rect.x + rect.w / 2, rect.y + rect.h / 2 + 5, 14,
                                label_num, Z_ALIGN_CENTER,
                                unlocked ? Z_INK_PRIMARY : Z_INK_SECONDARY, false);
    }
}

void z_prim_draw_room_backdrop(z_canvas_t *c, z_rect_t r, uint8_t theme_index, bool has_unique) {
    if (!c || r.w <= 16 || r.h <= 16) return;
    /* Layer 0: background */
    z_canvas_fill_rect(c, r, Z_INK_PAPER);
    z_canvas_draw_rect(c, r, 1, Z_INK_RULE);

    /* Layer 1: structure (desk/window/shelf/rail/garden lines per theme) */
    int desk_y = r.y + r.h - 54;
    z_canvas_fill_rect(c, (z_rect_t){r.x + 8, desk_y, r.w - 16, 2}, Z_INK_PRIMARY);
    z_canvas_hatch_fill(c, (z_rect_t){r.x + 8, desk_y + 2, r.w - 16, 6}, Z_HATCH_DIAGONAL_4PX, Z_INK_FADED);

    z_rect_t win = {r.x + 20, r.y + 18, 96, 84};
    if (theme_index == 0) { /* Morning desk: window + slant light */
        z_canvas_draw_rect(c, win, 1, Z_INK_SECONDARY);
        z_canvas_draw_line(c, win.x + win.w / 2, win.y, win.x + win.w / 2, win.y + win.h - 1, 1, Z_INK_RULE);
        z_canvas_draw_line(c, win.x, win.y + win.h / 2, win.x + win.w - 1, win.y + win.h / 2, 1, Z_INK_RULE);
    } else if (theme_index == 1) { /* Rain library: window + diagonal rain hatch */
        z_canvas_draw_rect(c, win, 2, Z_INK_PRIMARY);
        z_canvas_hatch_fill(c, (z_rect_t){win.x + 3, win.y + 3, win.w - 6, win.h - 6},
                            Z_HATCH_DIAGONAL_4PX, Z_INK_SECONDARY);
    } else if (theme_index == 2) { /* Old bookshop: wall shelves */
        z_canvas_draw_line(c, r.x + 18, r.y + 42, r.x + 180, r.y + 42, 2, Z_INK_PRIMARY);
        z_canvas_draw_line(c, r.x + 18, r.y + 88, r.x + 180, r.y + 88, 2, Z_INK_PRIMARY);
        for (int i = 0; i < 6; ++i) {
            z_canvas_draw_rect(c, (z_rect_t){r.x + 24 + i * 16, r.y + 20, 12, 22}, 1, Z_INK_SECONDARY);
        }
    } else if (theme_index == 3) { /* Night train: carriage arch window + stars */
        z_canvas_draw_rect(c, win, 2, Z_INK_PRIMARY);
        z_canvas_fill_rect(c, (z_rect_t){win.x + 4, win.y + 4, win.w - 8, win.h - 8}, Z_INK_PRIMARY);
        z_canvas_fill_rect(c, (z_rect_t){win.x + 18, win.y + 20, 2, 2}, Z_INK_PAPER);
        z_canvas_fill_rect(c, (z_rect_t){win.x + 58, win.y + 14, 2, 2}, Z_INK_PAPER);
        z_canvas_fill_rect(c, (z_rect_t){win.x + 74, win.y + 42, 2, 2}, Z_INK_PAPER);
    } else { /* Between pages garden: stone arch + trellis dots */
        z_canvas_draw_rect(c, win, 1, Z_INK_PRIMARY);
        z_canvas_dot_fill(c, (z_rect_t){win.x + 4, win.y + 4, win.w - 8, win.h - 8},
                          Z_DOT_SPARSE_4X4, Z_INK_SECONDARY);
    }

    if (has_unique) {
        /* Unique theme-level architectural border detail */
        z_canvas_draw_rect(c, (z_rect_t){r.x + 4, r.y + 4, r.w - 8, r.h - 8}, 1, Z_INK_PRIMARY);
    }
}
