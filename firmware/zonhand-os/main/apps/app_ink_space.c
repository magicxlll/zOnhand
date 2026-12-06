/* SPDX-License-Identifier: Apache-2.0 */
/* Hallmark · route: custom (bespoke) · macrostructure: Book-Centric Slow Reading Broadsheet / Tactile Workbench · theme: Dual (Mực Giấy + Phím Nổi) · pre-emit critique: P5 H5 E5 S5 R5 V5 */
/*
 * Không Gian Mực (Ink Space) — Book-Centric Slow Reading Square
 * Hallmark Dual-Theme UI: "Mực Giấy" (Editorial Broadsheet) & "Phím Nổi" (Tactile Mechanical Deck)
 * Zero user search, zero profiles, zero follow/DM, zero open comments (v1).
 */

#include "app_ink_space.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "app_registry.h"
#include "book_epub.h"
#include "book_title.h"
#include "display.h"
#include "e0470_epaper_waveform.h"
#include "esp_timer.h"
#include "settings.h"
#include "ui_gesture.h"
#include "ui_keyboard.h"
#include "ui_kit.h"
#include "ui_menu.h"
#include "ui_nav.h"
#include "ui_nav_layout.h"
#include "ui_text_input.h"
#include "../net/zink_space_api.h"
#include "../net/zink_space_model.h"
#include "../ui/ui_zen_theme.h"
#include "../book/zbook_taxonomy.h"

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
#include "esp_attr.h"
#include "read_pico_transfer.h"
#endif
#ifndef EXT_RAM_BSS_ATTR
#define EXT_RAM_BSS_ATTR
#endif

static EXT_RAM_BSS_ATTR zink_book_post_t s_compose_preview;

#define INK_POSTS_PER_PAGE   2
#define INK_LOCAL_BOOKS_MAX 16
#define INK_SAVED_PER_PAGE   5

typedef enum {
    INK_VIEW_FEED = 0,
    INK_VIEW_BOOK,
    INK_VIEW_DETAIL,
    INK_VIEW_COMPOSE,
    INK_VIEW_COMPOSE_KB,
    INK_VIEW_IDENTITY,
    INK_VIEW_SAVED,
} ink_view_t;

typedef enum {
    INK_KB_COMMENTARY = 0,
    INK_KB_QUOTE_TEXT,
    INK_KB_ALIAS,
    INK_KB_SERVER_URL,
} ink_kb_purpose_t;

typedef struct {
    char title[128];
    char author[80];
} ink_local_book_t;

static const char *const k_categories[] = {
    "Tất cả", "Văn học", "Triết lý", "Kỹ năng", "Lịch sử", "Khoa học"
};
#define INK_CAT_COUNT 6

static const char *const k_quick_comments[] = {
    "Đọc chậm từng trang trên mực điện tử thật dễ chịu.",
    "Một cuốn sách đáng giữ lại trên kệ và đọc lại nhiều lần.",
    "Chương này gợi nhiều suy nghĩ yên tĩnh vào cuối ngày.",
};

static const char *const k_report_reasons[] = {
    "Spam / quảng cáo", "Nội dung phản cảm", "Lộ thông tin cá nhân"
};

static ink_view_t s_view = INK_VIEW_FEED;
static int s_mode_tab = 0; /* 0:Mới, 1:Yêu thích, 2:Ngẫu nhiên, 3:Chủ đề, 4:Đã lưu */
static int s_cat_idx = 0;
static int s_feed_page = 0;
static int s_book_page = 0;
static int s_saved_page = 0;
static bool s_offline_cached = false;
static bool s_initial_synced = false;
static char s_status_banner[128] = "Không gian Mực — chạm Làm mới để tải tin sách";

/* Active selected post / book */
static EXT_RAM_BSS_ATTR zink_book_post_t s_active_post;
static bool s_has_active_post = false;
static bool s_report_open = false;
static char s_book_filter_ref[64];
static char s_book_filter_title[128];
static char s_book_filter_author[80];

/* Composer state */
static EXT_RAM_BSS_ATTR ink_local_book_t s_local_books[INK_LOCAL_BOOKS_MAX];
static int s_local_book_count = 0;
static int s_comp_book_idx = 0;
static zink_post_kind_t s_comp_kind = ZINK_POST_BOOK;
static zink_post_book_status_t s_comp_status = ZINK_BOOK_STATUS_READING;
static int s_comp_cat_idx = 1; /* Văn học */
static char s_comp_title[128];
static char s_comp_author[80];
static EXT_RAM_BSS_ATTR char s_comp_quote[600];
static EXT_RAM_BSS_ATTR char s_comp_comment[600] = "Một chương sách thật lắng đọng trên màn hình mực điện tử.";
static bool s_comp_preview = false;
static bool s_pending_external_compose = false;
static uint32_t s_alias_seed = 1u;

/* Keyboard state */
static ink_kb_purpose_t s_kb_purpose = INK_KB_COMMENTARY;
static EXT_RAM_BSS_ATTR char s_kb_buf[600];
static ui_text_edit_t s_kb_edit;
static EpdRect s_kb_dirty;
static bool s_kb_layout = false;
static bool s_kb_settle = false;

/* ---- Public Cross-App Compose Triggers ---- */

static void apply_reading_pct_status(uint8_t pct) {
    s_comp_status = (pct >= 95u) ? ZINK_BOOK_STATUS_FINISHED : ZINK_BOOK_STATUS_READING;
}

void app_ink_space_open_compose_book(const char *title, const char *author, uint8_t reading_pct) {
    s_comp_kind = ZINK_POST_BOOK;
    snprintf(s_comp_title, sizeof(s_comp_title), "%s", (title && title[0]) ? title : "Sách đang đọc");
    snprintf(s_comp_author, sizeof(s_comp_author), "%s", (author && author[0]) ? author : "");
    s_comp_quote[0] = '\0';
    apply_reading_pct_status(reading_pct);
    snprintf(s_comp_comment, sizeof(s_comp_comment), "%s",
             reading_pct >= 95u ? k_quick_comments[1] : k_quick_comments[0]);
    s_comp_preview = false;
    s_pending_external_compose = true;
}

void app_ink_space_open_compose_quote(const char *title, const char *author,
                                      const char *quote_utf8, uint8_t reading_pct) {
    s_comp_kind = ZINK_POST_QUOTE;
    snprintf(s_comp_title, sizeof(s_comp_title), "%s", (title && title[0]) ? title : "Sách đang đọc");
    snprintf(s_comp_author, sizeof(s_comp_author), "%s", (author && author[0]) ? author : "");
    snprintf(s_comp_quote, sizeof(s_comp_quote), "%s", (quote_utf8 && quote_utf8[0]) ? quote_utf8 : "");
    apply_reading_pct_status(reading_pct);
    snprintf(s_comp_comment, sizeof(s_comp_comment), "Một đoạn hay muốn giữ lại trong Không gian Mực.");
    s_comp_preview = false;
    s_pending_external_compose = true;
}

/* ---- UTF-8 & Text Helpers ---- */

static size_t utf8_cp_bytes(unsigned char c) {
    if (c < 0x80u) return 1u;
    if ((c & 0xE0u) == 0xC0u) return 2u;
    if ((c & 0xF0u) == 0xE0u) return 3u;
    if ((c & 0xF8u) == 0xF0u) return 4u;
    return 1u;
}

static void fit_line_ellipsis(char *buf, size_t cap, int px, int max_w) {
    if (!buf || !buf[0] || max_w < 20) return;
    if (ui_text_fixed_width_px(px, buf) <= max_w) return;
    int ew = ui_text_fixed_width_px(px, "...");
    while (buf[0] && ui_text_fixed_width_px(px, buf) + ew > max_w) {
        size_t n = strlen(buf) - 1;
        while (n > 0 && ((unsigned char)buf[n] & 0xC0u) == 0x80u) --n;
        buf[n] = '\0';
    }
    size_t n = strlen(buf);
    if (n + 4 <= cap) strcat(buf, "...");
}

static int draw_wrapped_text(uint8_t *fb, EpdRect box, int px, const char *text,
                             int max_lines, uint8_t gray) {
    if (!fb || !text || !text[0] || box.width <= 20 || max_lines <= 0) return 0;
    const int line_h = px + 6;
    const char *p = text;
    int lines_drawn = 0;

    for (int line = 0; line < max_lines && *p; ++line) {
        char line_buf[280];
        size_t i = 0;
        size_t best_len = 0;
        while (p[i] && i + 4 < sizeof(line_buf)) {
            if (p[i] == '\n' || p[i] == '\r') {
                best_len = i;
                break;
            }
            size_t cb = utf8_cp_bytes((unsigned char)p[i]);
            if (strnlen(p + i, cb) < cb) break;
            memcpy(line_buf + i, p + i, cb);
            i += cb;
            line_buf[i] = '\0';
            if (ui_text_fixed_width_px(px, line_buf) > box.width) {
                if (best_len == 0) {
                    /* Roll back the last char so single long word fits */
                    best_len = (i > cb) ? (i - cb) : i;
                }
                break;
            }
            if (p[i] == '\0' || p[i] == ' ' || p[i] == '\n' || p[i] == '\r') {
                best_len = i;
            } else if (best_len == 0) {
                best_len = i;
            }
        }
        if (best_len == 0) best_len = i;
        if (best_len >= sizeof(line_buf)) best_len = sizeof(line_buf) - 1;
        memcpy(line_buf, p, best_len);
        line_buf[best_len] = '\0';

        const char *next_p = p + best_len;
        while (*next_p == ' ' || *next_p == '\r' || *next_p == '\n') ++next_p;
        if (line == max_lines - 1 && *next_p != '\0') {
            fit_line_ellipsis(line_buf, sizeof(line_buf), px, box.width);
        }
        ui_text_fixed_ink_vc(fb, box.x, box.y + line * line_h + line_h / 2, px,
                             line_buf, EPD_DRAW_ALIGN_LEFT, gray);
        lines_drawn++;
        p = next_p;
    }
    return lines_drawn;
}

static void format_relative_time(uint64_t created_s, char *out, size_t cap) {
    if (!out || cap == 0) return;
    if (created_s == 0) {
        snprintf(out, cap, "Vừa xong");
        return;
    }
    time_t now = time(NULL);
    if (now <= 0 || (uint64_t)now <= created_s) {
        snprintf(out, cap, "Vừa xong");
        return;
    }
    uint64_t diff = (uint64_t)now - created_s;
    if (diff < 60u) snprintf(out, cap, "Vừa xong");
    else if (diff < 3600u) snprintf(out, cap, "%llu phút", (unsigned long long)(diff / 60u));
    else if (diff < 86400u) snprintf(out, cap, "%llu giờ", (unsigned long long)(diff / 3600u));
    else snprintf(out, cap, "%llu ngày", (unsigned long long)(diff / 86400u));
}

/* ---- Local Books Scanner for Composer ---- */

static void scan_local_books(void) {
    s_local_book_count = 0;
    const char *dir_path = app_settings_books_dir();
    if (!dir_path || !dir_path[0]) dir_path = "/sdcard/books";
    DIR *d = opendir(dir_path);
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL && s_local_book_count < INK_LOCAL_BOOKS_MAX) {
            if (ent->d_name[0] == '.' || strncmp(ent->d_name, "._", 2) == 0) continue;
            const char *ext = strrchr(ent->d_name, '.');
            if (!ext) continue;
            if (strcasecmp(ext, ".epub") != 0 && strcasecmp(ext, ".txt") != 0 &&
                strcasecmp(ext, ".pdf") != 0 && strcasecmp(ext, ".cbz") != 0) {
                continue;
            }
            char full[300], title[128], author[80];
            snprintf(full, sizeof(full), "%s/%s", dir_path, ent->d_name);
            title[0] = '\0';
            author[0] = '\0';
            if (strcasecmp(ext, ".epub") == 0) {
                (void)book_epub_metadata_cached(full, title, sizeof(title), author, sizeof(author));
            }
            if (!title[0] && !book_title_from_path(full, title, sizeof(title))) {
                snprintf(title, sizeof(title), "%.127s", ent->d_name);
            }
            snprintf(s_local_books[s_local_book_count].title, 128, "%s", title);
            snprintf(s_local_books[s_local_book_count].author, 80, "%s",
                     author[0] ? author : "Thư viện trên máy");
            s_local_book_count++;
        }
        closedir(d);
    }
    if (s_local_book_count == 0) {
        snprintf(s_local_books[0].title, 128, "Dế Mèn Phiêu Lưu Ký");
        snprintf(s_local_books[0].author, 80, "Tô Hoài");
        s_local_book_count = 1;
    }
    if (s_comp_book_idx >= s_local_book_count) s_comp_book_idx = 0;
}

static void sync_composer_book_from_idx(void) {
    if (s_local_book_count <= 0) scan_local_books();
    if (s_comp_book_idx < 0 || s_comp_book_idx >= s_local_book_count) s_comp_book_idx = 0;
    strlcpy(s_comp_title, s_local_books[s_comp_book_idx].title, sizeof(s_comp_title));
    strlcpy(s_comp_author, s_local_books[s_comp_book_idx].author, sizeof(s_comp_author));
}

/* ---- Sync & Feed Filtering ---- */

static zink_feed_mode_t active_api_mode(void) {
    if (s_mode_tab == 1) return ZINK_FEED_LIKED;
    if (s_mode_tab == 2) return ZINK_FEED_RANDOM;
    if (s_mode_tab == 3) return ZINK_FEED_CATEGORY;
    return ZINK_FEED_NEW;
}

static void trigger_sync(bool fetch_feed) {
    const char *cat = (s_mode_tab == 3 && s_cat_idx > 0 && s_cat_idx < INK_CAT_COUNT)
                          ? k_categories[s_cat_idx]
                          : NULL;
    const char *bref = (s_view == INK_VIEW_BOOK && s_book_filter_ref[0])
                           ? s_book_filter_ref
                           : NULL;
    zink_sync_status_t st = zink_space_sync_and_fetch(active_api_mode(), cat, NULL, bref, fetch_feed);
    s_offline_cached = st.using_cached_offline;
    if (st.status_msg[0]) {
        snprintf(s_status_banner, sizeof(s_status_banner), "%s", st.status_msg);
    }
}

static int collect_feed_posts(const zink_book_post_t **out_ptrs, int max_ptrs) {
    const zink_feed_cache_t *cache = zink_space_feed_cache();
    if (!cache || !out_ptrs || max_ptrs <= 0) return 0;

    int count = 0;
    const char *want_cat = (s_mode_tab == 3 && s_cat_idx > 0 && s_cat_idx < INK_CAT_COUNT)
                               ? k_categories[s_cat_idx]
                               : NULL;

    for (uint16_t i = 0; i < cache->count && count < max_ptrs; ++i) {
        const zink_book_post_t *p = &cache->posts[i];
        if (s_view == INK_VIEW_BOOK && s_book_filter_ref[0]) {
            if (strcmp(p->book_ref, s_book_filter_ref) != 0) continue;
        }
        if (want_cat && p->category[0] && strcasecmp(p->category, want_cat) != 0) {
            continue;
        }
        out_ptrs[count++] = p;
    }

    if (s_mode_tab == 1 && count > 1) {
        /* Sort by like_count desc locally for instant responsiveness */
        for (int i = 0; i < count - 1; ++i) {
            for (int j = i + 1; j < count; ++j) {
                if (out_ptrs[j]->like_count > out_ptrs[i]->like_count) {
                    const zink_book_post_t *tmp = out_ptrs[i];
                    out_ptrs[i] = out_ptrs[j];
                    out_ptrs[j] = tmp;
                }
            }
        }
    }
    return count;
}

static uint16_t pending_outbox_count(void) {
    const zink_outbox_queue_t *ob = zink_space_outbox();
    if (!ob) return 0;
    uint16_t n = 0;
    for (uint16_t i = 0; i < ob->count; ++i) {
        if (ob->entries[i].state == ZINK_OUTBOX_PENDING) ++n;
    }
    return n;
}

/* ---- Geometry Contracts (684x1216 Integer Pixels, Touch >= 44x44) ---- */

static EpdRect hdr_refresh_rect(void)  { return (EpdRect){ 378, 90, 50, 50 }; }
static EpdRect hdr_identity_rect(void) { return (EpdRect){ 436, 90, 50, 50 }; }
static EpdRect hdr_compose_rect(void)  { return (EpdRect){ 494, 90, 154, 50 }; }
static EpdRect mode_bar_rect(void)     { return (EpdRect){ 36, 158, 612, 50 }; }
static EpdRect cat_bar_rect(void)      { return (EpdRect){ 36, 214, 612, 44 }; }

static EpdRect feed_card_rect(int slot, bool cat_open) {
    int y0 = cat_open ? 266 : 220;
    int h = cat_open ? 348 : 370;
    int gap = cat_open ? 14 : 16;
    return (EpdRect){ 36, y0 + slot * (h + gap), 612, h };
}

static EpdRect feed_pager_prev_rect(void) { return (EpdRect){ 36, 998, 168, 52 }; }
static EpdRect feed_pager_next_rect(void) { return (EpdRect){ 480, 998, 168, 52 }; }

static int post_action_top_y(EpdRect card, bool is_quote, bool tactile) {
    (void)is_quote;
    (void)tactile;
    return card.y + card.height - 46;
}

/* Card internal hitboxes (all >= 44px touch height) */
static EpdRect post_book_hit_rect(EpdRect card)   { return (EpdRect){ card.x + 8, card.y + 8, 124, 164 }; }
static EpdRect post_title_hit_rect(EpdRect card)  { return (EpdRect){ card.x + 138, card.y + 34, card.width - 150, 46 }; }
static EpdRect post_heart_hit_rect(EpdRect card, bool is_quote, bool tactile) {
    return (EpdRect){ card.x + 136, post_action_top_y(card, is_quote, tactile) - 6, 84, 48 };
}
static EpdRect post_save_hit_rect(EpdRect card, bool is_quote, bool tactile) {
    return (EpdRect){ card.x + 220, post_action_top_y(card, is_quote, tactile) - 6, 134, 48 };
}
static EpdRect post_detail_hit_rect(EpdRect card, bool is_quote, bool tactile) {
    return (EpdRect){ card.x + 354, post_action_top_y(card, is_quote, tactile) - 6, 118, 48 };
}
static EpdRect post_book_btn_rect(EpdRect card, bool is_quote, bool tactile) {
    return (EpdRect){ card.x + 472, post_action_top_y(card, is_quote, tactile) - 6, 132, 48 };
}

static int count_wrapped_lines(int px, const char *text, int max_w, int max_lines) {
    if (!text || !text[0] || max_w <= 20 || max_lines <= 0) return 0;
    const char *p = text;
    int lines = 0;
    for (int line = 0; line < max_lines && *p; ++line) {
        char line_buf[280];
        size_t i = 0, best_len = 0;
        while (p[i] && i + 4 < sizeof(line_buf)) {
            if (p[i] == '\n' || p[i] == '\r') { best_len = i; break; }
            size_t cb = utf8_cp_bytes((unsigned char)p[i]);
            if (strnlen(p + i, cb) < cb) break;
            memcpy(line_buf + i, p + i, cb);
            i += cb;
            line_buf[i] = '\0';
            if (ui_text_fixed_width_px(px, line_buf) > max_w) {
                if (best_len == 0) best_len = (i > cb) ? (i - cb) : i;
                break;
            }
            if (p[i] == '\0' || p[i] == ' ' || p[i] == '\n' || p[i] == '\r') best_len = i;
            else if (best_len == 0) best_len = i;
        }
        if (best_len == 0) best_len = i;
        p += best_len;
        while (*p == ' ' || *p == '\r' || *p == '\n') ++p;
        ++lines;
    }
    return lines;
}

/* ---- Borderless Editorial Button Helper (Zero outer borders & zero solid black fill) ---- */

static void draw_ink_editorial_control(uint8_t *fb, EpdRect r, const char *label,
                                       int icon_id, bool active, bool underline,
                                       bool enabled, int px, enum EpdFontFlags align) {
    uint8_t fg = !enabled ? UI_PRESS_MUTED : (active ? UI_PRESS_INK : UI_PRESS_CHARCOAL);
    int cy = r.y + r.height / 2;
    int tw = (label && label[0]) ? ui_text_fixed_width_px(px, label) : 0;
    bool has_icon = (icon_id >= 0 && icon_id < UI_ICON_COUNT);
    int isz = (px >= 28) ? 32 : 28;
    int gap = (has_icon && tw > 0) ? 6 : 0;
    while (label && label[0] && px > 20 &&
           ((has_icon ? isz + gap : 0) + tw) > r.width - 4) {
        --px;
        tw = ui_text_fixed_width_px(px, label);
    }
    int total_w = (has_icon ? isz : 0) + gap + tw;
    int sx = r.x;
    if (align == EPD_DRAW_ALIGN_CENTER) sx = r.x + (r.width - total_w) / 2;
    else if (align == EPD_DRAW_ALIGN_RIGHT) sx = r.x + r.width - total_w;

    int cur_x = sx;
    if (has_icon) {
        ui_draw_icon(fb, cur_x + isz / 2, cy, isz, (ui_icon_t)icon_id, fg);
        cur_x += isz + gap;
    }
    if (label && label[0]) {
        ui_text_fixed_ink_vc(fb, cur_x, cy, px, label, EPD_DRAW_ALIGN_LEFT, fg);
        if (active && enabled) {
            ui_text_fixed_ink_vc(fb, cur_x + 1, cy, px, label, EPD_DRAW_ALIGN_LEFT, fg);
        }
    }
    if (underline && enabled && total_w > 6) {
        ui_fill_rect_fast((EpdRect){ sx, cy + px / 2 + 5, total_w, 2 }, UI_PRESS_INK, fb);
    }
}

static void draw_theme_pill_or_chip(uint8_t *fb, EpdRect r, const char *label,
                                    int icon_id, bool active, bool primary_btn) {
    /* Hallmark Mực Giấy & Phím Nổi Ink Space: clean borderless controls without outer boxes */
    int px = (r.height >= 48 && primary_btn) ? 27 : 25;
    draw_ink_editorial_control(fb, r, label, icon_id, active, active && primary_btn, true, px,
                               EPD_DRAW_ALIGN_CENTER);
}

static void draw_post_card(uint8_t *fb, EpdRect card, const zink_book_post_t *p, bool last_on_page) {
    if (!fb || !p) return;
    const bool tactile = ui_theme_is_tactile();
    const bool is_quote = (p->post_kind == ZINK_POST_QUOTE && p->quote_text[0] != '\0');
    const bool saved = zink_space_is_book_saved(p->book_ref);

    int top_pad = (tactile && is_quote) ? 28 : 14;
    int action_y = post_action_top_y(card, is_quote, tactile);
    int foot_y = action_y + 34;

    if (tactile) {
        ui_tactile_draw_shadow_box(fb, card, UI_TACTILE_RADIUS_LG, UI_TACTILE_PAPER, 3, 3, false);
        if (is_quote) {
            ui_tactile_draw_diagonal_stripes(fb, (EpdRect){ card.x + 2, card.y + 2, card.width - 4, 18 }, 6, 0x40);
            ui_fill_rect_fast((EpdRect){ card.x, card.y + 20, card.width, 2 }, UI_TACTILE_BORDER, fb);
        }
    } else {
        ui_fill_rect_fast(card, UI_PRESS_PAPER, fb);
        if (is_quote) {
            ui_fill_rect_fast((EpdRect){ card.x, card.y + top_pad, 3, foot_y - (card.y + top_pad) },
                              UI_PRESS_INK, fb);
        }
        if (!last_on_page) {
            ui_hairline(fb, card.y + card.height + 7, card.x, card.width, UI_PRESS_RULE_LIGHT);
        }
    }

    /* Left Bookplate Cover */
    EpdRect cov = { card.x + 14, card.y + top_pad, 112, card.height >= 310 ? 162 : 140 };
    ui_press_draw_book_cover(fb, cov, p->title_snapshot,
                             p->author_snapshot[0] ? p->author_snapshot : "Mực",
                             ui_press_hash_str(p->book_ref));
    if (!tactile) {
        ui_draw_round_rect(fb, cov, UI_PRESS_RADIUS_SM, UI_PRESS_BORDER);
    }

    /* Status stamp underneath cover */
    EpdRect st_chip = { cov.x, cov.y + cov.height + 8, cov.width, 30 };
    const char *st_lbl = (p->status == ZINK_BOOK_STATUS_FINISHED) ? "ĐÃ ĐỌC" : "ĐANG ĐỌC";
    if (p->status == ZINK_BOOK_STATUS_FINISHED) {
        ui_fill_round_rect(fb, st_chip, 4, UI_PRESS_CHARCOAL);
        ui_text_fixed_ink_vc(fb, st_chip.x + st_chip.width / 2, st_chip.y + st_chip.height / 2,
                             25, st_lbl, EPD_DRAW_ALIGN_CENTER, UI_PRESS_PAPER);
    } else {
        ui_draw_round_rect(fb, st_chip, 4, UI_PRESS_BORDER);
        ui_text_fixed_ink_vc(fb, st_chip.x + st_chip.width / 2, st_chip.y + st_chip.height / 2,
                             25, st_lbl, EPD_DRAW_ALIGN_CENTER, UI_PRESS_CHARCOAL);
    }
    if (is_quote) {
        EpdRect q_chip = { cov.x, st_chip.y + 36, cov.width, 28 };
        ui_fill_rect_fast(q_chip, UI_PRESS_WASH, fb);
        ui_draw_round_rect(fb, q_chip, 3, UI_PRESS_MUTED);
        ui_text_fixed_ink_vc(fb, q_chip.x + q_chip.width / 2, q_chip.y + q_chip.height / 2,
                             23, "TRÍCH DẪN", EPD_DRAW_ALIGN_CENTER, UI_PRESS_INK);
    }

    /* Right Broadsheet Content Column */
    int rx = card.x + 140;
    int rw = card.width - 154;

    char ago[24];
    format_relative_time(p->created_at_s, ago, sizeof(ago));
    char right_meta[64];
    snprintf(right_meta, sizeof(right_meta), "%s · %s",
             p->category[0] ? p->category : "Văn học",
             p->pending_local ? "Chờ gửi" : ago);
    int rmeta_w = ui_text_fixed_width_px(26, right_meta);

    char alias_line[128];
    snprintf(alias_line, sizeof(alias_line), "%s %s",
             p->display_name_snapshot[0] ? p->display_name_snapshot : "Một người đọc",
             p->status == ZINK_BOOK_STATUS_FINISHED ? "đã đọc" : "đang đọc");
    fit_line_ellipsis(alias_line, sizeof(alias_line), 26, rw - rmeta_w - 12);
    ui_text_fixed_ink_vc(fb, rx, card.y + top_pad + 12, 26, alias_line,
                         EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    ui_text_fixed_ink_vc(fb, card.x + card.width - 14, card.y + top_pad + 12, 26, right_meta,
                         EPD_DRAW_ALIGN_RIGHT, UI_PRESS_MUTED);

    /* Book Title + Author */
    char title_author[192];
    if (p->author_snapshot[0]) {
        snprintf(title_author, sizeof(title_author), "%.110s — %.70s", p->title_snapshot, p->author_snapshot);
    } else {
        strlcpy(title_author, p->title_snapshot, sizeof(title_author));
    }
    fit_line_ellipsis(title_author, sizeof(title_author), 36, rw);
    ui_text_fixed_vc(fb, rx, card.y + top_pad + 46, 36, title_author,
                     EPD_DRAW_ALIGN_LEFT, false);

    int body_y = card.y + top_pad + 74;
    if (is_quote) {
        int max_qlines = (card.height >= 330) ? 4 : 2;
        int q_lines = count_wrapped_lines(27, p->quote_text, rw - 52, max_qlines);
        if (q_lines < 1) q_lines = 1;
        int qh = q_lines * 33 + 18;
        if (qh > action_y - body_y - 10) qh = action_y - body_y - 10;
        EpdRect qbox = { rx, body_y, rw, qh };
        ui_fill_round_rect(fb, qbox, 6, tactile ? UI_TACTILE_CANVAS : UI_PRESS_WASH);
        ui_fill_rect_fast((EpdRect){ qbox.x, qbox.y + 4, 3, qbox.height - 8 }, UI_PRESS_INK, fb);
        ui_draw_icon(fb, qbox.x + 22, qbox.y + 24, UI_ICON_SZ_SM, UI_ICON_PH_QUOTES_FILL, UI_PRESS_MUTED);
        draw_wrapped_text(fb, (EpdRect){ qbox.x + 42, qbox.y + 8, qbox.width - 52, qbox.height - 12 },
                          27, p->quote_text, max_qlines, UI_PRESS_INK);
        int rem_h = action_y - (qbox.y + qbox.height + 8);
        if (p->commentary[0] && rem_h >= 30) {
            int c_lines = rem_h >= 66 ? 2 : 1;
            draw_wrapped_text(fb, (EpdRect){ rx, qbox.y + qbox.height + 8, rw, rem_h },
                              25, p->commentary, c_lines, UI_PRESS_MUTED);
        }
    } else {
        int max_blines = (card.height >= 330) ? 6 : 3;
        ui_press_draw_quote_glyph(fb, rx, body_y + 4, UI_PRESS_MUTED);
        draw_wrapped_text(fb, (EpdRect){ rx + 26, body_y + 2, rw - 28, action_y - body_y - 8 },
                          28, p->commentary[0] ? p->commentary : p->quote_text, max_blines, UI_PRESS_CHARCOAL);
    }

    /* Action Footer */
    char like_lbl[24];
    snprintf(like_lbl, sizeof(like_lbl), "%d", (int)p->like_count);
    EpdRect r_heart  = { rx, action_y, 76, 36 };
    EpdRect r_save   = { rx + 82, action_y, 130, 36 };
    EpdRect r_detail = { rx + 216, action_y, 114, 36 };
    EpdRect r_book   = { rx + 334, action_y, 122, 36 };

    draw_ink_editorial_control(fb, r_heart, like_lbl,
                               p->liked_by_me ? UI_ICON_PH_HEART_FILL : UI_ICON_PH_HEART_DUOTONE,
                               p->liked_by_me, false, true, 25, EPD_DRAW_ALIGN_LEFT);
    draw_ink_editorial_control(fb, r_save, saved ? "Đã lưu" : "Lưu sách",
                               saved ? UI_ICON_PH_BOOKMARK_SIMPLE_FILL : UI_ICON_PH_BOOKMARK_SIMPLE_DUOTONE,
                               saved, false, true, 25, EPD_DRAW_ALIGN_LEFT);
    draw_ink_editorial_control(fb, r_detail, "Cảm nhận", UI_PRESS_ICON_NONE,
                               false, false, true, 25, EPD_DRAW_ALIGN_CENTER);
    draw_ink_editorial_control(fb, r_book, "Cùng sách ›", UI_PRESS_ICON_NONE,
                               false, false, true, 25, EPD_DRAW_ALIGN_RIGHT);
}

/* ---- Render Views ---- */

static void render_header_chrome(uint8_t *fb, const char *eyebrow, const char *title,
                                 bool with_back, bool offline_badge) {
    const bool tactile = ui_theme_is_tactile();
    if (tactile) {
        ui_fill_rect_fast((EpdRect){ 0, 68, UI_LOCK_WIDTH, UI_NAV_REFRESH_END - 68 },
                          UI_TACTILE_CANVAS, fb);
    }
    if (with_back) {
        ui_nav_back(fb, 36, 79);
    }
    int tx = with_back ? 116 : 36;
    if (offline_badge) {
        ui_draw_icon(fb, tx + 14, 82, UI_ICON_SZ_SM, UI_ICON_PX_ALERT, UI_PRESS_INK);
        ui_text_fixed_ink_vc(fb, tx + 34, 82, UI_TYPE_MICRO, eyebrow, EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
    } else {
        ui_text_fixed_ink_vc(fb, tx, 82, UI_TYPE_MICRO, eyebrow, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    }
    if (!with_back) {
        ui_draw_icon(fb, tx + 18, 118, UI_ICON_SZ_MD, UI_ICON_PH_DROP_FILL, UI_PRESS_INK);
        ui_text_fixed_vc(fb, tx + 42, 118, UI_TYPE_BODY, title, EPD_DRAW_ALIGN_LEFT, false);
    } else {
        ui_text_fixed_vc(fb, tx, 118, UI_TYPE_BODY, title, EPD_DRAW_ALIGN_LEFT, false);
    }
    ui_press_draw_double_rule(fb, 36, 148, 612);
}

static void render_feed_header_and_modes(uint8_t *fb) {
    render_header_chrome(fb,
                         s_offline_cached ? "MỰC · BẢN ĐÃ LƯU" : "QUẢNG TRƯỜNG SÁCH",
                         "Mực", false, s_offline_cached);

    /* Top-right action cluster */
    ui_press_draw_icon_stamp(fb, hdr_refresh_rect(), UI_ICON_TB_REFRESH, false);
    ui_press_draw_icon_stamp(fb, hdr_identity_rect(), UI_ICON_TB_LOCK_ACCESS, false);
    uint16_t pend = pending_outbox_count();
    if (pend > 0) {
        char pstr[8];
        snprintf(pstr, sizeof(pstr), "%u", (unsigned)pend);
        EpdRect dot = { hdr_identity_rect().x + 26, hdr_identity_rect().y - 2, 24, 24 };
        ui_fill_round_rect(fb, dot, 12, UI_PRESS_INK);
        ui_text_fixed_ink_vc(fb, dot.x + 12, dot.y + 12, 20, pstr, EPD_DRAW_ALIGN_CENTER, UI_PRESS_PAPER);
    }
    draw_ink_editorial_control(fb, hdr_compose_rect(), "Chia sẻ", UI_ICON_PH_FEATHER_FILL,
                               true, true, true, 27, EPD_DRAW_ALIGN_CENTER);

    /* 5-Tab Mode Rail */
    const zink_saved_books_t *saved = zink_space_saved_books();
    char saved_tab[32];
    snprintf(saved_tab, sizeof(saved_tab), "Lưu (%u)", saved ? (unsigned)saved->count : 0u);
    const char *mode_labels[5] = { "Mới", "Thích", "Ngẫu nhiên", "Chủ đề", saved_tab };

    if (ui_theme_is_tactile()) {
        ui_press_draw_tab_strip(fb, mode_bar_rect(), mode_labels, 5, s_mode_tab);
    } else {
        EpdRect bar = mode_bar_rect();
        int seg_w = bar.width / 5;
        for (int i = 0; i < 5; ++i) {
            int sx = bar.x + i * seg_w;
            int cx = sx + seg_w / 2;
            bool active = (i == s_mode_tab);
            if (i > 0) {
                ui_fill_rect_fast((EpdRect){ sx, bar.y + 10, 1, bar.height - 20 }, UI_PRESS_RULE_LIGHT, fb);
            }
            int tpx = 26;
            while (tpx > 18 && ui_text_fixed_width_px(tpx, mode_labels[i]) > seg_w - 8) --tpx;
            ui_text_fixed_ink_vc(fb, cx, bar.y + bar.height / 2, tpx, mode_labels[i],
                                 EPD_DRAW_ALIGN_CENTER, active ? UI_PRESS_INK : UI_PRESS_CHARCOAL);
            if (active) {
                ui_fill_rect_fast((EpdRect){ sx + 8, bar.y + bar.height - 4, seg_w - 16, 4 }, UI_PRESS_INK, fb);
            }
        }
        ui_hairline(fb, bar.y + bar.height, bar.x, bar.width, UI_PRESS_RULE_LIGHT);
    }
}

static void render_feed(uint8_t *fb) {
    render_feed_header_and_modes(fb);

    bool cat_open = (s_mode_tab == 3);
    if (cat_open) {
        EpdRect cbar = cat_bar_rect();
        int cw = cbar.width / INK_CAT_COUNT;
        for (int i = 0; i < INK_CAT_COUNT; ++i) {
            EpdRect cr = { cbar.x + i * cw + 2, cbar.y + 2, cw - 4, cbar.height - 4 };
            draw_ink_editorial_control(fb, cr, k_categories[i], UI_PRESS_ICON_NONE,
                                       i == s_cat_idx, i == s_cat_idx, true, 24, EPD_DRAW_ALIGN_CENTER);
        }
    }

    const zink_book_post_t *posts[ZINK_FEED_CACHE_MAX];
    int total = collect_feed_posts(posts, ZINK_FEED_CACHE_MAX);
    int pages = (total + INK_POSTS_PER_PAGE - 1) / INK_POSTS_PER_PAGE;
    if (pages < 1) pages = 1;
    if (s_feed_page >= pages) s_feed_page = pages - 1;
    if (s_feed_page < 0) s_feed_page = 0;

    if (total == 0) {
        EpdRect empty = { 42, 330, 600, 340 };
        ui_press_draw_folio_card(fb, empty, UI_PRESS_PAPER, UI_PRESS_BORDER);
        ui_draw_icon(fb, 342, 408, UI_ICON_SZ_LG + 8, UI_ICON_PH_DROP_DUOTONE, UI_PRESS_CHARCOAL);
        ui_text_fixed_vc(fb, 342, 470, UI_TYPE_CAPTION, "Chưa có tin sách trong mục này", EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){ empty.x + 24, 504, empty.width - 48, 52 }, 22,
                    s_status_banner, EPD_DRAW_ALIGN_CENTER, false);
        draw_theme_pill_or_chip(fb, (EpdRect){ 152, 578, 380, 56 }, "+ Chia sẻ cuốn sách đầu tiên",
                                UI_ICON_PH_FEATHER_FILL, true, true);
    } else {
        int start = s_feed_page * INK_POSTS_PER_PAGE;
        int remain = total - start;
        int show_n = remain < INK_POSTS_PER_PAGE ? remain : INK_POSTS_PER_PAGE;
        for (int slot = 0; slot < show_n; ++slot) {
            EpdRect cr = feed_card_rect(slot, cat_open);
            draw_post_card(fb, cr, posts[start + slot], slot == show_n - 1);
        }
    }

    /* Bottom Pager */
    char pg_lbl[96];
    snprintf(pg_lbl, sizeof(pg_lbl), "Trang %d/%d · %d tin", s_feed_page + 1, pages, total);
    draw_ink_editorial_control(fb, feed_pager_prev_rect(), "← Trước", UI_PRESS_ICON_NONE,
                               s_feed_page > 0, false, s_feed_page > 0, 29, EPD_DRAW_ALIGN_LEFT);
    ui_text_fixed_ink_vc(fb, 342, 1024, 28, pg_lbl, EPD_DRAW_ALIGN_CENTER, UI_PRESS_CHARCOAL);
    draw_ink_editorial_control(fb, feed_pager_next_rect(), "Sau →", UI_PRESS_ICON_NONE,
                               s_feed_page + 1 < pages, false, s_feed_page + 1 < pages, 29, EPD_DRAW_ALIGN_RIGHT);

    ui_nav_draw(fb, 9);
}

static void render_book_folio(uint8_t *fb) {
    render_header_chrome(fb, "TỦ SÁCH CỘNG ĐỒNG",
                         s_book_filter_title[0] ? s_book_filter_title : "Chi tiết sách", true, false);

    EpdRect hero = { 36, 162, 612, 204 };
    ui_press_draw_folio_card(fb, hero, UI_PRESS_PAPER, UI_PRESS_BORDER);

    EpdRect cov = { hero.x + 14, hero.y + 14, 118, 174 };
    ui_press_draw_book_cover(fb, cov, s_book_filter_title,
                             s_book_filter_author[0] ? s_book_filter_author : "Mực",
                             ui_press_hash_str(s_book_filter_ref));
    ui_draw_round_rect(fb, cov, UI_PRESS_RADIUS_SM, UI_PRESS_BORDER);

    int tx = hero.x + 146;
    int tw = hero.width - 160;
    char tbuf[128], abuf[96];
    snprintf(tbuf, sizeof(tbuf), "%s", s_book_filter_title);
    fit_line_ellipsis(tbuf, sizeof(tbuf), 34, tw);
    ui_text_fixed_vc(fb, tx, hero.y + 36, 34, tbuf, EPD_DRAW_ALIGN_LEFT, false);

    snprintf(abuf, sizeof(abuf), "Tác giả: %s",
             s_book_filter_author[0] ? s_book_filter_author : "Chưa rõ tác giả");
    fit_line_ellipsis(abuf, sizeof(abuf), 28, tw);
    ui_text_fixed_ink_vc(fb, tx, hero.y + 72, 28, abuf, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);

    const zink_book_post_t *posts[ZINK_FEED_CACHE_MAX];
    int total = collect_feed_posts(posts, ZINK_FEED_CACHE_MAX);
    char meta[96];
    snprintf(meta, sizeof(meta), "%d tin chia sẻ & trích dẫn", total);
    fit_line_ellipsis(meta, sizeof(meta), 27, tw);
    ui_text_fixed_ink_vc(fb, tx, hero.y + 104, 27, meta, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);

    bool saved = zink_space_is_book_saved(s_book_filter_ref);
    draw_theme_pill_or_chip(fb, (EpdRect){ tx, hero.y + 132, 210, 52 },
                            saved ? "Đã lưu" : "Lưu sách",
                            saved ? UI_ICON_PH_BOOKMARK_SIMPLE_FILL : UI_ICON_PH_BOOKMARK_SIMPLE_DUOTONE,
                            saved, true);
    draw_theme_pill_or_chip(fb, (EpdRect){ tx + 218, hero.y + 132, 232, 52 },
                            "Viết về sách", UI_ICON_PH_FEATHER_FILL, true, true);

    /* 2 posts per page below hero */
    int pages = (total + 1) / 2;
    if (pages < 1) pages = 1;
    if (s_book_page >= pages) s_book_page = pages - 1;
    if (s_book_page < 0) s_book_page = 0;

    if (total == 0) {
        ui_text_fixed_ink_vc(fb, 342, 520, 29, "Chưa có tin sách cho tác phẩm này.",
                             EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
    } else {
        int start = s_book_page * 2;
        for (int s = 0; s < 2 && start + s < total; ++s) {
            EpdRect cr = { 36, 380 + s * 302, 612, 286 };
            draw_post_card(fb, cr, posts[start + s], s == 1 || start + s + 1 >= total);
        }
    }

    char pg_lbl[64];
    snprintf(pg_lbl, sizeof(pg_lbl), "Trang %d / %d", s_book_page + 1, pages);
    draw_ink_editorial_control(fb, feed_pager_prev_rect(), "← Trước", UI_PRESS_ICON_NONE,
                               s_book_page > 0, false, s_book_page > 0, 29, EPD_DRAW_ALIGN_LEFT);
    ui_text_fixed_ink_vc(fb, 342, 1024, 28, pg_lbl, EPD_DRAW_ALIGN_CENTER, UI_PRESS_CHARCOAL);
    draw_ink_editorial_control(fb, feed_pager_next_rect(), "Sau →", UI_PRESS_ICON_NONE,
                               s_book_page + 1 < pages, false, s_book_page + 1 < pages, 29, EPD_DRAW_ALIGN_RIGHT);
    ui_nav_draw(fb, 9);
}

static void detail_compute_layout(const zink_book_post_t *p, int *out_qpanel_h,
                                  int *out_body_h, int *out_act_y,
                                  int *out_react_y, int *out_foot_y) {
    bool is_quote = (p && p->post_kind == ZINK_POST_QUOTE && p->quote_text[0] != '\0');
    int qlines = is_quote ? count_wrapped_lines(28, p->quote_text, 612 - 96, 4) : 0;
    if (is_quote && qlines < 1) qlines = 1;
    int qpanel_h = is_quote ? (qlines * 35 + 24) : 0;
    int clines = (p && p->commentary[0]) ? count_wrapped_lines(28, p->commentary, 612 - 36, is_quote ? 3 : 5) : 0;
    if (p && p->commentary[0] && clines < 1) clines = 1;
    int body_h = 18 + (is_quote ? (qpanel_h + 14) : 0) + (clines > 0 ? (32 + clines * 35 + 16) : 10);
    if (body_h < 104) body_h = 104;
    int act_y = 358 + body_h + 16;
    if (act_y > 760) act_y = 760;
    int react_y = act_y + 70;
    int foot_y = react_y + 84;
    if (out_qpanel_h) *out_qpanel_h = qpanel_h;
    if (out_body_h) *out_body_h = body_h;
    if (out_act_y) *out_act_y = act_y;
    if (out_react_y) *out_react_y = react_y;
    if (out_foot_y) *out_foot_y = foot_y;
}

static void render_detail(uint8_t *fb) {
    render_header_chrome(fb, "TIN SÁCH CỘNG ĐỒNG",
                         "Chi tiết Tin Mực", true, false);

    if (!s_has_active_post) {
        ui_text_fixed_ink_vc(fb, 342, 500, 32, "Không tìm thấy tin sách.", EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
        ui_nav_draw(fb, 9);
        return;
    }

    /* Refresh snapshot from cache so counters stay live */
    const zink_feed_cache_t *cache = zink_space_feed_cache();
    if (cache) {
        for (uint16_t i = 0; i < cache->count; ++i) {
            if (strcmp(cache->posts[i].post_id, s_active_post.post_id) == 0) {
                s_active_post = cache->posts[i];
                break;
            }
        }
    }
    const zink_book_post_t *p = &s_active_post;
    const bool tactile = ui_theme_is_tactile();
    const bool is_quote = (p->post_kind == ZINK_POST_QUOTE && p->quote_text[0] != '\0');
    const bool saved = zink_space_is_book_saved(p->book_ref);

    /* Book Header Card */
    EpdRect bcard = { 36, 162, 612, 182 };
    ui_press_draw_folio_card(fb, bcard, UI_PRESS_PAPER, UI_PRESS_BORDER);
    EpdRect cov = { bcard.x + 14, bcard.y + 14, 102, 154 };
    ui_press_draw_book_cover(fb, cov, p->title_snapshot, p->author_snapshot, ui_press_hash_str(p->book_ref));
    ui_draw_round_rect(fb, cov, UI_PRESS_RADIUS_SM, UI_PRESS_BORDER);

    int bx = bcard.x + 132;
    int bw = bcard.width - 146;
    char tbuf[128], abuf[96], meta[128];
    strlcpy(tbuf, p->title_snapshot, sizeof(tbuf));
    fit_line_ellipsis(tbuf, sizeof(tbuf), 34, bw);
    ui_text_fixed_vc(fb, bx, bcard.y + 34, 34, tbuf, EPD_DRAW_ALIGN_LEFT, false);

    snprintf(abuf, sizeof(abuf), "%.58s · %.30s",
             p->author_snapshot[0] ? p->author_snapshot : "Chưa rõ tác giả",
             p->category[0] ? p->category : "Văn học");
    fit_line_ellipsis(abuf, sizeof(abuf), 25, bw);
    ui_text_fixed_ink_vc(fb, bx, bcard.y + 68, 25, abuf, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);

    snprintf(meta, sizeof(meta), "%.104s %s",
             p->display_name_snapshot,
             p->status == ZINK_BOOK_STATUS_FINISHED ? "đã đọc xong" : "đang đọc");
    fit_line_ellipsis(meta, sizeof(meta), 25, bw);
    ui_text_fixed_ink_vc(fb, bx, bcard.y + 100, 25, meta, EPD_DRAW_ALIGN_LEFT, UI_PRESS_CHARCOAL);
    draw_theme_pill_or_chip(fb, (EpdRect){ bx, bcard.y + 124, 280, 48 },
                            "Xem tin cùng sách ›", UI_PRESS_ICON_NONE, false, true);

    /* Main Literary Content Folio */
    int qpanel_h = 0, body_h = 0, act_y = 0, react_y = 0, foot_y = 0;
    detail_compute_layout(p, &qpanel_h, &body_h, &act_y, &react_y, &foot_y);
    EpdRect body = { 36, 358, 612, body_h };
    ui_press_draw_folio_card(fb, body, UI_PRESS_PAPER, UI_PRESS_BORDER);
    int cur_y = body.y + 16;
    if (is_quote) {
        EpdRect qpanel = { body.x + 16, cur_y, body.width - 32, qpanel_h };
        ui_fill_round_rect(fb, qpanel, 6, tactile ? UI_TACTILE_CANVAS : UI_PRESS_WASH);
        ui_fill_rect_fast((EpdRect){ qpanel.x, qpanel.y + 6, 4, qpanel.height - 12 }, UI_PRESS_INK, fb);
        ui_draw_icon(fb, qpanel.x + 24, qpanel.y + 26, UI_ICON_SZ_SM, UI_ICON_PH_QUOTES_FILL, UI_PRESS_CHARCOAL);
        draw_wrapped_text(fb, (EpdRect){ qpanel.x + 44, qpanel.y + 10, qpanel.width - 56, qpanel.height - 16 },
                          28, p->quote_text, 4, UI_PRESS_INK);
        cur_y += qpanel_h + 14;
    }
    if (p->commentary[0]) {
        ui_text_fixed_ink_vc(fb, body.x + 18, cur_y + 12, UI_TYPE_MICRO, "LỜI BÌNH PHẨM",
                             EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
        draw_wrapped_text(fb, (EpdRect){ body.x + 18, cur_y + 32, body.width - 36, body.y + body.height - cur_y - 38 },
                          28, p->commentary, is_quote ? 3 : 5, UI_PRESS_INK);
    }

    /* Like + Local-Only Save Row */
    char heart_txt[48];
    snprintf(heart_txt, sizeof(heart_txt), "Thả tim (%d)", (int)p->like_count);
    draw_theme_pill_or_chip(fb, (EpdRect){ 36, act_y, 298, 54 }, heart_txt,
                            p->liked_by_me ? UI_ICON_PH_HEART_FILL : UI_ICON_PH_HEART_DUOTONE,
                            p->liked_by_me, true);
    draw_theme_pill_or_chip(fb, (EpdRect){ 350, act_y, 298, 54 },
                            saved ? "Đã lưu trên máy" : "Lưu sách trên máy",
                            saved ? UI_ICON_PH_BOOKMARK_SIMPLE_FILL : UI_ICON_PH_BOOKMARK_SIMPLE_DUOTONE,
                            saved, true);

    /* Bounded Spec §9.5 Reactions */
    if (tactile) {
        ui_tactile_draw_section_header(fb, 36, react_y, 612, "PHẢN HỒI NHANH", "CHỈ KÍN");
    } else {
        ui_text_fixed_ink_vc(fb, 36, react_y, UI_TYPE_MICRO, "PHẢN HỒI NHANH (KHÔNG BÌNH LUẬN MỞ)",
                             EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    }
    char r0[40], r1[40], r2[40];
    snprintf(r0, sizeof(r0), "Muốn đọc (%d)", (int)p->want_count);
    snprintf(r1, sizeof(r1), "Đã đọc (%d)", (int)p->finished_count);
    snprintf(r2, sizeof(r2), "Cảm ơn (%d)", (int)p->thanks_count);
    draw_theme_pill_or_chip(fb, (EpdRect){ 36, react_y + 20, 196, 50 }, r0, UI_PRESS_ICON_NONE, false, true);
    draw_theme_pill_or_chip(fb, (EpdRect){ 244, react_y + 20, 196, 50 }, r1, UI_PRESS_ICON_NONE, false, true);
    draw_theme_pill_or_chip(fb, (EpdRect){ 452, react_y + 20, 196, 50 }, r2, UI_PRESS_ICON_NONE, false, true);

    /* Report / Delete Bar */
    if (s_report_open) {
        ui_text_fixed_ink_vc(fb, 36, foot_y, UI_TYPE_CAPTION - 2, "Chọn lý do báo cáo:", EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
        for (int i = 0; i < 3; ++i) {
            draw_theme_pill_or_chip(fb, (EpdRect){ 36 + i * 208, foot_y + 22, 196, 50 },
                                    k_report_reasons[i], UI_ICON_TB_FLAG, false, true);
        }
    } else {
        draw_theme_pill_or_chip(fb, (EpdRect){ 36, foot_y + 12, 224, 50 }, "Báo cáo tin",
                                UI_ICON_TB_FLAG, false, true);
        if (p->is_mine) {
            draw_theme_pill_or_chip(fb, (EpdRect){ 276, foot_y + 12, 236, 50 }, "Xóa tin của tôi",
                                    UI_ICON_TB_TRASH, false, true);
        }
    }

    ui_text_fixed_ink_vc(fb, 342, 1062, UI_TYPE_MICRO,
                         "Kết nối qua sách · Không theo dõi hay nhắn tin",
                         EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
    ui_nav_draw(fb, 9);
}

static void render_compose(uint8_t *fb) {
    render_header_chrome(fb, "CHIA SẺ VÀO QUẢNG TRƯỜNG SÁCH",
                         s_comp_preview ? "Xem trước Tin Mực" : "Soạn Tin Mực", true, false);

    if (s_comp_preview) {
        char alias[76];
        zink_space_resolve_display_name(alias, sizeof(alias), s_alias_seed);

        memset(&s_compose_preview, 0, sizeof(s_compose_preview));
        snprintf(s_compose_preview.post_id, sizeof(s_compose_preview.post_id), "preview");
        zink_canonical_book_ref(NULL, s_comp_title, s_comp_author, s_compose_preview.book_ref, sizeof(s_compose_preview.book_ref));
        snprintf(s_compose_preview.title_snapshot, sizeof(s_compose_preview.title_snapshot), "%s", s_comp_title);
        snprintf(s_compose_preview.author_snapshot, sizeof(s_compose_preview.author_snapshot), "%s", s_comp_author);
        snprintf(s_compose_preview.category, sizeof(s_compose_preview.category), "%s", k_categories[s_comp_cat_idx]);
        s_compose_preview.status = s_comp_status;
        s_compose_preview.post_kind = s_comp_kind;
        snprintf(s_compose_preview.quote_text, sizeof(s_compose_preview.quote_text), "%s", s_comp_quote);
        snprintf(s_compose_preview.commentary, sizeof(s_compose_preview.commentary), "%s", s_comp_comment);
        snprintf(s_compose_preview.display_name_snapshot, sizeof(s_compose_preview.display_name_snapshot), "%s", alias);
        s_compose_preview.pending_local = true;

        draw_post_card(fb, (EpdRect){ 36, 176, 612, 340 }, &s_compose_preview, true);

        /* Privacy Notice Box (Mandatory copy when fixed_alias per Spec §9.3) */
        EpdRect priv = { 36, 534, 612, 168 };
        ui_press_draw_folio_card(fb, priv, UI_PRESS_WASH, UI_PRESS_BORDER);
        const char *mode_txt = (app_settings_ink_alias_mode() == ZINK_ALIAS_FIXED)
                                   ? "CHẾ ĐỘ BIỆT DANH CỐ ĐỊNH"
                                   : "CHẾ ĐỘ BIỆT DANH TRÔI NỔI (MẶC ĐỊNH)";
        ui_text_fixed_ink_vc(fb, priv.x + 18, priv.y + 24, UI_TYPE_MICRO, mode_txt,
                             EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
        draw_wrapped_text(fb, (EpdRect){ priv.x + 18, priv.y + 46, priv.width - 36, 112 },
                          24, ZINK_FIXED_ALIAS_WARNING, 4, UI_PRESS_CHARCOAL);

        draw_theme_pill_or_chip(fb, (EpdRect){ 36, 728, 290, 58 }, "← Chỉnh sửa",
                                UI_PRESS_ICON_NONE, false, true);
        draw_theme_pill_or_chip(fb, (EpdRect){ 346, 728, 302, 58 }, "Đăng vào Mực",
                                UI_ICON_TB_SEND, true, true);
        ui_nav_draw(fb, 9);
        return;
    }

    /* Post Kind Toggle: Tin sách vs Trích dẫn hay */
    draw_theme_pill_or_chip(fb, (EpdRect){ 36, 164, 298, 50 }, "Tin sách",
                            UI_ICON_PH_BOOK_OPEN_TEXT_FILL, s_comp_kind == ZINK_POST_BOOK, true);
    draw_theme_pill_or_chip(fb, (EpdRect){ 350, 164, 298, 50 }, "Trích dẫn hay",
                            UI_ICON_PH_QUOTES_FILL, s_comp_kind == ZINK_POST_QUOTE, true);

    /* Book Selector Row */
    EpdRect bbox = { 36, 224, 612, 94 };
    ui_press_draw_folio_card(fb, bbox, UI_PRESS_PAPER, UI_PRESS_BORDER);
    draw_theme_pill_or_chip(fb, (EpdRect){ bbox.x + 10, bbox.y + 22, 48, 50 }, "<",
                            UI_PRESS_ICON_NONE, false, true);
    char btitle[128], bsub[96];
    snprintf(btitle, sizeof(btitle), "%s", s_comp_title);
    fit_line_ellipsis(btitle, sizeof(btitle), 32, 460);
    ui_text_fixed_vc(fb, bbox.x + 306, bbox.y + 32, 32, btitle, EPD_DRAW_ALIGN_CENTER, false);
    snprintf(bsub, sizeof(bsub), "%s (%d/%d)", s_comp_author[0] ? s_comp_author : "Thư viện",
             s_comp_book_idx + 1, s_local_book_count);
    fit_line_ellipsis(bsub, sizeof(bsub), 24, 460);
    ui_text_fixed_ink_vc(fb, bbox.x + 306, bbox.y + 68, 24, bsub, EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
    draw_theme_pill_or_chip(fb, (EpdRect){ bbox.x + bbox.width - 58, bbox.y + 22, 48, 50 }, ">",
                            UI_PRESS_ICON_NONE, false, true);

    /* Status & Category Row */
    draw_theme_pill_or_chip(fb, (EpdRect){ 36, 328, 194, 48 }, "Đang đọc",
                            UI_PRESS_ICON_NONE, s_comp_status == ZINK_BOOK_STATUS_READING, true);
    draw_theme_pill_or_chip(fb, (EpdRect){ 242, 328, 194, 48 }, "Đã xong",
                            UI_PRESS_ICON_NONE, s_comp_status == ZINK_BOOK_STATUS_FINISHED, true);
    draw_theme_pill_or_chip(fb, (EpdRect){ 448, 328, 200, 48 }, k_categories[s_comp_cat_idx],
                            UI_PRESS_ICON_NONE, false, true);

    int cur_y = 388;
    if (s_comp_kind == ZINK_POST_QUOTE) {
        EpdRect qcard = { 36, cur_y, 612, 146 };
        ui_press_draw_folio_card(fb, qcard, UI_PRESS_WASH, UI_PRESS_BORDER);
        char qlbl[64];
        snprintf(qlbl, sizeof(qlbl), "TRÍCH DẪN (%u/280) · CHẠM ĐỂ SỬA",
                 (unsigned)zink_utf8_codepoint_count(s_comp_quote, strlen(s_comp_quote)));
        ui_text_fixed_ink_vc(fb, qcard.x + 16, qcard.y + 22, UI_TYPE_MICRO, qlbl,
                             EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
        draw_wrapped_text(fb, (EpdRect){ qcard.x + 16, qcard.y + 42, qcard.width - 32, 96 },
                          27, s_comp_quote[0] ? s_comp_quote : "Chạm để nhập câu trích dẫn hay...",
                          3, s_comp_quote[0] ? UI_PRESS_INK : UI_PRESS_MUTED);
        cur_y += 156;
    }

    /* Commentary Input Card */
    int c_h = (s_comp_kind == ZINK_POST_QUOTE) ? 148 : 224;
    EpdRect ccard = { 36, cur_y, 612, c_h };
    ui_press_draw_folio_card(fb, ccard, UI_PRESS_PAPER, UI_PRESS_BORDER);
    char clbl[64];
    snprintf(clbl, sizeof(clbl), "BÌNH PHẨM (%u/280) · CHẠM ĐỂ NHẬP",
             (unsigned)zink_utf8_codepoint_count(s_comp_comment, strlen(s_comp_comment)));
    ui_text_fixed_ink_vc(fb, ccard.x + 16, ccard.y + 22, UI_TYPE_MICRO, clbl,
                         EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    draw_wrapped_text(fb, (EpdRect){ ccard.x + 16, ccard.y + 44, ccard.width - 32, c_h - 54 },
                      28, s_comp_comment[0] ? s_comp_comment : "Chạm để viết cảm nhận ngắn về sách...",
                      s_comp_kind == ZINK_POST_QUOTE ? 3 : 5,
                      s_comp_comment[0] ? UI_PRESS_INK : UI_PRESS_MUTED);

    /* Quick Literary Phrases */
    static const char *const quick_chips[3] = {
        "Mẫu 1 · Nhịp đọc", "Mẫu 2 · Đáng giữ", "Mẫu 3 · Suy ngẫm"
    };
    int qy = cur_y + c_h + 12;
    for (int i = 0; i < 3; ++i) {
        draw_theme_pill_or_chip(fb, (EpdRect){ 36 + i * 208, qy, 196, 48 }, quick_chips[i],
                                UI_PRESS_ICON_NONE, false, true);
    }

    /* Alias + Preview CTA */
    char alias[76], alias_btn[112];
    zink_space_resolve_display_name(alias, sizeof(alias), s_alias_seed);
    snprintf(alias_btn, sizeof(alias_btn), "Tên: %s ›", alias);
    draw_theme_pill_or_chip(fb, (EpdRect){ 36, 984, 332, 58 }, alias_btn,
                            UI_ICON_TB_LOCK_ACCESS, false, true);
    draw_theme_pill_or_chip(fb, (EpdRect){ 380, 984, 268, 58 }, "Xem trước ›",
                            UI_ICON_TB_SEND, true, true);

    ui_nav_draw(fb, 9);
}

static void render_compose_kb(uint8_t *fb) {
    const char *title =
        s_kb_purpose == INK_KB_QUOTE_TEXT ? "Nhập câu trích dẫn" :
        s_kb_purpose == INK_KB_ALIAS      ? "Đặt biệt danh cố định" :
        s_kb_purpose == INK_KB_SERVER_URL ? "Máy chủ Không Gian Mực" :
                                            "Viết lời bình phẩm (tối đa 280 chữ)";
    render_header_chrome(fb, "NHẬP LIỆU MỰC ĐIỆN TỬ", title, true, false);
    draw_theme_pill_or_chip(fb, (EpdRect){ 512, 92, 136, 48 }, "Xong",
                            UI_ICON_PX_CHECK, true, true);

    char count_info[64];
    snprintf(count_info, sizeof(count_info), "Số ký tự: %u",
             (unsigned)zink_utf8_codepoint_count(s_kb_buf, strlen(s_kb_buf)));
    ui_text_fixed_ink_vc(fb, 36, 188, 26, count_info, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    ui_text_input_draw(fb, &s_kb_edit, (EpdRect){ 36, 224, 612, 86 }, 30, false, NULL);
    ui_keyboard_draw(fb, UI_SYSTEM_KEYBOARD_TOP);
    ui_nav_draw(fb, -1);
}

static void render_identity(uint8_t *fb) {
    render_header_chrome(fb, "BẢO VỆ DANH TÍNH",
                         "Ẩn danh & Hộp gửi", true, false);

    uint8_t amode = app_settings_ink_alias_mode();
    EpdRect r0 = { 36, 166, 612, 96 };
    EpdRect r1 = { 36, 272, 612, 96 };
    ui_press_draw_folio_card(fb, r0, amode == 0 ? UI_PRESS_WASH : UI_PRESS_PAPER,
                             amode == 0 ? UI_PRESS_INK : UI_PRESS_BORDER);
    ui_text_fixed_vc(fb, r0.x + 18, r0.y + 30, 31, "Biệt danh trôi nổi (Riêng tư cao)",
                     EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_ink_vc(fb, r0.x + 18, r0.y + 66, 24,
                         "Tự xoay tên văn học cho mỗi lần chia sẻ.",
                         EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);

    ui_press_draw_folio_card(fb, r1, amode == 1 ? UI_PRESS_WASH : UI_PRESS_PAPER,
                             amode == 1 ? UI_PRESS_INK : UI_PRESS_BORDER);
    char fixed_lbl[120];
    snprintf(fixed_lbl, sizeof(fixed_lbl), "Cố định: %s",
             app_settings_ink_alias()[0] ? app_settings_ink_alias() : app_settings_device_name());
    fit_line_ellipsis(fixed_lbl, sizeof(fixed_lbl), 31, r1.width - 36);
    ui_text_fixed_vc(fb, r1.x + 18, r1.y + 30, 31, fixed_lbl, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_ink_vc(fb, r1.x + 18, r1.y + 66, 24, "Chạm [Đặt biệt danh] bên dưới để tùy chỉnh.",
                         EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);

    /* Mandatory Spec §9.3 Copy */
    EpdRect warn = { 36, 380, 612, 146 };
    ui_press_draw_folio_card(fb, warn, UI_PRESS_WASH, UI_PRESS_BORDER);
    if (ui_theme_is_tactile()) {
        ui_tactile_draw_section_header(fb, warn.x + 18, warn.y + 22, warn.width - 36,
                                       "QUY TẮC RIÊNG TƯ", "SPEC 9.3");
    } else {
        ui_text_fixed_ink_vc(fb, warn.x + 18, warn.y + 22, UI_TYPE_MICRO, "QUY TẮC RIÊNG TƯ",
                             EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
    }
    draw_wrapped_text(fb, (EpdRect){ warn.x + 18, warn.y + 44, warn.width - 36, 94 },
                      22, ZINK_FIXED_ALIAS_WARNING, 4, UI_PRESS_CHARCOAL);

    draw_theme_pill_or_chip(fb, (EpdRect){ 36, 540, 298, 54 }, "Đặt biệt danh",
                            UI_ICON_PH_FEATHER_DUOTONE, false, true);
    draw_theme_pill_or_chip(fb, (EpdRect){ 350, 540, 298, 54 }, "Đổi máy chủ Mực",
                            UI_ICON_TB_ADJUSTMENTS_HORIZONTAL, false, true);

    /* Outbox Status Card */
    const zink_outbox_queue_t *ob = zink_space_outbox();
    uint16_t pend = 0, sent = 0, dead = 0;
    if (ob) {
        for (uint16_t i = 0; i < ob->count; ++i) {
            if (ob->entries[i].state == ZINK_OUTBOX_PENDING) pend++;
            else if (ob->entries[i].state == ZINK_OUTBOX_SENT) sent++;
            else dead++;
        }
    }
    EpdRect obox = { 36, 610, 612, 260 };
    ui_press_draw_folio_card(fb, obox, UI_PRESS_PAPER, UI_PRESS_BORDER);
    ui_text_fixed_vc(fb, obox.x + 18, obox.y + 32, 32, "Hộp gửi ngoại tuyến & Máy chủ", EPD_DRAW_ALIGN_LEFT, false);
    char l1[96], l2[128], l3[192];
    snprintf(l1, sizeof(l1), "Chờ gửi: %u · Đã gửi: %u · Lỗi: %u",
             (unsigned)pend, (unsigned)sent, (unsigned)dead);
    snprintf(l2, sizeof(l2), "Máy chủ: %s", zink_space_api_base_url());
    snprintf(l3, sizeof(l3), "Token thiết bị lưu nội bộ · Reset máy sẽ tạo mã ẩn danh mới.");
    ui_text_fixed_ink_vc(fb, obox.x + 18, obox.y + 74, 26, l1, EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
    fit_line_ellipsis(l2, sizeof(l2), 24, obox.width - 36);
    ui_text_fixed_ink_vc(fb, obox.x + 18, obox.y + 110, 24, l2, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    draw_wrapped_text(fb, (EpdRect){ obox.x + 18, obox.y + 136, obox.width - 36, 56 }, 23, l3, 2, UI_PRESS_MUTED);

    draw_theme_pill_or_chip(fb, (EpdRect){ obox.x + 18, obox.y + 196, 300, 52 }, "Đồng bộ Hộp gửi",
                            UI_ICON_TB_REFRESH, true, true);
    ui_nav_draw(fb, 9);
}

static void render_saved(uint8_t *fb) {
    render_feed_header_and_modes(fb);
    if (ui_theme_is_tactile()) {
        ui_fill_rect_fast((EpdRect){ 0, 214, UI_LOCK_WIDTH, 874 }, UI_TACTILE_CANVAS, fb);
    }

    const zink_saved_books_t *sb = zink_space_saved_books();
    int total = sb ? (int)sb->count : 0;
    int pages = (total + INK_SAVED_PER_PAGE - 1) / INK_SAVED_PER_PAGE;
    if (pages < 1) pages = 1;
    if (s_saved_page >= pages) s_saved_page = pages - 1;
    if (s_saved_page < 0) s_saved_page = 0;

    if (total == 0) {
        EpdRect empty = { 42, 330, 600, 280 };
        ui_press_draw_folio_card(fb, empty, UI_PRESS_PAPER, UI_PRESS_BORDER);
        ui_text_fixed_vc(fb, 342, 428, UI_TYPE_CAPTION, "Chưa lưu cuốn sách nào", EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){ empty.x + 24, 468, empty.width - 48, 72 }, 22,
                    "Nhấn [Lưu sách] trên bất kỳ tin nào — lưu riêng trên máy.",
                    EPD_DRAW_ALIGN_CENTER, false);
    } else {
        int start = s_saved_page * INK_SAVED_PER_PAGE;
        for (int row = 0; row < INK_SAVED_PER_PAGE && start + row < total; ++row) {
            const zink_saved_book_t *b = &sb->books[start + row];
            EpdRect rr = { 36, 224 + row * 150, 612, 136 };
            ui_press_draw_folio_card(fb, rr, UI_PRESS_PAPER, UI_PRESS_BORDER);
            EpdRect mc = { rr.x + 14, rr.y + 14, 74, 108 };
            ui_press_draw_book_cover(fb, mc, b->title, b->author, ui_press_hash_str(b->book_ref));
            char tbuf[128], abuf[96];
            snprintf(tbuf, sizeof(tbuf), "%s", b->title);
            fit_line_ellipsis(tbuf, sizeof(tbuf), 31, 344);
            snprintf(abuf, sizeof(abuf), "%s", b->author[0] ? b->author : "Chưa rõ tác giả");
            fit_line_ellipsis(abuf, sizeof(abuf), 25, 344);
            ui_text_fixed_vc(fb, rr.x + 102, rr.y + 44, 31, tbuf, EPD_DRAW_ALIGN_LEFT, false);
            ui_text_fixed_ink_vc(fb, rr.x + 102, rr.y + 84, 25, abuf, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
            draw_theme_pill_or_chip(fb, (EpdRect){ rr.x + rr.width - 146, rr.y + 42, 132, 52 },
                                    "Bỏ lưu", UI_ICON_PH_BOOKMARK_SIMPLE_FILL, true, true);
        }
    }

    char pg_lbl[64];
    snprintf(pg_lbl, sizeof(pg_lbl), "Trang %d/%d · %d sách", s_saved_page + 1, pages, total);
    draw_ink_editorial_control(fb, feed_pager_prev_rect(), "← Trước", UI_PRESS_ICON_NONE,
                               s_saved_page > 0, false, s_saved_page > 0, 27, EPD_DRAW_ALIGN_LEFT);
    ui_text_fixed_ink_vc(fb, 342, 1024, 25, pg_lbl, EPD_DRAW_ALIGN_CENTER, UI_PRESS_CHARCOAL);
    draw_ink_editorial_control(fb, feed_pager_next_rect(), "Sau →", UI_PRESS_ICON_NONE,
                               s_saved_page + 1 < pages, false, s_saved_page + 1 < pages, 27, EPD_DRAW_ALIGN_RIGHT);
    ui_nav_draw(fb, 9);
}

static void ink_render(app_ctx_t *ctx, uint8_t *fb) {
    (void)ctx;
    ui_clear_page(fb);
    ui_nav_status(fb);
    switch (s_view) {
        case INK_VIEW_BOOK:       render_book_folio(fb); break;
        case INK_VIEW_DETAIL:     render_detail(fb); break;
        case INK_VIEW_COMPOSE:    render_compose(fb); break;
        case INK_VIEW_COMPOSE_KB: render_compose_kb(fb); break;
        case INK_VIEW_IDENTITY:   render_identity(fb); break;
        case INK_VIEW_SAVED:      render_saved(fb); break;
        default:                  render_feed(fb); break;
    }
}

/* ---- Keyboard & Lifecycle ---- */

static void begin_kb(ink_kb_purpose_t purpose, const char *initial) {
    s_kb_purpose = purpose;
    s_view = INK_VIEW_COMPOSE_KB;
    snprintf(s_kb_buf, sizeof(s_kb_buf), "%s", initial ? initial : "");
    ui_text_edit_init(&s_kb_edit, s_kb_buf, sizeof(s_kb_buf));
    ui_keyboard_begin(&s_kb_edit, purpose == INK_KB_SERVER_URL);
}

static app_redraw_t commit_kb(void) {
    ui_keyboard_end();
    if (s_kb_purpose == INK_KB_QUOTE_TEXT) {
        snprintf(s_comp_quote, sizeof(s_comp_quote), "%s", s_kb_buf);
        s_view = INK_VIEW_COMPOSE;
    } else if (s_kb_purpose == INK_KB_ALIAS) {
        if (zink_validate_display_name(s_kb_buf)) {
            app_settings_set_ink_alias(s_kb_buf);
            app_settings_set_ink_alias_mode(ZINK_ALIAS_FIXED);
        }
        s_view = INK_VIEW_IDENTITY;
    } else if (s_kb_purpose == INK_KB_SERVER_URL) {
        (void)app_settings_set_ink_url(s_kb_buf);
        zink_space_api_set_base_url(app_settings_ink_url());
        s_view = INK_VIEW_IDENTITY;
    } else {
        snprintf(s_comp_comment, sizeof(s_comp_comment), "%s", s_kb_buf);
        s_view = INK_VIEW_COMPOSE;
    }
    return APP_REDRAW_PAGE;
}

static app_redraw_t kb_paint(app_ctx_t *ctx, bool force_field) {
    ui_keyboard_update_t u = ui_keyboard_update(ctx->fb, UI_SYSTEM_KEYBOARD_TOP,
                                                (EpdRect){ 36, 224, 612, 86 }, 28, false, NULL, force_field);
    s_kb_dirty = u.area;
    s_kb_layout = u.layout;
    s_kb_settle = u.settle;
    return u.area.width ? APP_REDRAW_AREA : APP_REDRAW_NONE;
}

static bool ink_present(app_ctx_t *ctx, app_redraw_t redraw) {
    if (redraw != APP_REDRAW_AREA || s_view != INK_VIEW_COMPOSE_KB) return false;
    if (s_kb_settle) {
        guard_draw_result(ctx->hl, update_display_area_full_with(ctx->hl, &E0470_WAVEFORM, MODE_GL16, s_kb_dirty));
        s_kb_settle = false;
        return true;
    }
    guard_draw_result(ctx->hl, update_display_area_diff_with(
        ctx->hl,
        s_kb_layout ? &E0470_WAVEFORM : &E0470_FOLLOW_WAVEFORM,
        s_kb_layout ? MODE_GL16 : MODE_DU,
        s_kb_dirty));
    return true;
}

static void ink_on_enter(app_ctx_t *ctx) {
    (void)ctx;
    ui_keyboard_end();
    zink_space_api_init();
    scan_local_books();
    if (s_pending_external_compose) {
        s_pending_external_compose = false;
        s_view = INK_VIEW_COMPOSE;
        s_comp_preview = false;
        return;
    }
    s_view = (s_mode_tab == 4) ? INK_VIEW_SAVED : INK_VIEW_FEED;
    s_feed_page = 0;
    if (!zink_space_network_ready()) {
        s_offline_cached = true;
        snprintf(s_status_banner, sizeof(s_status_banner),
                 "Ngoại tuyến · Bật Wi-Fi để đồng bộ Mực");
    } else if (!s_initial_synced || pending_outbox_count() > 0) {
        s_initial_synced = true;
        trigger_sync(true);
    }
}

static void ink_on_exit(app_ctx_t *ctx) {
    (void)ctx;
    ui_keyboard_end();
    if (s_view == INK_VIEW_COMPOSE_KB) s_view = INK_VIEW_COMPOSE;
}

static app_redraw_t ink_on_tick(app_ctx_t *ctx) {
    if (s_view != INK_VIEW_COMPOSE_KB) return APP_REDRAW_NONE;
    bool held = ctx->touch && ctx->touch->touched;
    if (ui_keyboard_hold_tick(held, ctx->touch ? ctx->touch->x : 0,
                              ctx->touch ? ctx->touch->y : 0, ctx->now_ms) == UI_KEYBOARD_CHANGED) {
        return kb_paint(ctx, true);
    }
    if (ui_keyboard_idle_tick(held, ctx->now_ms) == UI_KEYBOARD_CHANGED) {
        return kb_paint(ctx, false);
    }
    return APP_REDRAW_NONE;
}

static void open_post_detail(const zink_book_post_t *p) {
    if (!p) return;
    s_active_post = *p;
    s_has_active_post = true;
    s_report_open = false;
    s_view = INK_VIEW_DETAIL;
}

static void open_book_folio(const char *book_ref, const char *title, const char *author) {
    snprintf(s_book_filter_ref, sizeof(s_book_filter_ref), "%s", book_ref ? book_ref : "");
    snprintf(s_book_filter_title, sizeof(s_book_filter_title), "%s", title ? title : "Tác phẩm");
    snprintf(s_book_filter_author, sizeof(s_book_filter_author), "%s", author ? author : "");
    s_book_page = 0;
    s_view = INK_VIEW_BOOK;
    trigger_sync(true);
}

static app_redraw_t handle_post_card_tap(EpdRect card, const zink_book_post_t *p, uint16_t x, uint16_t y) {
    const bool is_quote = (p->post_kind == ZINK_POST_QUOTE && p->quote_text[0] != '\0');
    const bool tactile = ui_theme_is_tactile();
    if (ui_rect_hit(post_heart_hit_rect(card, is_quote, tactile), x, y)) {
        (void)zink_space_enqueue_like(p->post_id, !p->liked_by_me);
        trigger_sync(false);
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(post_save_hit_rect(card, is_quote, tactile), x, y)) {
        (void)zink_space_toggle_save_book(p->book_ref, p->title_snapshot, p->author_snapshot);
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(post_book_hit_rect(card), x, y) ||
        ui_rect_hit(post_title_hit_rect(card), x, y) ||
        ui_rect_hit(post_book_btn_rect(card, is_quote, tactile), x, y)) {
        open_book_folio(p->book_ref, p->title_snapshot, p->author_snapshot);
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(post_detail_hit_rect(card, is_quote, tactile), x, y) || ui_rect_hit(card, x, y)) {
        open_post_detail(p);
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t ink_on_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (!ev) return APP_REDRAW_NONE;

    if (s_view == INK_VIEW_COMPOSE_KB) {
        if (ev->type == UI_GESTURE_SWIPE_L) { if (ui_keyboard_page(1)) return kb_paint(ctx, false); }
        if (ev->type == UI_GESTURE_SWIPE_R) { if (ui_keyboard_page(-1)) return kb_paint(ctx, false); }
        if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;

        if (ui_rect_hit((EpdRect){ 36, 79, 64, 64 }, ev->x0, ev->y0)) {
            ui_keyboard_end();
            s_view = (s_kb_purpose == INK_KB_ALIAS || s_kb_purpose == INK_KB_SERVER_URL)
                         ? INK_VIEW_IDENTITY : INK_VIEW_COMPOSE;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){ 512, 92, 136, 48 }, ev->x0, ev->y0)) {
            return commit_kb();
        }
        if (ui_text_input_tap(&s_kb_edit, (EpdRect){ 36, 224, 612, 86 }, 28, false, NULL, ev->x0, ev->y0)) {
            return kb_paint(ctx, true);
        }
        ui_keyboard_result_t kr = ui_keyboard_tap(ev->x0, ev->y0, UI_SYSTEM_KEYBOARD_TOP, ctx->now_ms);
        if (kr == UI_KEYBOARD_DONE) return commit_kb();
        if (kr == UI_KEYBOARD_CHANGED) return kb_paint(ctx, true);
        return APP_REDRAW_NONE;
    }

    if (ev->type == UI_GESTURE_SWIPE_L && (s_view == INK_VIEW_FEED || s_view == INK_VIEW_SAVED)) {
        if (s_view == INK_VIEW_FEED) s_feed_page++;
        else s_saved_page++;
        return APP_REDRAW_PAGE;
    }
    if (ev->type == UI_GESTURE_SWIPE_R) {
        if (s_view == INK_VIEW_FEED && s_feed_page > 0) { s_feed_page--; return APP_REDRAW_PAGE; }
        if (s_view == INK_VIEW_SAVED && s_saved_page > 0) { s_saved_page--; return APP_REDRAW_PAGE; }
    }
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;

    uint16_t x = ev->x0, y = ev->y0;
    int nav_tab = ui_nav_hit(x, y);
    if (nav_tab >= 0 && nav_tab != 9) {
        ui_nav_request(ctx, nav_tab);
        return APP_REDRAW_NONE;
    }
    if (nav_tab == 9) {
        s_view = (s_mode_tab == 4) ? INK_VIEW_SAVED : INK_VIEW_FEED;
        return APP_REDRAW_PAGE;
    }

    /* Back button on secondary views */
    if (s_view != INK_VIEW_FEED && s_view != INK_VIEW_SAVED &&
        ui_rect_hit((EpdRect){ 36, 79, 64, 64 }, x, y)) {
        if (s_view == INK_VIEW_COMPOSE && s_comp_preview) {
            s_comp_preview = false;
        } else {
            s_view = (s_mode_tab == 4) ? INK_VIEW_SAVED : INK_VIEW_FEED;
        }
        return APP_REDRAW_PAGE;
    }

    if (s_view == INK_VIEW_IDENTITY) {
        if (ui_rect_hit((EpdRect){ 36, 166, 612, 96 }, x, y)) {
            app_settings_set_ink_alias_mode(ZINK_ALIAS_DRIFTING);
            s_alias_seed++;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){ 36, 272, 612, 96 }, x, y)) {
            app_settings_set_ink_alias_mode(ZINK_ALIAS_FIXED);
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){ 36, 540, 298, 54 }, x, y)) {
            begin_kb(INK_KB_ALIAS, app_settings_ink_alias()[0] ? app_settings_ink_alias() : app_settings_device_name());
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){ 350, 540, 298, 54 }, x, y)) {
            begin_kb(INK_KB_SERVER_URL, zink_space_api_base_url());
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){ 54, 806, 300, 52 }, x, y)) {
            trigger_sync(true);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }

    if (s_view == INK_VIEW_COMPOSE) {
        if (s_comp_preview) {
            if (ui_rect_hit((EpdRect){ 36, 728, 290, 58 }, x, y)) {
                s_comp_preview = false;
                return APP_REDRAW_PAGE;
            }
            if (ui_rect_hit((EpdRect){ 346, 728, 302, 58 }, x, y)) {
                char alias[76];
                zink_space_resolve_display_name(alias, sizeof(alias), s_alias_seed);
                bool ok = (s_comp_kind == ZINK_POST_QUOTE)
                              ? zink_space_enqueue_quote_post(s_comp_title, s_comp_author, NULL,
                                                              k_categories[s_comp_cat_idx], s_comp_status,
                                                              s_comp_quote, s_comp_comment, alias, NULL)
                              : zink_space_enqueue_book_post(s_comp_title, s_comp_author, NULL,
                                                             k_categories[s_comp_cat_idx], s_comp_status,
                                                             s_comp_comment, alias, NULL);
                if (ok) {
                    zbook_taxonomy_note_ink_share();
                    s_alias_seed++;
                    s_comp_preview = false;
                    s_mode_tab = 0;
                    s_feed_page = 0;
                    s_view = INK_VIEW_FEED;
                    trigger_sync(true);
                }
                return APP_REDRAW_PAGE;
            }
            return APP_REDRAW_NONE;
        }

        if (ui_rect_hit((EpdRect){ 36, 164, 298, 50 }, x, y)) { s_comp_kind = ZINK_POST_BOOK; return APP_REDRAW_PAGE; }
        if (ui_rect_hit((EpdRect){ 350, 164, 298, 50 }, x, y)) { s_comp_kind = ZINK_POST_QUOTE; return APP_REDRAW_PAGE; }
        if (ui_rect_hit((EpdRect){ 46, 246, 48, 50 }, x, y)) {
            s_comp_book_idx = (s_comp_book_idx + s_local_book_count - 1) % s_local_book_count;
            sync_composer_book_from_idx();
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){ 590, 246, 48, 50 }, x, y)) {
            s_comp_book_idx = (s_comp_book_idx + 1) % s_local_book_count;
            sync_composer_book_from_idx();
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){ 36, 328, 194, 48 }, x, y)) { s_comp_status = ZINK_BOOK_STATUS_READING; return APP_REDRAW_PAGE; }
        if (ui_rect_hit((EpdRect){ 242, 328, 194, 48 }, x, y)) { s_comp_status = ZINK_BOOK_STATUS_FINISHED; return APP_REDRAW_PAGE; }
        if (ui_rect_hit((EpdRect){ 448, 328, 200, 48 }, x, y)) {
            s_comp_cat_idx++;
            if (s_comp_cat_idx >= INK_CAT_COUNT) s_comp_cat_idx = 1;
            return APP_REDRAW_PAGE;
        }
        int cur_y = 388;
        if (s_comp_kind == ZINK_POST_QUOTE) {
            if (ui_rect_hit((EpdRect){ 36, cur_y, 612, 146 }, x, y)) {
                begin_kb(INK_KB_QUOTE_TEXT, s_comp_quote);
                return APP_REDRAW_PAGE;
            }
            cur_y += 156;
        }
        int c_h = (s_comp_kind == ZINK_POST_QUOTE) ? 148 : 224;
        if (ui_rect_hit((EpdRect){ 36, cur_y, 612, c_h }, x, y)) {
            begin_kb(INK_KB_COMMENTARY, s_comp_comment);
            return APP_REDRAW_PAGE;
        }
        int qy = cur_y + c_h + 12;
        for (int i = 0; i < 3; ++i) {
            if (ui_rect_hit((EpdRect){ 36 + i * 208, qy, 196, 48 }, x, y)) {
                snprintf(s_comp_comment, sizeof(s_comp_comment), "%s", k_quick_comments[i]);
                return APP_REDRAW_PAGE;
            }
        }
        if (ui_rect_hit((EpdRect){ 36, 984, 332, 56 }, x, y)) {
            s_view = INK_VIEW_IDENTITY;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){ 380, 984, 268, 56 }, x, y)) {
            if (s_comp_kind == ZINK_POST_QUOTE && !zink_validate_quote(s_comp_quote)) {
                snprintf(s_comp_quote, sizeof(s_comp_quote), "Mỗi trang sách mở ra một khoảng tĩnh lặng.");
            }
            if (s_comp_kind == ZINK_POST_BOOK && !zink_validate_commentary(s_comp_comment, false)) {
                snprintf(s_comp_comment, sizeof(s_comp_comment), "%s", k_quick_comments[0]);
            }
            s_comp_preview = true;
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }

    if (s_view == INK_VIEW_DETAIL && s_has_active_post) {
        int act_y = 0, react_y = 0, foot_y = 0;
        detail_compute_layout(&s_active_post, NULL, NULL, &act_y, &react_y, &foot_y);

        if (ui_rect_hit((EpdRect){ 168, 286, 280, 48 }, x, y)) {
            open_book_folio(s_active_post.book_ref, s_active_post.title_snapshot, s_active_post.author_snapshot);
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){ 36, act_y, 298, 54 }, x, y)) {
            (void)zink_space_enqueue_like(s_active_post.post_id, !s_active_post.liked_by_me);
            trigger_sync(false);
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){ 350, act_y, 298, 54 }, x, y)) {
            (void)zink_space_toggle_save_book(s_active_post.book_ref,
                                              s_active_post.title_snapshot,
                                              s_active_post.author_snapshot);
            return APP_REDRAW_PAGE;
        }
        for (int r = 0; r < 3; ++r) {
            if (ui_rect_hit((EpdRect){ 36 + r * 208, react_y + 20, 196, 50 }, x, y)) {
                (void)zink_space_enqueue_reaction(s_active_post.post_id, (zink_post_reaction_t)r);
                trigger_sync(false);
                return APP_REDRAW_PAGE;
            }
        }
        if (s_report_open) {
            for (int r = 0; r < 3; ++r) {
                if (ui_rect_hit((EpdRect){ 36 + r * 208, foot_y + 22, 196, 50 }, x, y)) {
                    (void)zink_space_enqueue_report(s_active_post.post_id, k_report_reasons[r]);
                    s_report_open = false;
                    trigger_sync(false);
                    s_view = INK_VIEW_FEED;
                    return APP_REDRAW_PAGE;
                }
            }
        } else {
            if (ui_rect_hit((EpdRect){ 36, foot_y + 12, 224, 50 }, x, y)) {
                s_report_open = true;
                return APP_REDRAW_PAGE;
            }
            if (s_active_post.is_mine && ui_rect_hit((EpdRect){ 276, foot_y + 12, 236, 50 }, x, y)) {
                (void)zink_space_enqueue_delete(s_active_post.post_id);
                trigger_sync(false);
                s_has_active_post = false;
                s_view = INK_VIEW_FEED;
                return APP_REDRAW_PAGE;
            }
        }
        return APP_REDRAW_NONE;
    }

    if (s_view == INK_VIEW_BOOK) {
        if (ui_rect_hit((EpdRect){ 182, 294, 210, 52 }, x, y)) {
            (void)zink_space_toggle_save_book(s_book_filter_ref, s_book_filter_title, s_book_filter_author);
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){ 400, 294, 232, 52 }, x, y)) {
            app_ink_space_open_compose_book(s_book_filter_title, s_book_filter_author, 0);
            s_pending_external_compose = false;
            s_view = INK_VIEW_COMPOSE;
            return APP_REDRAW_PAGE;
        }
        const zink_book_post_t *posts[ZINK_FEED_CACHE_MAX];
        int total = collect_feed_posts(posts, ZINK_FEED_CACHE_MAX);
        int start = s_book_page * 2;
        for (int s = 0; s < 2 && start + s < total; ++s) {
            EpdRect cr = { 36, 380 + s * 302, 612, 286 };
            if (ui_rect_hit(cr, x, y)) {
                return handle_post_card_tap(cr, posts[start + s], x, y);
            }
        }
        int pages = (total + 1) / 2;
        if (pages < 1) pages = 1;
        if (ui_rect_hit(feed_pager_prev_rect(), x, y) && s_book_page > 0) { s_book_page--; return APP_REDRAW_PAGE; }
        if (ui_rect_hit(feed_pager_next_rect(), x, y) && s_book_page + 1 < pages) { s_book_page++; return APP_REDRAW_PAGE; }
        return APP_REDRAW_NONE;
    }

    /* INK_VIEW_FEED or INK_VIEW_SAVED shared header & mode rail */
    if (ui_rect_hit(hdr_refresh_rect(), x, y)) {
        if (!zink_space_network_ready()) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
            char ssid[33] = {0};
            bool configured = false;
            if (read_pico_transfer_get_saved_wifi(ssid, &configured) == ESP_OK && configured) {
                if (read_pico_transfer_preempt_for_network() == ESP_OK) {
                    snprintf(s_status_banner, sizeof(s_status_banner),
                             "Đang bật Wi-Fi (%s)... Chạm lại sau vài giây", ssid);
                } else {
                    snprintf(s_status_banner, sizeof(s_status_banner),
                             "Đang kết nối Wi-Fi... Chạm lại sau vài giây");
                }
            } else {
                snprintf(s_status_banner, sizeof(s_status_banner),
                         "Chưa lưu Wi-Fi · Vào Cài Đặt > Wi-Fi");
            }
            s_offline_cached = true;
            return APP_REDRAW_PAGE;
#endif
        }
        trigger_sync(true);
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(hdr_identity_rect(), x, y)) {
        s_view = INK_VIEW_IDENTITY;
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(hdr_compose_rect(), x, y)) {
        scan_local_books();
        sync_composer_book_from_idx();
        s_comp_kind = ZINK_POST_BOOK;
        s_comp_preview = false;
        s_view = INK_VIEW_COMPOSE;
        return APP_REDRAW_PAGE;
    }
    EpdRect mbar = mode_bar_rect();
    if (ui_rect_hit(mbar, x, y)) {
        int seg_w = mbar.width / 5;
        int tab = (x - mbar.x) / seg_w;
        if (tab < 0) tab = 0;
        if (tab > 4) tab = 4;
        s_mode_tab = tab;
        s_feed_page = 0;
        if (tab == 4) {
            s_view = INK_VIEW_SAVED;
        } else {
            s_view = INK_VIEW_FEED;
            trigger_sync(true);
        }
        return APP_REDRAW_PAGE;
    }

    if (s_view == INK_VIEW_SAVED) {
        const zink_saved_books_t *sb = zink_space_saved_books();
        int total = sb ? (int)sb->count : 0;
        int pages = (total + INK_SAVED_PER_PAGE - 1) / INK_SAVED_PER_PAGE;
        if (pages < 1) pages = 1;
        int start = s_saved_page * INK_SAVED_PER_PAGE;
        for (int row = 0; row < INK_SAVED_PER_PAGE && start + row < total; ++row) {
            EpdRect rr = { 36, 224 + row * 150, 612, 136 };
            EpdRect unsave = { rr.x + rr.width - 146, rr.y + 42, 132, 52 };
            if (ui_rect_hit(unsave, x, y)) {
                (void)zink_space_toggle_save_book(sb->books[start + row].book_ref,
                                                  sb->books[start + row].title,
                                                  sb->books[start + row].author);
                return APP_REDRAW_PAGE;
            }
            if (ui_rect_hit(rr, x, y)) {
                open_book_folio(sb->books[start + row].book_ref,
                                sb->books[start + row].title,
                                sb->books[start + row].author);
                return APP_REDRAW_PAGE;
            }
        }
        if (ui_rect_hit(feed_pager_prev_rect(), x, y) && s_saved_page > 0) { s_saved_page--; return APP_REDRAW_PAGE; }
        if (ui_rect_hit(feed_pager_next_rect(), x, y) && s_saved_page + 1 < pages) { s_saved_page++; return APP_REDRAW_PAGE; }
        return APP_REDRAW_NONE;
    }

    /* INK_VIEW_FEED body */
    bool cat_open = (s_mode_tab == 3);
    if (cat_open && ui_rect_hit(cat_bar_rect(), x, y)) {
        int cw = cat_bar_rect().width / INK_CAT_COUNT;
        int ci = (x - cat_bar_rect().x) / cw;
        if (ci < 0) ci = 0;
        if (ci >= INK_CAT_COUNT) ci = INK_CAT_COUNT - 1;
        s_cat_idx = ci;
        s_feed_page = 0;
        trigger_sync(true);
        return APP_REDRAW_PAGE;
    }

    const zink_book_post_t *posts[ZINK_FEED_CACHE_MAX];
    int total = collect_feed_posts(posts, ZINK_FEED_CACHE_MAX);
    int pages = (total + INK_POSTS_PER_PAGE - 1) / INK_POSTS_PER_PAGE;
    if (pages < 1) pages = 1;

    if (total == 0) {
        if (ui_rect_hit((EpdRect){ 152, 578, 380, 56 }, x, y)) {
            scan_local_books();
            sync_composer_book_from_idx();
            s_comp_kind = ZINK_POST_BOOK;
            s_comp_preview = false;
            s_view = INK_VIEW_COMPOSE;
            return APP_REDRAW_PAGE;
        }
    } else {
        int start = s_feed_page * INK_POSTS_PER_PAGE;
        for (int slot = 0; slot < INK_POSTS_PER_PAGE && start + slot < total; ++slot) {
            EpdRect cr = feed_card_rect(slot, cat_open);
            if (ui_rect_hit(cr, x, y)) {
                return handle_post_card_tap(cr, posts[start + slot], x, y);
            }
        }
    }

    if (ui_rect_hit(feed_pager_prev_rect(), x, y) && s_feed_page > 0) { s_feed_page--; return APP_REDRAW_PAGE; }
    if (ui_rect_hit(feed_pager_next_rect(), x, y) && s_feed_page + 1 < pages) { s_feed_page++; return APP_REDRAW_PAGE; }
    return APP_REDRAW_NONE;
}

static app_redraw_t ink_on_key(app_ctx_t *ctx, int key) {
    (void)ctx;
    if (s_view == INK_VIEW_FEED) {
        const zink_book_post_t *posts[ZINK_FEED_CACHE_MAX];
        int total = collect_feed_posts(posts, ZINK_FEED_CACHE_MAX);
        int pages = (total + INK_POSTS_PER_PAGE - 1) / INK_POSTS_PER_PAGE;
        if (pages < 1) pages = 1;
        if (key == UI_KEY_1 && s_feed_page > 0) { s_feed_page--; return APP_REDRAW_PAGE; }
        if (key == UI_KEY_3 && s_feed_page + 1 < pages) { s_feed_page++; return APP_REDRAW_PAGE; }
        if (key == UI_KEY_2) { trigger_sync(true); return APP_REDRAW_PAGE; }
    } else if (key == UI_KEY_1) {
        if (s_view == INK_VIEW_COMPOSE_KB) {
            ui_keyboard_end();
            s_view = INK_VIEW_COMPOSE;
        } else {
            s_view = (s_mode_tab == 4) ? INK_VIEW_SAVED : INK_VIEW_FEED;
        }
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t ink_on_key_long(app_ctx_t *ctx, int key) {
    (void)ctx;
    return (key == UI_KEY_2) ? APP_REDRAW_FULL : APP_REDRAW_NONE;
}

static bool ink_edge_back(app_ctx_t *ctx) {
    (void)ctx;
    return s_view != INK_VIEW_COMPOSE_KB;
}

static bool ink_back_swipe_area(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    (void)ctx;
    return s_view == INK_VIEW_COMPOSE_KB && ev && ev->y0 >= UI_SYSTEM_KEYBOARD_TOP;
}

const app_desc_t app_ink_space = {
    .title = "Mực",
    .detail = "Không gian Mực — quảng trường sách ẩn danh",
    .enter_full = false,
    .binary_ui = false,
    .persistent_navigation = true,
    .owns_keys = true,
    .edge_back_enabled = ink_edge_back,
    .back_swipe_area = ink_back_swipe_area,
    .on_enter = ink_on_enter,
    .on_exit = ink_on_exit,
    .on_tick = ink_on_tick,
    .render = ink_render,
    .present = ink_present,
    .on_gesture = ink_on_gesture,
    .on_key = ink_on_key,
    .on_key_long = ink_on_key_long,
};
