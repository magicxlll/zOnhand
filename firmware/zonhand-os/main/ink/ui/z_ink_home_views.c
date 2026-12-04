/* SPDX-License-Identifier: Apache-2.0 */
#include "z_ink_home_views.h"

#include <stdio.h>
#include <string.h>

#include "../core/z_achievement.h"
#include "../core/z_content_pack.h"
#include "../core/z_home_engine.h"
#include "../core/z_reward_engine.h"
#include "../core/z_store.h"
#include "../platform/z_display_profile.h"
#include "../renderer/z_font_service.h"
#include "../renderer/z_primitives.h"

static bool rect_contains(z_rect_t r, int x, int y) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

static void draw_header_bar(z_canvas_t *c, const char *title, const char *right_sub) {
    z_rect_t back = {24, 68, 76, 44};
    z_canvas_draw_rect(c, back, 1, Z_INK_PRIMARY);
    z_canvas_draw_text_utf8(c, back.x + back.w / 2, back.y + 28, Z_TYPE_BUTTON,
                            "< Về", Z_ALIGN_CENTER, Z_INK_PRIMARY, false);

    z_canvas_draw_text_utf8(c, 114, 96, Z_TYPE_TITLE, title, Z_ALIGN_LEFT, Z_INK_PRIMARY, true);
    if (right_sub && right_sub[0]) {
        z_canvas_draw_text_utf8(c, 660, 96, Z_TYPE_META, right_sub, Z_ALIGN_RIGHT, Z_INK_SECONDARY, false);
    }
    z_canvas_fill_rect(c, (z_rect_t){24, 120, 636, 1}, Z_INK_RULE);
    z_canvas_fill_rect(c, (z_rect_t){24, 123, 636, 2}, Z_INK_PRIMARY);
}

static void draw_tab_pill(z_canvas_t *c, z_rect_t r, const char *label, bool active) {
    if (active) {
        z_canvas_fill_rect(c, r, Z_INK_PRIMARY);
        z_canvas_draw_text_utf8(c, r.x + r.w / 2, r.y + (r.h + 12) / 2, Z_TYPE_BUTTON,
                                label, Z_ALIGN_CENTER, Z_INK_PAPER, false);
    } else {
        z_canvas_fill_rect(c, r, Z_INK_PAPER);
        z_canvas_draw_rect(c, r, 1, Z_INK_PRIMARY);
        z_canvas_draw_text_utf8(c, r.x + r.w / 2, r.y + (r.h + 12) / 2, Z_TYPE_BUTTON,
                                label, Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
    }
}

void z_ink_gallery_render(z_canvas_t *c, const z_gallery_ui_state_t *ui) {
    if (!c || !ui) return;
    const z_store_state_t *st = z_store_state();
    z_canvas_fill_rect(c, (z_rect_t){0, 0, 684, z_target_display_profile().nav_refresh_end_y}, Z_INK_PAPER);

    uint32_t owned_cnt = z_achievement_badge_value(5);
    char sub[48];
    snprintf(sub, sizeof(sub), "%u/100 món · %ld mảnh", (unsigned)owned_cnt, (long)st->fragments);
    draw_header_bar(c, "Tàng Thư", sub);

    /* Mode Tabs (Vật phẩm | Huy chương) */
    draw_tab_pill(c, (z_rect_t){24, 134, 314, 42}, "Vật phẩm (100)", ui->mode == 0);
    draw_tab_pill(c, (z_rect_t){346, 134, 314, 42}, "Huy chương (6x6)", ui->mode == 1);

    if (ui->mode == 0) {
        int theme = (ui->theme_idx >= 0 && ui->theme_idx < (int)Z_THEME_COUNT) ? ui->theme_idx : 0;
        /* 5 Theme pills */
        static const char *const short_themes[5] = { "Thư phòng", "Cắm trại", "Vườn Zen", "Hành tinh", "Cổ tích" };
        for (int t = 0; t < 5; ++t) {
            z_rect_t tb = {24 + t * 128, 186, 122, 38};
            draw_tab_pill(c, tb, short_themes[t], t == theme);
        }

        /* Theme action bar: [Đặt làm phòng] + Equip Slot [Ô 1..4] */
        bool is_active_theme = ((int)st->active_theme == theme);
        z_rect_t set_th_btn = {24, 232, 188, 38};
        draw_tab_pill(c, set_th_btn, is_active_theme ? "Đang dùng phòng" : "Đặt làm phòng", is_active_theme);

        z_canvas_draw_text_utf8(c, 224, 256, Z_TYPE_META, "Trang bị:", Z_ALIGN_LEFT, Z_INK_SECONDARY, false);
        for (int s = 0; s < 4; ++s) {
            z_rect_t sb = {304 + s * 88, 232, 82, 38};
            char lbl[16];
            snprintf(lbl, sizeof(lbl), "Ô %d", s + 1);
            draw_tab_pill(c, sb, lbl, ui->equip_slot == s);
        }

        /* Grid: 2 cols x 4 rows = 8 items per page (pages 0, 1, 2 -> 20 items) */
        int page = (ui->page >= 0 && ui->page <= 2) ? ui->page : 0;
        int start_local = page * 8;
        int count_on_page = (start_local + 8 <= (int)Z_ITEMS_PER_THEME) ? 8 : ((int)Z_ITEMS_PER_THEME - start_local);
        if (count_on_page < 0) count_on_page = 0;

        for (int idx = 0; idx < count_on_page; ++idx) {
            uint16_t item_idx = (uint16_t)(theme * Z_ITEMS_PER_THEME + start_local + idx);
            const z_item_def_t *def = z_content_item(item_idx);
            if (!def) continue;

            int col = idx % 2;
            int row = idx / 2;
            z_rect_t card = {24 + col * 322, 280 + row * 172, 314, 162};
            bool owned = st->item_qty[item_idx] > 0;
            int eq_slot = -1;
            for (int s = 0; s < 4; ++s) {
                if (st->equipped_items[theme][s] == item_idx) { eq_slot = s; break; }
            }

            z_canvas_fill_rect(c, card, owned ? Z_INK_PAPER : Z_INK_SOFT);
            z_canvas_draw_rect(c, card, (eq_slot >= 0) ? 2 : 1, owned ? Z_INK_PRIMARY : Z_INK_RULE);

            z_rect_t art_r = {card.x + 10, card.y + 16, 84, 84};
            if (owned) z_prim_draw_item(c, art_r, def, true);
            else z_prim_draw_item_silhouette(c, art_r, def);

            char name[48];
            snprintf(name, sizeof(name), "%s", def->name_vi);
            z_utf8_cluster_truncate(name, 22);
            z_canvas_draw_text_utf8(c, card.x + 104, card.y + 34, Z_TYPE_BODY, name,
                                    Z_ALIGN_LEFT, owned ? Z_INK_PRIMARY : Z_INK_SECONDARY, true);

            const char *rname = z_content_rarity_name(def->rarity);
            z_canvas_draw_text_utf8(c, card.x + 104, card.y + 58, Z_TYPE_META, rname,
                                    Z_ALIGN_LEFT, Z_INK_SECONDARY, false);

            char stat[48];
            if (eq_slot >= 0) {
                snprintf(stat, sizeof(stat), "Đang đặt ở Ô %d", eq_slot + 1);
            } else if (def->rarity == Z_RARITY_UNIQUE) {
                snprintf(stat, sizeof(stat), owned ? "Độc bản phòng" : "Đạt 19/20 tự mở");
            } else if (owned) {
                snprintf(stat, sizeof(stat), "×%u · Chạm đặt Ô %d", (unsigned)st->item_qty[item_idx], ui->equip_slot + 1);
            } else {
                int cost = z_luck_craft_cost(def->rarity);
                snprintf(stat, sizeof(stat), "Chưa có · Ghép %d mảnh", cost);
            }
            z_canvas_draw_text_utf8(c, card.x + 104, card.y + 84, Z_TYPE_META, stat,
                                    Z_ALIGN_LEFT, owned ? Z_INK_PRIMARY : Z_INK_SECONDARY, false);

            /* Bottom strip inside card */
            char lore[64];
            snprintf(lore, sizeof(lore), "%s", def->lore_vi);
            z_utf8_cluster_truncate(lore, 36);
            z_canvas_draw_text_utf8(c, card.x + 10, card.y + 142, Z_TYPE_CAPTION, lore,
                                    Z_ALIGN_LEFT, Z_INK_SECONDARY, false);
        }

        /* Pagination & Notice bar */
        if (ui->notice[0]) {
            z_canvas_draw_text_utf8(c, 24, 996, Z_TYPE_META, ui->notice, Z_ALIGN_LEFT, Z_INK_PRIMARY, true);
        } else {
            const z_theme_def_t *th = z_content_theme((uint8_t)theme);
            uint8_t th_owned = z_luck_theme_non_unique_owned((uint8_t)theme);
            char msg[72];
            snprintf(msg, sizeof(msg), "%s: %u/20 món thường", th ? th->name_vi : "", (unsigned)th_owned);
            z_canvas_draw_text_utf8(c, 24, 996, Z_TYPE_META, msg, Z_ALIGN_LEFT, Z_INK_SECONDARY, false);
        }
        draw_tab_pill(c, (z_rect_t){24, 1018, 196, 44}, "< Trang trước", page > 0);
        char pbuf[24];
        snprintf(pbuf, sizeof(pbuf), "Trang %d / 3", page + 1);
        z_canvas_draw_text_utf8(c, 342, 1046, Z_TYPE_BODY, pbuf, Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
        draw_tab_pill(c, (z_rect_t){464, 1018, 196, 44}, "Trang sau >", page < 2);
    } else {
        /* 6x6 Achievement Badges grid (2 cols x 3 rows) */
        z_canvas_draw_text_utf8(c, 24, 202, Z_TYPE_META,
                                "6 Huy chương · 6 cấp bậc: Mầm -> Đồng -> Bạc -> Vàng -> Bạch kim -> Di sản",
                                Z_ALIGN_LEFT, Z_INK_SECONDARY, false);
        for (uint8_t b = 0; b < 6; ++b) {
            int col = b % 2;
            int row = b / 2;
            z_rect_t card = {24 + col * 322, 218 + row * 280, 314, 266};
            uint8_t tier = st->badge_tiers[b];
            if (tier > 6u) tier = 6u;
            uint32_t cur = z_achievement_badge_value(b);
            uint32_t next_t = z_achievement_badge_target(b, (tier < 6u) ? (uint8_t)(tier + 1u) : 6u);

            z_canvas_fill_rect(c, card, (tier > 0) ? Z_INK_PAPER : Z_INK_SOFT);
            z_canvas_draw_rect(c, card, (tier >= 4) ? 2 : 1, Z_INK_PRIMARY);

            char bnum[8];
            snprintf(bnum, sizeof(bnum), "B%d", b + 1);
            z_prim_draw_badge(c, (z_rect_t){card.x + 16, card.y + 20, 64, 64}, b, tier, bnum);

            z_canvas_draw_text_utf8(c, card.x + 94, card.y + 42, Z_TYPE_SECTION,
                                    z_achievement_badge_name(b), Z_ALIGN_LEFT, Z_INK_PRIMARY, true);
            z_canvas_draw_text_utf8(c, card.x + 94, card.y + 68, Z_TYPE_META,
                                    z_achievement_tier_name(tier), Z_ALIGN_LEFT, Z_INK_SECONDARY, false);

            char prog[64];
            if (tier >= 6u) {
                snprintf(prog, sizeof(prog), "Đạt tối đa · %u", (unsigned)cur);
            } else {
                snprintf(prog, sizeof(prog), "Tiến độ: %u / %u (Mốc %s +%ld Mực)",
                         (unsigned)cur, (unsigned)next_t,
                         z_achievement_tier_name((uint8_t)(tier + 1u)),
                         (long)z_achievement_tier_reward((uint8_t)(tier + 1u)));
            }
            z_utf8_cluster_truncate(prog, 38);
            z_canvas_draw_text_utf8(c, card.x + 16, card.y + 124, Z_TYPE_META, prog,
                                    Z_ALIGN_LEFT, Z_INK_PRIMARY, false);

            /* 6 tier pills */
            for (int t = 1; t <= 6; ++t) {
                z_rect_t tp = {card.x + 16 + (t - 1) * 47, card.y + 164, 42, 32};
                char tl[8];
                snprintf(tl, sizeof(tl), "C%d", t);
                draw_tab_pill(c, tp, tl, tier >= (uint8_t)t);
            }
        }
    }
}

bool z_ink_gallery_handle_tap(z_gallery_ui_state_t *ui, int x, int y,
                              uint64_t wall_ms, uint64_t mono_ms, bool *out_back) {
    if (out_back) *out_back = false;
    if (!ui) return false;
    if (rect_contains((z_rect_t){24, 68, 76, 44}, x, y)) {
        if (out_back) *out_back = true;
        return true;
    }
    if (rect_contains((z_rect_t){24, 134, 314, 42}, x, y)) {
        ui->mode = 0; ui->notice[0] = '\0'; return true;
    }
    if (rect_contains((z_rect_t){346, 134, 314, 42}, x, y)) {
        ui->mode = 1; ui->notice[0] = '\0'; return true;
    }
    if (ui->mode != 0) return false;

    for (int t = 0; t < 5; ++t) {
        if (rect_contains((z_rect_t){24 + t * 128, 186, 122, 38}, x, y)) {
            ui->theme_idx = t;
            ui->page = 0;
            ui->notice[0] = '\0';
            (void)z_reward_award_theme((uint8_t)t, wall_ms, mono_ms);
            return true;
        }
    }
    if (rect_contains((z_rect_t){24, 232, 188, 38}, x, y)) {
        z_store_event_t ev;
        char idem[48];
        snprintf(idem, sizeof(idem), "ui_theme_%u_%llu", (unsigned)ui->theme_idx, (unsigned long long)mono_ms);
        if (z_store_begin_event(&ev, Z_EVT_SET_THEME, "home", idem, wall_ms, mono_ms)) {
            ev.arg_a = ui->theme_idx;
            (void)z_store_commit_event(&ev);
            (void)z_reward_award_theme((uint8_t)ui->theme_idx, wall_ms, mono_ms);
            snprintf(ui->notice, sizeof(ui->notice), "Đã đặt phòng trưng bày mới");
        }
        return true;
    }
    for (int s = 0; s < 4; ++s) {
        if (rect_contains((z_rect_t){304 + s * 88, 232, 82, 38}, x, y)) {
            ui->equip_slot = s;
            return true;
        }
    }
    if (rect_contains((z_rect_t){24, 1018, 196, 44}, x, y) && ui->page > 0) {
        --ui->page;
        return true;
    }
    if (rect_contains((z_rect_t){464, 1018, 196, 44}, x, y) && ui->page < 2) {
        ++ui->page;
        return true;
    }

    int start_local = ui->page * 8;
    int count_on_page = (start_local + 8 <= (int)Z_ITEMS_PER_THEME) ? 8 : ((int)Z_ITEMS_PER_THEME - start_local);
    const z_store_state_t *st = z_store_state();
    for (int idx = 0; idx < count_on_page; ++idx) {
        int col = idx % 2;
        int row = idx / 2;
        z_rect_t card = {24 + col * 322, 280 + row * 172, 314, 162};
        if (!rect_contains(card, x, y)) continue;
        uint16_t item_idx = (uint16_t)(ui->theme_idx * Z_ITEMS_PER_THEME + start_local + idx);
        const z_item_def_t *def = z_content_item(item_idx);
        if (!def) return false;
        if (st->item_qty[item_idx] > 0) {
            z_store_event_t ev;
            char idem[64];
            snprintf(idem, sizeof(idem), "equip_%u_%d_%llu", (unsigned)item_idx, ui->equip_slot, (unsigned long long)mono_ms);
            if (z_store_begin_event(&ev, Z_EVT_EQUIP_ITEM, "gallery", idem, wall_ms, mono_ms)) {
                ev.arg_a = ui->theme_idx;
                ev.arg_b = ui->equip_slot;
                ev.arg_c = (int32_t)item_idx;
                if (z_store_commit_event(&ev)) {
                    snprintf(ui->notice, sizeof(ui->notice), "Đã đặt %.32s vào Ô %d", def->name_vi, ui->equip_slot + 1);
                }
            }
        } else if (def->rarity != Z_RARITY_UNIQUE) {
            char idem[64];
            snprintf(idem, sizeof(idem), "craft_%u_%llu", (unsigned)item_idx, (unsigned long long)mono_ms);
            if (z_luck_craft_item(item_idx, idem, wall_ms, mono_ms)) {
                snprintf(ui->notice, sizeof(ui->notice), "Đã ghép xong: %.36s", def->name_vi);
            } else {
                snprintf(ui->notice, sizeof(ui->notice), "Cần %ld mảnh để ghép %.24s",
                         (long)z_luck_craft_cost(def->rarity), def->name_vi);
            }
        } else {
            snprintf(ui->notice, sizeof(ui->notice), "Độc bản tự mở khi đủ 19/20 món");
        }
        return true;
    }
    return false;
}

void z_ink_luck_desk_render(z_canvas_t *c, const z_luck_ui_state_t *ui, bool power_saver) {
    if (!c || !ui) return;
    const z_store_state_t *st = z_store_state();
    z_canvas_fill_rect(c, (z_rect_t){0, 0, 684, z_target_display_profile().nav_refresh_end_y}, Z_INK_PAPER);

    draw_header_bar(c, "Bàn Mực & Phiếu", st->choice_pending ? "Chọn 1 trong 3" : "Mở vật phẩm phòng đọc");

    /* Ledger banner */
    z_rect_t ledger = {24, 134, 636, 78};
    z_canvas_draw_rect(c, ledger, 1, Z_INK_PRIMARY);
    char l1[80], l2[80];
    snprintf(l1, sizeof(l1), "Mực: %ld/60   ·   Phiếu niêm phong: %ld   ·   Mảnh ghép: %ld",
             (long)st->ink, (long)st->sealed_tickets, (long)st->fragments);
    snprintf(l2, sizeof(l2), "Bảo hiểm Hiếm: %u/5   ·   Bảo hiểm Độc (Chọn 1 trong 3): %u/12",
             (unsigned)st->pity_rare, (unsigned)st->pity_new);
    z_canvas_draw_text_utf8(c, ledger.x + 14, ledger.y + 30, Z_TYPE_BODY, l1, Z_ALIGN_LEFT, Z_INK_PRIMARY, true);
    z_canvas_draw_text_utf8(c, ledger.x + 14, ledger.y + 60, Z_TYPE_META, l2, Z_ALIGN_LEFT, Z_INK_SECONDARY, false);

    /* Mint Ticket Button */
    z_rect_t mint_btn = {24, 222, 636, 44};
    if (st->ink >= Z_REWARD_TICKET_COST) {
        draw_tab_pill(c, mint_btn, "Quy đổi 60 Mực -> +1 Phiếu niêm phong", true);
    } else {
        draw_tab_pill(c, mint_btn, "Đọc thêm sách để tích đủ 60 Mực đổi 1 Phiếu", false);
    }

    if (st->choice_pending) {
        z_canvas_draw_text_utf8(c, 342, 304, Z_TYPE_TITLE, "Chạm chọn 1 trong 3 vật phẩm",
                                Z_ALIGN_CENTER, Z_INK_PRIMARY, true);
        for (int k = 0; k < 3; ++k) {
            uint16_t id = st->choice_candidates[k];
            const z_item_def_t *def = z_content_item(id);
            z_rect_t card = {24 + k * 214, 330, 206, 460};
            z_canvas_draw_rect(c, card, 2, Z_INK_PRIMARY);
            z_rect_t art = {card.x + 33, card.y + 28, 140, 140};
            if (def) {
                z_prim_draw_item(c, art, def, true);
                char nm[48];
                snprintf(nm, sizeof(nm), "%s", def->name_vi);
                z_utf8_cluster_truncate(nm, 18);
                z_canvas_draw_text_utf8(c, card.x + card.w / 2, card.y + 216, Z_TYPE_BODY,
                                        nm, Z_ALIGN_CENTER, Z_INK_PRIMARY, true);
                z_canvas_draw_text_utf8(c, card.x + card.w / 2, card.y + 246, Z_TYPE_META,
                                        z_content_rarity_name(def->rarity), Z_ALIGN_CENTER, Z_INK_SECONDARY, false);
            }
            draw_tab_pill(c, (z_rect_t){card.x + 14, card.y + 390, card.w - 28, 44}, "Chọn món này", true);
        }
    } else if ((ui->stage == Z_LUCK_STAGE_REVEALING || ui->stage == Z_LUCK_STAGE_REVEALED) && ui->last_roll.ok) {
        const z_item_def_t *def = z_content_item(ui->last_roll.item_index);
        z_rect_t stage = {64, 282, 556, 512};
        z_canvas_draw_rect(c, stage, 2, Z_INK_PRIMARY);
        if (def) {
            z_prim_draw_reveal_frame(c, (z_rect_t){212, 310, 260, 260}, def, ui->reveal_frame, power_saver);
            z_canvas_draw_text_utf8(c, 342, 608, Z_TYPE_TITLE, def->name_vi, Z_ALIGN_CENTER, Z_INK_PRIMARY, true);
            char rline[64];
            snprintf(rline, sizeof(rline), "%s · %s", z_content_rarity_name(def->rarity),
                     ui->last_roll.is_duplicate ? "Món đã có -> Hoàn mảnh" : "Món mới sưu tầm!");
            z_canvas_draw_text_utf8(c, 342, 642, Z_TYPE_BODY, rline, Z_ALIGN_CENTER, Z_INK_SECONDARY, false);
            if (ui->last_roll.is_duplicate) {
                char frag[48];
                snprintf(frag, sizeof(frag), "+%ld mảnh ghép (Tổng: %ld)", (long)ui->last_roll.fragments_gained, (long)st->fragments);
                z_canvas_draw_text_utf8(c, 342, 676, Z_TYPE_BODY, frag, Z_ALIGN_CENTER, Z_INK_PRIMARY, true);
            } else {
                z_canvas_draw_text_utf8(c, 342, 676, Z_TYPE_META, def->lore_vi, Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
            }
            if (ui->last_roll.unique_unlocked) {
                z_canvas_draw_text_utf8(c, 342, 712, Z_TYPE_BODY, "ĐẠT 19/20 -> MỞ KHÓA ĐỘC BẢN PHÒNG!",
                                        Z_ALIGN_CENTER, Z_INK_PRIMARY, true);
            }
        }
        draw_tab_pill(c, (z_rect_t){64, 816, 268, 52}, "Đặt vào phòng ngay", true);
        draw_tab_pill(c, (z_rect_t){352, 816, 268, 52},
                      (st->sealed_tickets > 0) ? "Mở tiếp 1 Phiếu" : "Đọc thêm nhận Mực",
                      st->sealed_tickets > 0);
    } else {
        z_rect_t seal_box = {132, 290, 420, 420};
        z_canvas_draw_rect(c, seal_box, 2, Z_INK_PRIMARY);
        z_canvas_draw_rect(c, (z_rect_t){144, 302, 396, 396}, 1, Z_INK_RULE);
        z_canvas_hatch_fill(c, (z_rect_t){164, 322, 356, 240}, Z_HATCH_DIAGONAL_4PX, Z_INK_FADED);
        z_canvas_fill_rect(c, (z_rect_t){242, 386, 200, 112}, Z_INK_PAPER);
        z_canvas_draw_rect(c, (z_rect_t){242, 386, 200, 112}, 2, Z_INK_PRIMARY);
        z_canvas_draw_text_utf8(c, 342, 434, Z_TYPE_TITLE, "PHIẾU NIÊM PHONG", Z_ALIGN_CENTER, Z_INK_PRIMARY, true);
        z_canvas_draw_text_utf8(c, 342, 468, Z_TYPE_META, "100 món đồ 5 chủ đề", Z_ALIGN_CENTER, Z_INK_SECONDARY, false);

        z_canvas_draw_text_utf8(c, 342, 606, Z_TYPE_META, "Thường 58% · Tinh 27% · Hiếm 11% · Di sản 4%",
                                Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
        z_canvas_draw_text_utf8(c, 342, 638, Z_TYPE_META, "Trùng tự động đổi mảnh · Độc bản mở khi đủ 19/20",
                                Z_ALIGN_CENTER, Z_INK_SECONDARY, false);

        draw_tab_pill(c, (z_rect_t){64, 738, 556, 56},
                      (st->sealed_tickets > 0) ? "Mở 1 Phiếu niêm phong" : "Chưa có Phiếu (Cần 60 Mực)",
                      st->sealed_tickets > 0);
    }

    if (ui->notice[0]) {
        z_canvas_draw_text_utf8(c, 342, 1020, Z_TYPE_BODY, ui->notice, Z_ALIGN_CENTER, Z_INK_PRIMARY, true);
    }
}

bool z_ink_luck_desk_handle_tap(z_luck_ui_state_t *ui, int x, int y,
                                uint64_t wall_ms, uint64_t mono_ms,
                                bool power_saver, bool *out_back) {
    if (out_back) *out_back = false;
    if (!ui) return false;
    if (rect_contains((z_rect_t){24, 68, 76, 44}, x, y)) {
        if (out_back) *out_back = true;
        return true;
    }

    const z_store_state_t *st = z_store_state();
    if (rect_contains((z_rect_t){24, 222, 636, 44}, x, y)) {
        int32_t minted = z_reward_mint_tickets_if_ready(wall_ms, mono_ms);
        if (minted > 0) snprintf(ui->notice, sizeof(ui->notice), "Đã quy đổi +%ld Phiếu!", (long)minted);
        else snprintf(ui->notice, sizeof(ui->notice), "Cần tối thiểu 60 Mực để quy đổi 1 Phiếu");
        return true;
    }

    if (st->choice_pending) {
        for (int k = 0; k < 3; ++k) {
            z_rect_t card = {24 + k * 214, 330, 206, 460};
            if (rect_contains(card, x, y)) {
                uint16_t picked = st->choice_candidates[k];
                char idem[64];
                snprintf(idem, sizeof(idem), "choice_%u_%llu", (unsigned)k, (unsigned long long)mono_ms);
                if (z_luck_pick_choice_candidate((uint8_t)k, idem, wall_ms, mono_ms)) {
                    const z_item_def_t *def = z_content_item(picked);
                    ui->last_roll = (z_luck_roll_result_t){
                        .ok = true, .item_index = picked,
                        .rarity = def ? def->rarity : Z_RARITY_RARE,
                        .is_duplicate = false,
                    };
                    ui->reveal_frame = def && def->reveal_frames > 0 ? (uint8_t)(def->reveal_frames - 1) : 0;
                    ui->stage = Z_LUCK_STAGE_REVEALED;
                    ui->notice[0] = '\0';
                    return true;
                }
            }
        }
        return false;
    }

    bool trigger_open = false;
    if (ui->stage == Z_LUCK_STAGE_SEALED && rect_contains((z_rect_t){64, 738, 556, 56}, x, y)) {
        trigger_open = true;
    } else if (ui->stage == Z_LUCK_STAGE_REVEALED) {
        if (rect_contains((z_rect_t){64, 816, 268, 52}, x, y)) {
            const z_item_def_t *def = z_content_item(ui->last_roll.item_index);
            if (def && def->rarity != Z_RARITY_UNIQUE) {
                z_store_event_t ev;
                char idem[64];
                snprintf(idem, sizeof(idem), "luck_eq_%u_%llu", (unsigned)def->index, (unsigned long long)mono_ms);
                if (z_store_begin_event(&ev, Z_EVT_EQUIP_ITEM, "luck", idem, wall_ms, mono_ms)) {
                    ev.arg_a = def->theme_index;
                    ev.arg_b = ui->equip_slot;
                    ev.arg_c = (int32_t)def->index;
                    (void)z_store_commit_event(&ev);
                    snprintf(ui->notice, sizeof(ui->notice), "Đã trang bị vào Ô %d phòng %s",
                             ui->equip_slot + 1, z_content_theme(def->theme_index)->name_vi);
                }
            }
            return true;
        }
        if (rect_contains((z_rect_t){352, 816, 268, 52}, x, y)) {
            trigger_open = true;
        }
    } else if (ui->stage == Z_LUCK_STAGE_REVEALING) {
        /* Tap during reveal skips straight to final frame */
        const z_item_def_t *def = z_content_item(ui->last_roll.item_index);
        ui->reveal_frame = (def && def->reveal_frames > 0) ? (uint8_t)(def->reveal_frames - 1u) : 0u;
        ui->stage = Z_LUCK_STAGE_REVEALED;
        return true;
    }

    if (trigger_open) {
        if (st->sealed_tickets <= 0) {
            snprintf(ui->notice, sizeof(ui->notice), "Bạn chưa có Phiếu niêm phong");
            return true;
        }
        char idem[64];
        snprintf(idem, sizeof(idem), "open_%u_%llu", (unsigned)st->total_pulls, (unsigned long long)mono_ms);
        z_luck_roll_result_t roll = z_luck_open_sealed_ticket(idem, wall_ms, mono_ms);
        if (roll.ok) {
            ui->last_roll = roll;
            ui->notice[0] = '\0';
            if (roll.choice_pack_triggered) {
                ui->stage = Z_LUCK_STAGE_SEALED;
            } else if (power_saver) {
                const z_item_def_t *def = z_content_item(roll.item_index);
                ui->reveal_frame = (def && def->reveal_frames > 0) ? (uint8_t)(def->reveal_frames - 1u) : 0u;
                ui->stage = Z_LUCK_STAGE_REVEALED;
            } else {
                ui->reveal_frame = 0;
                ui->stage = Z_LUCK_STAGE_REVEALING;
                ui->next_frame_ms = (int64_t)mono_ms + 140;
            }
        }
        return true;
    }
    return false;
}

void z_ink_recovery_render_overlay(z_canvas_t *c) {
    if (!c) return;
    z_rect_t box = {64, 340, 556, 240};
    z_canvas_fill_rect(c, (z_rect_t){box.x + 6, box.y + 6, box.w, box.h}, Z_INK_PRIMARY);
    z_canvas_fill_rect(c, box, Z_INK_PAPER);
    z_canvas_draw_rect(c, box, 2, Z_INK_PRIMARY);
    z_canvas_draw_text_utf8(c, box.x + 24, box.y + 44, Z_TYPE_TITLE,
                            "Khôi phục lưu trữ Mực", Z_ALIGN_LEFT, Z_INK_PRIMARY, true);
    z_canvas_draw_text_utf8(c, box.x + 24, box.y + 84, Z_TYPE_BODY,
                            "Snapshot và nhật ký lưu trữ bị hỏng không thể đọc.",
                            Z_ALIGN_LEFT, Z_INK_PRIMARY, false);
    z_canvas_draw_text_utf8(c, box.x + 24, box.y + 114, Z_TYPE_META,
                            "Đọc sách trên máy vẫn hoạt động bình thường.",
                            Z_ALIGN_LEFT, Z_INK_SECONDARY, false);
    draw_tab_pill(c, (z_rect_t){box.x + 24, box.y + 162, 508, 50},
                  "Đặt lại kho lưu trữ Mực (Khôi phục sạch)", true);
}

bool z_ink_recovery_handle_tap(int x, int y, bool *out_reset_done) {
    if (out_reset_done) *out_reset_done = false;
    if (rect_contains((z_rect_t){88, 502, 508, 50}, x, y)) {
        z_store_reset_all();
        if (out_reset_done) *out_reset_done = true;
        return true;
    }
    return false;
}
