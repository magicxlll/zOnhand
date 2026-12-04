/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 */

#include "app_ztruyen.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "app_ai_assistant.h"
#include "app_comic.h"
#include "app_registry.h"
#include "app_tts_player.h"
#include "display.h"
#include "e0470_epaper_waveform.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "read_pico_sd.h"
#include "settings.h"
#include "ui_gesture.h"
#include "ui_keyboard.h"
#include "ui_kit.h"
#include "ui_menu.h"
#include "ui_nav.h"
#include "ui_text_input.h"
#include "../net/zhub_client.h"
#include "../ui/ui_zen_theme.h"

typedef enum {
    ZT_TAB_NOVEL  = 0,
    ZT_TAB_COMIC  = 1,
    ZT_TAB_GDRIVE = 2,
} zt_tab_t;

typedef enum {
    ZT_VIEW_BROWSE = 0,
    ZT_VIEW_SOURCES,
    ZT_VIEW_DETAIL,
    ZT_VIEW_READER,
    ZT_VIEW_KEYBOARD,
} zt_view_t;

typedef enum {
    ZT_KB_SEARCH = 0,
    ZT_KB_GDRIVE_ID,
    ZT_KB_SERVER_URL,
} zt_kb_purpose_t;

typedef struct {
    size_t start;
    size_t len;
} zt_line_t;

#define ZT_BOOKS_PER_PAGE   3
#define ZT_CHAPS_PER_PAGE   7
#define ZT_GDRIVE_PER_PAGE  6
#define ZT_READ_LINES_MAX   2048
#define ZT_READ_LINES_PG    18
#define ZT_READ_BODY_PX     28
#define ZT_READ_TEXT_W      (UI_LOCK_WIDTH - 80)

static app_ztruyen_tts_fn_t s_tts_handler = NULL;

void app_ztruyen_set_tts_handler(app_ztruyen_tts_fn_t fn) {
    s_tts_handler = fn;
}

static zt_tab_t s_tab = ZT_TAB_NOVEL;
static int s_requested_tab = -1;

void app_ztruyen_open_tab(int tab) {
    if (tab >= 0 && tab <= 2) s_requested_tab = tab;
}
static zt_view_t s_view = ZT_VIEW_BROWSE;
static zt_kb_purpose_t s_kb_purpose = ZT_KB_SEARCH;

static char s_active_source[48] = "demo_ztruyen";
static char s_search_query[128];
static char s_gdrive_folder[128];
static char s_status_msg[128];

static zhub_source_list_t *s_sources = NULL;
static zhub_book_list_t *s_books = NULL;
static zhub_gdrive_list_t *s_gdrive = NULL;
static zhub_book_detail_t s_detail = {0};
static zhub_chapter_text_t s_chapter = {0};

static int s_browse_page = 0;
static int s_detail_page = 0;
static int s_cur_chap_idx = 0;

/* Novel Reader Pagination */
static zt_line_t *s_read_lines = NULL;
static int s_read_line_count = 0;
static int s_read_page = 0;
static int s_read_contrast = 0; /* -5..+5 */

/* Keyboard State */
static char s_kb_buf[256];
static ui_text_edit_t s_kb_edit;
static EpdRect s_kb_dirty;
static bool s_kb_layout = false;
static bool s_kb_settle = false;

static void *zt_alloc(size_t sz) {
    void *p = heap_caps_malloc(sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = malloc(sz);
    return p;
}

static void *zt_calloc(size_t n, size_t sz) {
    void *p = heap_caps_calloc(n, sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = calloc(n, sz);
    return p;
}

static void ensure_buffers(void) {
    if (!s_sources) s_sources = (zhub_source_list_t *)zt_calloc(1, sizeof(zhub_source_list_t));
    if (!s_books) s_books = (zhub_book_list_t *)zt_calloc(1, sizeof(zhub_book_list_t));
    if (!s_gdrive) s_gdrive = (zhub_gdrive_list_t *)zt_calloc(1, sizeof(zhub_gdrive_list_t));
}

/* ---- UTF-8 Novel Chapter Paginator ---- */
static size_t utf8_char_bytes(unsigned char c) {
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;
}

static void paginate_chapter(const char *text) {
    if (!s_read_lines) {
        s_read_lines = (zt_line_t *)zt_alloc(ZT_READ_LINES_MAX * sizeof(zt_line_t));
    }
    s_read_line_count = 0;
    s_read_page = 0;
    if (!s_read_lines || !text || !text[0]) return;

    const size_t total = strlen(text);
    size_t pos = 0;
    char probe[256];

    while (pos < total && s_read_line_count < ZT_READ_LINES_MAX) {
        if (text[pos] == '\n') {
            s_read_lines[s_read_line_count++] = (zt_line_t){ .start = pos, .len = 0 };
            ++pos;
            continue;
        }
        size_t line_start = pos;
        size_t last_space = 0;
        size_t cur = pos;
        bool hit_nl = false;

        while (cur < total) {
            if (text[cur] == '\n') {
                hit_nl = true;
                break;
            }
            size_t cb = utf8_char_bytes((unsigned char)text[cur]);
            if (cur + cb > total) cb = total - cur;
            size_t cand = (cur + cb) - line_start;
            if (cand >= sizeof(probe) - 1) break;
            memcpy(probe, text + line_start, cand);
            probe[cand] = '\0';
            if (ui_text_fixed_width_px(ZT_READ_BODY_PX, probe) > ZT_READ_TEXT_W && cur > line_start) {
                break;
            }
            if (text[cur] == ' ' || text[cur] == '\t') last_space = cur;
            cur += cb;
        }

        size_t end = cur;
        if (!hit_nl && cur < total && last_space > line_start) {
            end = last_space;
        }
        s_read_lines[s_read_line_count++] = (zt_line_t){ .start = line_start, .len = end - line_start };
        pos = end;
        if (hit_nl && pos < total && text[pos] == '\n') ++pos;
        else while (pos < total && (text[pos] == ' ' || text[pos] == '\t')) ++pos;
    }
}

static void extract_current_page_excerpt(char *out, size_t out_cap) {
    if (!out || !out_cap) return;
    out[0] = '\0';
    if (!s_chapter.content || !s_read_lines || s_read_line_count == 0) return;

    int start_l = s_read_page * ZT_READ_LINES_PG;
    int end_l = start_l + ZT_READ_LINES_PG;
    if (end_l > s_read_line_count) end_l = s_read_line_count;

    size_t pos = 0;
    for (int i = start_l; i < end_l && pos + 2 < out_cap; ++i) {
        size_t n = s_read_lines[i].len;
        if (pos + n + 2 >= out_cap) n = out_cap - pos - 2;
        if (n > 0) {
            memcpy(out + pos, s_chapter.content + s_read_lines[i].start, n);
            pos += n;
        }
        out[pos++] = '\n';
    }
    out[pos] = '\0';
}

/* ---- Network Operations ---- */
static void load_sources(void) {
    ensure_buffers();
    if (!s_sources) return;
    char err[96] = {0};
    if (zhub_fetch_sources(s_sources, err, sizeof(err)) == ESP_OK && s_sources->count > 0) {
        bool found = false;
        for (size_t i = 0; i < s_sources->count; ++i) {
            if (strcmp(s_sources->items[i].id, s_active_source) == 0) { found = true; break; }
        }
        if (!found) snprintf(s_active_source, sizeof(s_active_source), "%s", s_sources->items[0].id);
        s_status_msg[0] = '\0';
    } else if (err[0]) {
        snprintf(s_status_msg, sizeof(s_status_msg), "%s", err);
    }
}

static void load_books_list(void) {
    ensure_buffers();
    if (!s_books) return;
    char err[96] = {0};
    const char *tab = (s_tab == ZT_TAB_COMIC) ? "hot" : "hot";
    if (zhub_fetch_books(s_active_source, tab, s_search_query, 1, s_books, err, sizeof(err)) == ESP_OK) {
        s_browse_page = 0;
        snprintf(s_status_msg, sizeof(s_status_msg), "Tải %u truyện từ %s",
                 (unsigned)s_books->count, s_active_source);
    } else {
        snprintf(s_status_msg, sizeof(s_status_msg), "%s", err[0] ? err : "Không tải được danh sách");
    }
}

static void load_gdrive_folder(void) {
    ensure_buffers();
    if (!s_gdrive) return;
    if (!s_gdrive_folder[0]) {
        snprintf(s_status_msg, sizeof(s_status_msg), "Nhấn [Folder ID] để nhập mã thư mục Google Drive");
        return;
    }
    char err[96] = {0};
    if (zhub_gdrive_list_folder(s_gdrive_folder, s_gdrive, err, sizeof(err)) == ESP_OK) {
        s_browse_page = 0;
        snprintf(s_status_msg, sizeof(s_status_msg), "Tìm thấy %u tệp trong Drive",
                 (unsigned)s_gdrive->count);
    } else {
        snprintf(s_status_msg, sizeof(s_status_msg), "%s", err[0] ? err : "Lỗi đọc Google Drive");
    }
}

static bool open_book_detail(const zhub_book_item_t *book) {
    if (!book || !book->url[0]) return false;
    zhub_book_detail_free(&s_detail);
    char err[96] = {0};
    if (zhub_fetch_book_detail(s_active_source, book->url, &s_detail, err, sizeof(err)) != ESP_OK) {
        snprintf(s_status_msg, sizeof(s_status_msg), "%s", err[0] ? err : "Không tải được chi tiết truyện");
        return false;
    }
    s_detail_page = 0;
    s_view = ZT_VIEW_DETAIL;
    s_status_msg[0] = '\0';
    return true;
}

static bool open_novel_chapter(int chap_idx) {
    if (!s_detail.chapters || chap_idx < 0 || (size_t)chap_idx >= s_detail.chapter_count) return false;
    zhub_chapter_text_free(&s_chapter);
    char err[96] = {0};
    if (zhub_fetch_chapter_text(s_active_source, s_detail.chapters[chap_idx].url,
                                &s_chapter, err, sizeof(err)) != ESP_OK) {
        snprintf(s_status_msg, sizeof(s_status_msg), "%s", err[0] ? err : "Không tải được nội dung chương");
        return false;
    }
    s_cur_chap_idx = chap_idx;
    paginate_chapter(s_chapter.content);
    s_view = ZT_VIEW_READER;
    s_status_msg[0] = '\0';
    return true;
}

static void sanitize_name(const char *src, char *dst, size_t cap) {
    size_t j = 0;
    for (size_t i = 0; src && src[i] && j + 16 < cap; ++i) {
        unsigned char c = (unsigned char)src[i];
        if (c < 32 || c == '/' || c == '\\' || c == ':' || c == '*' ||
            c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
            dst[j++] = '_';
        } else {
            dst[j++] = (char)c;
        }
    }
    while (j > 0 && (dst[j - 1] == ' ' || dst[j - 1] == '.')) --j;
    dst[j] = '\0';
    if (!dst[0]) snprintf(dst, cap, "ztruyen_download");
}

static const char *resolve_download_dir(bool comic) {
    read_pico_sd_info_t sd = {0};
    if (read_pico_sd_get_info(&sd) == ESP_OK && sd.mounted) {
        if (comic) {
            (void)mkdir("/sdcard/comics", 0775);
            return "/sdcard/comics";
        }
        const char *books = app_settings_books_dir();
        (void)mkdir(books, 0775);
        return books;
    }
    (void)mkdir("/flash/books", 0775);
    return "/flash/books";
}

static void download_gdrive_file(const zhub_gdrive_file_t *gf) {
    if (!gf || !gf->download_url[0]) return;
    bool is_cbz = strcasecmp(gf->ext, "cbz") == 0;
    const char *dir = resolve_download_dir(is_cbz);
    char clean[160];
    sanitize_name(gf->name, clean, sizeof(clean));
    char dest[300];
    if (gf->ext[0] && !strstr(clean, ".")) {
        snprintf(dest, sizeof(dest), "%s/%s.%s", dir, clean, gf->ext);
    } else {
        snprintf(dest, sizeof(dest), "%s/%s", dir, clean);
    }
    char err[96] = {0};
    if (zhub_download_file(gf->download_url, dest, NULL, NULL, err, sizeof(err)) == ESP_OK) {
        snprintf(s_status_msg, sizeof(s_status_msg), "Đã tải về: %.100s", clean);
    } else {
        snprintf(s_status_msg, sizeof(s_status_msg), "%s", err[0] ? err : "Tải tệp thất bại");
    }
}

static void save_current_chapter_to_sd(void) {
    if (!s_chapter.content || !s_chapter.content[0]) {
        snprintf(s_status_msg, sizeof(s_status_msg), "Chưa có nội dung để lưu");
        return;
    }
    const char *dir = resolve_download_dir(false);
    char bclean[96], cclean[64], dest[300];
    sanitize_name(s_detail.title[0] ? s_detail.title : "Truyen", bclean, sizeof(bclean));
    sanitize_name(s_chapter.title[0] ? s_chapter.title : "Chuong", cclean, sizeof(cclean));
    snprintf(dest, sizeof(dest), "%s/%s_%s.txt", dir, bclean, cclean);

    FILE *f = fopen(dest, "wb");
    if (!f) {
        snprintf(s_status_msg, sizeof(s_status_msg), "Không ghi được thẻ SD");
        return;
    }
    fprintf(f, "%s\n%s\n\n%s\n", s_detail.title, s_chapter.title, s_chapter.content);
    fclose(f);
    snprintf(s_status_msg, sizeof(s_status_msg), "Đã lưu offline: %s.txt", cclean);
}

/* ---- Geometry Helpers (BookMuse Feed & Catalog Macrostructure) ---- */
static EpdRect src_btn_rect(void)     { return (EpdRect){ 444, 84, 56, 56 }; }
static EpdRect mode_badge_rect(void)  { return (EpdRect){ 516, 84, 56, 56 }; }
static EpdRect reload_pill_rect(void) { return (EpdRect){ 588, 84, 56, 56 }; }
static EpdRect search_box_rect(void)  { return (EpdRect){ 36, 232, UI_LOCK_WIDTH - 72, 54 }; }
static EpdRect tab_bar_rect(void)     { return (EpdRect){ 36, 298, UI_LOCK_WIDTH - 72, 54 }; }
static EpdRect tab_pill_rect(int i) {
    int w = (UI_LOCK_WIDTH - 72) / 3;
    return (EpdRect){ 36 + i * w, 298, w, 54 };
}

static EpdRect browse_card_rect(int row) {
    return (EpdRect){ 36, 368 + row * 204, UI_LOCK_WIDTH - 72, 190 };
}

static EpdRect gdrive_row_rect(int r) {
    return (EpdRect){ 36, 368 + r * 100, UI_LOCK_WIDTH - 72, 88 };
}

static EpdRect kb_field_rect(void) {
    return (EpdRect){ 36, 260, UI_LOCK_WIDTH - 72, 82 };
}

/* ---- Rendering ---- */
static void render_browse(uint8_t *fb) {
    ui_nav_status(fb);

    /* BookMuse Screenshot 2 Asymmetric Geometric Header + 3 Circular Action Icons + Wave */
    ui_muse_fill_circle_clipped(fb, 152, 42, 106, 68, UI_MUSE_INK_CHARCOAL);
    ui_muse_draw_ring_clipped(fb, 284, 108, 38, 2, 68, UI_MUSE_BORDER);

    bool is_lan = (zhub_get_mode() == ZHUB_MODE_LAN);
    ui_muse_draw_circle_btn(fb, 472, 112, 26, UI_ICON_LIST, false);
    ui_muse_draw_circle_btn(fb, 544, 112, 26, UI_ICON_WIFI, is_lan);
    ui_muse_draw_circle_btn(fb, 616, 112, 26, UI_ICON_REFRESH_CW, false);

    ui_muse_draw_wave_motif(fb, 380, 150, 54, 4, UI_MUSE_INK_MUTED);

    ui_text_fixed_vc(fb, 36, 198, 42, "Z-Truyện", EPD_DRAW_ALIGN_LEFT, false);
    char mode_lbl[64];
    snprintf(mode_lbl, sizeof(mode_lbl), "%s · %s",
             s_active_source, is_lan ? "LAN (C)" : "Z-Hub");
    ui_text_fixed_ink_vc(fb, 648, 202, 18, mode_lbl, EPD_DRAW_ALIGN_RIGHT, UI_MUSE_INK_MUTED);

    /* BookMuse Pill Search Bar */
    const char *box_txt = (s_tab == ZT_TAB_GDRIVE)
        ? (s_gdrive_folder[0] ? s_gdrive_folder : "Nhập Folder ID Google Drive...")
        : (s_search_query[0] ? s_search_query : "Tìm tên truyện, tác giả và nguồn...");
    bool is_ph = (s_tab == ZT_TAB_GDRIVE) ? !s_gdrive_folder[0] : !s_search_query[0];
    ui_muse_draw_search_bar(fb, search_box_rect(), box_txt, is_ph);

    /* Full-width 3-Segment Pill Switcher */
    static const char *const tab_names[3] = { "Truyện Chữ", "Truyện Tranh", "Google Drive" };
    ui_muse_draw_segmented_pills(fb, tab_bar_rect(), tab_names, 3, (int)s_tab);

    if (s_tab == ZT_TAB_GDRIVE) {
        size_t total = s_gdrive ? s_gdrive->count : 0;
        if (total == 0) {
            ui_muse_draw_card(fb, (EpdRect){ 36, 376, UI_LOCK_WIDTH - 72, 188 }, UI_ZEN_RADIUS_CARD,
                              UI_MUSE_SURFACE, UI_MUSE_BORDER);
            ui_muse_draw_wave_motif(fb, UI_LOCK_WIDTH / 2, 412, 52, 3, UI_MUSE_INK_MUTED);
            ui_text_fixed_vc(fb, 342, 464, 24, "Chưa tải danh sách Google Drive", EPD_DRAW_ALIGN_CENTER, false);
            ui_text_fixed_ink_vc(fb, 342, 504, 19, "Chạm thanh tìm kiếm để nhập Folder ID",
                                 EPD_DRAW_ALIGN_CENTER, UI_MUSE_INK_MUTED);
        } else {
            for (int r = 0; r < ZT_GDRIVE_PER_PAGE; ++r) {
                size_t idx = (size_t)s_browse_page * ZT_GDRIVE_PER_PAGE + (size_t)r;
                if (idx >= total) break;
                const zhub_gdrive_file_t *gf = &s_gdrive->items[idx];
                EpdRect row = gdrive_row_rect(r);
                ui_muse_draw_card(fb, row, 20, UI_MUSE_SURFACE, UI_MUSE_BORDER);
                char badge[16];
                snprintf(badge, sizeof(badge), "%s", gf->ext[0] ? gf->ext : "FILE");
                for (size_t k = 0; badge[k]; ++k) badge[k] = (char)toupper((unsigned char)badge[k]);
                ui_muse_draw_pill_btn(fb, (EpdRect){ row.x + 14, row.y + 24, 82, 40 },
                                      badge, UI_MUSE_ICON_NONE, false);
                ui_text_box(fb, (EpdRect){ row.x + 108, row.y + 12, row.width - 232, 38 },
                            22, gf->name, EPD_DRAW_ALIGN_LEFT, false);
                if (gf->size_hint[0]) {
                    ui_text_fixed_ink_vc(fb, row.x + 108, row.y + 62, 17, gf->size_hint,
                                         EPD_DRAW_ALIGN_LEFT, UI_MUSE_INK_MUTED);
                }
                ui_muse_draw_pill_btn(fb, (EpdRect){ row.x + row.width - 112, row.y + 22, 98, 44 },
                                      "Tải SD", UI_MUSE_ICON_NONE, true);
            }
            int pages = (int)((total + ZT_GDRIVE_PER_PAGE - 1) / ZT_GDRIVE_PER_PAGE);
            char pg[32];
            snprintf(pg, sizeof(pg), "Trang %d/%d", s_browse_page + 1, pages > 0 ? pages : 1);
            ui_pager_draw_at(fb, pg, s_browse_page, pages, false, UI_PAGER_NONE, 1006);
        }
    } else {
        int matched_indices[ZHUB_MAX_BOOKS];
        int match_count = 0;
        const char *want = (s_tab == ZT_TAB_COMIC) ? "comic" : "novel";
        if (s_books) {
            for (size_t i = 0; i < s_books->count; ++i) {
                if (strcmp(s_books->items[i].kind, want) == 0 ||
                    (s_tab == ZT_TAB_NOVEL && strcmp(s_books->items[i].kind, "comic") != 0)) {
                    matched_indices[match_count++] = (int)i;
                }
            }
        }

        if (match_count == 0) {
            ui_muse_draw_card(fb, (EpdRect){ 36, 376, UI_LOCK_WIDTH - 72, 188 }, UI_ZEN_RADIUS_CARD,
                              UI_MUSE_SURFACE, UI_MUSE_BORDER);
            ui_muse_draw_wave_motif(fb, UI_LOCK_WIDTH / 2, 412, 52, 3, UI_MUSE_INK_MUTED);
            ui_text_fixed_vc(fb, 342, 464, 24, "Chưa có truyện nào ở mục này", EPD_DRAW_ALIGN_CENTER, false);
            ui_text_fixed_ink_vc(fb, 342, 504, 19, "Nhấn nút Làm mới (góc trên phải) để tải từ Z-Hub",
                                 EPD_DRAW_ALIGN_CENTER, UI_MUSE_INK_MUTED);
        } else {
            for (int slot = 0; slot < ZT_BOOKS_PER_PAGE; ++slot) {
                int m = s_browse_page * ZT_BOOKS_PER_PAGE + slot;
                if (m >= match_count) break;
                const zhub_book_item_t *bk = &s_books->items[matched_indices[m]];
                EpdRect card = browse_card_rect(slot);
                ui_muse_draw_card(fb, card, UI_ZEN_RADIUS_CARD, UI_MUSE_SURFACE, UI_MUSE_BORDER);

                /* Left BookMuse Procedural Editorial Cover */
                EpdRect cov = { card.x + 16, card.y + 16, 108, 158 };
                ui_muse_draw_geometric_cover(fb, cov, bk->title, bk->author, ui_muse_hash_str(bk->title));
                ui_muse_draw_dots_badge(fb, cov.x + 18, cov.y + 18, 12);

                /* Right Editorial Metadata */
                int rx = card.x + 142;
                int rw = card.width - 160;
                ui_text_fixed_ink_vc(fb, rx, card.y + 26, 16,
                                     s_tab == ZT_TAB_COMIC ? "TRUYỆN TRANH · 16-GRAY" : "TRUYỆN CHỮ · Z-HUB",
                                     EPD_DRAW_ALIGN_LEFT, UI_MUSE_INK_MUTED);
                ui_text_box(fb, (EpdRect){ rx, card.y + 42, rw, 52 }, 24, bk->title, EPD_DRAW_ALIGN_LEFT, false);
                ui_text_box(fb, (EpdRect){ rx, card.y + 94, rw, 28 }, 18,
                            bk->author[0] ? bk->author : s_active_source, EPD_DRAW_ALIGN_LEFT, false);
                ui_zen_draw_hairline(fb, rx, card.y + 126, rw);

                ui_muse_draw_pill_btn(fb, (EpdRect){ rx, card.y + 138, 104, 38 },
                                      "Đọc", UI_ICON_BOOK_OPEN, true);
                if (bk->latest_chapter[0]) {
                    ui_text_box(fb, (EpdRect){ rx + 114, card.y + 140, rw - 160, 34 }, 17,
                                bk->latest_chapter, EPD_DRAW_ALIGN_LEFT, false);
                }
                ui_muse_draw_arrow_right(fb, card.x + card.width - 54, card.y + 157, 34, UI_MUSE_INK_CHARCOAL);
            }
            int pages = (match_count + ZT_BOOKS_PER_PAGE - 1) / ZT_BOOKS_PER_PAGE;
            char pg[32];
            snprintf(pg, sizeof(pg), "Trang %d/%d", s_browse_page + 1, pages > 0 ? pages : 1);
            ui_pager_draw_at(fb, pg, s_browse_page, pages, false, UI_PAGER_NONE, 1006);
        }
    }

    ui_nav_draw(fb, 5);
}

static void render_sources(uint8_t *fb) {
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_text_vc(fb, 342, 107, 30, "Chọn Nguồn & Máy Chủ", EPD_DRAW_ALIGN_CENTER, false);
    ui_zen_draw_hairline(fb, 36, 158, UI_LOCK_WIDTH - 72);

    /* Active server URL hero card */
    EpdRect url_card = { 36, 174, UI_LOCK_WIDTH - 72, 110 };
    ui_zen_draw_hero_card(fb, url_card, false);
    EpdRect left_70, right_30;
    ui_zen_hero_split(ui_inset_rect(url_card, 12), UI_ZEN_HERO_GAP, &left_70, &right_30);
    ui_text(fb, left_70.x, left_70.y + 4, 20,
            zhub_get_mode() == ZHUB_MODE_LAN ? "LAN Z-Truyen URL (Plan C):" : "Z-Hub Cloud URL (Mode A):",
            EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){ left_70.x, left_70.y + 38, left_70.width, 46 },
                21, zhub_active_base_url(), EPD_DRAW_ALIGN_LEFT, false);
    ui_zen_draw_pebble_badge(fb, (EpdRect){ right_30.x + 8, right_30.y + 20, right_30.width - 16, 46 },
                             "Đổi URL", true);

    size_t cnt = s_sources ? s_sources->count : 0;
    for (size_t i = 0; i < cnt && i < 6; ++i) {
        const zhub_source_t *s = &s_sources->items[i];
        bool sel = strcmp(s->id, s_active_source) == 0;
        EpdRect card = { 36, 304 + (int)i * 116, UI_LOCK_WIDTH - 72, 100 };
        ui_zen_draw_card(fb, card, UI_ZEN_RADIUS_CARD, sel);
        ui_zen_draw_pebble_badge(fb, (EpdRect){ card.x + 14, card.y + 14, 128, 32 },
                                 s->kind[0] ? s->kind : s->type, sel);
        ui_text_box(fb, (EpdRect){ card.x + 154, card.y + 12, card.width - 170, 38 },
                    24, s->name, EPD_DRAW_ALIGN_LEFT, false);
        ui_text_box(fb, (EpdRect){ card.x + 14, card.y + 52, card.width - 28, 40 },
                    18, s->description, EPD_DRAW_ALIGN_LEFT, false);
    }
    ui_nav_draw(fb, -1);
}

static void render_detail(uint8_t *fb) {
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_text_box(fb, (EpdRect){ 108, 84, UI_LOCK_WIDTH - 144, 54 }, 28,
                s_detail.title, EPD_DRAW_ALIGN_LEFT, false);
    ui_zen_draw_hairline(fb, 36, 152, UI_LOCK_WIDTH - 72);

    EpdRect info = { 36, 168, UI_LOCK_WIDTH - 72, 168 };
    ui_zen_draw_hero_card(fb, info, false);
    EpdRect left_70, right_30;
    ui_zen_hero_split(ui_inset_rect(info, 12), UI_ZEN_HERO_GAP, &left_70, &right_30);
    bool is_comic = (strcmp(s_detail.kind, "comic") == 0);
    ui_zen_draw_pebble_badge(fb, (EpdRect){ left_70.x, left_70.y + 4, 108, 34 },
                             is_comic ? "[TRUYỆN TRANH]" : "[TRUYỆN CHỮ]", false);
    ui_text_box(fb, (EpdRect){ left_70.x, left_70.y + 44, left_70.width, 36 },
                21, s_detail.author, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){ left_70.x, left_70.y + 84, left_70.width, 58 },
                18, s_detail.description, EPD_DRAW_ALIGN_LEFT, false);

    ui_zen_draw_pebble_badge(fb, (EpdRect){ right_30.x + 6, right_30.y + 18, right_30.width - 12, 48 },
                             is_comic ? "Đọc Tranh" : "Đọc Ch.1", true);
    ui_zen_draw_pebble_badge(fb, (EpdRect){ right_30.x + 6, right_30.y + 82, right_30.width - 12, 48 },
                             "Tải SD", false);

    for (int r = 0; r < ZT_CHAPS_PER_PAGE; ++r) {
        size_t idx = (size_t)s_detail_page * ZT_CHAPS_PER_PAGE + (size_t)r;
        if (idx >= s_detail.chapter_count) break;
        EpdRect row = { 36, 354 + r * 90, UI_LOCK_WIDTH - 72, 78 };
        ui_zen_draw_card(fb, row, UI_ZEN_RADIUS_CARD, false);
        ui_text_box(fb, (EpdRect){ row.x + 18, row.y + 14, row.width - 154, 50 },
                    23, s_detail.chapters[idx].title, EPD_DRAW_ALIGN_LEFT, false);
        ui_zen_draw_pebble_badge(fb, (EpdRect){ row.x + row.width - 128, row.y + 17, 114, 44 },
                                 is_comic ? "Xem Tranh" : "Đọc Chương", true);
    }

    int pages = (int)((s_detail.chapter_count + ZT_CHAPS_PER_PAGE - 1) / ZT_CHAPS_PER_PAGE);
    if (pages < 1) pages = 1;
    char pg[32];
    snprintf(pg, sizeof(pg), "Trang %d/%d", s_detail_page + 1, pages);
    ui_pager_draw_at(fb, pg, s_detail_page, pages, false, UI_PAGER_NONE, 1006);

    if (s_status_msg[0]) {
        ui_text_box(fb, (EpdRect){ 36, 1054, UI_LOCK_WIDTH - 72, 34 }, 19, s_status_msg,
                    EPD_DRAW_ALIGN_CENTER, false);
    }
    ui_nav_draw(fb, -1);
}

static void render_reader(uint8_t *fb) {
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_text_box(fb, (EpdRect){ 106, 84, 326, 48 }, 24,
                s_chapter.title[0] ? s_chapter.title : "Đọc Chương",
                EPD_DRAW_ALIGN_LEFT, false);

    /* Top action pills: TTS, AI, Save SD */
    ui_zen_draw_pebble_badge(fb, (EpdRect){ 438, 86, 68, 42 }, "TTS", false);
    ui_zen_draw_pebble_badge(fb, (EpdRect){ 512, 86, 62, 42 }, "AI", true);
    ui_zen_draw_pebble_badge(fb, (EpdRect){ 580, 86, 72, 42 }, "Lưu", false);
    ui_zen_draw_hairline(fb, 36, 146, UI_LOCK_WIDTH - 72);

    /* Body Text */
    int pages = (s_read_line_count + ZT_READ_LINES_PG - 1) / ZT_READ_LINES_PG;
    if (pages < 1) pages = 1;
    if (s_read_page >= pages) s_read_page = pages - 1;
    if (s_read_page < 0) s_read_page = 0;

    int start_l = s_read_page * ZT_READ_LINES_PG;
    char line_buf[256];
    for (int i = 0; i < ZT_READ_LINES_PG; ++i) {
        int li = start_l + i;
        if (li >= s_read_line_count) break;
        size_t n = s_read_lines[li].len;
        if (n >= sizeof(line_buf)) n = sizeof(line_buf) - 1;
        if (n > 0 && s_chapter.content) {
            memcpy(line_buf, s_chapter.content + s_read_lines[li].start, n);
            line_buf[n] = '\0';
            ui_text_fixed(fb, 40, 164 + i * 44, ZT_READ_BODY_PX,
                          line_buf, EPD_DRAW_ALIGN_LEFT, false);
        }
    }

    if (s_read_contrast != 0) {
        ui_zen_apply_contrast_rect(fb, (EpdRect){ 36, 156, UI_LOCK_WIDTH - 72, 820 }, s_read_contrast);
    }

    /* Reader footer controls */
    ui_zen_draw_pebble_badge(fb, (EpdRect){ 36, 1004, 114, 46 }, "< Ch.Trước", false);
    char pg[40];
    snprintf(pg, sizeof(pg), "Trang %d/%d", s_read_page + 1, pages);
    ui_text_fixed_vc(fb, 342, 1027, 22, pg, EPD_DRAW_ALIGN_CENTER, false);
    ui_zen_draw_pebble_badge(fb, (EpdRect){ 534, 1004, 114, 46 }, "Ch.Sau >", true);

    if (s_status_msg[0]) {
        ui_text_box(fb, (EpdRect){ 36, 1054, UI_LOCK_WIDTH - 72, 34 }, 19, s_status_msg,
                    EPD_DRAW_ALIGN_CENTER, false);
    }
    ui_nav_draw(fb, -1);
}

static void render_keyboard(uint8_t *fb) {
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    const char *title = (s_kb_purpose == ZT_KB_GDRIVE_ID) ? "Nhập Google Drive ID"
                      : (s_kb_purpose == ZT_KB_SERVER_URL) ? "Cấu Hình URL Máy Chủ"
                                                           : "Tìm Truyện Online";
    ui_text_vc(fb, 342, 107, 30, title, EPD_DRAW_ALIGN_CENTER, false);
    ui_zen_draw_pebble_badge(fb, (EpdRect){ 528, 86, 120, 42 }, "Xác nhận", true);
    ui_zen_draw_hairline(fb, 36, 162, UI_LOCK_WIDTH - 72);

    const char *hint = (s_kb_purpose == ZT_KB_GDRIVE_ID) ? "Dán Folder ID công khai:"
                     : (s_kb_purpose == ZT_KB_SERVER_URL) ? "URL Z-Hub hoặc LAN (http://ip:8080):"
                                                          : "Từ khóa tên truyện / tác giả:";
    ui_text(fb, 36, 206, 24, hint, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_input_draw(fb, &s_kb_edit, kb_field_rect(), 29, false, NULL);
    ui_keyboard_draw(fb, UI_SYSTEM_KEYBOARD_TOP);
    ui_nav_draw(fb, -1);
}

static void ztruyen_render(app_ctx_t *ctx, uint8_t *fb) {
    (void)ctx;
    ui_clear_page(fb);
    switch (s_view) {
        case ZT_VIEW_SOURCES:  render_sources(fb); break;
        case ZT_VIEW_DETAIL:   render_detail(fb); break;
        case ZT_VIEW_READER:   render_reader(fb); break;
        case ZT_VIEW_KEYBOARD: render_keyboard(fb); break;
        default:               render_browse(fb); break;
    }
}

static bool ztruyen_present(app_ctx_t *ctx, app_redraw_t redraw) {
    if (redraw != APP_REDRAW_AREA || s_view != ZT_VIEW_KEYBOARD) return false;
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

static app_redraw_t kb_paint(app_ctx_t *ctx, bool force_field) {
    ui_keyboard_update_t u = ui_keyboard_update(ctx->fb, UI_SYSTEM_KEYBOARD_TOP,
                                                kb_field_rect(), 29, false, NULL, force_field);
    s_kb_dirty = u.area;
    s_kb_layout = u.layout;
    s_kb_settle = u.settle;
    return u.area.width ? APP_REDRAW_AREA : APP_REDRAW_NONE;
}

static void begin_kb(zt_kb_purpose_t purpose, const char *initial) {
    s_kb_purpose = purpose;
    s_view = ZT_VIEW_KEYBOARD;
    snprintf(s_kb_buf, sizeof(s_kb_buf), "%s", initial ? initial : "");
    ui_text_edit_init(&s_kb_edit, s_kb_buf, sizeof(s_kb_buf));
    ui_keyboard_begin(&s_kb_edit, false);
}

static app_redraw_t commit_kb(void) {
    ui_keyboard_end();
    if (s_kb_purpose == ZT_KB_GDRIVE_ID) {
        snprintf(s_gdrive_folder, sizeof(s_gdrive_folder), "%.127s", s_kb_buf);
        s_view = ZT_VIEW_BROWSE;
        s_tab = ZT_TAB_GDRIVE;
        load_gdrive_folder();
    } else if (s_kb_purpose == ZT_KB_SERVER_URL) {
        if (zhub_get_mode() == ZHUB_MODE_LAN) zhub_set_lan_url(s_kb_buf);
        else zhub_set_base_url(s_kb_buf);
        s_view = ZT_VIEW_SOURCES;
        load_sources();
    } else {
        snprintf(s_search_query, sizeof(s_search_query), "%.127s", s_kb_buf);
        s_view = ZT_VIEW_BROWSE;
        load_books_list();
    }
    return APP_REDRAW_PAGE;
}

/* ---- Lifecycle & Input ---- */
static void ztruyen_on_enter(app_ctx_t *ctx) {
    (void)ctx;
    ensure_buffers();
    ui_keyboard_end();
    if (s_requested_tab >= 0 && s_requested_tab <= 2) {
        s_tab = (zt_tab_t)s_requested_tab;
        s_requested_tab = -1;
        s_browse_page = 0;
        s_view = ZT_VIEW_BROWSE;
    }
    if (s_view == ZT_VIEW_KEYBOARD) s_view = ZT_VIEW_BROWSE;
    if (s_sources && s_sources->count == 0) {
        load_sources();
        if (s_tab == ZT_TAB_GDRIVE) load_gdrive_folder();
        else if (s_books && s_books->count == 0) load_books_list();
    } else if (s_tab == ZT_TAB_GDRIVE && s_gdrive && s_gdrive->count == 0 && s_gdrive_folder[0]) {
        load_gdrive_folder();
    }
}

static void ztruyen_on_exit(app_ctx_t *ctx) {
    (void)ctx;
    ui_keyboard_end();
    if (s_view == ZT_VIEW_KEYBOARD) s_view = ZT_VIEW_BROWSE;
}

static app_redraw_t ztruyen_on_tick(app_ctx_t *ctx) {
    if (s_view != ZT_VIEW_KEYBOARD) return APP_REDRAW_NONE;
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

static app_redraw_t turn_reader_page(int delta) {
    int pages = (s_read_line_count + ZT_READ_LINES_PG - 1) / ZT_READ_LINES_PG;
    if (pages < 1) pages = 1;
    int np = s_read_page + delta;
    if (np >= 0 && np < pages) {
        s_read_page = np;
        return APP_REDRAW_PAGE;
    }
    if (delta > 0 && (size_t)(s_cur_chap_idx + 1) < s_detail.chapter_count) {
        if (open_novel_chapter(s_cur_chap_idx + 1)) return APP_REDRAW_PAGE;
    } else if (delta < 0 && s_cur_chap_idx > 0) {
        if (open_novel_chapter(s_cur_chap_idx - 1)) return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t ztruyen_on_key(app_ctx_t *ctx, int key) {
    if (s_view == ZT_VIEW_KEYBOARD) {
        ui_keyboard_end();
        s_view = (s_kb_purpose == ZT_KB_SERVER_URL) ? ZT_VIEW_SOURCES : ZT_VIEW_BROWSE;
        return APP_REDRAW_PAGE;
    }
    if (s_view == ZT_VIEW_READER) {
        if (key == UI_KEY_1) return turn_reader_page(-1);
        if (key == UI_KEY_3) return turn_reader_page(1);
        if (key == UI_KEY_2) { s_view = ZT_VIEW_DETAIL; return APP_REDRAW_PAGE; }
        return APP_REDRAW_NONE;
    }
    if (key == UI_KEY_2) { ctx->request_app = app_home_page(); return APP_REDRAW_NONE; }
    if (s_view == ZT_VIEW_DETAIL) {
        int pages = (int)((s_detail.chapter_count + ZT_CHAPS_PER_PAGE - 1) / ZT_CHAPS_PER_PAGE);
        if (key == UI_KEY_1 && s_detail_page > 0) { --s_detail_page; return APP_REDRAW_PAGE; }
        if (key == UI_KEY_3 && s_detail_page + 1 < pages) { ++s_detail_page; return APP_REDRAW_PAGE; }
        s_view = ZT_VIEW_BROWSE;
        return APP_REDRAW_PAGE;
    }
    if (s_view == ZT_VIEW_SOURCES) {
        s_view = ZT_VIEW_BROWSE;
        return APP_REDRAW_PAGE;
    }
    ctx->request_return = true;
    return APP_REDRAW_NONE;
}

static app_redraw_t ztruyen_on_key_long(app_ctx_t *ctx, int key) {
    if (key == UI_KEY_2) return APP_REDRAW_FULL;
    if (key == UI_KEY_3) { ctx->request_menu = true; return APP_REDRAW_NONE; }
    if (key == UI_KEY_1 && s_view == ZT_VIEW_READER) {
        s_view = ZT_VIEW_DETAIL;
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t ztruyen_on_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (!ev) return APP_REDRAW_NONE;

    if (s_view == ZT_VIEW_KEYBOARD) {
        if (ev->type == UI_GESTURE_PRESS) {
            return ui_keyboard_press(ev->x0, ev->y0, UI_SYSTEM_KEYBOARD_TOP, ctx->now_ms)
                   ? kb_paint(ctx, false) : APP_REDRAW_NONE;
        }
        bool fb_rel = (ev->type != UI_GESTURE_LONG_PRESS) && ui_keyboard_release();
        if (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R) {
            bool pg = ui_keyboard_page(ev->type == UI_GESTURE_SWIPE_L ? 1 : -1);
            return (pg || fb_rel) ? kb_paint(ctx, false) : APP_REDRAW_NONE;
        }
        if (ev->type != UI_GESTURE_TAP) return fb_rel ? kb_paint(ctx, false) : APP_REDRAW_NONE;
        if (ev->y0 < 160 && ev->x0 < 150) {
            ui_keyboard_end();
            s_view = (s_kb_purpose == ZT_KB_SERVER_URL) ? ZT_VIEW_SOURCES : ZT_VIEW_BROWSE;
            return APP_REDRAW_PAGE;
        }
        if (ev->y0 < 160 && ev->x0 > 500) return commit_kb();
        if (ui_text_input_tap(&s_kb_edit, kb_field_rect(), 29, false, NULL, ev->x0, ev->y0)) {
            return kb_paint(ctx, true);
        }
        ui_keyboard_result_t r = ui_keyboard_tap(ev->x0, ev->y0, UI_SYSTEM_KEYBOARD_TOP,
                                                 esp_timer_get_time() / 1000);
        if (r == UI_KEYBOARD_DONE) return commit_kb();
        return (r == UI_KEYBOARD_CHANGED) ? kb_paint(ctx, false) : APP_REDRAW_NONE;
    }

    if (s_view == ZT_VIEW_READER) {
        if (ev->type == UI_GESTURE_SWIPE_L) return turn_reader_page(1);
        if (ev->type == UI_GESTURE_SWIPE_R) return turn_reader_page(-1);
        if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;

        if (ev->y0 < 146 && ev->x0 < 110) { s_view = ZT_VIEW_DETAIL; return APP_REDRAW_PAGE; }
        if (ui_rect_hit((EpdRect){438, 86, 68, 42}, ev->x0, ev->y0)) {
            char excerpt[1536];
            extract_current_page_excerpt(excerpt, sizeof(excerpt));
            if (s_tts_handler) {
                s_tts_handler(s_chapter.title, excerpt[0] ? excerpt : s_chapter.content);
            } else {
                app_tts_player_set_source(s_chapter.title, excerpt[0] ? excerpt : s_chapter.content, true);
            }
            ctx->request_app = &app_tts_player;
            return APP_REDRAW_NONE;
        }
        if (ui_rect_hit((EpdRect){512, 86, 62, 42}, ev->x0, ev->y0)) {
            char excerpt[3072];
            extract_current_page_excerpt(excerpt, sizeof(excerpt));
            app_ai_open_with_context(excerpt[0] ? excerpt : s_chapter.content);
            ctx->request_app = &app_ai_assistant;
            return APP_REDRAW_NONE;
        }
        if (ui_rect_hit((EpdRect){580, 86, 72, 42}, ev->x0, ev->y0)) {
            save_current_chapter_to_sd();
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){36, 1004, 114, 46}, ev->x0, ev->y0)) {
            if (s_cur_chap_idx > 0 && open_novel_chapter(s_cur_chap_idx - 1)) return APP_REDRAW_PAGE;
            return APP_REDRAW_NONE;
        }
        if (ui_rect_hit((EpdRect){534, 1004, 114, 46}, ev->x0, ev->y0)) {
            if ((size_t)(s_cur_chap_idx + 1) < s_detail.chapter_count &&
                open_novel_chapter(s_cur_chap_idx + 1)) return APP_REDRAW_PAGE;
            return APP_REDRAW_NONE;
        }
        if (ev->x0 < UI_LOCK_WIDTH / 2) return turn_reader_page(-1);
        return turn_reader_page(1);
    }

    if (s_view == ZT_VIEW_SOURCES) {
        if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
        int nav_tab = ui_nav_hit(ev->x0, ev->y0);
        if (nav_tab >= 0 && nav_tab != 5) { ui_nav_request(ctx, nav_tab); return APP_REDRAW_NONE; }
        if (ev->y0 < 156 && ev->x0 < 130) { s_view = ZT_VIEW_BROWSE; return APP_REDRAW_PAGE; }
        if (ui_rect_hit((EpdRect){36, 174, UI_LOCK_WIDTH - 72, 110}, ev->x0, ev->y0)) {
            begin_kb(ZT_KB_SERVER_URL, zhub_active_base_url());
            return APP_REDRAW_PAGE;
        }
        size_t cnt = s_sources ? s_sources->count : 0;
        for (size_t i = 0; i < cnt && i < 6; ++i) {
            EpdRect card = { 36, 304 + (int)i * 116, UI_LOCK_WIDTH - 72, 100 };
            if (ui_rect_hit(card, ev->x0, ev->y0)) {
                snprintf(s_active_source, sizeof(s_active_source), "%s", s_sources->items[i].id);
                s_view = ZT_VIEW_BROWSE;
                load_books_list();
                return APP_REDRAW_PAGE;
            }
        }
        return APP_REDRAW_NONE;
    }

    if (s_view == ZT_VIEW_DETAIL) {
        int pages = (int)((s_detail.chapter_count + ZT_CHAPS_PER_PAGE - 1) / ZT_CHAPS_PER_PAGE);
        if (ev->type == UI_GESTURE_SWIPE_L && s_detail_page + 1 < pages) { ++s_detail_page; return APP_REDRAW_PAGE; }
        if (ev->type == UI_GESTURE_SWIPE_R && s_detail_page > 0) { --s_detail_page; return APP_REDRAW_PAGE; }
        if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
        int nav_tab = ui_nav_hit(ev->x0, ev->y0);
        if (nav_tab >= 0 && nav_tab != 5) { ui_nav_request(ctx, nav_tab); return APP_REDRAW_NONE; }
        if (ev->y0 < 152 && ev->x0 < 120) { s_view = ZT_VIEW_BROWSE; return APP_REDRAW_PAGE; }

        bool is_comic = (strcmp(s_detail.kind, "comic") == 0);
        if (ui_rect_hit((EpdRect){460, 170, 188, 72}, ev->x0, ev->y0) && s_detail.chapter_count > 0) {
            if (is_comic) {
                app_comic_open_online(s_detail.title, s_active_source, s_detail.chapters[0].url);
                ctx->request_app = &app_comic;
                return APP_REDRAW_NONE;
            }
            if (open_novel_chapter(0)) return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){460, 246, 188, 72}, ev->x0, ev->y0)) {
            if (!is_comic && open_novel_chapter(0)) {
                save_current_chapter_to_sd();
                s_view = ZT_VIEW_DETAIL;
                return APP_REDRAW_PAGE;
            }
            snprintf(s_status_msg, sizeof(s_status_msg), "Mở chương hoặc dùng Google Drive để tải tệp");
            return APP_REDRAW_PAGE;
        }

        int pact = ui_pager_hit_at(ev->x0, ev->y0, 1006);
        if (pact != UI_PAGER_NONE && pages > 0) {
            int np = ui_pager_target(pact, s_detail_page, pages);
            if (np != s_detail_page) { s_detail_page = np; return APP_REDRAW_PAGE; }
        }
        for (int r = 0; r < ZT_CHAPS_PER_PAGE; ++r) {
            size_t idx = (size_t)s_detail_page * ZT_CHAPS_PER_PAGE + (size_t)r;
            if (idx >= s_detail.chapter_count) break;
            EpdRect row = { 36, 354 + r * 90, UI_LOCK_WIDTH - 72, 78 };
            if (ui_rect_hit(row, ev->x0, ev->y0)) {
                if (is_comic) {
                    app_comic_open_online(s_detail.chapters[idx].title[0]
                                          ? s_detail.chapters[idx].title : s_detail.title,
                                          s_active_source, s_detail.chapters[idx].url);
                    ctx->request_app = &app_comic;
                    return APP_REDRAW_NONE;
                }
                if (open_novel_chapter((int)idx)) return APP_REDRAW_PAGE;
                return APP_REDRAW_PAGE;
            }
        }
        return APP_REDRAW_NONE;
    }

    /* ZT_VIEW_BROWSE */
    if (ev->type == UI_GESTURE_SWIPE_L) { ++s_browse_page; return APP_REDRAW_PAGE; }
    if (ev->type == UI_GESTURE_SWIPE_R && s_browse_page > 0) { --s_browse_page; return APP_REDRAW_PAGE; }
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;

    int nav_tab = ui_nav_hit(ev->x0, ev->y0);
    if (nav_tab >= 0 && nav_tab != 5) {
        ui_nav_request(ctx, nav_tab);
        return APP_REDRAW_NONE;
    }

    if (ui_rect_hit(src_btn_rect(), ev->x0, ev->y0)) {
        if (s_tab == ZT_TAB_GDRIVE) begin_kb(ZT_KB_SERVER_URL, zhub_active_base_url());
        else { s_view = ZT_VIEW_SOURCES; load_sources(); }
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(mode_badge_rect(), ev->x0, ev->y0)) {
        zhub_mode_t nxt = (zhub_get_mode() == ZHUB_MODE_LAN) ? ZHUB_MODE_CLOUD : ZHUB_MODE_LAN;
        zhub_set_mode(nxt);
        load_sources();
        if (s_tab == ZT_TAB_GDRIVE) load_gdrive_folder();
        else load_books_list();
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(reload_pill_rect(), ev->x0, ev->y0)) {
        if (s_tab == ZT_TAB_GDRIVE) load_gdrive_folder();
        else load_books_list();
        return APP_REDRAW_PAGE;
    }
    for (int i = 0; i < 3; ++i) {
        if (ui_rect_hit(tab_pill_rect(i), ev->x0, ev->y0)) {
            s_tab = (zt_tab_t)i;
            s_browse_page = 0;
            if (s_tab == ZT_TAB_GDRIVE) load_gdrive_folder();
            else load_books_list();
            return APP_REDRAW_PAGE;
        }
    }
    if (ui_rect_hit(search_box_rect(), ev->x0, ev->y0)) {
        if (s_tab == ZT_TAB_GDRIVE) begin_kb(ZT_KB_GDRIVE_ID, s_gdrive_folder);
        else begin_kb(ZT_KB_SEARCH, s_search_query);
        return APP_REDRAW_PAGE;
    }

    if (s_tab == ZT_TAB_GDRIVE && s_gdrive) {
        int pages = (int)((s_gdrive->count + ZT_GDRIVE_PER_PAGE - 1) / ZT_GDRIVE_PER_PAGE);
        int pact = ui_pager_hit_at(ev->x0, ev->y0, 1006);
        if (pact != UI_PAGER_NONE && pages > 0) {
            int np = ui_pager_target(pact, s_browse_page, pages);
            if (np != s_browse_page) { s_browse_page = np; return APP_REDRAW_PAGE; }
        }
        for (int r = 0; r < ZT_GDRIVE_PER_PAGE; ++r) {
            size_t idx = (size_t)s_browse_page * ZT_GDRIVE_PER_PAGE + (size_t)r;
            if (idx >= s_gdrive->count) break;
            if (ui_rect_hit(gdrive_row_rect(r), ev->x0, ev->y0)) {
                download_gdrive_file(&s_gdrive->items[idx]);
                return APP_REDRAW_PAGE;
            }
        }
    } else if (s_books) {
        int matched[ZHUB_MAX_BOOKS];
        int match_count = 0;
        const char *want = (s_tab == ZT_TAB_COMIC) ? "comic" : "novel";
        for (size_t i = 0; i < s_books->count; ++i) {
            if (strcmp(s_books->items[i].kind, want) == 0 ||
                (s_tab == ZT_TAB_NOVEL && strcmp(s_books->items[i].kind, "comic") != 0)) {
                matched[match_count++] = (int)i;
            }
        }
        int pages = (match_count + ZT_BOOKS_PER_PAGE - 1) / ZT_BOOKS_PER_PAGE;
        int pact = ui_pager_hit_at(ev->x0, ev->y0, 1006);
        if (pact != UI_PAGER_NONE && pages > 0) {
            int np = ui_pager_target(pact, s_browse_page, pages);
            if (np != s_browse_page) { s_browse_page = np; return APP_REDRAW_PAGE; }
        }
        for (int slot = 0; slot < ZT_BOOKS_PER_PAGE; ++slot) {
            int m = s_browse_page * ZT_BOOKS_PER_PAGE + slot;
            if (m >= match_count) break;
            if (ui_rect_hit(browse_card_rect(slot), ev->x0, ev->y0)) {
                open_book_detail(&s_books->items[matched[m]]);
                return APP_REDRAW_PAGE;
            }
        }
    }
    return APP_REDRAW_NONE;
}

static bool ztruyen_edge_back(app_ctx_t *ctx) {
    (void)ctx;
    return s_view != ZT_VIEW_KEYBOARD;
}

static bool ztruyen_back_swipe_area(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    (void)ctx;
    return s_view == ZT_VIEW_KEYBOARD && ev && ev->y0 >= UI_SYSTEM_KEYBOARD_TOP;
}

const app_desc_t app_ztruyen = {
    .title = "Z-Truyện",
    .detail = "Truyện chữ, truyện tranh & Google Drive (Z-Hub / LAN)",
    .enter_full = false,
    .binary_ui = false,
    .persistent_navigation = true,
    .owns_keys = true,
    .edge_back_enabled = ztruyen_edge_back,
    .back_swipe_area = ztruyen_back_swipe_area,
    .on_enter = ztruyen_on_enter,
    .on_exit = ztruyen_on_exit,
    .on_tick = ztruyen_on_tick,
    .render = ztruyen_render,
    .present = ztruyen_present,
    .on_gesture = ztruyen_on_gesture,
    .on_key = ztruyen_on_key,
    .on_key_long = ztruyen_on_key_long,
};
