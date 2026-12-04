/* SPDX-License-Identifier: Apache-2.0 */
#include "z_home_engine.h"
#include "z_achievement.h"
#include "z_content_pack.h"
#include "z_store.h"
#include "../renderer/z_font_service.h"
#include "../renderer/z_primitives.h"

#include <stdio.h>
#include <string.h>

static const uint8_t k_bayer4x4[4][4] = {
    {  0,  8,  2, 10 },
    { 12,  4, 14,  6 },
    {  3, 11,  1,  9 },
    { 15,  7, 13,  5 },
};

z_hero_selection_t z_home_select_hero(const z_book_summary_t *books, int count,
                                      const char *active_path, const char *pinned_path) {
    z_hero_selection_t sel = {0};
    sel.source = Z_HERO_EMPTY_INVITATION;
    sel.status_label = "chưa có sách";

    if (!books || count <= 0) return sel;

    if (active_path && active_path[0]) {
        for (int i = 0; i < count; ++i) {
            if (strcmp(books[i].path, active_path) == 0) {
                sel.source = Z_HERO_ACTIVE_BOOK;
                sel.book = books[i];
                sel.book.active = true;
                sel.status_label = books[i].completed ? "đã hoàn thành" : "đang đọc";
                return sel;
            }
        }
    }
    if (pinned_path && pinned_path[0]) {
        for (int i = 0; i < count; ++i) {
            if (strcmp(books[i].path, pinned_path) == 0) {
                sel.source = Z_HERO_PINNED_BOOK;
                sel.book = books[i];
                sel.book.pinned = true;
                sel.status_label = books[i].completed ? "đã hoàn thành · ghim" : "đã ghim";
                return sel;
            }
        }
    }
    for (int i = 0; i < count; ++i) {
        if (!books[i].completed) {
            sel.source = Z_HERO_RECENT_OPENED;
            sel.book = books[i];
            sel.status_label = "đang đọc";
            return sel;
        }
    }
    for (int i = 0; i < count; ++i) {
        if (books[i].completed) {
            sel.source = Z_HERO_RECENT_COMPLETED;
            sel.book = books[i];
            sel.status_label = "đã hoàn thành";
            return sel;
        }
    }
    sel.source = Z_HERO_RECENT_OPENED;
    sel.book = books[0];
    sel.status_label = "đang đọc";
    return sel;
}

void z_cover_pipeline_dither_gray_to_4bpp(const uint8_t *src_gray8, int src_w, int src_h,
                                          uint8_t *dst_4bpp, int dst_w, int dst_h) {
    if (!src_gray8 || !dst_4bpp || src_w <= 0 || src_h <= 0 || dst_w <= 0 || dst_h <= 0) return;

    /* Aspect-preserving center crop */
    int crop_w = src_w;
    int crop_h = src_h;
    if ((int64_t)src_w * dst_h > (int64_t)dst_w * src_h) {
        crop_w = (int)(((int64_t)src_h * dst_w) / dst_h);
    } else {
        crop_h = (int)(((int64_t)src_w * dst_h) / dst_w);
    }
    if (crop_w < 1) crop_w = 1;
    if (crop_h < 1) crop_h = 1;
    int ox = (src_w - crop_w) / 2;
    int oy = (src_h - crop_h) / 2;

    for (int dy = 0; dy < dst_h; ++dy) {
        int sy = oy + (dy * crop_h) / dst_h;
        if (sy >= src_h) sy = src_h - 1;
        for (int dx = 0; dx < dst_w; ++dx) {
            int sx = ox + (dx * crop_w) / dst_w;
            if (sx >= src_w) sx = src_w - 1;
            uint8_t g = src_gray8[sy * src_w + sx];
            /* Quantize to 4-level ordered dither (0, 5, 10, 15) */
            int level = (g * 3 + k_bayer4x4[dy & 3][dx & 3] * 15 / 16) / 255;
            if (level < 0) level = 0;
            if (level > 3) level = 3;
            uint8_t nib = (uint8_t)(level * 5);
            int idx = dy * ((dst_w + 1) / 2) + (dx >> 1);
            if (dx & 1) dst_4bpp[idx] = (uint8_t)((dst_4bpp[idx] & 0x0Fu) | (nib << 4));
            else dst_4bpp[idx] = (uint8_t)((dst_4bpp[idx] & 0xF0u) | nib);
        }
    }
}

void z_home_draw_hero_cover(z_canvas_t *c, z_rect_t cover_rect,
                            const z_book_summary_t *book, bool has_artwork) {
    if (!c) return;
    /* Offset hatch shadow (no blur) */
    z_canvas_hatch_fill(c, (z_rect_t){cover_rect.x + 6, cover_rect.y + 6, cover_rect.w, cover_rect.h},
                        Z_HATCH_DIAGONAL_4PX, Z_INK_SECONDARY);
    z_canvas_fill_rect(c, cover_rect, Z_INK_PAPER);

    if (has_artwork && book && book->cover_4bpp && book->cover_w > 0 && book->cover_h > 0) {
        int bw = book->cover_w < cover_rect.w - 4 ? book->cover_w : cover_rect.w - 4;
        int bh = book->cover_h < cover_rect.h - 4 ? book->cover_h : cover_rect.h - 4;
        z_canvas_draw_bitmap_native_format(
            c, cover_rect.x + (cover_rect.w - bw) / 2, cover_rect.y + (cover_rect.h - bh) / 2,
            bw, bh, (book->cover_w + 1) / 2, Z_PIXEL_4BPP_EPDIY, book->cover_4bpp);
        /* Spec §6.3: NEVER overlay text onto artwork cover */
        z_canvas_draw_rect(c, cover_rect, 2, Z_INK_PRIMARY);
        return;
    }

    /* Clean typographic bookplate fallback cover */
    z_canvas_draw_rect(c, cover_rect, 2, Z_INK_PRIMARY);
    z_canvas_draw_rect(c, (z_rect_t){cover_rect.x + 8, cover_rect.y + 8,
                                     cover_rect.w - 16, cover_rect.h - 16}, 1, Z_INK_RULE);
    z_canvas_hatch_fill(c, (z_rect_t){cover_rect.x + 14, cover_rect.y + 14,
                                      cover_rect.w - 28, 36}, Z_HATCH_DIAGONAL_4PX, Z_INK_FADED);

    const char *title = (book && book->title[0]) ? book->title : "Chọn cuốn sách đầu tiên";
    z_line_range_t lines[4];
    int nlines = z_canvas_wrap_utf8(title, cover_rect.w - 36, Z_TYPE_SECTION, true, lines, 4);
    int y = cover_rect.y + cover_rect.h / 2 - (nlines * 14);
    for (int i = 0; i < nlines; ++i) {
        char line[128];
        size_t cp_len = lines[i].byte_len < sizeof(line) - 1 ? lines[i].byte_len : sizeof(line) - 1;
        memcpy(line, title + lines[i].byte_start, cp_len);
        line[cp_len] = '\0';
        z_canvas_draw_text_utf8(c, cover_rect.x + cover_rect.w / 2, y, Z_TYPE_SECTION,
                                line, Z_ALIGN_CENTER, Z_INK_PRIMARY, true);
        y += 26;
    }

    if (book && book->author[0]) {
        z_canvas_draw_line(c, cover_rect.x + 48, cover_rect.y + cover_rect.h - 56,
                           cover_rect.x + cover_rect.w - 48, cover_rect.y + cover_rect.h - 56,
                           1, Z_INK_RULE);
        char auth[64];
        snprintf(auth, sizeof(auth), "%.63s", book->author);
        z_utf8_cluster_truncate(auth, 24);
        z_canvas_draw_text_utf8(c, cover_rect.x + cover_rect.w / 2, cover_rect.y + cover_rect.h - 32,
                                Z_TYPE_META, auth, Z_ALIGN_CENTER, Z_INK_SECONDARY, false);
    }
}

void z_home_resolve_room_slots(z_rect_t room_rect, z_rect_t item_slots[4], z_rect_t badge_slots[2]) {
    int desk_y = room_rect.y + room_rect.h - 54;
    for (int i = 0; i < 4; ++i) {
        item_slots[i] = (z_rect_t){
            room_rect.x + 132 + i * 96,
            desk_y - 84,
            84,
            80
        };
    }
    badge_slots[0] = (z_rect_t){room_rect.x + room_rect.w - 116, room_rect.y + 18, 48, 48};
    badge_slots[1] = (z_rect_t){room_rect.x + room_rect.w - 62, room_rect.y + 18, 48, 48};
}

void z_home_render(z_canvas_t *c, const z_hero_selection_t *hero, const z_home_render_opts_t *opts) {
    if (!c) return;
    const z_store_state_t *st = z_store_state();
    z_home_render_opts_t def_opts = {.quiet_mode = false, .power_saver = false, .clock_str = "--:--"};
    if (!opts) opts = &def_opts;

    z_rect_t mast = z_layout_masthead_rect();
    z_rect_t hero_r = z_layout_hero_rect();
    z_rect_t cov_r = z_layout_cover_rect();
    z_rect_t meta_r = z_layout_hero_meta_rect();
    z_rect_t strip_r = z_layout_reading_strip_rect();
    z_rect_t room_r = z_layout_room_rect();

    /* Clear safe content region only (above nav refresh boundary) */
    z_canvas_fill_rect(c, (z_rect_t){0, 0, 684, z_target_display_profile().nav_refresh_end_y}, Z_INK_PAPER);

    /* 1. Masthead */
    z_canvas_draw_text_utf8(c, mast.x, mast.y + 36, Z_TYPE_DISPLAY, "zOnhand", Z_ALIGN_LEFT, Z_INK_PRIMARY, true);
    z_canvas_draw_text_utf8(c, mast.x + 134, mast.y + 34, Z_TYPE_CAPTION,
                            "thế giới sách trên tay bạn", Z_ALIGN_LEFT, Z_INK_SECONDARY, false);
    if (opts->clock_str[0]) {
        z_canvas_draw_text_utf8(c, mast.x + mast.w - 4, mast.y + 34, Z_TYPE_BODY,
                                opts->clock_str, Z_ALIGN_RIGHT, Z_INK_PRIMARY, false);
    }
    if (!opts->quiet_mode && (opts->has_pending_pack || st->sealed_tickets > 0)) {
        z_rect_t badge_box = {mast.x + mast.w - 110, mast.y + 8, 44, 44};
        z_canvas_draw_rect(c, badge_box, 1, Z_INK_PRIMARY);
        char tbuf[16];
        snprintf(tbuf, sizeof(tbuf), "P:%ld", (long)st->sealed_tickets);
        z_canvas_draw_text_utf8(c, badge_box.x + 22, badge_box.y + 27, Z_TYPE_META,
                                tbuf, Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
    }
    z_canvas_fill_rect(c, (z_rect_t){mast.x, 92, mast.w, 1}, Z_INK_RULE);
    z_canvas_fill_rect(c, (z_rect_t){mast.x, 95, mast.w, 2}, Z_INK_PRIMARY);

    /* 2. Hero Editorial */
    z_home_draw_hero_cover(c, cov_r, hero ? &hero->book : NULL,
                           hero && hero->book.cover_4bpp != NULL);

    const char *stag = (hero && hero->status_label) ? hero->status_label : "đang đọc";
    z_canvas_draw_rect(c, (z_rect_t){meta_r.x, meta_r.y, 148, 24}, 1, Z_INK_SECONDARY);
    z_canvas_draw_text_utf8(c, meta_r.x + 8, meta_r.y + 17, Z_TYPE_CAPTION, stag, Z_ALIGN_LEFT, Z_INK_PRIMARY, false);

    const char *title = (hero && hero->source != Z_HERO_EMPTY_INVITATION && hero->book.title[0])
                        ? hero->book.title : "Mở thư viện để đọc";
    z_line_range_t tlines[3];
    int tn = z_canvas_wrap_utf8(title, meta_r.w - 8, Z_TYPE_TITLE, true, tlines, 3);
    int ty = meta_r.y + 62;
    for (int i = 0; i < tn; ++i) {
        char buf[128];
        size_t len = tlines[i].byte_len < sizeof(buf) - 1 ? tlines[i].byte_len : sizeof(buf) - 1;
        memcpy(buf, title + tlines[i].byte_start, len);
        buf[len] = '\0';
        z_canvas_draw_text_utf8(c, meta_r.x, ty, Z_TYPE_TITLE, buf, Z_ALIGN_LEFT, Z_INK_PRIMARY, true);
        ty += 30;
    }

    const char *author = (hero && hero->book.author[0]) ? hero->book.author : "Tác giả ẩn danh";
    char abuf[64];
    snprintf(abuf, sizeof(abuf), "%.63s", author);
    z_utf8_cluster_truncate(abuf, 26);
    z_canvas_draw_text_utf8(c, meta_r.x, ty + 14, Z_TYPE_BODY, abuf, Z_ALIGN_LEFT, Z_INK_SECONDARY, false);

    int rule_y = ty + 32;
    if (rule_y > meta_r.y + 220) rule_y = meta_r.y + 220;
    z_canvas_fill_rect(c, (z_rect_t){meta_r.x, rule_y, meta_r.w - 8, 1}, Z_INK_RULE);

    char prog[64];
    if (hero && hero->source != Z_HERO_EMPTY_INVITATION) {
        snprintf(prog, sizeof(prog), "Đã đọc %u%% · Chương %u",
                 (unsigned)hero->book.progress_pct, (unsigned)(hero->book.chapter_num + 1u));
    } else {
        snprintf(prog, sizeof(prog), "Đọc offline trước · Pin dài ngày");
    }
    z_canvas_draw_text_utf8(c, meta_r.x, rule_y + 26, Z_TYPE_META, prog, Z_ALIGN_LEFT, Z_INK_SECONDARY, false);

    /* Primary CTA >= 44px height */
    z_rect_t cta = {meta_r.x, meta_r.y + 278, meta_r.w - 8, 48};
    z_canvas_fill_rect(c, (z_rect_t){cta.x + 2, cta.y + cta.h, cta.w, 2}, Z_INK_PRIMARY);
    z_canvas_fill_rect(c, (z_rect_t){cta.x + cta.w, cta.y + 2, 2, cta.h}, Z_INK_PRIMARY);
    z_canvas_fill_rect(c, cta, Z_INK_PRIMARY);
    z_canvas_draw_text_utf8(c, cta.x + cta.w / 2, cta.y + 30, Z_TYPE_BUTTON,
                            (hero && hero->source != Z_HERO_EMPTY_INVITATION) ? "Tiếp tục đọc" : "Mở thư viện",
                            Z_ALIGN_CENTER, Z_INK_PAPER, false);

    /* Secondary compact action row (TTS | Chia sẻ | Tóm tắt) */
    int sec_y = cta.y + 62;
    int btn_w = (meta_r.w - 24) / 3;
    const char *sec_lbls[3] = { "Nghe TTS", "Chia sẻ", "Tóm tắt" };
    for (int i = 0; i < 3; ++i) {
        z_rect_t sb = {meta_r.x + i * (btn_w + 8), sec_y, btn_w, 44};
        z_canvas_draw_rect(c, sb, 1, Z_INK_PRIMARY);
        z_canvas_draw_text_utf8(c, sb.x + sb.w / 2, sb.y + 28, Z_TYPE_META,
                                sec_lbls[i], Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
    }
    (void)hero_r;

    /* 3. Reading Strip (hidden in Quiet Mode) */
    if (!opts->quiet_mode) {
        z_canvas_draw_rect(c, strip_r, 1, Z_INK_RULE);
        char s1[32], s2[32], s3[32];
        snprintf(s1, sizeof(s1), "Mực: %ld/60", (long)st->ink);
        snprintf(s2, sizeof(s2), "Phiếu: %ld", (long)st->sealed_tickets);
        snprintf(s3, sizeof(s3), "Hôm nay: %um", (unsigned)st->today_active_mins);
        z_canvas_draw_text_utf8(c, strip_r.x + 14, strip_r.y + 34, Z_TYPE_BODY, s1, Z_ALIGN_LEFT, Z_INK_PRIMARY, false);
        z_canvas_draw_text_utf8(c, strip_r.x + 210, strip_r.y + 34, Z_TYPE_BODY, s2, Z_ALIGN_LEFT, Z_INK_PRIMARY, false);
        z_canvas_draw_text_utf8(c, strip_r.x + 390, strip_r.y + 34, Z_TYPE_BODY, s3, Z_ALIGN_LEFT, Z_INK_PRIMARY, false);

        const z_theme_def_t *th = z_content_theme(st->active_theme);
        char sub[80];
        snprintf(sub, sizeof(sub), "%s · Chuỗi %u ngày · Chạm mở Bàn Mực",
                 th ? th->name_vi : "Phòng đọc", (unsigned)st->current_streak);
        z_canvas_draw_text_utf8(c, strip_r.x + 14, strip_r.y + 66, Z_TYPE_META, sub, Z_ALIGN_LEFT, Z_INK_SECONDARY, false);
    }

    /* 4. Room / Shelf (6-layer fixed slot scene: background -> structure -> books -> items -> badges -> annotation) */
    uint8_t theme = st->active_theme < Z_THEME_COUNT ? st->active_theme : 0u;
    uint16_t uniq_idx = 0;
    bool has_uniq = false;
    for (uint16_t i = 0; i < Z_PACK_ITEM_COUNT; ++i) {
        const z_item_def_t *d = z_content_item(i);
        if (d && d->theme_index == theme && d->rarity == Z_RARITY_UNIQUE && st->item_qty[i] > 0) {
            has_uniq = true;
            uniq_idx = i;
            break;
        }
    }
    (void)uniq_idx;

    /* Layers 0 & 1: Background + Structure */
    z_prim_draw_room_backdrop(c, room_r, theme, has_uniq);

    /* Layer 2: Mini shelf books */
    for (int b = 0; b < 3; ++b) {
        z_rect_t bk = {room_r.x + 28 + b * 24, room_r.y + room_r.h - 94, 18, 40};
        z_canvas_draw_rect(c, bk, 1, Z_INK_PRIMARY);
        z_canvas_fill_rect(c, (z_rect_t){bk.x + 4, bk.y + 6, 10, 4}, Z_INK_SECONDARY);
    }

    /* Layers 3 & 4: Items + Badges in fixed slots */
    z_rect_t item_slots[4], badge_slots[2];
    z_home_resolve_room_slots(room_r, item_slots, badge_slots);
    for (int s = 0; s < 4; ++s) {
        uint16_t item_id = st->equipped_items[theme][s];
        const z_item_def_t *def = (item_id < Z_PACK_ITEM_COUNT) ? z_content_item(item_id) : NULL;
        if (def && st->item_qty[item_id] > 0) {
            z_prim_draw_item(c, item_slots[s], def, true);
        } else {
            z_canvas_dot_fill(c, item_slots[s], Z_DOT_SPARSE_4X4, Z_INK_FADED);
            z_canvas_draw_rect(c, item_slots[s], 1, Z_INK_RULE);
        }
    }
    for (int b = 0; b < 2; ++b) {
        char num[8];
        snprintf(num, sizeof(num), "B%d", b + 1);
        z_prim_draw_badge(c, badge_slots[b], (uint8_t)b, st->badge_tiers[b], num);
    }

    /* Layer 5: Annotation & Gallery / Luck Desk quick buttons */
    uint32_t owned_cnt = z_achievement_badge_value(5);
    char ann[64];
    snprintf(ann, sizeof(ann), "Tàng Thư: %u/100 · Mảnh: %ld", (unsigned)owned_cnt, (long)st->fragments);
    z_canvas_draw_text_utf8(c, room_r.x + 14, room_r.y + room_r.h - 18, Z_TYPE_META,
                            ann, Z_ALIGN_LEFT, Z_INK_PRIMARY, false);

    z_rect_t gal_btn = {room_r.x + room_r.w - 252, room_r.y + room_r.h - 44, 116, 36};
    z_rect_t luck_btn = {room_r.x + room_r.w - 128, room_r.y + room_r.h - 44, 116, 36};
    z_canvas_draw_rect(c, gal_btn, 1, Z_INK_PRIMARY);
    z_canvas_draw_text_utf8(c, gal_btn.x + gal_btn.w / 2, gal_btn.y + 24, Z_TYPE_META,
                            "Tàng Thư", Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
    z_canvas_fill_rect(c, luck_btn, Z_INK_PRIMARY);
    z_canvas_draw_text_utf8(c, luck_btn.x + luck_btn.w / 2, luck_btn.y + 24, Z_TYPE_META,
                            "Bàn Mực", Z_ALIGN_CENTER, Z_INK_PAPER, false);
}
