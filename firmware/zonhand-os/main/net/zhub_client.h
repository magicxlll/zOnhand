/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 *
 * Dual-transport HTTP/HTTPS client for Z-Hub E-Ink Gateway (Mode A)
 * and Z-Truyen LAN Shelf Server / Plan C Bridge (Mode C).
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ZHUB_URL_MAX 256
#define ZHUB_MAX_SOURCES 16
#define ZHUB_MAX_BOOKS 24
#define ZHUB_MAX_GDRIVE_FILES 64
#define ZHUB_MAX_CHAPTERS 1024
#define ZHUB_MAX_STRIPS 512

typedef enum {
    ZHUB_MODE_CLOUD = 0, ///< Mode A: Standalone Z-Hub gateway (e.g. https://hub.zit.io.vn or http://127.0.0.1:8787)
    ZHUB_MODE_LAN   = 1, ///< Plan C: Z-Truyen LAN shelf_server / bridge (http://<ip>:8080)
} zhub_mode_t;

typedef struct {
    char id[48];
    char name[96];
    char type[24];
    char kind[24];       ///< "novel", "comic", or "novel+comic"
    char description[160];
    bool enabled;
} zhub_source_t;

typedef struct {
    size_t count;
    zhub_source_t items[ZHUB_MAX_SOURCES];
} zhub_source_list_t;

typedef struct {
    char id[64];
    char title[128];
    char author[64];
    char kind[16];       ///< "novel" or "comic"
    char url[256];
    char cover[256];
    char latest_chapter[96];
    char summary[192];
} zhub_book_item_t;

typedef struct {
    int page;
    int total;
    size_t count;
    zhub_book_item_t items[ZHUB_MAX_BOOKS];
} zhub_book_list_t;

typedef struct {
    int index;
    char id[64];
    char title[128];
    char url[256];
} zhub_chapter_ref_t;

typedef struct {
    char id[64];
    char title[128];
    char author[64];
    char kind[16];
    char url[256];
    char cover[256];
    char description[384];
    size_t chapter_count;
    zhub_chapter_ref_t *chapters; ///< Heap/PSRAM allocated; free with zhub_book_detail_free()
} zhub_book_detail_t;

typedef struct {
    char id[64];
    char title[128];
    char url[256];
    char prev_url[256];
    char next_url[256];
    size_t char_count;
    size_t content_len;
    char *content;       ///< NUL-terminated UTF-8 in PSRAM/heap; free with zhub_chapter_text_free()
} zhub_chapter_text_t;

typedef struct {
    int index;
    int width;
    int height;
    char url[320];       ///< Resolved absolute URL ready for zhub_fetch_bytes()
} zhub_comic_strip_t;

typedef struct {
    char title[128];
    char url[256];
    int width;
    int bpp;
    size_t strip_count;
    zhub_comic_strip_t *strips; ///< Heap/PSRAM allocated; free with zhub_comic_chapter_free()
} zhub_comic_chapter_t;

typedef struct {
    char id[128];
    char name[160];
    char ext[16];
    char size_hint[32];
    char download_url[320];
} zhub_gdrive_file_t;

typedef struct {
    char folder_id[128];
    size_t count;
    zhub_gdrive_file_t items[ZHUB_MAX_GDRIVE_FILES];
} zhub_gdrive_list_t;

typedef void (*zhub_progress_cb_t)(size_t received_bytes, size_t total_bytes, void *user_ctx);

/* ---- Configuration (persisted in NVS namespace "zhub") ---- */
zhub_mode_t zhub_get_mode(void);
esp_err_t zhub_set_mode(zhub_mode_t mode);

const char *zhub_get_base_url(void);
esp_err_t zhub_set_base_url(const char *url);

const char *zhub_get_lan_url(void);
esp_err_t zhub_set_lan_url(const char *url);

const char *zhub_active_base_url(void);

/* ---- API Calls ---- */
esp_err_t zhub_fetch_sources(zhub_source_list_t *out, char *err_msg, size_t err_cap);

esp_err_t zhub_fetch_books(const char *source, const char *tab, const char *query,
                           int page, zhub_book_list_t *out, char *err_msg, size_t err_cap);

esp_err_t zhub_fetch_book_detail(const char *source, const char *url,
                                 zhub_book_detail_t *out, char *err_msg, size_t err_cap);
void zhub_book_detail_free(zhub_book_detail_t *detail);

esp_err_t zhub_fetch_chapter_text(const char *source, const char *url,
                                  zhub_chapter_text_t *out, char *err_msg, size_t err_cap);
void zhub_chapter_text_free(zhub_chapter_text_t *chapter);

esp_err_t zhub_fetch_comic_chapter(const char *source, const char *url,
                                   int width, int bpp,
                                   zhub_comic_chapter_t *out, char *err_msg, size_t err_cap);
void zhub_comic_chapter_free(zhub_comic_chapter_t *comic);

esp_err_t zhub_gdrive_list_folder(const char *folder_id,
                                  zhub_gdrive_list_t *out, char *err_msg, size_t err_cap);

/// Stream download in 8 KB chunks to `<dest_path>.part`, validate magic bytes
/// (PK\x03\x04, %PDF, BM, PNG, JPEG, BOOKMOBI) & reject HTML error pages before atomic rename.
esp_err_t zhub_download_file(const char *url, const char *dest_path,
                             zhub_progress_cb_t progress_cb, void *user_ctx,
                             char *err_msg, size_t err_cap);

/// Fetch raw binary payload (e.g. comic strip image) into PSRAM/heap buffer. Caller must free(*out_data).
esp_err_t zhub_fetch_bytes(const char *url, uint8_t **out_data, size_t *out_len,
                           size_t max_bytes, char *err_msg, size_t err_cap);

#ifdef __cplusplus
}
#endif
