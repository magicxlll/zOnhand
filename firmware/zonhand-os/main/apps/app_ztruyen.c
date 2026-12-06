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
#include <unistd.h>

#include "app_ai_assistant.h"
#include "app_comic.h"
#include "app_registry.h"
#include "app_tts_player.h"
#include "cJSON.h"
#include "display.h"
#include "e0470_epaper_waveform.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#endif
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

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM) && !defined(ZONHAND_HOST_TEST)
#include "esp_attr.h"
#endif
#ifndef EXT_RAM_BSS_ATTR
#define EXT_RAM_BSS_ATTR
#endif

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
#define ZT_SRCS_PER_PAGE    5
#define ZT_CHAPS_PER_PAGE   7
#define ZT_GDRIVE_PER_PAGE  6
#define ZT_READ_LINES_MAX   2048
#define ZT_READ_LINES_PG    17
#define ZT_READ_BODY_PX     UI_TYPE_CAPTION
#define ZT_READ_TEXT_W      (UI_LOCK_WIDTH - 80)
#define ZT_CACHE_ROOT       "/sdcard/.zonhand"
#define ZT_CACHE_DIR        "/sdcard/.zonhand/cache"
#define ZT_CACHE_FILE       "/sdcard/.zonhand/cache/ztruyen_browse.json"
#define ZT_CACHE_TMP        "/sdcard/.zonhand/cache/ztruyen_browse.json.tmp"
#define ZT_CACHE_MAX_BYTES  (128u * 1024u)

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
static zhub_book_detail_t EXT_RAM_BSS_ATTR s_detail = {0};
static zhub_chapter_text_t EXT_RAM_BSS_ATTR s_chapter = {0};

static int s_browse_page = 0;
static int s_src_page = 0;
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

static bool s_needs_paginate = false;
static bool s_app_active = false;

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
typedef enum {
    ZT_JOB_NONE = 0,
    ZT_JOB_INIT,
    ZT_JOB_SOURCES,
    ZT_JOB_BOOKS,
    ZT_JOB_GDRIVE_LIST,
    ZT_JOB_DETAIL,
    ZT_JOB_CHAPTER,
    ZT_JOB_GDRIVE_DL,
    ZT_JOB_EXPORT_BOOK,
} zt_job_type_t;

typedef struct {
    zt_job_type_t type;
    uint32_t gen;
    zt_tab_t tab;
    char source[48];
    char query[128];
    char url[256];
    char gdrive_folder[128];
    char book_title[128];
    char fallback_chap_url[256];
    int chap_idx;
    bool force_sources;
    bool save_after;
    bool is_comic;
    zhub_gdrive_file_t gdrive_file;
} zt_net_job_t;

static portMUX_TYPE s_net_mux = portMUX_INITIALIZER_UNLOCKED;
static SemaphoreHandle_t s_data_mutex = NULL;
static uint32_t s_net_gen = 0;
static bool s_net_busy = false;
static bool s_net_dirty = false;
static bool s_worker_running = false;
static bool s_cache_loaded = false;
static bool s_live_synced = false;
static zt_net_job_t *s_pending_job = NULL;
#endif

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
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
    if (!s_data_mutex) s_data_mutex = xSemaphoreCreateMutex();
#endif
}

static inline void zt_data_lock(void) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
    if (s_data_mutex) xSemaphoreTake(s_data_mutex, portMAX_DELAY);
#endif
}

static inline void zt_data_unlock(void) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
    if (s_data_mutex) xSemaphoreGive(s_data_mutex);
#endif
}

static bool zt_is_net_busy(void) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
    portENTER_CRITICAL(&s_net_mux);
    bool b = s_net_busy;
    portEXIT_CRITICAL(&s_net_mux);
    return b;
#else
    return false;
#endif
}

static int src_total_pages(void) {
    size_t cnt = s_sources ? s_sources->count : 0;
    return (cnt > 0) ? (int)((cnt + ZT_SRCS_PER_PAGE - 1) / ZT_SRCS_PER_PAGE) : 1;
}

static void clamp_src_page(void) {
    int pages = src_total_pages();
    if (s_src_page >= pages) s_src_page = pages - 1;
    if (s_src_page < 0) s_src_page = 0;
}

static bool zt_take_net_dirty(void) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
    portENTER_CRITICAL(&s_net_mux);
    bool d = s_net_dirty;
    s_net_dirty = false;
    portEXIT_CRITICAL(&s_net_mux);
    return d;
#else
    return false;
#endif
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

static void download_gdrive_file_with_status(const zhub_gdrive_file_t *gf, char *status_out, size_t status_cap) {
    if (!gf || !gf->download_url[0]) return;
    bool is_cbz = strcasecmp(gf->ext, "cbz") == 0;
    const char *dir = resolve_download_dir(is_cbz);
    char clean[160];
    sanitize_name(gf->name, clean, sizeof(clean));
    char *dest = (char *)zt_alloc(320);
    if (!dest) {
        snprintf(status_out, status_cap, "Thiếu bộ nhớ lưu tệp");
        return;
    }
    if (gf->ext[0] && !strstr(clean, ".")) {
        snprintf(dest, 320, "%s/%s.%s", dir, clean, gf->ext);
    } else {
        snprintf(dest, 320, "%s/%s", dir, clean);
    }
    char err[96] = {0};
    if (zhub_download_file(gf->download_url, dest, NULL, NULL, err, sizeof(err)) == ESP_OK) {
        snprintf(status_out, status_cap, "Đã tải về: %.100s", clean);
    } else {
        snprintf(status_out, status_cap, "%s", err[0] ? err : "Tải tệp thất bại");
    }
    free(dest);
}

static void save_chapter_to_sd(const char *book_title, const zhub_chapter_text_t *ch,
                               char *status_out, size_t status_cap) {
    if (!ch || !ch->content || !ch->content[0]) {
        snprintf(status_out, status_cap, "Chưa có nội dung để lưu");
        return;
    }
    const char *dir = resolve_download_dir(false);
    char bclean[96], cclean[64];
    sanitize_name((book_title && book_title[0]) ? book_title : "Truyen", bclean, sizeof(bclean));
    sanitize_name(ch->title[0] ? ch->title : "Chuong", cclean, sizeof(cclean));
    char *dest = (char *)zt_alloc(320);
    if (!dest) {
        snprintf(status_out, status_cap, "Thiếu bộ nhớ lưu chương");
        return;
    }
    snprintf(dest, 320, "%s/%s_%s.txt", dir, bclean, cclean);

    FILE *f = fopen(dest, "wb");
    free(dest);
    if (!f) {
        snprintf(status_out, status_cap, "Không ghi được thẻ SD");
        return;
    }
    fprintf(f, "%s\n%s\n\n%s\n", (book_title && book_title[0]) ? book_title : "", ch->title, ch->content);
    fclose(f);
    snprintf(status_out, status_cap, "Đã lưu offline: %s.txt", cclean);
}

static esp_err_t download_book_export_to_sd(const char *source, const char *book_url,
                                            const char *book_title, bool is_comic,
                                            char *status_out, size_t status_cap) {
    if (!book_url || !book_url[0]) {
        snprintf(status_out, status_cap, "Không có đường dẫn truyện để tải");
        return ESP_ERR_INVALID_ARG;
    }
    char *url_buf = (char *)zt_alloc(768);
    char *dest = (char *)zt_alloc(320);
    if (!url_buf || !dest) {
        free(url_buf);
        free(dest);
        snprintf(status_out, status_cap, "Thiếu bộ nhớ tải sách");
        return ESP_ERR_NO_MEM;
    }
    char bclean[96];
    sanitize_name((book_title && book_title[0]) ? book_title : "Truyen", bclean, sizeof(bclean));
    const char *fmt = is_comic ? "cbz" : "epub";
    esp_err_t err_code = zhub_build_export_url(fmt, source, book_url, 1, is_comic ? 3 : 30, url_buf, 768);
    if (err_code != ESP_OK) {
        free(url_buf);
        free(dest);
        snprintf(status_out, status_cap, "Không tạo được URL tải %s", is_comic ? "CBZ" : "EPUB");
        return err_code;
    }
    const char *dir = resolve_download_dir(is_comic);
    snprintf(dest, 320, "%s/%s.%s", dir, bclean, fmt);

    char err[96] = {0};
    err_code = zhub_download_file(url_buf, dest, NULL, NULL, err, sizeof(err));
    free(url_buf);
    free(dest);
    if (err_code == ESP_OK) {
        snprintf(status_out, status_cap, "Đã tải %s: %.80s.%s",
                 is_comic ? "CBZ" : "EPUB", bclean, fmt);
        return ESP_OK;
    }
    snprintf(status_out, status_cap, "%s",
             err[0] ? err : (is_comic ? "Không tải được CBZ" : "Không tải được EPUB"));
    return err_code;
}

static void fallback_save_chapter0_to_sd(const char *source, const char *chap_url,
                                         const char *book_title,
                                         char *status_out, size_t status_cap) {
    if (!chap_url || !chap_url[0]) return;
    zhub_chapter_text_t *tmp_ch = (zhub_chapter_text_t *)zt_calloc(1, sizeof(zhub_chapter_text_t));
    if (!tmp_ch) return;
    char err[96] = {0};
    if (zhub_fetch_chapter_text(source, chap_url, tmp_ch, err, sizeof(err)) == ESP_OK) {
        save_chapter_to_sd(book_title, tmp_ch, status_out, status_cap);
    }
    zhub_chapter_text_free(tmp_ch);
    free(tmp_ch);
}

/* ---- Network Operations ---- */
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)

static void zt_cache_copy_str(const cJSON *obj, const char *key, char *dst, size_t cap) {
    if (!dst || !cap) return;
    dst[0] = '\0';
    if (!obj) return;
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (cJSON_IsString(it) && it->valuestring) {
        snprintf(dst, cap, "%s", it->valuestring);
    }
}

static void zt_cache_load(void) {
    read_pico_sd_info_t sd = {0};
    if (read_pico_sd_get_info(&sd) != ESP_OK || !sd.mounted) return;
    FILE *f = fopen(ZT_CACHE_FILE, "rb");
    if (!f) return;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return; }
    long sz = ftell(f);
    if (sz <= 0 || (size_t)sz > ZT_CACHE_MAX_BYTES || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return;
    }
    char *raw = (char *)zt_alloc((size_t)sz + 1u);
    if (!raw) { fclose(f); return; }
    size_t nr = fread(raw, 1, (size_t)sz, f);
    fclose(f);
    raw[nr] = '\0';

    cJSON *root = cJSON_ParseWithLength(raw, nr);
    free(raw);
    if (!root) return;

    zt_data_lock();
    const cJSON *asrc = cJSON_GetObjectItemCaseSensitive(root, "activeSource");
    if (cJSON_IsString(asrc) && asrc->valuestring && asrc->valuestring[0]) {
        snprintf(s_active_source, sizeof(s_active_source), "%s", asrc->valuestring);
    }
    const cJSON *gf = cJSON_GetObjectItemCaseSensitive(root, "gdriveFolder");
    if (cJSON_IsString(gf) && gf->valuestring && gf->valuestring[0]) {
        snprintf(s_gdrive_folder, sizeof(s_gdrive_folder), "%s", gf->valuestring);
    }

    if (s_sources) {
        const cJSON *arr = cJSON_GetObjectItemCaseSensitive(root, "sources");
        if (cJSON_IsArray(arr)) {
            s_sources->count = 0;
            const cJSON *el = NULL;
            cJSON_ArrayForEach(el, arr) {
                if (s_sources->count >= ZHUB_MAX_SOURCES) break;
                if (!cJSON_IsObject(el)) continue;
                zhub_source_t *s = &s_sources->items[s_sources->count];
                memset(s, 0, sizeof(*s));
                zt_cache_copy_str(el, "id", s->id, sizeof(s->id));
                zt_cache_copy_str(el, "name", s->name, sizeof(s->name));
                zt_cache_copy_str(el, "type", s->type, sizeof(s->type));
                zt_cache_copy_str(el, "kind", s->kind, sizeof(s->kind));
                zt_cache_copy_str(el, "desc", s->description, sizeof(s->description));
                s->enabled = true;
                if (s->id[0]) ++s_sources->count;
            }
            clamp_src_page();
        }
    }

    if (s_books) {
        const cJSON *arr = cJSON_GetObjectItemCaseSensitive(root, "books");
        if (cJSON_IsArray(arr)) {
            s_books->count = 0;
            const cJSON *el = NULL;
            cJSON_ArrayForEach(el, arr) {
                if (s_books->count >= ZHUB_MAX_BOOKS) break;
                if (!cJSON_IsObject(el)) continue;
                zhub_book_item_t *b = &s_books->items[s_books->count];
                memset(b, 0, sizeof(*b));
                zt_cache_copy_str(el, "id", b->id, sizeof(b->id));
                zt_cache_copy_str(el, "title", b->title, sizeof(b->title));
                zt_cache_copy_str(el, "author", b->author, sizeof(b->author));
                zt_cache_copy_str(el, "kind", b->kind, sizeof(b->kind));
                zt_cache_copy_str(el, "url", b->url, sizeof(b->url));
                zt_cache_copy_str(el, "latest", b->latest_chapter, sizeof(b->latest_chapter));
                if (!b->kind[0]) snprintf(b->kind, sizeof(b->kind), "novel");
                if (b->title[0]) ++s_books->count;
            }
            s_books->total = (int)s_books->count;
        }
    }

    if (s_gdrive) {
        const cJSON *arr = cJSON_GetObjectItemCaseSensitive(root, "gdrive");
        if (cJSON_IsArray(arr)) {
            s_gdrive->count = 0;
            const cJSON *el = NULL;
            cJSON_ArrayForEach(el, arr) {
                if (s_gdrive->count >= ZHUB_MAX_GDRIVE_FILES) break;
                if (!cJSON_IsObject(el)) continue;
                zhub_gdrive_file_t *g = &s_gdrive->items[s_gdrive->count];
                memset(g, 0, sizeof(*g));
                zt_cache_copy_str(el, "id", g->id, sizeof(g->id));
                zt_cache_copy_str(el, "name", g->name, sizeof(g->name));
                zt_cache_copy_str(el, "ext", g->ext, sizeof(g->ext));
                zt_cache_copy_str(el, "size", g->size_hint, sizeof(g->size_hint));
                zt_cache_copy_str(el, "url", g->download_url, sizeof(g->download_url));
                if (g->id[0] && g->name[0]) ++s_gdrive->count;
            }
        }
    }
    zt_data_unlock();
    cJSON_Delete(root);
}

static void zt_cache_save(const char *active_src, const char *gdrive_folder,
                          const zhub_source_list_t *sources,
                          const zhub_book_list_t *books,
                          const zhub_gdrive_list_t *gdrive) {
    read_pico_sd_info_t sd = {0};
    if (read_pico_sd_get_info(&sd) != ESP_OK || !sd.mounted) return;
    (void)mkdir(ZT_CACHE_ROOT, 0775);
    (void)mkdir(ZT_CACHE_DIR, 0775);

    cJSON *root = cJSON_CreateObject();
    if (!root) return;
    if (active_src && active_src[0]) cJSON_AddStringToObject(root, "activeSource", active_src);
    if (gdrive_folder && gdrive_folder[0]) cJSON_AddStringToObject(root, "gdriveFolder", gdrive_folder);

    if (sources && sources->count > 0) {
        cJSON *arr = cJSON_AddArrayToObject(root, "sources");
        if (arr) {
            for (size_t i = 0; i < sources->count; ++i) {
                const zhub_source_t *s = &sources->items[i];
                cJSON *o = cJSON_CreateObject();
                if (!o) break;
                cJSON_AddStringToObject(o, "id", s->id);
                cJSON_AddStringToObject(o, "name", s->name);
                cJSON_AddStringToObject(o, "type", s->type);
                cJSON_AddStringToObject(o, "kind", s->kind);
                cJSON_AddStringToObject(o, "desc", s->description);
                cJSON_AddItemToArray(arr, o);
            }
        }
    }
    if (books && books->count > 0) {
        cJSON *arr = cJSON_AddArrayToObject(root, "books");
        if (arr) {
            for (size_t i = 0; i < books->count; ++i) {
                const zhub_book_item_t *b = &books->items[i];
                cJSON *o = cJSON_CreateObject();
                if (!o) break;
                cJSON_AddStringToObject(o, "id", b->id);
                cJSON_AddStringToObject(o, "title", b->title);
                cJSON_AddStringToObject(o, "author", b->author);
                cJSON_AddStringToObject(o, "kind", b->kind);
                cJSON_AddStringToObject(o, "url", b->url);
                cJSON_AddStringToObject(o, "latest", b->latest_chapter);
                cJSON_AddItemToArray(arr, o);
            }
        }
    }
    if (gdrive && gdrive->count > 0) {
        cJSON *arr = cJSON_AddArrayToObject(root, "gdrive");
        if (arr) {
            for (size_t i = 0; i < gdrive->count; ++i) {
                const zhub_gdrive_file_t *g = &gdrive->items[i];
                cJSON *o = cJSON_CreateObject();
                if (!o) break;
                cJSON_AddStringToObject(o, "id", g->id);
                cJSON_AddStringToObject(o, "name", g->name);
                cJSON_AddStringToObject(o, "ext", g->ext);
                cJSON_AddStringToObject(o, "size", g->size_hint);
                cJSON_AddStringToObject(o, "url", g->download_url);
                cJSON_AddItemToArray(arr, o);
            }
        }
    }

    char *json = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!json) return;

    FILE *f = fopen(ZT_CACHE_TMP, "wb");
    if (f) {
        size_t len = strlen(json);
        bool ok = (fwrite(json, 1, len, f) == len);
        fclose(f);
        if (ok) {
            unlink(ZT_CACHE_FILE);
            if (rename(ZT_CACHE_TMP, ZT_CACHE_FILE) != 0) unlink(ZT_CACHE_TMP);
        } else {
            unlink(ZT_CACHE_TMP);
        }
    }
    free(json);
}

static bool zt_is_stale(uint32_t gen) {
    portENTER_CRITICAL(&s_net_mux);
    bool stale = (gen != s_net_gen);
    portEXIT_CRITICAL(&s_net_mux);
    return stale;
}

static bool zt_is_network_abort_err(esp_err_t err) {
    return err == ESP_ERR_NOT_FOUND || err == ESP_ERR_TIMEOUT || err == ESP_ERR_INVALID_STATE;
}

static void ztruyen_net_task(void *arg) {
    (void)arg;
    for (;;) {
        zt_net_job_t *job = NULL;
        portENTER_CRITICAL(&s_net_mux);
        job = s_pending_job;
        s_pending_job = NULL;
        if (!job) {
            s_worker_running = false;
            s_net_busy = false;
        }
        portEXIT_CRITICAL(&s_net_mux);

        if (!job) break;

        char err[96] = {0};
        char status_buf[128] = {0};
        char eff_source[48];
        snprintf(eff_source, sizeof(eff_source), "%s", job->source[0] ? job->source : "demo_ztruyen");

        if (job->type == ZT_JOB_INIT || job->type == ZT_JOB_SOURCES ||
            job->type == ZT_JOB_BOOKS || job->type == ZT_JOB_GDRIVE_LIST) {

            zhub_source_list_t *tmp_src = NULL;
            zhub_book_list_t *tmp_books = NULL;
            zhub_gdrive_list_t *tmp_gd = NULL;
            esp_err_t src_err = ESP_OK;
            esp_err_t list_err = ESP_OK;
            bool did_src = false;
            bool did_books = false;
            bool did_gd = false;

            if ((job->type == ZT_JOB_INIT && job->force_sources) || job->type == ZT_JOB_SOURCES) {
                tmp_src = (zhub_source_list_t *)zt_calloc(1, sizeof(zhub_source_list_t));
                if (tmp_src) {
                    did_src = true;
                    src_err = zhub_fetch_sources(tmp_src, err, sizeof(err));
                    if (src_err == ESP_OK && tmp_src->count > 0) {
                        bool found = false;
                        for (size_t i = 0; i < tmp_src->count; ++i) {
                            if (strcmp(tmp_src->items[i].id, eff_source) == 0) { found = true; break; }
                        }
                        if (!found) snprintf(eff_source, sizeof(eff_source), "%s", tmp_src->items[0].id);
                    }
                } else {
                    src_err = ESP_ERR_NO_MEM;
                    snprintf(err, sizeof(err), "Thiếu bộ nhớ PSRAM");
                }
            }

            bool skip_list = (did_src && src_err != ESP_OK && zt_is_network_abort_err(src_err));
            if (!zt_is_stale(job->gen) && !skip_list) {
                if (job->type == ZT_JOB_GDRIVE_LIST ||
                    (job->type == ZT_JOB_INIT && job->tab == ZT_TAB_GDRIVE)) {
                    if (job->gdrive_folder[0]) {
                        tmp_gd = (zhub_gdrive_list_t *)zt_calloc(1, sizeof(zhub_gdrive_list_t));
                        if (tmp_gd) {
                            did_gd = true;
                            list_err = zhub_gdrive_list_folder(job->gdrive_folder, tmp_gd, err, sizeof(err));
                        } else {
                            list_err = ESP_ERR_NO_MEM;
                        }
                    }
                } else if (job->type == ZT_JOB_BOOKS ||
                           (job->type == ZT_JOB_INIT && job->tab != ZT_TAB_GDRIVE)) {
                    tmp_books = (zhub_book_list_t *)zt_calloc(1, sizeof(zhub_book_list_t));
                    if (tmp_books) {
                        did_books = true;
                        list_err = zhub_fetch_books(eff_source, "hot", job->query, 1, tmp_books, err, sizeof(err));
                    } else {
                        list_err = ESP_ERR_NO_MEM;
                    }
                }
            }

            if (!zt_is_stale(job->gen)) {
                zhub_source_list_t *snap_src = NULL;
                zhub_book_list_t *snap_books = NULL;
                zhub_gdrive_list_t *snap_gd = NULL;
                char snap_src_id[48] = {0};
                char snap_gd_id[128] = {0};
                bool need_cache = false;

                zt_data_lock();
                if (!zt_is_stale(job->gen)) {
                    if (did_src && src_err == ESP_OK && tmp_src && tmp_src->count > 0 && s_sources) {
                        *s_sources = *tmp_src;
                        snprintf(s_active_source, sizeof(s_active_source), "%s", eff_source);
                        clamp_src_page();
                        need_cache = true;
                    }
                    if (did_books && list_err == ESP_OK && tmp_books && s_books) {
                        *s_books = *tmp_books;
                        s_browse_page = 0;
                        s_live_synced = true;
                        snprintf(s_status_msg, sizeof(s_status_msg), "Tải %u truyện từ %s",
                                 (unsigned)s_books->count, eff_source);
                        need_cache = true;
                    } else if (did_gd && list_err == ESP_OK && tmp_gd && s_gdrive) {
                        *s_gdrive = *tmp_gd;
                        s_browse_page = 0;
                        s_live_synced = true;
                        snprintf(s_status_msg, sizeof(s_status_msg), "Tìm thấy %u tệp trong Drive",
                                 (unsigned)s_gdrive->count);
                        need_cache = true;
                    } else if (did_src && src_err == ESP_OK && !did_books && !did_gd) {
                        if (job->type == ZT_JOB_INIT && job->tab == ZT_TAB_GDRIVE && !job->gdrive_folder[0]) {
                            snprintf(s_status_msg, sizeof(s_status_msg),
                                     "Nhấn [Folder ID] để nhập mã thư mục Google Drive");
                        } else {
                            s_status_msg[0] = '\0';
                        }
                        s_live_synced = true;
                    } else {
                        snprintf(s_status_msg, sizeof(s_status_msg), "%s",
                                 err[0] ? err : "Không tải được dữ liệu");
                    }

                    if (need_cache) {
                        snprintf(snap_src_id, sizeof(snap_src_id), "%s", s_active_source);
                        snprintf(snap_gd_id, sizeof(snap_gd_id), "%s", s_gdrive_folder);
                        if (s_sources && s_sources->count > 0) {
                            snap_src = (zhub_source_list_t *)zt_alloc(sizeof(zhub_source_list_t));
                            if (snap_src) *snap_src = *s_sources;
                        }
                        if (s_books && s_books->count > 0 && !job->query[0]) {
                            snap_books = (zhub_book_list_t *)zt_alloc(sizeof(zhub_book_list_t));
                            if (snap_books) *snap_books = *s_books;
                        }
                        if (s_gdrive && s_gdrive->count > 0) {
                            snap_gd = (zhub_gdrive_list_t *)zt_alloc(sizeof(zhub_gdrive_list_t));
                            if (snap_gd) *snap_gd = *s_gdrive;
                        }
                    }
                }
                zt_data_unlock();

                if (need_cache) {
                    zt_cache_save(snap_src_id, snap_gd_id, snap_src, snap_books, snap_gd);
                }
                free(snap_src);
                free(snap_books);
                free(snap_gd);
            }
            free(tmp_src);
            free(tmp_books);
            free(tmp_gd);

        } else if (job->type == ZT_JOB_DETAIL) {
            zhub_book_detail_t *tmp_det = (zhub_book_detail_t *)zt_calloc(1, sizeof(zhub_book_detail_t));
            esp_err_t derr = ESP_ERR_NO_MEM;
            if (tmp_det) {
                derr = zhub_fetch_book_detail(eff_source, job->url, tmp_det, err, sizeof(err));
            }
            if (!zt_is_stale(job->gen)) {
                zt_data_lock();
                if (!zt_is_stale(job->gen)) {
                    if (derr == ESP_OK && tmp_det) {
                        zhub_book_detail_free(&s_detail);
                        s_detail = *tmp_det;
                        tmp_det->chapters = NULL;
                        tmp_det->chapter_count = 0;
                        s_detail_page = 0;
                        if (s_app_active) s_view = ZT_VIEW_DETAIL;
                        s_status_msg[0] = '\0';
                    } else {
                        snprintf(s_status_msg, sizeof(s_status_msg), "%s",
                                 err[0] ? err : "Không tải được chi tiết truyện");
                    }
                }
                zt_data_unlock();
            }
            if (tmp_det) {
                zhub_book_detail_free(tmp_det);
                free(tmp_det);
            }

        } else if (job->type == ZT_JOB_CHAPTER) {
            zhub_chapter_text_t *tmp_ch = (zhub_chapter_text_t *)zt_calloc(1, sizeof(zhub_chapter_text_t));
            esp_err_t cerr = ESP_ERR_NO_MEM;
            if (tmp_ch) {
                cerr = zhub_fetch_chapter_text(eff_source, job->url, tmp_ch, err, sizeof(err));
                if (cerr == ESP_OK && job->save_after && !zt_is_stale(job->gen)) {
                    save_chapter_to_sd(job->query, tmp_ch, status_buf, sizeof(status_buf));
                }
            }
            if (!zt_is_stale(job->gen)) {
                zt_data_lock();
                if (!zt_is_stale(job->gen)) {
                    if (cerr == ESP_OK && tmp_ch) {
                        if (job->save_after) {
                            snprintf(s_status_msg, sizeof(s_status_msg), "%s", status_buf);
                        } else {
                            zhub_chapter_text_free(&s_chapter);
                            s_chapter = *tmp_ch;
                            tmp_ch->content = NULL;
                            tmp_ch->content_len = 0;
                            s_cur_chap_idx = job->chap_idx;
                            s_needs_paginate = true;
                            if (s_app_active) s_view = ZT_VIEW_READER;
                            s_status_msg[0] = '\0';
                        }
                    } else {
                        snprintf(s_status_msg, sizeof(s_status_msg), "%s",
                                 err[0] ? err : "Không tải được nội dung chương");
                    }
                }
                zt_data_unlock();
            }
            if (tmp_ch) {
                zhub_chapter_text_free(tmp_ch);
                free(tmp_ch);
            }

        } else if (job->type == ZT_JOB_GDRIVE_DL) {
            download_gdrive_file_with_status(&job->gdrive_file, status_buf, sizeof(status_buf));
            if (!zt_is_stale(job->gen)) {
                zt_data_lock();
                if (!zt_is_stale(job->gen)) {
                    snprintf(s_status_msg, sizeof(s_status_msg), "%s", status_buf);
                }
                zt_data_unlock();
            }

        } else if (job->type == ZT_JOB_EXPORT_BOOK) {
            esp_err_t eerr = download_book_export_to_sd(eff_source, job->url, job->book_title,
                                                        job->is_comic, status_buf, sizeof(status_buf));
            if (eerr != ESP_OK && !job->is_comic && job->fallback_chap_url[0] && !zt_is_stale(job->gen)) {
                fallback_save_chapter0_to_sd(eff_source, job->fallback_chap_url, job->book_title,
                                             status_buf, sizeof(status_buf));
            }
            if (!zt_is_stale(job->gen)) {
                zt_data_lock();
                if (!zt_is_stale(job->gen)) {
                    snprintf(s_status_msg, sizeof(s_status_msg), "%s", status_buf);
                }
                zt_data_unlock();
            }
        }

        free(job);

        portENTER_CRITICAL(&s_net_mux);
        s_net_dirty = true;
        if (!s_pending_job) {
            s_net_busy = false;
        }
        portEXIT_CRITICAL(&s_net_mux);
    }
    vTaskDelete(NULL);
}

static bool zt_dispatch_job(zt_net_job_t *job) {
    if (!job) return false;
    ensure_buffers();
    zt_net_job_t *dropped = NULL;
    bool need_spawn = false;

    portENTER_CRITICAL(&s_net_mux);
    job->gen = ++s_net_gen;
    dropped = s_pending_job;
    s_pending_job = job;
    s_net_busy = true;
    if (!s_worker_running) {
        s_worker_running = true;
        need_spawn = true;
    }
    portEXIT_CRITICAL(&s_net_mux);

    free(dropped);

    if (need_spawn) {
        if (xTaskCreate(ztruyen_net_task, "ztruyen_net", 8192, NULL, 2, NULL) != pdPASS) {
            zt_net_job_t *orphan = NULL;
            portENTER_CRITICAL(&s_net_mux);
            s_worker_running = false;
            s_net_busy = false;
            orphan = s_pending_job;
            s_pending_job = NULL;
            portEXIT_CRITICAL(&s_net_mux);
            free(orphan);
            snprintf(s_status_msg, sizeof(s_status_msg), "Không thể tạo luồng tải mạng");
            return false;
        }
    }
    return true;
}

static void zt_dispatch_browse(zt_job_type_t type, bool force_sources, const char *loading_msg) {
    zt_net_job_t *job = (zt_net_job_t *)zt_calloc(1, sizeof(zt_net_job_t));
    if (!job) return;
    job->type = type;
    job->tab = s_tab;
    job->force_sources = force_sources;
    snprintf(job->source, sizeof(job->source), "%s", s_active_source);
    snprintf(job->query, sizeof(job->query), "%s", s_search_query);
    snprintf(job->gdrive_folder, sizeof(job->gdrive_folder), "%s", s_gdrive_folder);
    if (loading_msg && loading_msg[0]) {
        snprintf(s_status_msg, sizeof(s_status_msg), "%s", loading_msg);
    }
    (void)zt_dispatch_job(job);
}

static void zt_dispatch_detail(const zhub_book_item_t *book) {
    if (!book || !book->url[0]) return;
    zt_net_job_t *job = (zt_net_job_t *)zt_calloc(1, sizeof(zt_net_job_t));
    if (!job) return;
    job->type = ZT_JOB_DETAIL;
    snprintf(job->source, sizeof(job->source), "%s", s_active_source);
    snprintf(job->url, sizeof(job->url), "%s", book->url);
    snprintf(s_status_msg, sizeof(s_status_msg), "Đang tải chi tiết truyện...");
    (void)zt_dispatch_job(job);
}

static void zt_dispatch_chapter(int chap_idx, bool save_after, const char *loading_msg) {
    if (!s_detail.chapters || chap_idx < 0 || (size_t)chap_idx >= s_detail.chapter_count) return;
    zt_net_job_t *job = (zt_net_job_t *)zt_calloc(1, sizeof(zt_net_job_t));
    if (!job) return;
    job->type = ZT_JOB_CHAPTER;
    job->chap_idx = chap_idx;
    job->save_after = save_after;
    snprintf(job->source, sizeof(job->source), "%s", s_active_source);
    snprintf(job->url, sizeof(job->url), "%s", s_detail.chapters[chap_idx].url);
    snprintf(job->query, sizeof(job->query), "%s", s_detail.title);
    snprintf(s_status_msg, sizeof(s_status_msg), "%s",
             (loading_msg && loading_msg[0]) ? loading_msg : "Đang tải nội dung chương...");
    (void)zt_dispatch_job(job);
}

static void zt_dispatch_gdrive_dl(const zhub_gdrive_file_t *gf) {
    if (!gf || !gf->download_url[0]) return;
    zt_net_job_t *job = (zt_net_job_t *)zt_calloc(1, sizeof(zt_net_job_t));
    if (!job) return;
    job->type = ZT_JOB_GDRIVE_DL;
    job->gdrive_file = *gf;
    snprintf(s_status_msg, sizeof(s_status_msg), "Đang tải tệp về thẻ SD...");
    (void)zt_dispatch_job(job);
}

static void zt_dispatch_export_book(bool is_comic) {
    zt_net_job_t *job = (zt_net_job_t *)zt_calloc(1, sizeof(zt_net_job_t));
    if (!job) return;

    bool has_url = false;
    zt_data_lock();
    if (s_detail.url[0]) {
        has_url = true;
        job->type = ZT_JOB_EXPORT_BOOK;
        job->is_comic = is_comic;
        snprintf(job->source, sizeof(job->source), "%s", s_active_source);
        snprintf(job->url, sizeof(job->url), "%s", s_detail.url);
        snprintf(job->book_title, sizeof(job->book_title), "%s", s_detail.title);
        if (!is_comic && s_detail.chapters && s_detail.chapter_count > 0 && s_detail.chapters[0].url[0]) {
            snprintf(job->fallback_chap_url, sizeof(job->fallback_chap_url), "%s", s_detail.chapters[0].url);
        }
        snprintf(s_status_msg, sizeof(s_status_msg),
                 is_comic ? "Đang tải CBZ về thẻ SD..." : "Đang tải EPUB về thẻ SD...");
    } else {
        snprintf(s_status_msg, sizeof(s_status_msg), "Không có đường dẫn truyện để tải");
    }
    zt_data_unlock();

    if (!has_url) {
        free(job);
        return;
    }
    (void)zt_dispatch_job(job);
}

#else /* ZONHAND_SIM synchronous fast localhost path */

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
        clamp_src_page();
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

static void download_gdrive_file(const zhub_gdrive_file_t *gf) {
    download_gdrive_file_with_status(gf, s_status_msg, sizeof(s_status_msg));
}

#endif /* ESP_PLATFORM && !ZONHAND_SIM */

static void save_current_chapter_to_sd(void) {
    save_chapter_to_sd(s_detail.title, &s_chapter, s_status_msg, sizeof(s_status_msg));
}

/* ---- Geometry Helpers (zOnhand Editorial Press Broadsheet) ---- */
static EpdRect src_btn_rect(void)     { return (EpdRect){ 454, 84, 52, 52 }; }
static EpdRect mode_badge_rect(void)  { return (EpdRect){ 522, 84, 52, 52 }; }
static EpdRect reload_pill_rect(void) { return (EpdRect){ 590, 84, 52, 52 }; }
static EpdRect search_box_rect(void)  { return (EpdRect){ 36, 168, UI_LOCK_WIDTH - 72, 52 }; }
static EpdRect tab_bar_rect(void)     { return (EpdRect){ 36, 234, UI_LOCK_WIDTH - 72, 52 }; }
static EpdRect tab_pill_rect(int i) {
    int w = (UI_LOCK_WIDTH - 72) / 3;
    return (EpdRect){ 36 + i * w, 234, w, 52 };
}

static EpdRect browse_card_rect(int row) {
    return (EpdRect){ 36, 304 + row * 212, UI_LOCK_WIDTH - 72, 198 };
}

static EpdRect gdrive_row_rect(int r) {
    return (EpdRect){ 36, 304 + r * 102, UI_LOCK_WIDTH - 72, 90 };
}

static EpdRect kb_field_rect(void) {
    return (EpdRect){ 36, 260, UI_LOCK_WIDTH - 72, 82 };
}

/* ---- Rendering ---- */
static void render_fitted_fixed_vc(uint8_t *fb, int x, int cy, int px, int max_w,
                                   const char *text, enum EpdFontFlags align, uint8_t gray) {
    if (!fb || !text || !text[0] || max_w <= 16) return;
    char buf[160];
    snprintf(buf, sizeof(buf), "%s", text);
    int cur_px = px;
    while (cur_px > 20 && ui_text_fixed_width_px(cur_px, buf) > max_w) {
        --cur_px;
    }
    if (ui_text_fixed_width_px(cur_px, buf) > max_w) {
        size_t n = strlen(buf);
        while (n > 3 && ui_text_fixed_width_px(cur_px, buf) > max_w - 18) {
            --n;
            while (n > 0 && ((unsigned char)buf[n] & 0xC0u) == 0x80u) --n;
            buf[n] = '\0';
        }
        if (strlen(buf) + 4 <= sizeof(buf)) strcat(buf, "...");
    }
    ui_text_fixed_ink_vc(fb, x, cy, cur_px, buf, align, gray);
}

static void render_status_pill(uint8_t *fb, EpdRect bar, const char *msg) {
    if (!fb || !msg || !msg[0]) return;
    ui_press_draw_folio_card(fb, bar, UI_PRESS_WASH, UI_PRESS_RULE_LIGHT);
    render_fitted_fixed_vc(fb, bar.x + bar.width / 2, bar.y + bar.height / 2,
                           UI_TYPE_MICRO, bar.width - 28, msg,
                           EPD_DRAW_ALIGN_CENTER, UI_PRESS_CHARCOAL);
}

static void render_browse(uint8_t *fb) {
    ui_nav_status(fb);
    bool busy = zt_is_net_busy();

    /* Bespoke Editorial Press Masthead + 3 Square Icon Stamps */
    bool is_lan = (zhub_get_mode() == ZHUB_MODE_LAN);
    char mode_lbl[96];
    snprintf(mode_lbl, sizeof(mode_lbl), "KHÁM PHÁ · %s · %s",
             s_active_source, is_lan ? "LAN (C)" : "Z-Hub");
    render_fitted_fixed_vc(fb, 36, 80, UI_TYPE_MICRO, 406, mode_lbl,
                           EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    ui_text_fixed_vc(fb, 36, 118, UI_TYPE_TITLE, "Khám Phá", EPD_DRAW_ALIGN_LEFT, false);

    ui_press_draw_icon_stamp(fb, src_btn_rect(), UI_ICON_TB_LIST_TREE, false);
    ui_press_draw_icon_stamp(fb, mode_badge_rect(), UI_ICON_TB_WIFI, is_lan);
    ui_press_draw_icon_stamp(fb, reload_pill_rect(), UI_ICON_TB_REFRESH, false);
    ui_press_draw_double_rule(fb, 36, 152, 612);

    /* Architectural Search Bar */
    const char *box_txt = (s_tab == ZT_TAB_GDRIVE)
        ? (s_gdrive_folder[0] ? s_gdrive_folder : "Nhập Folder ID Google Drive...")
        : (s_search_query[0] ? s_search_query : "Tìm tên truyện, tác giả và nguồn...");
    bool is_ph = (s_tab == ZT_TAB_GDRIVE) ? !s_gdrive_folder[0] : !s_search_query[0];
    ui_press_draw_search_field(fb, search_box_rect(), box_txt, is_ph);

    /* Full-width 3-Segment Press Tab Switcher */
    static const char *const tab_names[3] = { "Truyện Chữ", "Truyện Tranh", "Google Drive" };
    ui_press_draw_tab_strip(fb, tab_bar_rect(), tab_names, 3, (int)s_tab);

    if (s_tab == ZT_TAB_GDRIVE) {
        size_t total = s_gdrive ? s_gdrive->count : 0;
        if (total == 0) {
            ui_press_draw_folio_card(fb, (EpdRect){ 36, 320, UI_LOCK_WIDTH - 72, 196 },
                                     UI_PRESS_WASH, UI_PRESS_BORDER);
            ui_press_draw_diamond_mark(fb, UI_LOCK_WIDTH / 2, 364, 7, UI_PRESS_CHARCOAL);
            const char *title_txt = busy ? "Đang tải danh sách Drive..." : "Chưa tải danh sách Google Drive";
            const char *sub_txt = busy ? "Đang kết nối Z-Hub / LAN ở nền..."
                                       : (s_status_msg[0] ? s_status_msg : "Chạm thanh tìm kiếm để nhập Folder ID");
            render_fitted_fixed_vc(fb, 342, 418, UI_TYPE_CAPTION, UI_LOCK_WIDTH - 104,
                                   title_txt, EPD_DRAW_ALIGN_CENTER, UI_PRESS_INK);
            render_fitted_fixed_vc(fb, 342, 466, UI_TYPE_MICRO, UI_LOCK_WIDTH - 104,
                                   sub_txt, EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
        } else {
            for (int r = 0; r < ZT_GDRIVE_PER_PAGE; ++r) {
                size_t idx = (size_t)s_browse_page * ZT_GDRIVE_PER_PAGE + (size_t)r;
                if (idx >= total) break;
                const zhub_gdrive_file_t *gf = &s_gdrive->items[idx];
                EpdRect row = gdrive_row_rect(r);
                ui_press_draw_folio_card(fb, row, UI_PRESS_PAPER, UI_PRESS_BORDER);
                char badge[16];
                snprintf(badge, sizeof(badge), "%s", gf->ext[0] ? gf->ext : "FILE");
                for (size_t k = 0; badge[k]; ++k) badge[k] = (char)toupper((unsigned char)badge[k]);
                ui_press_draw_btn(fb, (EpdRect){ row.x + 14, row.y + 22, 94, 46 },
                                  badge, UI_PRESS_ICON_NONE, false);
                ui_text_box(fb, (EpdRect){ row.x + 120, row.y + 10, row.width - 252, 42 },
                            22, gf->name, EPD_DRAW_ALIGN_LEFT, false);
                if (gf->size_hint[0]) {
                    ui_text_fixed_ink_vc(fb, row.x + 120, row.y + 66, UI_TYPE_MICRO, gf->size_hint,
                                         EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
                }
                ui_press_draw_btn(fb, (EpdRect){ row.x + row.width - 122, row.y + 22, 108, 46 },
                                  "Tải SD", UI_PRESS_ICON_NONE, true);
            }
            if (busy || s_status_msg[0]) {
                render_status_pill(fb, (EpdRect){ 36, 944, UI_LOCK_WIDTH - 72, 44 },
                                   s_status_msg[0] ? s_status_msg : "Đang tải danh sách Drive...");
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
            ui_press_draw_folio_card(fb, (EpdRect){ 36, 320, UI_LOCK_WIDTH - 72, 196 },
                                     UI_PRESS_WASH, UI_PRESS_BORDER);
            ui_press_draw_diamond_mark(fb, UI_LOCK_WIDTH / 2, 364, 7, UI_PRESS_CHARCOAL);
            const char *title_txt = busy ? "Đang tải danh sách truyện..." : "Chưa có truyện nào ở mục này";
            const char *sub_txt = busy ? "Đang kết nối Z-Hub / LAN ở nền..."
                                       : (s_status_msg[0] ? s_status_msg : "Nhấn Làm mới (trên phải) để tải từ Z-Hub");
            render_fitted_fixed_vc(fb, 342, 418, UI_TYPE_CAPTION, UI_LOCK_WIDTH - 104,
                                   title_txt, EPD_DRAW_ALIGN_CENTER, UI_PRESS_INK);
            render_fitted_fixed_vc(fb, 342, 466, UI_TYPE_MICRO, UI_LOCK_WIDTH - 104,
                                   sub_txt, EPD_DRAW_ALIGN_CENTER, UI_PRESS_MUTED);
        } else {
            for (int slot = 0; slot < ZT_BOOKS_PER_PAGE; ++slot) {
                int m = s_browse_page * ZT_BOOKS_PER_PAGE + slot;
                if (m >= match_count) break;
                const zhub_book_item_t *bk = &s_books->items[matched_indices[m]];
                EpdRect card = browse_card_rect(slot);
                ui_press_draw_folio_card(fb, card, UI_PRESS_PAPER, UI_PRESS_BORDER);

                /* Left Original Editorial Book Cover (zero dot badges) */
                EpdRect cov = { card.x + 16, card.y + 16, 108, 166 };
                ui_press_draw_book_cover(fb, cov, bk->title, bk->author, ui_press_hash_str(bk->title));

                /* Right Editorial Metadata */
                int rx = card.x + 142;
                int rw = card.width - 160;
                ui_text_fixed_ink_vc(fb, rx, card.y + 22, UI_TYPE_MICRO,
                                     s_tab == ZT_TAB_COMIC ? "TRUYỆN TRANH · 16-GRAY" : "TRUYỆN CHỮ · Z-HUB",
                                     EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
                ui_text_box(fb, (EpdRect){ rx, card.y + 40, rw, 50 }, 26, bk->title, EPD_DRAW_ALIGN_LEFT, false);
                ui_text_box(fb, (EpdRect){ rx, card.y + 92, rw, 32 }, 20,
                            bk->author[0] ? bk->author : s_active_source, EPD_DRAW_ALIGN_LEFT, false);
                ui_zen_draw_hairline(fb, rx, card.y + 128, rw);

                ui_press_draw_btn(fb, (EpdRect){ rx, card.y + 138, 124, 46 },
                                  "Đọc", UI_ICON_BOOK_OPEN, true);
                if (bk->latest_chapter[0]) {
                    ui_text_box(fb, (EpdRect){ rx + 134, card.y + 142, rw - 188, 38 }, 20,
                                bk->latest_chapter, EPD_DRAW_ALIGN_LEFT, false);
                }
                ui_press_draw_arrow_right(fb, card.x + card.width - 54, card.y + 163, 34, UI_PRESS_CHARCOAL);
            }
            if (busy || s_status_msg[0]) {
                render_status_pill(fb, (EpdRect){ 36, 944, UI_LOCK_WIDTH - 72, 44 },
                                   s_status_msg[0] ? s_status_msg : "Đang cập nhật danh sách truyện...");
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

    bool busy = zt_is_net_busy();
    size_t cnt = s_sources ? s_sources->count : 0;
    int pages = (cnt > 0) ? (int)((cnt + ZT_SRCS_PER_PAGE - 1) / ZT_SRCS_PER_PAGE) : 1;
    if (s_src_page >= pages) s_src_page = pages - 1;
    if (s_src_page < 0) s_src_page = 0;

    if (cnt == 0 && busy) {
        ui_press_draw_folio_card(fb, (EpdRect){ 36, 304, UI_LOCK_WIDTH - 72, 160 },
                                 UI_PRESS_WASH, UI_PRESS_BORDER);
        render_fitted_fixed_vc(fb, 342, 384, UI_TYPE_CAPTION, UI_LOCK_WIDTH - 104,
                               "Đang tải danh sách nguồn...", EPD_DRAW_ALIGN_CENTER, UI_PRESS_INK);
    } else {
        for (int r = 0; r < ZT_SRCS_PER_PAGE; ++r) {
            size_t idx = (size_t)s_src_page * ZT_SRCS_PER_PAGE + (size_t)r;
            if (idx >= cnt) break;
            const zhub_source_t *s = &s_sources->items[idx];
            bool sel = strcmp(s->id, s_active_source) == 0;
            EpdRect card = { 36, 304 + r * 116, UI_LOCK_WIDTH - 72, 100 };
            ui_zen_draw_card(fb, card, UI_ZEN_RADIUS_CARD, sel);
            ui_zen_draw_pebble_badge(fb, (EpdRect){ card.x + 14, card.y + 12, 140, 36 },
                                     s->kind[0] ? s->kind : s->type, sel);
            ui_text_box(fb, (EpdRect){ card.x + 164, card.y + 10, card.width - 180, 40 },
                        24, s->name, EPD_DRAW_ALIGN_LEFT, false);
            ui_text_box(fb, (EpdRect){ card.x + 14, card.y + 52, card.width - 28, 40 },
                        18, s->description, EPD_DRAW_ALIGN_LEFT, false);
        }
        if (busy || s_status_msg[0]) {
            render_status_pill(fb, (EpdRect){ 36, 924, UI_LOCK_WIDTH - 72, 44 },
                               s_status_msg[0] ? s_status_msg : "Đang tải danh sách nguồn...");
        }
        if (cnt > 0) {
            char pg[32];
            snprintf(pg, sizeof(pg), "Trang %d/%d", s_src_page + 1, pages);
            ui_pager_draw_at(fb, pg, s_src_page, pages, false, UI_PAGER_NONE, 1006);
        }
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
    ui_zen_draw_pebble_badge(fb, (EpdRect){ left_70.x, left_70.y + 4, 240, 36 },
                             is_comic ? "[TRUYỆN TRANH]" : "[TRUYỆN CHỮ]", false);
    ui_text_box(fb, (EpdRect){ left_70.x, left_70.y + 44, left_70.width, 36 },
                21, s_detail.author, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){ left_70.x, left_70.y + 84, left_70.width, 58 },
                18, s_detail.description, EPD_DRAW_ALIGN_LEFT, false);

    ui_zen_draw_pebble_badge(fb, (EpdRect){ right_30.x + 6, right_30.y + 18, right_30.width - 12, 48 },
                             is_comic ? "Đọc Tranh" : "Đọc Ch.1", true);
    ui_zen_draw_pebble_badge(fb, (EpdRect){ right_30.x + 6, right_30.y + 82, right_30.width - 12, 48 },
                             is_comic ? "Tải CBZ" : "Tải EPUB", false);

    for (int r = 0; r < ZT_CHAPS_PER_PAGE; ++r) {
        size_t idx = (size_t)s_detail_page * ZT_CHAPS_PER_PAGE + (size_t)r;
        if (idx >= s_detail.chapter_count) break;
        EpdRect row = { 36, 354 + r * 90, UI_LOCK_WIDTH - 72, 78 };
        ui_zen_draw_card(fb, row, UI_ZEN_RADIUS_CARD, false);
        ui_text_box(fb, (EpdRect){ row.x + 18, row.y + 14, row.width - 174, 50 },
                    23, s_detail.chapters[idx].title, EPD_DRAW_ALIGN_LEFT, false);
        ui_zen_draw_pebble_badge(fb, (EpdRect){ row.x + row.width - 148, row.y + 17, 134, 44 },
                                 is_comic ? "Xem Tranh" : "Đọc Chương", true);
    }

    int pages = (int)((s_detail.chapter_count + ZT_CHAPS_PER_PAGE - 1) / ZT_CHAPS_PER_PAGE);
    if (pages < 1) pages = 1;
    char pg[32];
    snprintf(pg, sizeof(pg), "Trang %d/%d", s_detail_page + 1, pages);
    ui_pager_draw_at(fb, pg, s_detail_page, pages, false, UI_PAGER_NONE, 1006);

    if (s_status_msg[0]) {
        render_fitted_fixed_vc(fb, 342, 1072, UI_TYPE_MICRO, UI_LOCK_WIDTH - 72,
                               s_status_msg, EPD_DRAW_ALIGN_CENTER, UI_PRESS_CHARCOAL);
    }
    ui_nav_draw(fb, -1);
}

static void render_reader(uint8_t *fb) {
    if (s_needs_paginate) {
        s_needs_paginate = false;
        paginate_chapter(s_chapter.content);
    }
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_text_box(fb, (EpdRect){ 106, 82, 292, 50 }, 24,
                s_chapter.title[0] ? s_chapter.title : "Đọc Chương",
                EPD_DRAW_ALIGN_LEFT, false);

    /* Top action pills: Nghe, AI, Save SD */
    ui_zen_draw_pebble_badge(fb, (EpdRect){ 406, 84, 90, 46 }, "Nghe", false);
    ui_zen_draw_pebble_badge(fb, (EpdRect){ 504, 84, 60, 46 }, "AI", true);
    ui_zen_draw_pebble_badge(fb, (EpdRect){ 572, 84, 76, 46 }, "Lưu", false);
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
            ui_text_fixed(fb, 40, 162 + i * 47, ZT_READ_BODY_PX,
                          line_buf, EPD_DRAW_ALIGN_LEFT, false);
        }
    }

    if (s_read_contrast != 0) {
        ui_zen_apply_contrast_rect(fb, (EpdRect){ 36, 156, UI_LOCK_WIDTH - 72, 820 }, s_read_contrast);
    }

    /* Reader footer controls */
    ui_zen_draw_pebble_badge(fb, (EpdRect){ 36, 1004, 156, 46 }, "< Ch.Trước", false);
    char pg[40];
    snprintf(pg, sizeof(pg), "Trang %d/%d", s_read_page + 1, pages);
    ui_text_fixed_vc(fb, 342, 1027, UI_TYPE_MICRO, pg, EPD_DRAW_ALIGN_CENTER, false);
    ui_zen_draw_pebble_badge(fb, (EpdRect){ 492, 1004, 156, 46 }, "Ch.Sau >", true);

    if (s_status_msg[0]) {
        render_fitted_fixed_vc(fb, 342, 1072, UI_TYPE_MICRO, UI_LOCK_WIDTH - 72,
                               s_status_msg, EPD_DRAW_ALIGN_CENTER, UI_PRESS_CHARCOAL);
    }
    ui_nav_draw(fb, -1);
}

static void render_keyboard(uint8_t *fb) {
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    const char *title = (s_kb_purpose == ZT_KB_GDRIVE_ID) ? "Nhập Google Drive ID"
                      : (s_kb_purpose == ZT_KB_SERVER_URL) ? "Cấu Hình URL Máy Chủ"
                                                           : "Tìm Truyện Online";
    ui_text_box(fb, (EpdRect){ 106, 82, 412, 50 }, 28, title, EPD_DRAW_ALIGN_CENTER, false);
    ui_zen_draw_pebble_badge(fb, (EpdRect){ 524, 84, 124, 46 }, "Xác nhận", true);
    ui_zen_draw_hairline(fb, 36, 162, UI_LOCK_WIDTH - 72);

    const char *hint = (s_kb_purpose == ZT_KB_GDRIVE_ID) ? "Dán Folder ID công khai:"
                     : (s_kb_purpose == ZT_KB_SERVER_URL) ? "URL Z-Hub hoặc LAN (http://ip:8080):"
                                                          : "Từ khóa tên truyện / tác giả:";
    ui_text_box(fb, (EpdRect){ 36, 200, UI_LOCK_WIDTH - 72, 48 }, 24, hint, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_input_draw(fb, &s_kb_edit, kb_field_rect(), 29, false, NULL);
    ui_keyboard_draw(fb, UI_SYSTEM_KEYBOARD_TOP);
    ui_nav_draw(fb, -1);
}

static void ztruyen_render(app_ctx_t *ctx, uint8_t *fb) {
    (void)ctx;
    ui_clear_page(fb);
    zt_data_lock();
    switch (s_view) {
        case ZT_VIEW_SOURCES:  render_sources(fb); break;
        case ZT_VIEW_DETAIL:   render_detail(fb); break;
        case ZT_VIEW_READER:   render_reader(fb); break;
        case ZT_VIEW_KEYBOARD: render_keyboard(fb); break;
        default:               render_browse(fb); break;
    }
    zt_data_unlock();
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
        zt_data_lock();
        snprintf(s_gdrive_folder, sizeof(s_gdrive_folder), "%.127s", s_kb_buf);
        s_view = ZT_VIEW_BROWSE;
        s_tab = ZT_TAB_GDRIVE;
        s_browse_page = 0;
        zt_data_unlock();
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
        if (s_gdrive_folder[0]) zt_dispatch_browse(ZT_JOB_GDRIVE_LIST, false, "Đang tải danh sách Drive...");
        else snprintf(s_status_msg, sizeof(s_status_msg), "Nhấn [Folder ID] để nhập mã thư mục Google Drive");
#else
        load_gdrive_folder();
#endif
    } else if (s_kb_purpose == ZT_KB_SERVER_URL) {
        if (zhub_get_mode() == ZHUB_MODE_LAN) zhub_set_lan_url(s_kb_buf);
        else zhub_set_base_url(s_kb_buf);
        s_view = ZT_VIEW_SOURCES;
        clamp_src_page();
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
        zt_dispatch_browse(ZT_JOB_SOURCES, true, "Đang kết nối máy chủ...");
#else
        load_sources();
#endif
    } else {
        zt_data_lock();
        snprintf(s_search_query, sizeof(s_search_query), "%.127s", s_kb_buf);
        s_view = ZT_VIEW_BROWSE;
        s_browse_page = 0;
        zt_data_unlock();
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
        zt_dispatch_browse(ZT_JOB_BOOKS, false, "Đang tìm kiếm truyện...");
#else
        load_books_list();
#endif
    }
    return APP_REDRAW_PAGE;
}

/* ---- Lifecycle & Input ---- */
static void ztruyen_on_enter(app_ctx_t *ctx) {
    (void)ctx;
    ensure_buffers();
    ui_keyboard_end();
    s_app_active = true;
    (void)zt_take_net_dirty();

    if (s_requested_tab >= 0 && s_requested_tab <= 2) {
        s_tab = (zt_tab_t)s_requested_tab;
        s_requested_tab = -1;
        s_browse_page = 0;
        s_view = ZT_VIEW_BROWSE;
    }
    if (s_view == ZT_VIEW_KEYBOARD) s_view = ZT_VIEW_BROWSE;

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
    if (!s_cache_loaded) {
        s_cache_loaded = true;
        zt_cache_load();
    }
    bool need_sources = (!s_sources || s_sources->count == 0 || !s_live_synced);
    bool need_list = (s_tab == ZT_TAB_GDRIVE)
        ? (s_gdrive_folder[0] && (!s_gdrive || s_gdrive->count == 0 || !s_live_synced))
        : (!s_books || s_books->count == 0 || !s_live_synced);
    if (need_sources || need_list) {
        bool has_cached = (s_tab == ZT_TAB_GDRIVE)
            ? (s_gdrive && s_gdrive->count > 0)
            : (s_books && s_books->count > 0);
        const char *msg = has_cached ? "Đang cập nhật từ Z-Hub..." : "Đang tải danh sách truyện...";
        zt_dispatch_browse(ZT_JOB_INIT, need_sources, msg);
    } else if (s_tab == ZT_TAB_GDRIVE && !s_gdrive_folder[0]) {
        snprintf(s_status_msg, sizeof(s_status_msg), "Nhấn [Folder ID] để nhập mã thư mục Google Drive");
    }
#else
    if (s_sources && s_sources->count == 0) {
        load_sources();
        if (s_tab == ZT_TAB_GDRIVE) load_gdrive_folder();
        else if (s_books && s_books->count == 0) load_books_list();
    } else if (s_tab == ZT_TAB_GDRIVE && s_gdrive && s_gdrive->count == 0 && s_gdrive_folder[0]) {
        load_gdrive_folder();
    }
#endif
}

static void ztruyen_on_exit(app_ctx_t *ctx) {
    (void)ctx;
    s_app_active = false;
    ui_keyboard_end();
    if (s_view == ZT_VIEW_KEYBOARD) s_view = ZT_VIEW_BROWSE;
}

static app_redraw_t ztruyen_on_tick(app_ctx_t *ctx) {
    if (s_view != ZT_VIEW_KEYBOARD) {
        if (zt_take_net_dirty()) {
            if (s_needs_paginate) {
                zt_data_lock();
                s_needs_paginate = false;
                paginate_chapter(s_chapter.content);
                zt_data_unlock();
            }
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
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
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
        zt_dispatch_chapter(s_cur_chap_idx + 1, false, "Đang tải chương tiếp...");
        return APP_REDRAW_PAGE;
#else
        if (open_novel_chapter(s_cur_chap_idx + 1)) return APP_REDRAW_PAGE;
#endif
    } else if (delta < 0 && s_cur_chap_idx > 0) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
        zt_dispatch_chapter(s_cur_chap_idx - 1, false, "Đang tải chương trước...");
        return APP_REDRAW_PAGE;
#else
        if (open_novel_chapter(s_cur_chap_idx - 1)) return APP_REDRAW_PAGE;
#endif
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t ztruyen_on_key(app_ctx_t *ctx, int key) {
    if (s_view == ZT_VIEW_KEYBOARD) {
        ui_keyboard_end();
        s_view = (s_kb_purpose == ZT_KB_SERVER_URL) ? ZT_VIEW_SOURCES : ZT_VIEW_BROWSE;
        if (s_view == ZT_VIEW_SOURCES) clamp_src_page();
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
        zt_data_lock();
        int pages = src_total_pages();
        if (key == UI_KEY_1 && s_src_page > 0) {
            --s_src_page;
            zt_data_unlock();
            return APP_REDRAW_PAGE;
        }
        if (key == UI_KEY_3 && s_src_page + 1 < pages) {
            ++s_src_page;
            zt_data_unlock();
            return APP_REDRAW_PAGE;
        }
        zt_data_unlock();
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
            if (s_view == ZT_VIEW_SOURCES) clamp_src_page();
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
        if (ui_rect_hit((EpdRect){406, 84, 90, 46}, ev->x0, ev->y0)) {
            char *excerpt = (char *)zt_calloc(1, 1536);
            zt_data_lock();
            if (excerpt) extract_current_page_excerpt(excerpt, 1536);
            const char *src_txt = (excerpt && excerpt[0]) ? excerpt : s_chapter.content;
            if (s_tts_handler) {
                s_tts_handler(s_chapter.title, src_txt);
            } else {
                app_tts_player_set_source(s_chapter.title, src_txt, true);
            }
            zt_data_unlock();
            free(excerpt);
            ctx->request_app = &app_tts_player;
            return APP_REDRAW_NONE;
        }
        if (ui_rect_hit((EpdRect){504, 84, 60, 46}, ev->x0, ev->y0)) {
            char *excerpt = (char *)zt_calloc(1, 3072);
            zt_data_lock();
            if (excerpt) extract_current_page_excerpt(excerpt, 3072);
            app_ai_open_with_context((excerpt && excerpt[0]) ? excerpt : s_chapter.content);
            zt_data_unlock();
            free(excerpt);
            ctx->request_app = &app_ai_assistant;
            return APP_REDRAW_NONE;
        }
        if (ui_rect_hit((EpdRect){572, 84, 76, 46}, ev->x0, ev->y0)) {
            zt_data_lock();
            save_current_chapter_to_sd();
            zt_data_unlock();
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit((EpdRect){36, 1004, 156, 46}, ev->x0, ev->y0)) {
            if (s_cur_chap_idx > 0) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
                zt_dispatch_chapter(s_cur_chap_idx - 1, false, "Đang tải chương trước...");
                return APP_REDRAW_PAGE;
#else
                if (open_novel_chapter(s_cur_chap_idx - 1)) return APP_REDRAW_PAGE;
#endif
            }
            return APP_REDRAW_NONE;
        }
        if (ui_rect_hit((EpdRect){492, 1004, 156, 46}, ev->x0, ev->y0)) {
            if ((size_t)(s_cur_chap_idx + 1) < s_detail.chapter_count) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
                zt_dispatch_chapter(s_cur_chap_idx + 1, false, "Đang tải chương tiếp...");
                return APP_REDRAW_PAGE;
#else
                if (open_novel_chapter(s_cur_chap_idx + 1)) return APP_REDRAW_PAGE;
#endif
            }
            return APP_REDRAW_NONE;
        }
        if (ev->x0 < UI_LOCK_WIDTH / 2) return turn_reader_page(-1);
        return turn_reader_page(1);
    }

    if (s_view == ZT_VIEW_SOURCES) {
        if (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R) {
            zt_data_lock();
            int pages = src_total_pages();
            int np = s_src_page + (ev->type == UI_GESTURE_SWIPE_L ? 1 : -1);
            bool changed = (np >= 0 && np < pages && np != s_src_page);
            if (changed) s_src_page = np;
            zt_data_unlock();
            return changed ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
        }
        if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
        int nav_tab = ui_nav_hit(ev->x0, ev->y0);
        if (nav_tab >= 0 && nav_tab != 5) { ui_nav_request(ctx, nav_tab); return APP_REDRAW_NONE; }
        if (ev->y0 < 156 && ev->x0 < 130) { s_view = ZT_VIEW_BROWSE; return APP_REDRAW_PAGE; }
        if (ui_rect_hit((EpdRect){36, 174, UI_LOCK_WIDTH - 72, 110}, ev->x0, ev->y0)) {
            begin_kb(ZT_KB_SERVER_URL, zhub_active_base_url());
            return APP_REDRAW_PAGE;
        }
        zt_data_lock();
        size_t cnt = s_sources ? s_sources->count : 0;
        int pages = (cnt > 0) ? (int)((cnt + ZT_SRCS_PER_PAGE - 1) / ZT_SRCS_PER_PAGE) : 1;
        int pact = ui_pager_hit_at(ev->x0, ev->y0, 1006);
        if (pact != UI_PAGER_NONE && cnt > 0) {
            int np = ui_pager_target(pact, s_src_page, pages);
            if (np != s_src_page) {
                s_src_page = np;
                zt_data_unlock();
                return APP_REDRAW_PAGE;
            }
        }
        int hit_src = -1;
        for (int r = 0; r < ZT_SRCS_PER_PAGE; ++r) {
            size_t idx = (size_t)s_src_page * ZT_SRCS_PER_PAGE + (size_t)r;
            if (idx >= cnt) break;
            EpdRect card = { 36, 304 + r * 116, UI_LOCK_WIDTH - 72, 100 };
            if (ui_rect_hit(card, ev->x0, ev->y0)) {
                snprintf(s_active_source, sizeof(s_active_source), "%s", s_sources->items[idx].id);
                s_view = ZT_VIEW_BROWSE;
                s_browse_page = 0;
                if (s_books) s_books->count = 0;
                hit_src = (int)idx;
                break;
            }
        }
        zt_data_unlock();
        if (hit_src >= 0) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
            zt_dispatch_browse(ZT_JOB_BOOKS, false, "Đang tải danh sách truyện...");
#else
            load_books_list();
#endif
            return APP_REDRAW_PAGE;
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
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
            zt_dispatch_chapter(0, false, "Đang tải nội dung chương...");
            return APP_REDRAW_PAGE;
#else
            if (open_novel_chapter(0)) return APP_REDRAW_PAGE;
#endif
        }
        if (ui_rect_hit((EpdRect){460, 246, 188, 72}, ev->x0, ev->y0)) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
            zt_dispatch_export_book(is_comic);
            return APP_REDRAW_PAGE;
#else
            if (download_book_export_to_sd(s_active_source, s_detail.url, s_detail.title, is_comic,
                                           s_status_msg, sizeof(s_status_msg)) != ESP_OK &&
                !is_comic && s_detail.chapter_count > 0 && s_detail.chapters && s_detail.chapters[0].url[0]) {
                fallback_save_chapter0_to_sd(s_active_source, s_detail.chapters[0].url, s_detail.title,
                                             s_status_msg, sizeof(s_status_msg));
            }
            return APP_REDRAW_PAGE;
#endif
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
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
                zt_dispatch_chapter((int)idx, false, "Đang tải nội dung chương...");
                return APP_REDRAW_PAGE;
#else
                if (open_novel_chapter((int)idx)) return APP_REDRAW_PAGE;
                return APP_REDRAW_PAGE;
#endif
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
        else {
            s_view = ZT_VIEW_SOURCES;
            clamp_src_page();
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
            zt_dispatch_browse(ZT_JOB_SOURCES, true, "Đang tải danh sách nguồn...");
#else
            load_sources();
#endif
        }
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(mode_badge_rect(), ev->x0, ev->y0)) {
        zhub_mode_t nxt = (zhub_get_mode() == ZHUB_MODE_LAN) ? ZHUB_MODE_CLOUD : ZHUB_MODE_LAN;
        zhub_set_mode(nxt);
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
        zt_dispatch_browse(ZT_JOB_INIT, true, "Đang chuyển chế độ & tải lại...");
#else
        load_sources();
        if (s_tab == ZT_TAB_GDRIVE) load_gdrive_folder();
        else load_books_list();
#endif
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(reload_pill_rect(), ev->x0, ev->y0)) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
        if (s_tab == ZT_TAB_GDRIVE) {
            if (s_gdrive_folder[0]) zt_dispatch_browse(ZT_JOB_GDRIVE_LIST, false, "Đang tải danh sách Drive...");
            else snprintf(s_status_msg, sizeof(s_status_msg), "Nhấn [Folder ID] để nhập mã thư mục Google Drive");
        } else {
            zt_dispatch_browse(ZT_JOB_INIT, (!s_sources || s_sources->count == 0), "Đang tải danh sách truyện...");
        }
#else
        if (s_tab == ZT_TAB_GDRIVE) load_gdrive_folder();
        else load_books_list();
#endif
        return APP_REDRAW_PAGE;
    }
    for (int i = 0; i < 3; ++i) {
        if (ui_rect_hit(tab_pill_rect(i), ev->x0, ev->y0)) {
            s_tab = (zt_tab_t)i;
            s_browse_page = 0;
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
            if (s_tab == ZT_TAB_GDRIVE) {
                if (s_gdrive_folder[0] && (!s_gdrive || s_gdrive->count == 0)) {
                    zt_dispatch_browse(ZT_JOB_GDRIVE_LIST, false, "Đang tải danh sách Drive...");
                } else if (!s_gdrive_folder[0]) {
                    snprintf(s_status_msg, sizeof(s_status_msg), "Nhấn [Folder ID] để nhập mã thư mục Google Drive");
                }
            } else if (!s_books || s_books->count == 0) {
                zt_dispatch_browse(ZT_JOB_BOOKS, false, "Đang tải danh sách truyện...");
            }
#else
            if (s_tab == ZT_TAB_GDRIVE) load_gdrive_folder();
            else load_books_list();
#endif
            return APP_REDRAW_PAGE;
        }
    }
    if (ui_rect_hit(search_box_rect(), ev->x0, ev->y0)) {
        if (s_tab == ZT_TAB_GDRIVE) begin_kb(ZT_KB_GDRIVE_ID, s_gdrive_folder);
        else begin_kb(ZT_KB_SEARCH, s_search_query);
        return APP_REDRAW_PAGE;
    }

    if (s_tab == ZT_TAB_GDRIVE && s_gdrive) {
        zt_data_lock();
        size_t gcnt = s_gdrive->count;
        int pages = (int)((gcnt + ZT_GDRIVE_PER_PAGE - 1) / ZT_GDRIVE_PER_PAGE);
        int pact = ui_pager_hit_at(ev->x0, ev->y0, 1006);
        if (pact != UI_PAGER_NONE && pages > 0) {
            int np = ui_pager_target(pact, s_browse_page, pages);
            if (np != s_browse_page) { s_browse_page = np; zt_data_unlock(); return APP_REDRAW_PAGE; }
        }
        int hit_gd = -1;
        for (int r = 0; r < ZT_GDRIVE_PER_PAGE; ++r) {
            size_t idx = (size_t)s_browse_page * ZT_GDRIVE_PER_PAGE + (size_t)r;
            if (idx >= gcnt) break;
            if (ui_rect_hit(gdrive_row_rect(r), ev->x0, ev->y0)) {
                hit_gd = (int)idx;
                break;
            }
        }
        if (hit_gd >= 0) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
            zt_dispatch_gdrive_dl(&s_gdrive->items[hit_gd]);
            zt_data_unlock();
#else
            zt_data_unlock();
            download_gdrive_file(&s_gdrive->items[hit_gd]);
#endif
            return APP_REDRAW_PAGE;
        }
        zt_data_unlock();
    } else if (s_books) {
        zt_data_lock();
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
            if (np != s_browse_page) { s_browse_page = np; zt_data_unlock(); return APP_REDRAW_PAGE; }
        }
        int hit_bk = -1;
        for (int slot = 0; slot < ZT_BOOKS_PER_PAGE; ++slot) {
            int m = s_browse_page * ZT_BOOKS_PER_PAGE + slot;
            if (m >= match_count) break;
            if (ui_rect_hit(browse_card_rect(slot), ev->x0, ev->y0)) {
                hit_bk = matched[m];
                break;
            }
        }
        if (hit_bk >= 0) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
            zt_dispatch_detail(&s_books->items[hit_bk]);
            zt_data_unlock();
#else
            zt_data_unlock();
            open_book_detail(&s_books->items[hit_bk]);
#endif
            return APP_REDRAW_PAGE;
        }
        zt_data_unlock();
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
