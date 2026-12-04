/* SPDX-License-Identifier: Apache-2.0 */
#include "app_ink_space.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "app_registry.h"
#include "book_title.h"
#include "display.h"
#include "esp_timer.h"
#include "settings.h"
#include "ui_gesture.h"
#include "ui_keyboard.h"
#include "ui_kit.h"
#include "ui_nav.h"
#include "ui_nav_layout.h"
#include "ui_text_input.h"
#include "../ink/ink_space/z_ink_space_api.h"
#include "../ink/ink_space/z_ink_space_model.h"
#include "../ink/platform/z_display_profile.h"
#include "../ink/renderer/z_font_service.h"
#include "../ink/renderer/z_renderer.h"

typedef enum {
    INK_VIEW_FEED = 0,
    INK_VIEW_BOOK,
    INK_VIEW_COMPOSE,
    INK_VIEW_COMPOSE_KB,
    INK_VIEW_SAVED,
} ink_view_t;

#define INK_POSTS_PER_SCREEN 3
#define INK_LOCAL_BOOKS_MAX  16

typedef struct {
    char title[128];
    char author[80];
} ink_local_book_t;

static ink_view_t s_view = INK_VIEW_FEED;
static z_feed_mode_t s_mode = Z_FEED_NEW;
static int s_page = 0;
static int s_selected_post = 0;
static char s_selected_book_ref[64];
static char s_selected_book_title[128];
static char s_selected_book_author[80];
static char s_status_banner[128] = "Không gian Mực — chạm Làm mới để tải tin sách";
static bool s_compose_prefill = false;

/* Compose state */
static ink_local_book_t s_local_books[INK_LOCAL_BOOKS_MAX];
static int s_local_book_count = 0;
static int s_compose_book_idx = 0;
static z_post_book_status_t s_compose_status = Z_BOOK_STATUS_READING;
static char s_compose_comment[600] = "Một chương sách thật lắng đọng trên màn hình mực điện tử.";
static bool s_compose_preview = false;
static ui_text_edit_t s_kb_edit;

static void scan_local_books(void) {
    s_local_book_count = 0;
    const char *dir_path = app_settings_books_dir();
    if (!dir_path || !dir_path[0]) dir_path = "/sdcard/books";
    DIR *d = opendir(dir_path);
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL && s_local_book_count < INK_LOCAL_BOOKS_MAX) {
            if (ent->d_name[0] == '.') continue;
            const char *ext = strrchr(ent->d_name, '.');
            if (!ext) continue;
            if (strcasecmp(ext, ".epub") != 0 && strcasecmp(ext, ".txt") != 0 &&
                strcasecmp(ext, ".pdf") != 0 && strcasecmp(ext, ".cbz") != 0) {
                continue;
            }
            char full[300], title[128];
            snprintf(full, sizeof(full), "%s/%s", dir_path, ent->d_name);
            if (!book_title_from_path(full, title, sizeof(title))) {
                snprintf(title, sizeof(title), "%.127s", ent->d_name);
            }
            snprintf(s_local_books[s_local_book_count].title, 128, "%s", title);
            snprintf(s_local_books[s_local_book_count].author, 80, "Thư viện trên máy");
            s_local_book_count++;
        }
        closedir(d);
    }
    if (s_local_book_count == 0) {
        snprintf(s_local_books[0].title, 128, "Dế Mèn Phiêu Lưu Ký");
        snprintf(s_local_books[0].author, 80, "Tô Hoài");
        s_local_book_count = 1;
    }
    if (s_compose_book_idx >= s_local_book_count) s_compose_book_idx = 0;
}

void app_ink_space_open_compose_for(const char *title, const char *author) {
    scan_local_books();
    if (title && title[0]) {
        int found = -1;
        for (int i = 0; i < s_local_book_count; ++i) {
            if (strcmp(s_local_books[i].title, title) == 0) { found = i; break; }
        }
        if (found < 0 && s_local_book_count < INK_LOCAL_BOOKS_MAX) {
            found = s_local_book_count++;
            snprintf(s_local_books[found].title, 128, "%s", title);
            snprintf(s_local_books[found].author, 80, "%s", (author && author[0]) ? author : "Tác giả");
        }
        if (found >= 0) s_compose_book_idx = found;
    }
    s_compose_prefill = true;
    s_compose_preview = false;
}

static void draw_thumb_1bpp_fallback(z_canvas_t *c, z_rect_t rect, const z_book_post_t *p) {
    z_canvas_fill_rect(c, rect, Z_INK_PAPER);
    z_canvas_draw_rect(c, rect, 2, Z_INK_PRIMARY);
    z_canvas_hatch_fill(c, (z_rect_t){rect.x + 4, rect.y + 4, rect.w - 8, 18},
                        Z_HATCH_DIAGONAL_4PX, Z_INK_SECONDARY);
    char short_t[48];
    snprintf(short_t, sizeof(short_t), "%.47s", p->title_snapshot);
    z_utf8_cluster_truncate(short_t, 18);
    z_line_range_t lines[3];
    int nl = z_canvas_wrap_utf8(short_t, rect.w - 14, Z_TYPE_CAPTION, true, lines, 3);
    int ty = rect.y + 48;
    for (int i = 0; i < nl; ++i) {
        char buf[48];
        size_t len = lines[i].byte_len < sizeof(buf) - 1 ? lines[i].byte_len : sizeof(buf) - 1;
        memcpy(buf, short_t + lines[i].byte_start, len);
        buf[len] = '\0';
        z_canvas_draw_text_utf8(c, rect.x + rect.w / 2, ty, Z_TYPE_CAPTION,
                                buf, Z_ALIGN_CENTER, Z_INK_PRIMARY, true);
        ty += 16;
    }
}

static void render_feed(z_canvas_t *c) {
    const z_feed_cache_t *fc = z_ink_space_feed_cache();
    const z_outbox_queue_t *ob = z_ink_space_outbox();

    /* Header */
    const char *hdr = (fc && fc->offline_snapshot)
        ? "Không gian Mực — bản đã lưu" : "Không gian Mực";
    z_canvas_draw_text_utf8(c, 28, 108, Z_TYPE_TITLE, hdr, Z_ALIGN_LEFT, Z_INK_PRIMARY, true);

    char sub[192];
    snprintf(sub, sizeof(sub), "%.120s · Chờ gửi: %u", s_status_banner, ob ? (unsigned)ob->count : 0u);
    z_utf8_cluster_truncate(sub, 58);
    z_canvas_draw_text_utf8(c, 28, 134, Z_TYPE_META, sub, Z_ALIGN_LEFT, Z_INK_SECONDARY, false);

    /* Action buttons: [Làm mới] [Đã lưu] [+ Viết Tin] */
    z_rect_t b_ref = {340, 84, 98, 38};
    z_rect_t b_sav = {446, 84, 96, 38};
    z_rect_t b_cmp = {550, 84, 110, 38};
    z_canvas_draw_rect(c, b_ref, 1, Z_INK_PRIMARY);
    z_canvas_draw_text_utf8(c, b_ref.x + b_ref.w / 2, b_ref.y + 24, Z_TYPE_META, "Làm mới", Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
    z_canvas_draw_rect(c, b_sav, 1, Z_INK_PRIMARY);
    z_canvas_draw_text_utf8(c, b_sav.x + b_sav.w / 2, b_sav.y + 24, Z_TYPE_META, "Đã lưu", Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
    z_canvas_fill_rect(c, b_cmp, Z_INK_PRIMARY);
    z_canvas_draw_text_utf8(c, b_cmp.x + b_cmp.w / 2, b_cmp.y + 24, Z_TYPE_META, "Viết Tin", Z_ALIGN_CENTER, Z_INK_PAPER, false);

    /* Mode tabs: Mới | Yêu thích | Ngẫu nhiên | Chủ đề */
    static const char *const k_modes[4] = {"Mới", "Yêu thích", "Ngẫu nhiên", "Chủ đề"};
    for (int i = 0; i < 4; ++i) {
        z_rect_t tab = {28 + i * 158, 148, 150, 34};
        if ((int)s_mode == i) {
            z_canvas_fill_rect(c, tab, Z_INK_PRIMARY);
            z_canvas_draw_text_utf8(c, tab.x + tab.w / 2, tab.y + 22, Z_TYPE_META, k_modes[i], Z_ALIGN_CENTER, Z_INK_PAPER, false);
        } else {
            z_canvas_draw_rect(c, tab, 1, Z_INK_RULE);
            z_canvas_draw_text_utf8(c, tab.x + tab.w / 2, tab.y + 22, Z_TYPE_META, k_modes[i], Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
        }
    }
    z_canvas_fill_rect(c, (z_rect_t){24, 190, 636, 2}, Z_INK_PRIMARY);

    uint16_t total = fc ? fc->count : 0;
    if (total == 0) {
        z_canvas_draw_rect(c, (z_rect_t){40, 260, 604, 180}, 1, Z_INK_RULE);
        z_canvas_draw_text_utf8(c, 342, 330, Z_TYPE_SECTION, "Chưa có Tin sách nào", Z_ALIGN_CENTER, Z_INK_PRIMARY, true);
        z_canvas_draw_text_utf8(c, 342, 366, Z_TYPE_BODY,
                                "Chạm [Làm mới] để nhận tin hoặc [Viết Tin] chia sẻ cuốn sách bạn đang đọc.",
                                Z_ALIGN_CENTER, Z_INK_SECONDARY, false);
        return;
    }

    int start = s_page * INK_POSTS_PER_SCREEN;
    if (start >= (int)total) { s_page = 0; start = 0; }
    int row_y = 204;

    for (int i = 0; i < INK_POSTS_PER_SCREEN; ++i) {
        int idx = start + i;
        if (idx >= (int)total) break;
        const z_book_post_t *p = &fc->posts[idx];
        z_rect_t block = {24, row_y, 636, 246};
        z_rect_t thumb = {block.x + 8, block.y + 12, Z_INK_SPACE_THUMB_W, Z_INK_SPACE_THUMB_H};
        draw_thumb_1bpp_fallback(c, thumb, p);

        int tx = thumb.x + thumb.w + 18;
        int tw = block.x + block.w - tx - 8;

        char meta_line[128];
        snprintf(meta_line, sizeof(meta_line), "%s %s",
                 p->display_name_snapshot,
                 p->status == Z_BOOK_STATUS_FINISHED ? "đã đọc" : "đang đọc");
        z_utf8_cluster_truncate(meta_line, 44);
        z_canvas_draw_text_utf8(c, tx, block.y + 28, Z_TYPE_META, meta_line, Z_ALIGN_LEFT, Z_INK_SECONDARY, false);

        char book_line[160];
        snprintf(book_line, sizeof(book_line), "%s — %s",
                 p->title_snapshot, p->author_snapshot[0] ? p->author_snapshot : "Khuyết danh");
        z_utf8_cluster_truncate(book_line, 42);
        z_canvas_draw_text_utf8(c, tx, block.y + 56, Z_TYPE_SECTION, book_line, Z_ALIGN_LEFT, Z_INK_PRIMARY, true);

        /* Wrap commentary max 4 lines at 15px (Spec §10.2) */
        z_line_range_t clines[4];
        int cn = z_canvas_wrap_utf8(p->commentary, tw, Z_TYPE_BODY, false, clines, 4);
        int cy = block.y + 84;
        for (int ln = 0; ln < cn; ++ln) {
            char lbuf[200];
            size_t len = clines[ln].byte_len < sizeof(lbuf) - 1 ? clines[ln].byte_len : sizeof(lbuf) - 1;
            memcpy(lbuf, p->commentary + clines[ln].byte_start, len);
            lbuf[len] = '\0';
            z_canvas_draw_text_utf8(c, tx, cy, Z_TYPE_BODY, lbuf, Z_ALIGN_LEFT, Z_INK_PRIMARY, false);
            cy += 22;
        }

        /* Actions: [<3 N]  [Lưu sách]  [Xem chi tiết] */
        int ay = block.y + 184;
        z_rect_t b_like = {tx, ay, 112, 44};
        z_rect_t b_save = {tx + 124, ay, 142, 44};
        z_rect_t b_det  = {tx + 278, ay, 134, 44};
        char like_lbl[24];
        snprintf(like_lbl, sizeof(like_lbl), "%s %ld", p->liked_by_me ? "Thích" : "Thích", (long)p->like_count);
        if (p->liked_by_me) {
            z_canvas_fill_rect(c, b_like, Z_INK_PRIMARY);
            z_canvas_draw_text_utf8(c, b_like.x + b_like.w / 2, b_like.y + 28, Z_TYPE_BUTTON, like_lbl, Z_ALIGN_CENTER, Z_INK_PAPER, false);
        } else {
            z_canvas_draw_rect(c, b_like, 1, Z_INK_PRIMARY);
            z_canvas_draw_text_utf8(c, b_like.x + b_like.w / 2, b_like.y + 28, Z_TYPE_BUTTON, like_lbl, Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
        }

        bool saved = z_ink_space_is_book_saved(p->book_ref);
        z_canvas_draw_rect(c, b_save, saved ? 2 : 1, Z_INK_PRIMARY);
        z_canvas_draw_text_utf8(c, b_save.x + b_save.w / 2, b_save.y + 28, Z_TYPE_META,
                                saved ? "Đã lưu *" : "Lưu sách", Z_ALIGN_CENTER, Z_INK_PRIMARY, false);

        z_canvas_draw_rect(c, b_det, 1, Z_INK_RULE);
        z_canvas_draw_text_utf8(c, b_det.x + b_det.w / 2, b_det.y + 28, Z_TYPE_META,
                                "Chi tiết ->", Z_ALIGN_CENTER, Z_INK_PRIMARY, false);

        z_canvas_fill_rect(c, (z_rect_t){24, block.y + block.h - 2, 636, 1}, Z_INK_RULE);
        row_y += block.h + 6;
    }

    int pages = ((int)total + INK_POSTS_PER_SCREEN - 1) / INK_POSTS_PER_SCREEN;
    if (pages < 1) pages = 1;
    char pstr[48];
    snprintf(pstr, sizeof(pstr), "Trang %d / %d", s_page + 1, pages);
    z_rect_t b_prev = {28, 996, 140, 44};
    z_rect_t b_next = {516, 996, 140, 44};
    z_canvas_draw_rect(c, b_prev, 1, s_page > 0 ? Z_INK_PRIMARY : Z_INK_FADED);
    z_canvas_draw_text_utf8(c, b_prev.x + 70, b_prev.y + 28, Z_TYPE_META, "<- Trang trước", Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
    z_canvas_draw_text_utf8(c, 342, 1024, Z_TYPE_META, pstr, Z_ALIGN_CENTER, Z_INK_SECONDARY, false);
    z_canvas_draw_rect(c, b_next, 1, (s_page + 1 < pages) ? Z_INK_PRIMARY : Z_INK_FADED);
    z_canvas_draw_text_utf8(c, b_next.x + 70, b_next.y + 28, Z_TYPE_META, "Trang sau ->", Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
}

static void render_book_detail(z_canvas_t *c) {
    const z_feed_cache_t *fc = z_ink_space_feed_cache();
    if (!fc || s_selected_post < 0 || s_selected_post >= (int)fc->count) {
        s_view = INK_VIEW_FEED;
        render_feed(c);
        return;
    }
    const z_book_post_t *p = &fc->posts[s_selected_post];

    z_rect_t b_back = {24, 82, 110, 44};
    z_canvas_draw_rect(c, b_back, 1, Z_INK_PRIMARY);
    z_canvas_draw_text_utf8(c, b_back.x + 55, b_back.y + 28, Z_TYPE_META, "<- Quay lại", Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
    z_canvas_draw_text_utf8(c, 152, 110, Z_TYPE_TITLE, "Chi tiết Tin sách", Z_ALIGN_LEFT, Z_INK_PRIMARY, true);
    z_canvas_fill_rect(c, (z_rect_t){24, 134, 636, 2}, Z_INK_PRIMARY);

    draw_thumb_1bpp_fallback(c, (z_rect_t){32, 154, 132, 192}, p);
    z_canvas_draw_text_utf8(c, 184, 184, Z_TYPE_TITLE, p->title_snapshot, Z_ALIGN_LEFT, Z_INK_PRIMARY, true);
    z_canvas_draw_text_utf8(c, 184, 214, Z_TYPE_BODY,
                            p->author_snapshot[0] ? p->author_snapshot : "Khuyết danh", Z_ALIGN_LEFT, Z_INK_SECONDARY, false);
    char badge[96];
    snprintf(badge, sizeof(badge), "%s · %s",
             p->display_name_snapshot,
             p->status == Z_BOOK_STATUS_FINISHED ? "đã đọc" : "đang đọc");
    z_canvas_draw_text_utf8(c, 184, 248, Z_TYPE_META, badge, Z_ALIGN_LEFT, Z_INK_PRIMARY, false);

    /* Full commentary */
    z_line_range_t lines[10];
    int n = z_canvas_wrap_utf8(p->commentary, 620, Z_TYPE_BODY, false, lines, 10);
    int cy = 384;
    for (int i = 0; i < n; ++i) {
        char buf[200];
        size_t len = lines[i].byte_len < sizeof(buf) - 1 ? lines[i].byte_len : sizeof(buf) - 1;
        memcpy(buf, p->commentary + lines[i].byte_start, len);
        buf[len] = '\0';
        z_canvas_draw_text_utf8(c, 32, cy, Z_TYPE_BODY, buf, Z_ALIGN_LEFT, Z_INK_PRIMARY, false);
        cy += 24;
    }

    /* Preset reactions (No open comment threads in v1!) */
    static const char *const k_reacts[3] = {"Muốn đọc", "Đã đọc", "Cảm ơn đề xuất"};
    for (int i = 0; i < 3; ++i) {
        z_rect_t rb = {28 + i * 212, 660, 200, 46};
        z_canvas_draw_rect(c, rb, 1, Z_INK_PRIMARY);
        z_canvas_draw_text_utf8(c, rb.x + rb.w / 2, rb.y + 29, Z_TYPE_META, k_reacts[i], Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
    }

    z_rect_t b_rep = {28, 728, 190, 44};
    z_canvas_draw_rect(c, b_rep, 1, Z_INK_RULE);
    z_canvas_draw_text_utf8(c, b_rep.x + b_rep.w / 2, b_rep.y + 28, Z_TYPE_META, "Báo cáo vi phạm", Z_ALIGN_CENTER, Z_INK_SECONDARY, false);

    if (p->is_own_local) {
        z_rect_t b_del = {236, 728, 160, 44};
        z_canvas_draw_rect(c, b_del, 1, Z_INK_PRIMARY);
        z_canvas_draw_text_utf8(c, b_del.x + b_del.w / 2, b_del.y + 28, Z_TYPE_META, "Ẩn / Xóa tin", Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
    }

    z_canvas_draw_text_utf8(c, 28, 810, Z_TYPE_CAPTION,
                            "Không gian Mực chỉ kết nối qua sách — không tìm người, theo dõi hay bình luận tự do.",
                            Z_ALIGN_LEFT, Z_INK_SECONDARY, false);
}

static void render_compose(z_canvas_t *c) {
    z_rect_t b_back = {24, 82, 110, 44};
    z_canvas_draw_rect(c, b_back, 1, Z_INK_PRIMARY);
    z_canvas_draw_text_utf8(c, b_back.x + 55, b_back.y + 28, Z_TYPE_META, "<- Hủy", Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
    z_canvas_draw_text_utf8(c, 152, 110, Z_TYPE_TITLE, "Chia sẻ Tin sách", Z_ALIGN_LEFT, Z_INK_PRIMARY, true);
    z_canvas_fill_rect(c, (z_rect_t){24, 134, 636, 2}, Z_INK_PRIMARY);

    /* 1. Pick local book */
    const char *btitle = (s_local_book_count > 0) ? s_local_books[s_compose_book_idx].title : "Dế Mèn Phiêu Lưu Ký";
    z_rect_t b_book = {28, 154, 628, 62};
    z_canvas_draw_rect(c, b_book, 1, Z_INK_PRIMARY);
    z_canvas_draw_text_utf8(c, b_book.x + 12, b_book.y + 24, Z_TYPE_CAPTION, "Cuốn sách từ thư viện (chạm để đổi):", Z_ALIGN_LEFT, Z_INK_SECONDARY, false);
    z_canvas_draw_text_utf8(c, b_book.x + 12, b_book.y + 50, Z_TYPE_BODY, btitle, Z_ALIGN_LEFT, Z_INK_PRIMARY, true);

    /* 2. Status toggle */
    z_rect_t b_r = {28, 232, 306, 46};
    z_rect_t b_f = {350, 232, 306, 46};
    if (s_compose_status == Z_BOOK_STATUS_READING) {
        z_canvas_fill_rect(c, b_r, Z_INK_PRIMARY);
        z_canvas_draw_text_utf8(c, b_r.x + 153, b_r.y + 29, Z_TYPE_BUTTON, "Đang đọc", Z_ALIGN_CENTER, Z_INK_PAPER, false);
        z_canvas_draw_rect(c, b_f, 1, Z_INK_PRIMARY);
        z_canvas_draw_text_utf8(c, b_f.x + 153, b_f.y + 29, Z_TYPE_BUTTON, "Đã đọc", Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
    } else {
        z_canvas_draw_rect(c, b_r, 1, Z_INK_PRIMARY);
        z_canvas_draw_text_utf8(c, b_r.x + 153, b_r.y + 29, Z_TYPE_BUTTON, "Đang đọc", Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
        z_canvas_fill_rect(c, b_f, Z_INK_PRIMARY);
        z_canvas_draw_text_utf8(c, b_f.x + 153, b_f.y + 29, Z_TYPE_BUTTON, "Đã đọc", Z_ALIGN_CENTER, Z_INK_PAPER, false);
    }

    /* 3. Alias mode & mandatory privacy notice */
    bool fixed = (app_settings_ink_alias_mode() == Z_ALIAS_FIXED);
    z_rect_t b_alias = {28, 294, 628, 96};
    z_canvas_draw_rect(c, b_alias, 1, Z_INK_RULE);
    char al_hdr[128];
    snprintf(al_hdr, sizeof(al_hdr), "Biệt danh: %s (%s · chạm đổi)",
             fixed ? app_settings_ink_display_name() : "Ẩn danh trôi",
             fixed ? "cố định" : "ẩn danh");
    z_canvas_draw_text_utf8(c, b_alias.x + 12, b_alias.y + 24, Z_TYPE_META, al_hdr, Z_ALIGN_LEFT, Z_INK_PRIMARY, false);

    z_line_range_t wlines[3];
    int wn = z_canvas_wrap_utf8(Z_INK_FIXED_ALIAS_WARNING, b_alias.w - 40, Z_TYPE_CAPTION, false, wlines, 3);
    int wy = b_alias.y + 48;
    for (int i = 0; i < wn; ++i) {
        char wb[220];
        size_t len = wlines[i].byte_len < sizeof(wb) - 1 ? wlines[i].byte_len : sizeof(wb) - 1;
        memcpy(wb, &Z_INK_FIXED_ALIAS_WARNING[wlines[i].byte_start], len);
        wb[len] = '\0';
        z_canvas_draw_text_utf8(c, b_alias.x + 12, wy, Z_TYPE_CAPTION, wb, Z_ALIGN_LEFT, Z_INK_SECONDARY, false);
        wy += 18;
    }

    /* 4. Commentary editor box */
    z_rect_t b_txt = {28, 402, 628, 170};
    z_canvas_draw_rect(c, b_txt, 2, Z_INK_PRIMARY);
    size_t ccnt = z_utf8_codepoint_count(s_compose_comment, sizeof(s_compose_comment));
    char hdr_c[64];
    snprintf(hdr_c, sizeof(hdr_c), "Lời bình phẩm (%zu/280 ký tự) — chạm để gõ:", ccnt);
    z_canvas_draw_text_utf8(c, b_txt.x + 12, b_txt.y + 24, Z_TYPE_CAPTION, hdr_c, Z_ALIGN_LEFT, Z_INK_SECONDARY, false);

    z_line_range_t clines[5];
    int cn = z_canvas_wrap_utf8(s_compose_comment, b_txt.w - 24, Z_TYPE_BODY, false, clines, 5);
    int cy = b_txt.y + 52;
    for (int i = 0; i < cn; ++i) {
        char cb[200];
        size_t len = clines[i].byte_len < sizeof(cb) - 1 ? clines[i].byte_len : sizeof(cb) - 1;
        memcpy(cb, s_compose_comment + clines[i].byte_start, len);
        cb[len] = '\0';
        z_canvas_draw_text_utf8(c, b_txt.x + 12, cy, Z_TYPE_BODY, cb, Z_ALIGN_LEFT, Z_INK_PRIMARY, false);
        cy += 22;
    }

    /* Quick sample pills + Submit */
    z_rect_t b_samp = {28, 590, 290, 48};
    z_rect_t b_send = {336, 590, 320, 48};
    z_canvas_draw_rect(c, b_samp, 1, Z_INK_PRIMARY);
    z_canvas_draw_text_utf8(c, b_samp.x + 145, b_samp.y + 30, Z_TYPE_META, "Đổi câu mẫu nhanh", Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
    z_canvas_fill_rect(c, b_send, Z_INK_PRIMARY);
    z_canvas_draw_text_utf8(c, b_send.x + 160, b_send.y + 30, Z_TYPE_BUTTON, "Gửi Tin sách", Z_ALIGN_CENTER, Z_INK_PAPER, false);
}

static void render_saved(z_canvas_t *c) {
    const z_saved_books_t *sb = z_ink_space_saved_books();
    z_rect_t b_back = {24, 82, 110, 44};
    z_canvas_draw_rect(c, b_back, 1, Z_INK_PRIMARY);
    z_canvas_draw_text_utf8(c, b_back.x + 55, b_back.y + 28, Z_TYPE_META, "<- Quay lại", Z_ALIGN_CENTER, Z_INK_PRIMARY, false);
    z_canvas_draw_text_utf8(c, 152, 110, Z_TYPE_TITLE, "Sách đã lưu (riêng tư)", Z_ALIGN_LEFT, Z_INK_PRIMARY, true);
    z_canvas_fill_rect(c, (z_rect_t){24, 134, 636, 2}, Z_INK_PRIMARY);

    if (!sb || sb->count == 0) {
        z_canvas_draw_text_utf8(c, 342, 260, Z_TYPE_BODY, "Chưa có cuốn sách nào được lưu local.", Z_ALIGN_CENTER, Z_INK_SECONDARY, false);
        return;
    }
    int y = 164;
    for (uint16_t i = 0; i < sb->count && i < 10; ++i) {
        z_canvas_draw_rect(c, (z_rect_t){28, y, 628, 72}, 1, Z_INK_RULE);
        z_canvas_draw_text_utf8(c, 42, y + 30, Z_TYPE_SECTION, sb->items[i].title, Z_ALIGN_LEFT, Z_INK_PRIMARY, true);
        z_canvas_draw_text_utf8(c, 42, y + 56, Z_TYPE_META, sb->items[i].author, Z_ALIGN_LEFT, Z_INK_SECONDARY, false);
        y += 82;
    }
}

static void ink_on_enter(app_ctx_t *ctx) {
    (void)ctx;
    z_ink_space_api_init();
    if (s_compose_prefill) {
        s_compose_prefill = false;
        s_view = INK_VIEW_COMPOSE;
    } else {
        s_view = INK_VIEW_FEED;
    }
    scan_local_books();
}

static void ink_on_exit(app_ctx_t *ctx) {
    (void)ctx;
    ui_keyboard_end();
}

static void ink_render(app_ctx_t *ctx, uint8_t *fb) {
    (void)ctx;
    ui_clear_page(fb);
    ui_nav_status(fb);

    z_canvas_t canvas;
    z_canvas_init_epdiy(&canvas, fb, (int)epd_get_rotation(), NULL);

    if (s_view == INK_VIEW_COMPOSE_KB) {
        ui_draw_header(fb, "Nhập lời bình phẩm", "Tối đa 280 ký tự Unicode");
        ui_text_input_draw(fb, &s_kb_edit, (EpdRect){36, 260, UI_LOCK_WIDTH - 72, 82}, 29, false, NULL);
        ui_keyboard_draw(fb, UI_SYSTEM_KEYBOARD_TOP);
        return;
    }

    if (s_view == INK_VIEW_BOOK) render_book_detail(&canvas);
    else if (s_view == INK_VIEW_COMPOSE) render_compose(&canvas);
    else if (s_view == INK_VIEW_SAVED) render_saved(&canvas);
    else render_feed(&canvas);

    ui_nav_draw(fb, app_index_of(&app_ink_space));
}

static bool ink_present(app_ctx_t *ctx, app_redraw_t redraw) {
    if (redraw == APP_REDRAW_PAGE || redraw == APP_REDRAW_FULL) {
        ink_render(ctx, ctx->fb);
        update_display_mode(ctx->hl, MODE_GL16);
        return true;
    }
    return false;
}

static app_redraw_t ink_on_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (!ev) return APP_REDRAW_NONE;

    if (s_view == INK_VIEW_COMPOSE_KB) {
        if (ev->type == UI_GESTURE_PRESS) {
            ui_keyboard_press(ev->x0, ev->y0, UI_SYSTEM_KEYBOARD_TOP, ctx->now_ms);
            return APP_REDRAW_PAGE;
        }
        if (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R) {
            ui_keyboard_page(ev->type == UI_GESTURE_SWIPE_L ? 1 : -1);
            return APP_REDRAW_PAGE;
        }
        if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
        if (ev->y0 < 160 && ev->x0 < 150) {
            ui_keyboard_end();
            s_view = INK_VIEW_COMPOSE;
            return APP_REDRAW_PAGE;
        }
        ui_keyboard_result_t r = ui_keyboard_tap(ev->x0, ev->y0, UI_SYSTEM_KEYBOARD_TOP, ctx->now_ms);
        if (r == UI_KEYBOARD_DONE) {
            ui_keyboard_end();
            s_view = INK_VIEW_COMPOSE;
        }
        return APP_REDRAW_PAGE;
    }

    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
    int nav_tab = ui_nav_hit(ev->x0, ev->y0);
    if (nav_tab >= 0) {
        ui_nav_request(ctx, nav_tab);
        return APP_REDRAW_NONE;
    }

    if (s_view == INK_VIEW_BOOK || s_view == INK_VIEW_SAVED) {
        if (ui_rect_hit((EpdRect){24, 82, 110, 44}, ev->x0, ev->y0)) {
            s_view = INK_VIEW_FEED;
            return APP_REDRAW_PAGE;
        }
        if (s_view == INK_VIEW_BOOK) {
            const z_feed_cache_t *fc = z_ink_space_feed_cache();
            const z_book_post_t *p = (fc && s_selected_post < (int)fc->count) ? &fc->posts[s_selected_post] : NULL;
            if (p) {
                for (int i = 0; i < 3; ++i) {
                    if (ui_rect_hit((EpdRect){28 + i * 212, 660, 200, 46}, ev->x0, ev->y0)) {
                        z_ink_space_enqueue_reaction(p->post_id, (z_post_reaction_t)i);
                        (void)z_ink_space_sync_and_fetch(s_mode, NULL, NULL, false);
                        snprintf(s_status_banner, sizeof(s_status_banner), "Đã ghi nhận phản hồi sách");
                        s_view = INK_VIEW_FEED;
                        return APP_REDRAW_PAGE;
                    }
                }
                if (ui_rect_hit((EpdRect){28, 728, 190, 44}, ev->x0, ev->y0)) {
                    z_ink_space_enqueue_report(p->post_id, "inappropriate");
                    (void)z_ink_space_sync_and_fetch(s_mode, NULL, NULL, false);
                    snprintf(s_status_banner, sizeof(s_status_banner), "Đã gửi báo cáo kiểm duyệt");
                    s_view = INK_VIEW_FEED;
                    return APP_REDRAW_PAGE;
                }
                if (p->is_own_local && ui_rect_hit((EpdRect){236, 728, 160, 44}, ev->x0, ev->y0)) {
                    z_ink_space_enqueue_delete(p->post_id);
                    (void)z_ink_space_sync_and_fetch(s_mode, NULL, NULL, false);
                    s_view = INK_VIEW_FEED;
                    return APP_REDRAW_PAGE;
                }
            }
        }
        return APP_REDRAW_NONE;
    }

    if (s_view == INK_VIEW_COMPOSE) {
        if (ui_rect_hit((EpdRect){24, 82, 110, 44}, ev->x0, ev->y0)) {
            s_view = INK_VIEW_FEED;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){28, 154, 628, 62}, ev->x0, ev->y0) && s_local_book_count > 0) {
            s_compose_book_idx = (s_compose_book_idx + 1) % s_local_book_count;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){28, 232, 306, 46}, ev->x0, ev->y0)) {
            s_compose_status = Z_BOOK_STATUS_READING;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){350, 232, 306, 46}, ev->x0, ev->y0)) {
            s_compose_status = Z_BOOK_STATUS_FINISHED;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){28, 294, 628, 96}, ev->x0, ev->y0)) {
            app_settings_set_ink_alias_mode(app_settings_ink_alias_mode() == 0 ? 1 : 0);
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){28, 402, 628, 170}, ev->x0, ev->y0)) {
            ui_text_edit_init(&s_kb_edit, s_compose_comment, sizeof(s_compose_comment));
            ui_keyboard_begin(&s_kb_edit, false);
            s_view = INK_VIEW_COMPOSE_KB;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){28, 590, 290, 48}, ev->x0, ev->y0)) {
            static const char *const k_samples[3] = {
                "Một chương sách thật lắng đọng trên màn hình mực điện tử.",
                "Đọc chậm từng trang, chữ rất sắc và dịu mắt.",
                "Cuốn sách này gợi nhớ nhiều kỷ niệm buổi sớm mùa thu.",
            };
            static int s_idx = 0;
            s_idx = (s_idx + 1) % 3;
            snprintf(s_compose_comment, sizeof(s_compose_comment), "%s", k_samples[s_idx]);
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){336, 590, 320, 48}, ev->x0, ev->y0)) {
            const char *bt = (s_local_book_count > 0) ? s_local_books[s_compose_book_idx].title : "Sách đọc";
            const char *ba = (s_local_book_count > 0) ? s_local_books[s_compose_book_idx].author : "";
            const char *alias = (app_settings_ink_alias_mode() == Z_ALIAS_FIXED)
                                ? app_settings_ink_display_name() : NULL;
            if (z_ink_space_enqueue_post(bt, ba, "", "văn học", s_compose_status,
                                         s_compose_comment, alias, NULL)) {
                z_ink_sync_status_t st = z_ink_space_sync_and_fetch(s_mode, NULL, NULL, true);
                snprintf(s_status_banner, sizeof(s_status_banner), "%s",
                         st.online_ok ? "Đã chia sẻ Tin sách" : "Đã xếp vào hàng chờ offline");
                s_view = INK_VIEW_FEED;
            }
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }

    /* INK_VIEW_FEED hits */
    if (ui_rect_hit((EpdRect){340, 84, 98, 38}, ev->x0, ev->y0)) {
        z_ink_sync_status_t st = z_ink_space_sync_and_fetch(s_mode, NULL, NULL, true);
        snprintf(s_status_banner, sizeof(s_status_banner), "%s", st.status_msg);
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit((EpdRect){446, 84, 96, 38}, ev->x0, ev->y0)) {
        s_view = INK_VIEW_SAVED;
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit((EpdRect){550, 84, 110, 38}, ev->x0, ev->y0)) {
        s_view = INK_VIEW_COMPOSE;
        return APP_REDRAW_PAGE;
    }
    for (int i = 0; i < 4; ++i) {
        if (ui_rect_hit((EpdRect){28 + i * 158, 148, 150, 34}, ev->x0, ev->y0)) {
            s_mode = (z_feed_mode_t)i;
            s_page = 0;
            z_ink_sync_status_t st = z_ink_space_sync_and_fetch(s_mode, NULL, NULL, true);
            snprintf(s_status_banner, sizeof(s_status_banner), "%s", st.status_msg);
            return APP_REDRAW_PAGE;
        }
    }

    const z_feed_cache_t *fc = z_ink_space_feed_cache();
    uint16_t total = fc ? fc->count : 0;
    int start = s_page * INK_POSTS_PER_SCREEN;
    int row_y = 204;
    for (int i = 0; i < INK_POSTS_PER_SCREEN && (start + i) < (int)total; ++i) {
        const z_book_post_t *p = &fc->posts[start + i];
        int tx = 24 + 8 + Z_INK_SPACE_THUMB_W + 18;
        int ay = row_y + 184;
        if (ui_rect_hit((EpdRect){tx, ay, 112, 44}, ev->x0, ev->y0)) {
            z_ink_space_enqueue_like(p->post_id, !p->liked_by_me);
            (void)z_ink_space_sync_and_fetch(s_mode, NULL, NULL, false);
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){tx + 124, ay, 142, 44}, ev->x0, ev->y0)) {
            z_ink_space_toggle_save_book(p->book_ref, p->title_snapshot, p->author_snapshot);
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){tx + 278, ay, 134, 44}, ev->x0, ev->y0) ||
            ui_rect_hit((EpdRect){24, row_y, 636, 175}, ev->x0, ev->y0)) {
            s_selected_post = start + i;
            snprintf(s_selected_book_ref, sizeof(s_selected_book_ref), "%s", p->book_ref);
            snprintf(s_selected_book_title, sizeof(s_selected_book_title), "%s", p->title_snapshot);
            snprintf(s_selected_book_author, sizeof(s_selected_book_author), "%s", p->author_snapshot);
            s_view = INK_VIEW_BOOK;
            return APP_REDRAW_PAGE;
        }
        row_y += 252;
    }

    int pages = ((int)total + INK_POSTS_PER_SCREEN - 1) / INK_POSTS_PER_SCREEN;
    if (ui_rect_hit((EpdRect){28, 996, 140, 44}, ev->x0, ev->y0) && s_page > 0) {
        s_page--;
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit((EpdRect){516, 996, 140, 44}, ev->x0, ev->y0) && (s_page + 1) < pages) {
        s_page++;
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t ink_on_key(app_ctx_t *ctx, int key) {
    if (s_view == INK_VIEW_COMPOSE_KB) {
        ui_keyboard_end();
        s_view = INK_VIEW_COMPOSE;
        return APP_REDRAW_PAGE;
    }
    if (key == 2) { ctx->request_app = app_home_page(); return APP_REDRAW_NONE; }
    if (s_view != INK_VIEW_FEED) { s_view = INK_VIEW_FEED; return APP_REDRAW_PAGE; }
    return APP_REDRAW_NONE;
}

const app_desc_t app_ink_space = {
    .title = "Không gian Mực",
    .detail = "Bảng tin sách cộng đồng (ẩn danh, không tìm người)",
    .enter_full = false,
    .binary_ui = false,
    .persistent_navigation = true,
    .owns_keys = false,
    .on_enter = ink_on_enter,
    .on_exit = ink_on_exit,
    .render = ink_render,
    .present = ink_present,
    .on_gesture = ink_on_gesture,
    .on_key = ink_on_key,
};
