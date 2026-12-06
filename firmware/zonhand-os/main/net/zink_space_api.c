/* SPDX-License-Identifier: Apache-2.0 */
#include "zink_space_api.h"

#include "cJSON.h"
#include "esp_heap_caps.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#if defined(ZONHAND_HOST_TEST)
static bool s_test_reader_active = false;
static int s_test_battery_pct = 85;
static bool s_test_charging = false;
static char s_test_dir[256] = "/tmp/zonhand_zink_test";
static bool s_storage_loaded = false;
void zink_space_test_set_guards(bool reader_active, int battery_pct, bool charging) {
    s_test_reader_active = reader_active;
    s_test_battery_pct = battery_pct;
    s_test_charging = charging;
}
void zink_space_test_set_storage_dir(const char *dir) {
    if (dir && dir[0]) {
        snprintf(s_test_dir, sizeof(s_test_dir), "%s", dir);
        s_storage_loaded = false;
    }
}
#else
#include "app_content_open.h"
#include "read_pico_pmu.h"
#include "settings.h"
static bool s_storage_loaded = false;
#endif

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM) && !defined(ZONHAND_HOST_TEST)
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "read_pico_transfer.h"
#else
#include <curl/curl.h>
#endif

#define ZINK_CACHE_MAGIC   0x5A464332u
#define ZINK_OUTBOX_MAGIC  0x5A4F4232u
#define ZINK_SAVED_MAGIC   0x5A534232u
#define ZINK_STRUCT_VER    2u

static char s_base_url[256] =
#if defined(ZONHAND_SIM) || defined(ZONHAND_HOST_TEST)
    "http://127.0.0.1:8788";
#else
    "https://ink.zit.io.vn";
#endif

static char s_install_secret[48] = {0};
static char s_bearer_token[128] = {0};

static zink_feed_cache_t *s_feed_cache = NULL;
static zink_outbox_queue_t *s_outbox = NULL;
static zink_saved_books_t *s_saved = NULL;
static uint32_t s_local_seq = 0;

static void *alloc_psram_zero(size_t sz) {
    void *p = heap_caps_calloc(1, sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = calloc(1, sz);
    return p;
}

static void ensure_buffers(void) {
    if (!s_feed_cache) {
        s_feed_cache = (zink_feed_cache_t *)alloc_psram_zero(sizeof(zink_feed_cache_t));
        if (s_feed_cache) {
            s_feed_cache->magic = ZINK_CACHE_MAGIC;
            s_feed_cache->version = ZINK_STRUCT_VER;
        }
    }
    if (!s_outbox) {
        s_outbox = (zink_outbox_queue_t *)alloc_psram_zero(sizeof(zink_outbox_queue_t));
        if (s_outbox) {
            s_outbox->magic = ZINK_OUTBOX_MAGIC;
            s_outbox->version = ZINK_STRUCT_VER;
        }
    }
    if (!s_saved) {
        s_saved = (zink_saved_books_t *)alloc_psram_zero(sizeof(zink_saved_books_t));
        if (s_saved) {
            s_saved->magic = ZINK_SAVED_MAGIC;
            s_saved->version = ZINK_STRUCT_VER;
        }
    }
}

static bool storage_ready(void) {
#if defined(ZONHAND_HOST_TEST) || defined(ZONHAND_SIM)
    return true;
#else
    struct stat st;
    if (stat("/sdcard", &st) == 0 && S_ISDIR(st.st_mode)) return true;
    if (stat("/flash", &st) == 0 && S_ISDIR(st.st_mode)) return true;
    return false;
#endif
}

static void lazy_load_if_ready(void) {
    ensure_buffers();
    if (!s_storage_loaded && storage_ready()) {
        zink_space_api_init();
    }
}

static uint64_t now_sec(void) {
    time_t t = time(NULL);
    return t > 0 ? (uint64_t)t : 0u;
}

static void mkdir_p(const char *path) {
    char tmp[256];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *p = tmp + 1; *p; ++p) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

static const char *storage_dir(void) {
#if defined(ZONHAND_HOST_TEST)
    mkdir_p(s_test_dir);
    return s_test_dir;
#else
    struct stat st;
    if (stat("/sdcard", &st) == 0 && S_ISDIR(st.st_mode)) {
        mkdir_p("/sdcard/.zonhand/ink_space");
        return "/sdcard/.zonhand/ink_space";
    }
    mkdir_p("/flash/.zonhand/ink_space");
    return "/flash/.zonhand/ink_space";
#endif
}

static bool write_atomic_blob(const char *name, const void *data, size_t len) {
    char final_path[320], tmp_path[320];
    const char *dir = storage_dir();
    snprintf(final_path, sizeof(final_path), "%s/%s", dir, name);
    snprintf(tmp_path, sizeof(tmp_path), "%s/%s.tmp", dir, name);

    FILE *f = fopen(tmp_path, "wb");
    if (!f) return false;
    size_t w = fwrite(data, 1, len, f);
    fflush(f);
    fclose(f);
    if (w != len) {
        unlink(tmp_path);
        return false;
    }
    unlink(final_path);
    if (rename(tmp_path, final_path) != 0) {
        unlink(tmp_path);
        return false;
    }
    return true;
}

static bool read_blob(const char *name, void *out, size_t expected_len) {
    char path[320];
    snprintf(path, sizeof(path), "%s/%s", storage_dir(), name);
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    size_t r = fread(out, 1, expected_len, f);
    fclose(f);
    return r == expected_len;
}

typedef struct {
    char magic[8];
    char install_secret[48];
    char bearer_token[128];
} ink_device_file_t;

static void fill_random_bytes(uint8_t *dst, size_t n) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM) && !defined(ZONHAND_HOST_TEST)
    esp_fill_random(dst, n);
#elif defined(__APPLE__)
    arc4random_buf(dst, n);
#else
    FILE *f = fopen("/dev/urandom", "rb");
    if (f) {
        size_t got = fread(dst, 1, n, f);
        fclose(f);
        if (got == n) return;
    }
    uint32_t s = (uint32_t)time(NULL) ^ 0xA55A1234u;
    for (size_t i = 0; i < n; ++i) {
        s = s * 1664525u + 1013904223u;
        dst[i] = (uint8_t)(s >> 24);
    }
#endif
}

static void save_device_auth(void) {
    ink_device_file_t df;
    memset(&df, 0, sizeof(df));
    memcpy(df.magic, "ZINKDV2", 8);
    snprintf(df.install_secret, sizeof(df.install_secret), "%s", s_install_secret);
    snprintf(df.bearer_token, sizeof(df.bearer_token), "%s", s_bearer_token);
    (void)write_atomic_blob("device.dat", &df, sizeof(df));
}

static void save_feed_cache(void) {
    if (!s_feed_cache) return;
    s_feed_cache->magic = ZINK_CACHE_MAGIC;
    s_feed_cache->version = ZINK_STRUCT_VER;
    s_feed_cache->crc32 = zink_crc32(s_feed_cache, offsetof(zink_feed_cache_t, crc32));
    (void)write_atomic_blob("feed_cache.bin", s_feed_cache, sizeof(*s_feed_cache));
}

static void save_outbox(void) {
    if (!s_outbox) return;
    s_outbox->magic = ZINK_OUTBOX_MAGIC;
    s_outbox->version = ZINK_STRUCT_VER;
    s_outbox->crc32 = zink_crc32(s_outbox, offsetof(zink_outbox_queue_t, crc32));
    (void)write_atomic_blob("outbox.bin", s_outbox, sizeof(*s_outbox));
}

static void save_saved_books(void) {
    if (!s_saved) return;
    s_saved->magic = ZINK_SAVED_MAGIC;
    s_saved->version = ZINK_STRUCT_VER;
    s_saved->crc32 = zink_crc32(s_saved, offsetof(zink_saved_books_t, crc32));
    (void)write_atomic_blob("saved_books.bin", s_saved, sizeof(*s_saved));
}

void zink_space_api_set_base_url(const char *url) {
    if (url && (strncmp(url, "http://", 7) == 0 || strncmp(url, "https://", 8) == 0)) {
        snprintf(s_base_url, sizeof(s_base_url), "%s", url);
        size_t n = strlen(s_base_url);
        while (n > 0 && s_base_url[n - 1] == '/') s_base_url[--n] = '\0';
    }
}

const char *zink_space_api_base_url(void) {
#if !defined(ZONHAND_HOST_TEST)
    const char *cfg = app_settings_ink_url();
    if (cfg && (strncmp(cfg, "http://", 7) == 0 || strncmp(cfg, "https://", 8) == 0)) {
        zink_space_api_set_base_url(cfg);
    }
#endif
    return s_base_url;
}

void zink_space_api_init(void) {
    ensure_buffers();
    (void)zink_space_api_base_url();
    if (!storage_ready()) return;
    if (s_storage_loaded) return;
    s_storage_loaded = true;

    ink_device_file_t df;
    memset(&df, 0, sizeof(df));
    if (read_blob("device.dat", &df, sizeof(df)) && memcmp(df.magic, "ZINKDV2", 8) == 0 && df.install_secret[0]) {
        snprintf(s_install_secret, sizeof(s_install_secret), "%s", df.install_secret);
        snprintf(s_bearer_token, sizeof(s_bearer_token), "%s", df.bearer_token);
    } else {
        uint8_t rnd[16];
        fill_random_bytes(rnd, sizeof(rnd));
        for (int i = 0; i < 16; ++i) {
            snprintf(s_install_secret + i * 2, 3, "%02x", rnd[i]);
        }
        s_bearer_token[0] = '\0';
        save_device_auth();
    }

    if (s_feed_cache) {
        if (!read_blob("feed_cache.bin", s_feed_cache, sizeof(*s_feed_cache)) ||
            s_feed_cache->magic != ZINK_CACHE_MAGIC ||
            s_feed_cache->version != ZINK_STRUCT_VER ||
            s_feed_cache->count > ZINK_FEED_CACHE_MAX ||
            s_feed_cache->crc32 != zink_crc32(s_feed_cache, offsetof(zink_feed_cache_t, crc32))) {
            memset(s_feed_cache, 0, sizeof(*s_feed_cache));
            s_feed_cache->magic = ZINK_CACHE_MAGIC;
            s_feed_cache->version = ZINK_STRUCT_VER;
        }
    }

    if (s_outbox) {
        if (!read_blob("outbox.bin", s_outbox, sizeof(*s_outbox)) ||
            s_outbox->magic != ZINK_OUTBOX_MAGIC ||
            s_outbox->version != ZINK_STRUCT_VER ||
            s_outbox->count > ZINK_OUTBOX_MAX ||
            s_outbox->crc32 != zink_crc32(s_outbox, offsetof(zink_outbox_queue_t, crc32))) {
            memset(s_outbox, 0, sizeof(*s_outbox));
            s_outbox->magic = ZINK_OUTBOX_MAGIC;
            s_outbox->version = ZINK_STRUCT_VER;
        }
    }

    if (s_saved) {
        if (!read_blob("saved_books.bin", s_saved, sizeof(*s_saved)) ||
            s_saved->magic != ZINK_SAVED_MAGIC ||
            s_saved->version != ZINK_STRUCT_VER ||
            s_saved->count > ZINK_SAVED_MAX ||
            s_saved->crc32 != zink_crc32(s_saved, offsetof(zink_saved_books_t, crc32))) {
            memset(s_saved, 0, sizeof(*s_saved));
            s_saved->magic = ZINK_SAVED_MAGIC;
            s_saved->version = ZINK_STRUCT_VER;
        }
    }
}

const zink_feed_cache_t *zink_space_feed_cache(void) {
    lazy_load_if_ready();
    return s_feed_cache;
}

const zink_outbox_queue_t *zink_space_outbox(void) {
    lazy_load_if_ready();
    return s_outbox;
}

const zink_saved_books_t *zink_space_saved_books(void) {
    lazy_load_if_ready();
    return s_saved;
}

bool zink_space_is_book_saved(const char *book_ref) {
    lazy_load_if_ready();
    if (!s_saved || !book_ref || !book_ref[0]) return false;
    for (uint16_t i = 0; i < s_saved->count; ++i) {
        if (strcmp(s_saved->books[i].book_ref, book_ref) == 0) return true;
    }
    return false;
}

bool zink_space_toggle_save_book(const char *book_ref, const char *title, const char *author) {
    lazy_load_if_ready();
    if (!s_saved || !book_ref || !book_ref[0]) return false;

    for (uint16_t i = 0; i < s_saved->count; ++i) {
        if (strcmp(s_saved->books[i].book_ref, book_ref) == 0) {
            for (uint16_t j = i; j + 1 < s_saved->count; ++j) {
                s_saved->books[j] = s_saved->books[j + 1];
            }
            s_saved->count--;
            save_saved_books();
            return false;
        }
    }

    if (s_saved->count >= ZINK_SAVED_MAX) {
        for (uint16_t j = 0; j + 1 < s_saved->count; ++j) {
            s_saved->books[j] = s_saved->books[j + 1];
        }
        s_saved->count--;
    }
    zink_saved_book_t *b = &s_saved->books[s_saved->count++];
    memset(b, 0, sizeof(*b));
    snprintf(b->book_ref, sizeof(b->book_ref), "%s", book_ref);
    snprintf(b->title, sizeof(b->title), "%s", (title && title[0]) ? title : "Không rõ tên sách");
    snprintf(b->author, sizeof(b->author), "%s", (author && author[0]) ? author : "");
    b->saved_at_s = now_sec();
    save_saved_books();
    return true;
}

void zink_space_resolve_display_name(char *out, size_t cap, uint32_t seed) {
    if (!out || cap == 0) return;
#if defined(ZONHAND_HOST_TEST)
    snprintf(out, cap, "%s", zink_pick_drifting_alias(seed));
#else
    if (app_settings_ink_alias_mode() == ZINK_ALIAS_FIXED) {
        const char *alias = app_settings_ink_alias();
        if (alias && alias[0] && zink_validate_display_name(alias)) {
            snprintf(out, cap, "%s", alias);
            return;
        }
        const char *dev = app_settings_device_name();
        if (dev && dev[0] && zink_validate_display_name(dev)) {
            snprintf(out, cap, "%s", dev);
            return;
        }
    }
    snprintf(out, cap, "%s", zink_pick_drifting_alias(seed));
#endif
}

static bool has_outbox_idem(const char *idem_key) {
    if (!s_outbox || !idem_key || !idem_key[0]) return false;
    for (uint16_t i = 0; i < s_outbox->count; ++i) {
        if (strcmp(s_outbox->entries[i].idempotency_key, idem_key) == 0 &&
            s_outbox->entries[i].state != ZINK_OUTBOX_DEAD_LETTER) {
            return true;
        }
    }
    return false;
}

static zink_outbox_entry_t *alloc_outbox_slot(void) {
    if (!s_outbox) return NULL;
    if (s_outbox->count < ZINK_OUTBOX_MAX) {
        return &s_outbox->entries[s_outbox->count++];
    }
    /* Evict oldest sent/rejected entry first, else shift oldest */
    uint16_t evict = 0;
    for (uint16_t i = 0; i < s_outbox->count; ++i) {
        if (s_outbox->entries[i].state == ZINK_OUTBOX_SENT ||
            s_outbox->entries[i].state == ZINK_OUTBOX_REJECTED) {
            evict = i;
            break;
        }
    }
    for (uint16_t i = evict; i + 1 < s_outbox->count; ++i) {
        s_outbox->entries[i] = s_outbox->entries[i + 1];
    }
    return &s_outbox->entries[s_outbox->count - 1];
}

static void insert_optimistic_post(const zink_outbox_entry_t *e) {
    if (!s_feed_cache || !e) return;
    if (s_feed_cache->count >= ZINK_FEED_CACHE_MAX) {
        s_feed_cache->count = ZINK_FEED_CACHE_MAX - 1;
    }
    for (int i = (int)s_feed_cache->count; i > 0; --i) {
        s_feed_cache->posts[i] = s_feed_cache->posts[i - 1];
    }
    s_feed_cache->count++;
    zink_book_post_t *p = &s_feed_cache->posts[0];
    memset(p, 0, sizeof(*p));
    snprintf(p->post_id, sizeof(p->post_id), "local_%s", e->local_id);
    zink_canonical_book_ref(e->isbn, e->title, e->author, p->book_ref, sizeof(p->book_ref));
    snprintf(p->title_snapshot, sizeof(p->title_snapshot), "%s", e->title);
    snprintf(p->author_snapshot, sizeof(p->author_snapshot), "%s", e->author);
    snprintf(p->category, sizeof(p->category), "%s", e->category[0] ? e->category : "Văn học");
    p->status = e->status;
    p->post_kind = e->post_kind;
    snprintf(p->quote_text, sizeof(p->quote_text), "%s", e->quote_text);
    snprintf(p->commentary, sizeof(p->commentary), "%s", e->commentary);
    snprintf(p->display_name_snapshot, sizeof(p->display_name_snapshot), "%s", e->display_name);
    p->created_at_s = now_sec();
    p->is_mine = true;
    p->pending_local = true;
    p->content_version = 1u;
    save_feed_cache();
}

static bool enqueue_post_internal(zink_post_kind_t kind, const char *title, const char *author,
                                  const char *isbn, const char *category,
                                  zink_post_book_status_t status, const char *quote_text,
                                  const char *commentary, const char *display_name,
                                  const char *idem_key_opt) {
    lazy_load_if_ready();
    if (!s_outbox || !title || !title[0]) return false;
    if (kind == ZINK_POST_QUOTE) {
        if (!zink_validate_quote(quote_text)) return false;
        if (!zink_validate_commentary(commentary ? commentary : "", true)) return false;
    } else {
        if (!zink_validate_commentary(commentary, false)) return false;
    }

    char resolved_name[76];
    if (display_name && display_name[0] && zink_validate_display_name(display_name)) {
        snprintf(resolved_name, sizeof(resolved_name), "%s", display_name);
    } else {
        zink_space_resolve_display_name(resolved_name, sizeof(resolved_name),
                                        (uint32_t)(now_sec() + s_local_seq));
    }

    char idem[64];
    if (idem_key_opt && idem_key_opt[0]) {
        snprintf(idem, sizeof(idem), "%s", idem_key_opt);
    } else {
        snprintf(idem, sizeof(idem), "post:%llu:%u",
                 (unsigned long long)now_sec(), (unsigned)++s_local_seq);
    }
    if (has_outbox_idem(idem)) return true;

    zink_outbox_entry_t *e = alloc_outbox_slot();
    if (!e) return false;
    memset(e, 0, sizeof(*e));
    snprintf(e->local_id, sizeof(e->local_id), "loc_%u", (unsigned)++s_local_seq);
    e->type = ZINK_OUTBOX_CREATE_POST;
    snprintf(e->idempotency_key, sizeof(e->idempotency_key), "%s", idem);
    snprintf(e->title, sizeof(e->title), "%s", title);
    snprintf(e->author, sizeof(e->author), "%s", author ? author : "");
    snprintf(e->isbn, sizeof(e->isbn), "%s", isbn ? isbn : "");
    snprintf(e->category, sizeof(e->category), "%s", (category && category[0]) ? category : "Văn học");
    e->status = status;
    e->post_kind = kind;
    if (quote_text && quote_text[0]) {
        snprintf(e->quote_text, sizeof(e->quote_text), "%s", quote_text);
    }
    if (commentary && commentary[0]) {
        snprintf(e->commentary, sizeof(e->commentary), "%s", commentary);
    }
    snprintf(e->display_name, sizeof(e->display_name), "%s", resolved_name);
    e->state = ZINK_OUTBOX_PENDING;

    insert_optimistic_post(e);
    save_outbox();
    return true;
}

bool zink_space_enqueue_book_post(const char *title, const char *author, const char *isbn,
                                  const char *category, zink_post_book_status_t status,
                                  const char *commentary, const char *display_name,
                                  const char *idem_key_opt) {
    return enqueue_post_internal(ZINK_POST_BOOK, title, author, isbn, category, status,
                                 NULL, commentary, display_name, idem_key_opt);
}

bool zink_space_enqueue_quote_post(const char *title, const char *author, const char *isbn,
                                   const char *category, zink_post_book_status_t status,
                                   const char *quote_text, const char *commentary,
                                   const char *display_name, const char *idem_key_opt) {
    return enqueue_post_internal(ZINK_POST_QUOTE, title, author, isbn, category, status,
                                 quote_text, commentary, display_name, idem_key_opt);
}

bool zink_space_enqueue_like(const char *post_id, bool like) {
    lazy_load_if_ready();
    if (!s_outbox || !post_id || !post_id[0]) return false;

    if (s_feed_cache) {
        for (uint16_t i = 0; i < s_feed_cache->count; ++i) {
            if (strcmp(s_feed_cache->posts[i].post_id, post_id) == 0) {
                if (like && !s_feed_cache->posts[i].liked_by_me) {
                    s_feed_cache->posts[i].liked_by_me = true;
                    s_feed_cache->posts[i].like_count++;
                } else if (!like && s_feed_cache->posts[i].liked_by_me) {
                    s_feed_cache->posts[i].liked_by_me = false;
                    if (s_feed_cache->posts[i].like_count > 0) {
                        s_feed_cache->posts[i].like_count--;
                    }
                }
                save_feed_cache();
                break;
            }
        }
    }

    if (strncmp(post_id, "local_", 6) == 0) return true;

    char idem[64];
    snprintf(idem, sizeof(idem), "%s:%s:%s",
             like ? "like" : "unlike", s_install_secret[0] ? s_install_secret : "dev", post_id);
    if (has_outbox_idem(idem)) return true;

    zink_outbox_entry_t *e = alloc_outbox_slot();
    if (!e) return false;
    memset(e, 0, sizeof(*e));
    snprintf(e->local_id, sizeof(e->local_id), "loc_%u", (unsigned)++s_local_seq);
    e->type = like ? ZINK_OUTBOX_LIKE : ZINK_OUTBOX_UNLIKE;
    snprintf(e->idempotency_key, sizeof(e->idempotency_key), "%s", idem);
    snprintf(e->target_post_id, sizeof(e->target_post_id), "%s", post_id);
    e->state = ZINK_OUTBOX_PENDING;
    save_outbox();
    return true;
}

bool zink_space_enqueue_reaction(const char *post_id, zink_post_reaction_t reaction) {
    lazy_load_if_ready();
    if (!s_outbox || !post_id || !post_id[0]) return false;

    if (s_feed_cache) {
        for (uint16_t i = 0; i < s_feed_cache->count; ++i) {
            if (strcmp(s_feed_cache->posts[i].post_id, post_id) == 0) {
                if (reaction == ZINK_REACT_WANT_TO_READ) s_feed_cache->posts[i].want_count++;
                else if (reaction == ZINK_REACT_FINISHED) s_feed_cache->posts[i].finished_count++;
                else s_feed_cache->posts[i].thanks_count++;
                save_feed_cache();
                break;
            }
        }
    }
    if (strncmp(post_id, "local_", 6) == 0) return true;

    char idem[64];
    snprintf(idem, sizeof(idem), "react:%d:%s", (int)reaction, post_id);
    if (has_outbox_idem(idem)) return true;

    zink_outbox_entry_t *e = alloc_outbox_slot();
    if (!e) return false;
    memset(e, 0, sizeof(*e));
    snprintf(e->local_id, sizeof(e->local_id), "loc_%u", (unsigned)++s_local_seq);
    e->type = ZINK_OUTBOX_REACT;
    snprintf(e->idempotency_key, sizeof(e->idempotency_key), "%s", idem);
    snprintf(e->target_post_id, sizeof(e->target_post_id), "%s", post_id);
    e->reaction = reaction;
    e->state = ZINK_OUTBOX_PENDING;
    save_outbox();
    return true;
}

bool zink_space_enqueue_report(const char *post_id, const char *reason) {
    lazy_load_if_ready();
    if (!s_outbox || !post_id || !post_id[0]) return false;

    char idem[64];
    snprintf(idem, sizeof(idem), "report:%s", post_id);
    if (has_outbox_idem(idem)) return true;

    zink_outbox_entry_t *e = alloc_outbox_slot();
    if (!e) return false;
    memset(e, 0, sizeof(*e));
    snprintf(e->local_id, sizeof(e->local_id), "loc_%u", (unsigned)++s_local_seq);
    e->type = ZINK_OUTBOX_REPORT;
    snprintf(e->idempotency_key, sizeof(e->idempotency_key), "%s", idem);
    snprintf(e->target_post_id, sizeof(e->target_post_id), "%s", post_id);
    snprintf(e->reason, sizeof(e->reason), "%s", (reason && reason[0]) ? reason : "spam");
    e->state = ZINK_OUTBOX_PENDING;
    save_outbox();
    return true;
}

bool zink_space_enqueue_delete(const char *post_id) {
    lazy_load_if_ready();
    if (!s_outbox || !post_id || !post_id[0]) return false;

    if (s_feed_cache) {
        for (uint16_t i = 0; i < s_feed_cache->count; ++i) {
            if (strcmp(s_feed_cache->posts[i].post_id, post_id) == 0) {
                for (uint16_t j = i; j + 1 < s_feed_cache->count; ++j) {
                    s_feed_cache->posts[j] = s_feed_cache->posts[j + 1];
                }
                s_feed_cache->count--;
                save_feed_cache();
                break;
            }
        }
    }
    if (strncmp(post_id, "local_", 6) == 0) return true;

    char idem[64];
    snprintf(idem, sizeof(idem), "del:%s", post_id);
    if (has_outbox_idem(idem)) return true;

    zink_outbox_entry_t *e = alloc_outbox_slot();
    if (!e) return false;
    memset(e, 0, sizeof(*e));
    snprintf(e->local_id, sizeof(e->local_id), "loc_%u", (unsigned)++s_local_seq);
    e->type = ZINK_OUTBOX_DELETE_POST;
    snprintf(e->idempotency_key, sizeof(e->idempotency_key), "%s", idem);
    snprintf(e->target_post_id, sizeof(e->target_post_id), "%s", post_id);
    e->state = ZINK_OUTBOX_PENDING;
    save_outbox();
    return true;
}

/* ---- Bounded HTTP Transport (connect 5s, request 8s, body <= 64 KiB) ---- */
typedef struct {
    char *buf;
    size_t len;
    size_t cap;
    bool overflow;
} http_buf_t;

static size_t append_http_bytes(http_buf_t *hb, const char *src, size_t n) {
    if (!hb || !src || n == 0) return 0;
    if (hb->len + n >= hb->cap) {
        hb->overflow = true;
        return 0;
    }
    memcpy(hb->buf + hb->len, src, n);
    hb->len += n;
    hb->buf[hb->len] = '\0';
    return n;
}

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM) && !defined(ZONHAND_HOST_TEST)
static esp_err_t esp_http_evt(esp_http_client_event_t *evt) {
    if (evt->event_id == HTTP_EVENT_ON_DATA && evt->user_data && evt->data && evt->data_len > 0) {
        http_buf_t *hb = (http_buf_t *)evt->user_data;
        if (append_http_bytes(hb, (const char *)evt->data, (size_t)evt->data_len) == 0 && evt->data_len > 0) {
            return ESP_FAIL;
        }
    }
    return ESP_OK;
}
#else
static size_t curl_write_cb(void *ptr, size_t size, size_t nmemb, void *userdata) {
    size_t total = size * nmemb;
    http_buf_t *hb = (http_buf_t *)userdata;
    if (append_http_bytes(hb, (const char *)ptr, total) == 0 && total > 0) {
        return 0;
    }
    return total;
}
#endif

bool zink_space_network_ready(void) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM) && !defined(ZONHAND_HOST_TEST)
    read_pico_transfer_status_t st = {0};
    read_pico_transfer_get_status(&st);
    return st.network_ready;
#elif defined(ZONHAND_SIM) && !defined(ZONHAND_HOST_TEST)
    extern bool sim_net_is_online(void);
    return sim_net_is_online();
#else
    return true;
#endif
}

static int http_request_json(const char *method, const char *path_and_query,
                             const char *body_json, const char *idem_key,
                             char *resp_out, size_t resp_cap, int *http_status_out) {
    if (http_status_out) *http_status_out = 0;
    if (!resp_out || resp_cap < 4) return -1;
    resp_out[0] = '\0';
    if (!zink_space_network_ready()) return -1;

    char url[512];
    snprintf(url, sizeof(url), "%s%s", zink_space_api_base_url(), path_and_query);
    http_buf_t hb = { .buf = resp_out, .len = 0, .cap = resp_cap, .overflow = false };

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM) && !defined(ZONHAND_HOST_TEST)
    esp_http_client_config_t cfg = {
        .url = url,
        .timeout_ms = 5000,
        .event_handler = esp_http_evt,
        .user_data = &hb,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 2048,
        .buffer_size_tx = 1024,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) return -1;
    if (strcmp(method, "POST") == 0) esp_http_client_set_method(client, HTTP_METHOD_POST);
    else if (strcmp(method, "DELETE") == 0) esp_http_client_set_method(client, HTTP_METHOD_DELETE);
    else esp_http_client_set_method(client, HTTP_METHOD_GET);

    esp_http_client_set_header(client, "Accept", "application/json");
    if (s_bearer_token[0]) {
        char auth[160];
        snprintf(auth, sizeof(auth), "Bearer %s", s_bearer_token);
        esp_http_client_set_header(client, "Authorization", auth);
    }
    if (idem_key && idem_key[0]) {
        esp_http_client_set_header(client, "Idempotency-Key", idem_key);
    }
    if (body_json && body_json[0]) {
        esp_http_client_set_header(client, "Content-Type", "application/json");
        esp_http_client_set_post_field(client, body_json, (int)strlen(body_json));
    }
    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    if (http_status_out) *http_status_out = status;
    if (err != ESP_OK || hb.overflow) return -1;
    return (int)hb.len;
#else
    CURL *curl = curl_easy_init();
    if (!curl) return -1;
    struct curl_slist *hdrs = NULL;
    hdrs = curl_slist_append(hdrs, "Accept: application/json");
    if (s_bearer_token[0]) {
        char auth[160];
        snprintf(auth, sizeof(auth), "Authorization: Bearer %s", s_bearer_token);
        hdrs = curl_slist_append(hdrs, auth);
    }
    if (idem_key && idem_key[0]) {
        char ik[96];
        snprintf(ik, sizeof(ik), "Idempotency-Key: %s", idem_key);
        hdrs = curl_slist_append(hdrs, ik);
    }
    if (body_json && body_json[0]) {
        hdrs = curl_slist_append(hdrs, "Content-Type: application/json");
    }

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdrs);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 8L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &hb);
    if (strcmp(method, "POST") == 0) {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body_json ? body_json : "{}");
    } else if (strcmp(method, "DELETE") == 0) {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "DELETE");
    }
    CURLcode res = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    curl_slist_free_all(hdrs);
    curl_easy_cleanup(curl);
    if (http_status_out) *http_status_out = (int)code;
    if (res != CURLE_OK || hb.overflow) return -1;
    return (int)hb.len;
#endif
}

static bool ensure_bootstrapped(char *resp_buf, size_t resp_cap) {
    if (s_bearer_token[0]) return true;
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "installation_secret", s_install_secret);
    char alias[76];
    zink_space_resolve_display_name(alias, sizeof(alias), 0u);
    cJSON_AddStringToObject(root, "display_name", alias);
    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!body) return false;

    int status = 0;
    int len = http_request_json("POST", "/v1/bootstrap", body, NULL, resp_buf, resp_cap, &status);
    free(body);
    if (len <= 0 || status < 200 || status >= 300) return false;

    cJSON *res = cJSON_ParseWithLength(resp_buf, (size_t)len);
    if (!res) return false;
    const cJSON *tok = cJSON_GetObjectItemCaseSensitive(res, "token");
    bool ok = false;
    if (cJSON_IsString(tok) && tok->valuestring && tok->valuestring[0]) {
        snprintf(s_bearer_token, sizeof(s_bearer_token), "%s", tok->valuestring);
        save_device_auth();
        ok = true;
    }
    cJSON_Delete(res);
    return ok;
}

static int send_outbox_entry(const zink_outbox_entry_t *e, char *resp_buf, size_t resp_cap, int *http_status) {
    char path[160];
    if (e->type == ZINK_OUTBOX_CREATE_POST) {
        cJSON *obj = cJSON_CreateObject();
        cJSON_AddStringToObject(obj, "title", e->title);
        cJSON_AddStringToObject(obj, "author", e->author);
        cJSON_AddStringToObject(obj, "isbn", e->isbn);
        cJSON_AddStringToObject(obj, "category", e->category);
        cJSON_AddStringToObject(obj, "status",
                                e->status == ZINK_BOOK_STATUS_FINISHED ? "finished" : "currently_reading");
        cJSON_AddStringToObject(obj, "post_kind",
                                e->post_kind == ZINK_POST_QUOTE ? "quote" : "book");
        if (e->quote_text[0]) cJSON_AddStringToObject(obj, "quote_text", e->quote_text);
        cJSON_AddStringToObject(obj, "commentary", e->commentary);
        cJSON_AddStringToObject(obj, "display_name", e->display_name);
        char *body = cJSON_PrintUnformatted(obj);
        cJSON_Delete(obj);
        if (!body) return -1;
        int n = http_request_json("POST", "/v1/posts", body, e->idempotency_key,
                                  resp_buf, resp_cap, http_status);
        free(body);
        return n;
    }
    if (e->type == ZINK_OUTBOX_LIKE || e->type == ZINK_OUTBOX_UNLIKE) {
        snprintf(path, sizeof(path), "/v1/posts/%s/like", e->target_post_id);
        return http_request_json(e->type == ZINK_OUTBOX_LIKE ? "POST" : "DELETE",
                                 path, e->type == ZINK_OUTBOX_LIKE ? "{}" : NULL,
                                 e->idempotency_key, resp_buf, resp_cap, http_status);
    }
    if (e->type == ZINK_OUTBOX_REACT) {
        static const char *const rnames[3] = { "want_to_read", "finished", "thanks_rec" };
        snprintf(path, sizeof(path), "/v1/posts/%s/react", e->target_post_id);
        char body[64];
        snprintf(body, sizeof(body), "{\"reaction\":\"%s\"}", rnames[e->reaction % 3]);
        return http_request_json("POST", path, body, e->idempotency_key,
                                 resp_buf, resp_cap, http_status);
    }
    if (e->type == ZINK_OUTBOX_REPORT) {
        snprintf(path, sizeof(path), "/v1/posts/%s/report", e->target_post_id);
        char body[128];
        snprintf(body, sizeof(body), "{\"reason\":\"%s\"}", e->reason[0] ? e->reason : "spam");
        return http_request_json("POST", path, body, e->idempotency_key,
                                 resp_buf, resp_cap, http_status);
    }
    if (e->type == ZINK_OUTBOX_DELETE_POST) {
        snprintf(path, sizeof(path), "/v1/posts/%s", e->target_post_id);
        return http_request_json("DELETE", path, NULL, e->idempotency_key,
                                 resp_buf, resp_cap, http_status);
    }
    return -1;
}

static void url_encode_param(const char *src, char *dst, size_t cap) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    static const char hex[] = "0123456789ABCDEF";
    size_t j = 0;
    for (const unsigned char *p = (const unsigned char *)src; *p && j + 4 < cap; ++p) {
        unsigned char c = *p;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            dst[j++] = (char)c;
        } else {
            dst[j++] = '%';
            dst[j++] = hex[(c >> 4) & 0x0Fu];
            dst[j++] = hex[c & 0x0Fu];
        }
    }
    dst[j] = '\0';
}

zink_sync_status_t zink_space_sync_and_fetch(zink_feed_mode_t mode, const char *category_opt,
                                             const char *cursor, const char *book_ref_filter,
                                             bool fetch_feed) {
    lazy_load_if_ready();
    zink_sync_status_t st;
    memset(&st, 0, sizeof(st));

    /* Reader-First Guard: NEVER run network sync while Reader body is active */
    bool reader_active = false;
    int bat_pct = -1;
    bool charging = false;
#if defined(ZONHAND_HOST_TEST)
    reader_active = s_test_reader_active;
    bat_pct = s_test_battery_pct;
    charging = s_test_charging;
#else
    reader_active = app_book_reader_body_visible();
    const pmu_snapshot_t *pmu = read_pico_pmu_get();
    bat_pct = pmu_battery_percent(pmu);
    charging = pmu_battery_charging(pmu);
#endif
    if (reader_active) {
        st.skipped_reader_active = true;
        st.using_cached_offline = true;
        snprintf(st.status_msg, sizeof(st.status_msg), "Đang đọc sách — tạm hoãn đồng bộ mạng");
        return st;
    }
    if (bat_pct >= 0 && bat_pct < 10 && !charging) {
        st.skipped_low_battery = true;
        st.using_cached_offline = true;
        snprintf(st.status_msg, sizeof(st.status_msg), "Pin yếu (%d%%) — đang dùng bản đã lưu", bat_pct);
        return st;
    }

    if (s_outbox) {
        for (uint16_t i = 0; i < s_outbox->count; ++i) {
            if (s_outbox->entries[i].state == ZINK_OUTBOX_PENDING) st.outbox_pending++;
            else if (s_outbox->entries[i].state == ZINK_OUTBOX_DEAD_LETTER) st.outbox_dead_letter++;
        }
    }
    if (!zink_space_network_ready()) {
        st.using_cached_offline = true;
        snprintf(st.status_msg, sizeof(st.status_msg), "Ngoại tuyến · Bật Wi-Fi để đồng bộ Mực");
        return st;
    }

    char *resp = (char *)alloc_psram_zero(ZINK_MAX_RESP_BYTES + 1u);
    if (!resp) {
        st.using_cached_offline = true;
        snprintf(st.status_msg, sizeof(st.status_msg), "Không đủ bộ nhớ đệm cho phản hồi mạng");
        return st;
    }

    /* Flush outbox first (retry max 2 per call) */
    bool net_ok = ensure_bootstrapped(resp, ZINK_MAX_RESP_BYTES);
    uint64_t ts = now_sec();
    if (net_ok && s_outbox) {
        for (uint16_t i = 0; i < s_outbox->count; ++i) {
            zink_outbox_entry_t *e = &s_outbox->entries[i];
            if (e->state != ZINK_OUTBOX_PENDING || e->next_retry_at_s > ts) continue;

            int http_status = 0;
            int n = -1;
            for (int try_idx = 0; try_idx < 2; ++try_idx) {
                n = send_outbox_entry(e, resp, ZINK_MAX_RESP_BYTES, &http_status);
                if (http_status == 0 || (n >= 0 && http_status < 500)) break;
            }
            if (http_status == 401) {
                /* Token rotated/expired — re-bootstrap once */
                s_bearer_token[0] = '\0';
                if (ensure_bootstrapped(resp, ZINK_MAX_RESP_BYTES)) {
                    n = send_outbox_entry(e, resp, ZINK_MAX_RESP_BYTES, &http_status);
                }
            }

            if (n >= 0 && http_status >= 200 && http_status < 300) {
                e->state = ZINK_OUTBOX_SENT;
                st.outbox_sent++;
            } else if (http_status >= 400 && http_status < 500 && http_status != 429) {
                e->state = ZINK_OUTBOX_REJECTED;
            } else {
                e->attempts++;
                if (e->attempts >= 3u) {
                    e->state = ZINK_OUTBOX_DEAD_LETTER;
                } else {
                    e->next_retry_at_s = ts + (uint64_t)(1u << e->attempts) * 5u;
                }
                net_ok = false;
            }
        }
        save_outbox();
    }

    st.outbox_pending = 0;
    st.outbox_dead_letter = 0;
    if (s_outbox) {
        for (uint16_t i = 0; i < s_outbox->count; ++i) {
            if (s_outbox->entries[i].state == ZINK_OUTBOX_PENDING) st.outbox_pending++;
            else if (s_outbox->entries[i].state == ZINK_OUTBOX_DEAD_LETTER) st.outbox_dead_letter++;
        }
    }

    if (fetch_feed && net_ok) {
        static const char *const mode_names[5] = { "new", "liked", "random", "category", "quote" };
        const char *mname = mode_names[(unsigned)mode < 5u ? (unsigned)mode : 0u];
        char qpath[384];
        char enc_cur[96] = {0};
        if (cursor && cursor[0]) url_encode_param(cursor, enc_cur, sizeof(enc_cur));
        if (book_ref_filter && book_ref_filter[0]) {
            char enc_ref[128] = {0};
            url_encode_param(book_ref_filter, enc_ref, sizeof(enc_ref));
            snprintf(qpath, sizeof(qpath), "/v1/books/%s/posts?limit=%u%s%s",
                     enc_ref, (unsigned)ZINK_FEED_PAGE_LIMIT,
                     enc_cur[0] ? "&cursor=" : "", enc_cur);
        } else if (mode == ZINK_FEED_CATEGORY && category_opt && category_opt[0]) {
            char enc_cat[128] = {0};
            url_encode_param(category_opt, enc_cat, sizeof(enc_cat));
            snprintf(qpath, sizeof(qpath), "/v1/feed?mode=category&category=%s&limit=%u",
                     enc_cat, (unsigned)ZINK_FEED_PAGE_LIMIT);
        } else {
            snprintf(qpath, sizeof(qpath), "/v1/feed?mode=%s&limit=%u%s%s",
                     mname, (unsigned)ZINK_FEED_PAGE_LIMIT,
                     enc_cur[0] ? "&cursor=" : "", enc_cur);
        }

        int http_status = 0;
        int len = -1;
        for (int try_idx = 0; try_idx < 2; ++try_idx) {
            len = http_request_json("GET", qpath, NULL, NULL, resp, ZINK_MAX_RESP_BYTES, &http_status);
            if (http_status == 0 || (len > 0 && http_status >= 200 && http_status < 300)) break;
        }
        if (len > 0 && http_status >= 200 && http_status < 300) {
            zink_book_post_t *parsed = (zink_book_post_t *)alloc_psram_zero(sizeof(zink_book_post_t) * ZINK_FEED_PAGE_LIMIT);
            size_t count = 0;
            char next_cur[48] = {0};
            if (parsed && zink_parse_feed_json(resp, (size_t)len, parsed, ZINK_FEED_PAGE_LIMIT,
                                               &count, next_cur, sizeof(next_cur))) {
                st.online_ok = true;
                if (s_feed_cache) {
                    /* Preserve unsent local pending posts at the top while updating server feed */
                    zink_book_post_t *merged = (zink_book_post_t *)alloc_psram_zero(sizeof(zink_book_post_t) * ZINK_FEED_CACHE_MAX);
                    if (merged) {
                        size_t m = 0;
                        for (uint16_t i = 0; i < s_feed_cache->count && m < ZINK_FEED_CACHE_MAX; ++i) {
                            if (s_feed_cache->posts[i].pending_local) {
                                /* Check if outbox item for it already became SENT */
                                merged[m++] = s_feed_cache->posts[i];
                            }
                        }
                        for (size_t i = 0; i < count && m < ZINK_FEED_CACHE_MAX; ++i) {
                            merged[m++] = parsed[i];
                        }
                        /* If we actually got server items, drop pending_local ones that match outbox SENT */
                        size_t final_n = 0;
                        for (size_t i = 0; i < m; ++i) {
                            if (merged[i].pending_local && st.outbox_pending == 0) continue;
                            s_feed_cache->posts[final_n++] = merged[i];
                        }
                        s_feed_cache->count = (uint16_t)final_n;
                        s_feed_cache->synced_at_s = now_sec();
                        snprintf(s_feed_cache->next_cursor, sizeof(s_feed_cache->next_cursor), "%s", next_cur);
                        save_feed_cache();
                        free(merged);
                    }
                }
                snprintf(st.status_msg, sizeof(st.status_msg),
                         "Không gian Mực · %u tin mới", (unsigned)count);
            } else {
                st.using_cached_offline = true;
                snprintf(st.status_msg, sizeof(st.status_msg),
                         "Không gian Mực — bản đã lưu (dữ liệu vượt giới hạn)");
            }
            free(parsed);
        } else {
            st.using_cached_offline = true;
            snprintf(st.status_msg, sizeof(st.status_msg),
                     "Không gian Mực — bản đã lưu (ngoại tuyến)");
        }
    } else if (fetch_feed && !net_ok) {
        st.using_cached_offline = true;
        snprintf(st.status_msg, sizeof(st.status_msg),
                 "Không gian Mực — máy chủ chưa phản hồi");
    } else {
        st.online_ok = net_ok;
        st.using_cached_offline = !net_ok;
        snprintf(st.status_msg, sizeof(st.status_msg),
                 net_ok ? "Đã đồng bộ %u mục" : "Ngoại tuyến — lưu trong Hộp gửi (%u)",
                 (unsigned)(net_ok ? st.outbox_sent : st.outbox_pending));
    }

    free(resp);
    return st;
}

size_t zink_space_book_posts(const char *book_ref, zink_book_post_t *out, size_t max_out) {
    lazy_load_if_ready();
    if (!s_feed_cache || !book_ref || !book_ref[0] || !out || max_out == 0) return 0;
    size_t n = 0;
    for (uint16_t i = 0; i < s_feed_cache->count && n < max_out; ++i) {
        if (strcmp(s_feed_cache->posts[i].book_ref, book_ref) == 0) {
            out[n++] = s_feed_cache->posts[i];
        }
    }
    return n;
}
