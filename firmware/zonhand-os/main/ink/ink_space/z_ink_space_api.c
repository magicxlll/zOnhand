/* SPDX-License-Identifier: Apache-2.0 */
#include "z_ink_space_api.h"
#include "../core/z_reading_engine.h"
#include "../core/z_store.h"

#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM) && !defined(ZONHAND_INK_HOST_TEST)
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#else
#include <curl/curl.h>
#endif

#define Z_INK_CACHE_MAGIC   0x5A464331u
#define Z_INK_OUTBOX_MAGIC  0x5A4F4231u
#define Z_INK_SAVED_MAGIC   0x5A534231u

#if defined(ZONHAND_SIM) || defined(ZONHAND_INK_HOST_TEST)
#define Z_INK_DEFAULT_URL "http://127.0.0.1:8788"
#else
#define Z_INK_DEFAULT_URL "https://ink.zit.io.vn"
#endif

static char s_base_url[256] = Z_INK_DEFAULT_URL;
static char s_install_secret[48] = {0};
static char s_bearer_token[128] = {0};

static z_feed_cache_t *s_feed_cache = NULL;
static z_outbox_queue_t *s_outbox = NULL;
static z_saved_books_t *s_saved = NULL;
static uint32_t s_local_seq = 0;

static void ensure_buffers(void) {
    if (!s_feed_cache) {
        s_feed_cache = (z_feed_cache_t *)calloc(1, sizeof(z_feed_cache_t));
        if (s_feed_cache) s_feed_cache->magic = Z_INK_CACHE_MAGIC;
    }
    if (!s_outbox) {
        s_outbox = (z_outbox_queue_t *)calloc(1, sizeof(z_outbox_queue_t));
        if (s_outbox) s_outbox->magic = Z_INK_OUTBOX_MAGIC;
    }
    if (!s_saved) {
        s_saved = (z_saved_books_t *)calloc(1, sizeof(z_saved_books_t));
        if (s_saved) s_saved->magic = Z_INK_SAVED_MAGIC;
    }
}

void z_ink_space_api_set_base_url(const char *url) {
    if (url && (strncmp(url, "http://", 7) == 0 || strncmp(url, "https://", 8) == 0)) {
        snprintf(s_base_url, sizeof(s_base_url), "%s", url);
        size_t n = strlen(s_base_url);
        while (n > 0 && s_base_url[n - 1] == '/') s_base_url[--n] = '\0';
        s_bearer_token[0] = '\0';
    }
}

const char *z_ink_space_api_base_url(void) {
    const char *env = getenv("ZONHAND_INKSPACE_URL");
    if (env && env[0]) return env;
    return s_base_url;
}

static void save_blob(const char *name, void *data, size_t sz, uint32_t crc_off) {
    char path[300], tmp[300];
    snprintf(path, sizeof(path), "%s/%s", z_store_root_dir(), name);
    snprintf(tmp, sizeof(tmp), "%s/%s.tmp", z_store_root_dir(), name);
    uint32_t crc = z_store_crc32(data, crc_off);
    memcpy((uint8_t *)data + crc_off, &crc, sizeof(crc));
    FILE *f = fopen(tmp, "wb");
    if (!f) return;
    size_t w = fwrite(data, 1, sz, f);
    fflush(f);
    fclose(f);
    if (w == sz) rename(tmp, path);
    else unlink(tmp);
}

static bool load_blob(const char *name, void *data, size_t sz, uint32_t crc_off, uint32_t magic) {
    char path[300];
    snprintf(path, sizeof(path), "%s/%s", z_store_root_dir(), name);
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    size_t r = fread(data, 1, sz, f);
    fclose(f);
    if (r != sz) return false;
    uint32_t m = 0, c = 0;
    memcpy(&m, data, sizeof(m));
    memcpy(&c, (const uint8_t *)data + crc_off, sizeof(c));
    return m == magic && z_store_crc32(data, crc_off) == c;
}

static void ensure_install_secret(void) {
    if (s_install_secret[0]) return;
    char path[300];
    snprintf(path, sizeof(path), "%s/install_secret.dat", z_store_root_dir());
    FILE *f = fopen(path, "rb");
    if (f) {
        size_t r = fread(s_install_secret, 1, sizeof(s_install_secret) - 1, f);
        fclose(f);
        if (r >= 16) {
            s_install_secret[r] = '\0';
            return;
        }
    }
    uint32_t a = (uint32_t)time(NULL) ^ 0xA5A51234u;
    uint32_t b = z_store_crc32(z_store_root_dir(), strlen(z_store_root_dir()));
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM) && !defined(ZONHAND_INK_HOST_TEST)
    a ^= esp_random();
    b ^= esp_random();
#else
    a ^= (uint32_t)getpid() * 2654435761u;
    b ^= (uint32_t)clock();
#endif
    snprintf(s_install_secret, sizeof(s_install_secret), "zn_%08x%08x", (unsigned)a, (unsigned)b);
    FILE *fw = fopen(path, "wb");
    if (fw) {
        fwrite(s_install_secret, 1, strlen(s_install_secret), fw);
        fclose(fw);
    }
}

void z_ink_space_api_init(void) {
    ensure_buffers();
    ensure_install_secret();
    if (s_feed_cache && !load_blob("ink_feed.bin", s_feed_cache, sizeof(*s_feed_cache),
                                   offsetof(z_feed_cache_t, crc32), Z_INK_CACHE_MAGIC)) {
        memset(s_feed_cache, 0, sizeof(*s_feed_cache));
        s_feed_cache->magic = Z_INK_CACHE_MAGIC;
        s_feed_cache->offline_snapshot = true;
    }
    if (s_outbox && !load_blob("ink_outbox.bin", s_outbox, sizeof(*s_outbox),
                               offsetof(z_outbox_queue_t, crc32), Z_INK_OUTBOX_MAGIC)) {
        memset(s_outbox, 0, sizeof(*s_outbox));
        s_outbox->magic = Z_INK_OUTBOX_MAGIC;
    }
    if (s_saved && !load_blob("ink_saved.bin", s_saved, sizeof(*s_saved),
                              offsetof(z_saved_books_t, crc32), Z_INK_SAVED_MAGIC)) {
        memset(s_saved, 0, sizeof(*s_saved));
        s_saved->magic = Z_INK_SAVED_MAGIC;
    }
}

const z_feed_cache_t *z_ink_space_feed_cache(void) {
    ensure_buffers();
    return s_feed_cache;
}

const z_outbox_queue_t *z_ink_space_outbox(void) {
    ensure_buffers();
    return s_outbox;
}

const z_saved_books_t *z_ink_space_saved_books(void) {
    ensure_buffers();
    return s_saved;
}

bool z_ink_space_is_book_saved(const char *book_ref) {
    ensure_buffers();
    if (!s_saved || !book_ref || !book_ref[0]) return false;
    for (uint16_t i = 0; i < s_saved->count && i < Z_INK_SAVED_MAX; ++i) {
        if (strcmp(s_saved->items[i].book_ref, book_ref) == 0) return true;
    }
    return false;
}

bool z_ink_space_toggle_save_book(const char *book_ref, const char *title, const char *author) {
    ensure_buffers();
    if (!s_saved || !book_ref || !book_ref[0]) return false;
    for (uint16_t i = 0; i < s_saved->count && i < Z_INK_SAVED_MAX; ++i) {
        if (strcmp(s_saved->items[i].book_ref, book_ref) == 0) {
            s_saved->items[i] = s_saved->items[s_saved->count - 1];
            s_saved->count--;
            save_blob("ink_saved.bin", s_saved, sizeof(*s_saved), offsetof(z_saved_books_t, crc32));
            return false;
        }
    }
    if (s_saved->count < Z_INK_SAVED_MAX) {
        z_saved_book_t *it = &s_saved->items[s_saved->count++];
        memset(it, 0, sizeof(*it));
        snprintf(it->book_ref, sizeof(it->book_ref), "%s", book_ref);
        if (title) snprintf(it->title, sizeof(it->title), "%s", title);
        if (author) snprintf(it->author, sizeof(it->author), "%s", author);
        it->saved_at_s = (uint64_t)time(NULL);
        save_blob("ink_saved.bin", s_saved, sizeof(*s_saved), offsetof(z_saved_books_t, crc32));
    }
    return true;
}

static bool outbox_has_idem(const char *idem) {
    if (!s_outbox || !idem || !idem[0]) return false;
    for (uint16_t i = 0; i < s_outbox->count && i < Z_INK_OUTBOX_MAX; ++i) {
        if (strcmp(s_outbox->entries[i].idempotency_key, idem) == 0 &&
            s_outbox->entries[i].state != Z_OUTBOX_REJECTED &&
            s_outbox->entries[i].state != Z_OUTBOX_DEAD_LETTER) {
            return true;
        }
    }
    return false;
}

static void outbox_compact_sent(void) {
    if (!s_outbox) return;
    uint16_t w = 0;
    for (uint16_t i = 0; i < s_outbox->count && i < Z_INK_OUTBOX_MAX; ++i) {
        if (s_outbox->entries[i].state != Z_OUTBOX_SENT) {
            s_outbox->entries[w++] = s_outbox->entries[i];
        }
    }
    s_outbox->count = w;
}

bool z_ink_space_enqueue_post(const char *title, const char *author, const char *isbn,
                              const char *category, z_post_book_status_t status,
                              const char *commentary, const char *display_name,
                              const char *idem_key_opt) {
    ensure_buffers();
    ensure_install_secret();
    if (!s_outbox || !title || !title[0] || !z_ink_validate_commentary(commentary)) return false;

    char alias[76];
    if (display_name && z_ink_validate_display_name(display_name)) {
        snprintf(alias, sizeof(alias), "%s", display_name);
    } else {
        snprintf(alias, sizeof(alias), "%s", z_ink_pick_drifting_alias(++s_local_seq));
    }

    char idem[72];
    if (idem_key_opt && idem_key_opt[0]) snprintf(idem, sizeof(idem), "%s", idem_key_opt);
    else snprintf(idem, sizeof(idem), "post:%s:%u:%u", s_install_secret, (unsigned)time(NULL), (unsigned)++s_local_seq);
    if (outbox_has_idem(idem)) return false;

    outbox_compact_sent();
    if (s_outbox->count >= Z_INK_OUTBOX_MAX) return false;

    z_outbox_entry_t *e = &s_outbox->entries[s_outbox->count++];
    memset(e, 0, sizeof(*e));
    snprintf(e->local_id, sizeof(e->local_id), "loc_%u", (unsigned)s_local_seq);
    e->type = Z_OUTBOX_CREATE_POST;
    snprintf(e->idempotency_key, sizeof(e->idempotency_key), "%s", idem);
    snprintf(e->book_title, sizeof(e->book_title), "%s", title);
    if (author) snprintf(e->book_author, sizeof(e->book_author), "%s", author);
    if (isbn) snprintf(e->isbn, sizeof(e->isbn), "%s", isbn);
    snprintf(e->category, sizeof(e->category), "%s", (category && category[0]) ? category : "văn học");
    e->status = status;
    snprintf(e->commentary, sizeof(e->commentary), "%s", commentary);
    snprintf(e->display_name, sizeof(e->display_name), "%s", alias);
    e->state = Z_OUTBOX_PENDING;

    /* Optimistically prepend into local feed cache for instant offline UX */
    if (s_feed_cache) {
        uint16_t lim = s_feed_cache->count < Z_INK_FEED_CACHE_MAX ? s_feed_cache->count : (Z_INK_FEED_CACHE_MAX - 1);
        for (int i = (int)lim; i > 0; --i) {
            s_feed_cache->posts[i] = s_feed_cache->posts[i - 1];
        }
        z_book_post_t local_p;
        memset(&local_p, 0, sizeof(local_p));
        snprintf(local_p.post_id, sizeof(local_p.post_id), "%s", e->local_id);
        z_ink_canonical_book_ref(e->isbn, e->book_title, e->book_author, local_p.book_ref, sizeof(local_p.book_ref));
        snprintf(local_p.title_snapshot, sizeof(local_p.title_snapshot), "%s", e->book_title);
        snprintf(local_p.author_snapshot, sizeof(local_p.author_snapshot), "%s", e->book_author);
        snprintf(local_p.category, sizeof(local_p.category), "%s", e->category);
        local_p.status = status;
        snprintf(local_p.commentary, sizeof(local_p.commentary), "%s", e->commentary);
        snprintf(local_p.display_name_snapshot, sizeof(local_p.display_name_snapshot), "%s", e->display_name);
        local_p.created_at_s = (uint64_t)time(NULL);
        local_p.is_own_local = true;
        local_p.content_version = 1;
        s_feed_cache->posts[0] = local_p;
        if (s_feed_cache->count < Z_INK_FEED_CACHE_MAX) s_feed_cache->count++;
        save_blob("ink_feed.bin", s_feed_cache, sizeof(*s_feed_cache), offsetof(z_feed_cache_t, crc32));
    }

    save_blob("ink_outbox.bin", s_outbox, sizeof(*s_outbox), offsetof(z_outbox_queue_t, crc32));
    return true;
}

bool z_ink_space_enqueue_like(const char *post_id, bool like) {
    ensure_buffers();
    ensure_install_secret();
    if (!s_outbox || !post_id || !post_id[0]) return false;
    char idem[72];
    snprintf(idem, sizeof(idem), "%s:%s:%s", like ? "like" : "unlike", s_install_secret, post_id);
    if (outbox_has_idem(idem)) return false;

    outbox_compact_sent();
    if (s_outbox->count >= Z_INK_OUTBOX_MAX) return false;
    z_outbox_entry_t *e = &s_outbox->entries[s_outbox->count++];
    memset(e, 0, sizeof(*e));
    snprintf(e->local_id, sizeof(e->local_id), "lk_%u", (unsigned)++s_local_seq);
    e->type = like ? Z_OUTBOX_LIKE : Z_OUTBOX_UNLIKE;
    snprintf(e->idempotency_key, sizeof(e->idempotency_key), "%s", idem);
    snprintf(e->target_id, sizeof(e->target_id), "%s", post_id);
    e->state = Z_OUTBOX_PENDING;

    if (s_feed_cache) {
        for (uint16_t i = 0; i < s_feed_cache->count; ++i) {
            if (strcmp(s_feed_cache->posts[i].post_id, post_id) == 0) {
                if (like && !s_feed_cache->posts[i].liked_by_me) {
                    s_feed_cache->posts[i].liked_by_me = true;
                    s_feed_cache->posts[i].like_count++;
                } else if (!like && s_feed_cache->posts[i].liked_by_me) {
                    s_feed_cache->posts[i].liked_by_me = false;
                    if (s_feed_cache->posts[i].like_count > 0) s_feed_cache->posts[i].like_count--;
                }
            }
        }
        save_blob("ink_feed.bin", s_feed_cache, sizeof(*s_feed_cache), offsetof(z_feed_cache_t, crc32));
    }

    save_blob("ink_outbox.bin", s_outbox, sizeof(*s_outbox), offsetof(z_outbox_queue_t, crc32));
    return true;
}

bool z_ink_space_enqueue_reaction(const char *post_id, z_post_reaction_t reaction) {
    ensure_buffers();
    ensure_install_secret();
    if (!s_outbox || !post_id || !post_id[0]) return false;
    char idem[72];
    snprintf(idem, sizeof(idem), "react:%s:%s:%u", s_install_secret, post_id, (unsigned)reaction);
    if (outbox_has_idem(idem)) return false;

    outbox_compact_sent();
    if (s_outbox->count >= Z_INK_OUTBOX_MAX) return false;
    z_outbox_entry_t *e = &s_outbox->entries[s_outbox->count++];
    memset(e, 0, sizeof(*e));
    snprintf(e->local_id, sizeof(e->local_id), "rx_%u", (unsigned)++s_local_seq);
    e->type = Z_OUTBOX_REACT;
    snprintf(e->idempotency_key, sizeof(e->idempotency_key), "%s", idem);
    snprintf(e->target_id, sizeof(e->target_id), "%s", post_id);
    e->reaction = (uint8_t)reaction;
    e->state = Z_OUTBOX_PENDING;

    if (s_feed_cache) {
        for (uint16_t i = 0; i < s_feed_cache->count; ++i) {
            if (strcmp(s_feed_cache->posts[i].post_id, post_id) == 0) {
                if (reaction == Z_REACT_WANT_TO_READ) s_feed_cache->posts[i].want_count++;
                else if (reaction == Z_REACT_FINISHED) s_feed_cache->posts[i].finished_count++;
                else s_feed_cache->posts[i].thanks_count++;
            }
        }
        save_blob("ink_feed.bin", s_feed_cache, sizeof(*s_feed_cache), offsetof(z_feed_cache_t, crc32));
    }
    save_blob("ink_outbox.bin", s_outbox, sizeof(*s_outbox), offsetof(z_outbox_queue_t, crc32));
    return true;
}

bool z_ink_space_enqueue_report(const char *post_id, const char *reason) {
    ensure_buffers();
    ensure_install_secret();
    if (!s_outbox || !post_id || !post_id[0]) return false;
    char idem[72];
    snprintf(idem, sizeof(idem), "rep:%s:%s", s_install_secret, post_id);
    if (outbox_has_idem(idem)) return false;

    outbox_compact_sent();
    if (s_outbox->count >= Z_INK_OUTBOX_MAX) return false;
    z_outbox_entry_t *e = &s_outbox->entries[s_outbox->count++];
    memset(e, 0, sizeof(*e));
    snprintf(e->local_id, sizeof(e->local_id), "rp_%u", (unsigned)++s_local_seq);
    e->type = Z_OUTBOX_REPORT;
    snprintf(e->idempotency_key, sizeof(e->idempotency_key), "%s", idem);
    snprintf(e->target_id, sizeof(e->target_id), "%s", post_id);
    snprintf(e->commentary, sizeof(e->commentary), "%s", (reason && reason[0]) ? reason : "spam");
    e->state = Z_OUTBOX_PENDING;
    save_blob("ink_outbox.bin", s_outbox, sizeof(*s_outbox), offsetof(z_outbox_queue_t, crc32));
    return true;
}

bool z_ink_space_enqueue_delete(const char *post_id) {
    ensure_buffers();
    ensure_install_secret();
    if (!s_outbox || !post_id || !post_id[0]) return false;
    outbox_compact_sent();
    if (s_outbox->count >= Z_INK_OUTBOX_MAX) return false;
    z_outbox_entry_t *e = &s_outbox->entries[s_outbox->count++];
    memset(e, 0, sizeof(*e));
    snprintf(e->local_id, sizeof(e->local_id), "del_%u", (unsigned)++s_local_seq);
    e->type = Z_OUTBOX_DELETE_POST;
    snprintf(e->idempotency_key, sizeof(e->idempotency_key), "del:%s:%s", s_install_secret, post_id);
    snprintf(e->target_id, sizeof(e->target_id), "%s", post_id);
    e->state = Z_OUTBOX_PENDING;
    save_blob("ink_outbox.bin", s_outbox, sizeof(*s_outbox), offsetof(z_outbox_queue_t, crc32));
    return true;
}

/* ---- Bounded HTTP transport (ESP-IDF esp_http_client vs host libcurl) ---- */
typedef struct {
    char *buf;
    size_t len;
    size_t cap;
} http_resp_t;

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM) && !defined(ZONHAND_INK_HOST_TEST)
static int do_http_req(const char *method, const char *url, const char *body,
                       const char *idem_key, char *out_buf, size_t out_cap, size_t *out_len) {
    if (out_len) *out_len = 0;
    esp_http_client_config_t cfg = {
        .url = url,
        .timeout_ms = 8000,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) return -1;
    esp_http_client_method_t m = HTTP_METHOD_GET;
    if (strcmp(method, "POST") == 0) m = HTTP_METHOD_POST;
    else if (strcmp(method, "DELETE") == 0) m = HTTP_METHOD_DELETE;
    esp_http_client_set_method(client, m);
    esp_http_client_set_header(client, "Content-Type", "application/json");
    if (s_bearer_token[0]) {
        char auth[160];
        snprintf(auth, sizeof(auth), "Bearer %s", s_bearer_token);
        esp_http_client_set_header(client, "Authorization", auth);
    }
    if (idem_key && idem_key[0]) {
        esp_http_client_set_header(client, "Idempotency-Key", idem_key);
    }
    size_t blen = body ? strlen(body) : 0;
    if (esp_http_client_open(client, (int)blen) != ESP_OK) {
        esp_http_client_cleanup(client);
        return -1;
    }
    if (blen > 0) esp_http_client_write(client, body, (int)blen);
    esp_http_client_fetch_headers(client);
    int status = esp_http_client_get_status_code(client);
    size_t total = 0;
    if (out_buf && out_cap > 1) {
        while (total + 1 < out_cap) {
            int r = esp_http_client_read(client, out_buf + total, (int)(out_cap - 1 - total));
            if (r <= 0) break;
            total += (size_t)r;
        }
        out_buf[total] = '\0';
    }
    if (out_len) *out_len = total;
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return status;
}
#else
static size_t curl_write_cb(void *ptr, size_t size, size_t nmemb, void *userdata) {
    http_resp_t *r = (http_resp_t *)userdata;
    size_t add = size * nmemb;
    if (r->len + add >= r->cap) {
        add = (r->cap > r->len + 1) ? (r->cap - r->len - 1) : 0;
    }
    if (add > 0) {
        memcpy(r->buf + r->len, ptr, add);
        r->len += add;
        r->buf[r->len] = '\0';
    }
    return size * nmemb;
}

static int do_http_req(const char *method, const char *url, const char *body,
                       const char *idem_key, char *out_buf, size_t out_cap, size_t *out_len) {
    if (out_len) *out_len = 0;
    CURL *curl = curl_easy_init();
    if (!curl) return -1;
    http_resp_t resp = {.buf = out_buf, .len = 0, .cap = out_cap};
    if (out_buf && out_cap > 0) out_buf[0] = '\0';

    struct curl_slist *hdrs = NULL;
    hdrs = curl_slist_append(hdrs, "Content-Type: application/json");
    if (s_bearer_token[0]) {
        char auth[160];
        snprintf(auth, sizeof(auth), "Authorization: Bearer %s", s_bearer_token);
        hdrs = curl_slist_append(hdrs, auth);
    }
    if (idem_key && idem_key[0]) {
        char ik[100];
        snprintf(ik, sizeof(ik), "Idempotency-Key: %s", idem_key);
        hdrs = curl_slist_append(hdrs, ik);
    }

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdrs);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 8L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &resp);
    if (strcmp(method, "POST") == 0) {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body ? body : "{}");
    } else if (strcmp(method, "DELETE") == 0) {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "DELETE");
    }

    CURLcode rc = curl_easy_perform(curl);
    long status = -1;
    if (rc == CURLE_OK) curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    if (out_len) *out_len = resp.len;
    curl_slist_free_all(hdrs);
    curl_easy_cleanup(curl);
    return (int)status;
}
#endif

static bool ensure_bootstrapped(char *scratch, size_t scratch_cap) {
    if (s_bearer_token[0]) return true;
    ensure_install_secret();
    char url[320];
    snprintf(url, sizeof(url), "%s/v1/bootstrap", z_ink_space_api_base_url());
    char body[160];
    snprintf(body, sizeof(body), "{\"installation_secret\":\"%s\",\"display_name\":\"Một người đọc\"}",
             s_install_secret);
    size_t rlen = 0;
    int st = do_http_req("POST", url, body, NULL, scratch, scratch_cap, &rlen);
    if (st >= 200 && st < 300 && rlen > 0) {
        cJSON *root = cJSON_ParseWithLength(scratch, rlen);
        const cJSON *tok = root ? cJSON_GetObjectItemCaseSensitive(root, "token") : NULL;
        if (cJSON_IsString(tok) && tok->valuestring) {
            snprintf(s_bearer_token, sizeof(s_bearer_token), "%s", tok->valuestring);
        }
        cJSON_Delete(root);
    }
    return s_bearer_token[0] != '\0';
}

z_ink_sync_status_t z_ink_space_sync_and_fetch(z_feed_mode_t mode, const char *cursor,
                                               const char *book_ref_filter, bool fetch_feed) {
    ensure_buffers();
    z_ink_sync_status_t status = {0};
    if (z_reading_engine_is_reader_foreground()) {
        status.skipped_reader_active = true;
        status.using_cached_offline = true;
        snprintf(status.status_msg, sizeof(status.status_msg), "Tạm dừng đồng bộ khi đang đọc sách");
        return status;
    }

    char *scratch = (char *)malloc(Z_INK_MAX_RESP_BYTES + 1u);
    if (!scratch) return status;

    if (!ensure_bootstrapped(scratch, Z_INK_MAX_RESP_BYTES)) {
        free(scratch);
        if (s_feed_cache) s_feed_cache->offline_snapshot = true;
        status.using_cached_offline = true;
        status.outbox_pending = s_outbox ? s_outbox->count : 0;
        snprintf(status.status_msg, sizeof(status.status_msg), "Không gian Mực — bản đã lưu");
        return status;
    }

    /* Flush outbox entries with <= 2 retries per sync cycle */
    if (s_outbox) {
        for (uint16_t i = 0; i < s_outbox->count; ++i) {
            z_outbox_entry_t *e = &s_outbox->entries[i];
            if (e->state != Z_OUTBOX_PENDING) continue;
            char url[384];
            char body[1024];
            const char *method = "POST";
            body[0] = '\0';

            if (e->type == Z_OUTBOX_CREATE_POST) {
                snprintf(url, sizeof(url), "%s/v1/posts", z_ink_space_api_base_url());
                cJSON *obj = cJSON_CreateObject();
                cJSON_AddStringToObject(obj, "title", e->book_title);
                cJSON_AddStringToObject(obj, "author", e->book_author);
                cJSON_AddStringToObject(obj, "isbn", e->isbn);
                cJSON_AddStringToObject(obj, "category", e->category);
                cJSON_AddStringToObject(obj, "status", e->status == Z_BOOK_STATUS_FINISHED ? "finished" : "currently_reading");
                cJSON_AddStringToObject(obj, "commentary", e->commentary);
                cJSON_AddStringToObject(obj, "display_name", e->display_name);
                char *printed = cJSON_PrintUnformatted(obj);
                if (printed) {
                    snprintf(body, sizeof(body), "%s", printed);
                    cJSON_free(printed);
                }
                cJSON_Delete(obj);
            } else if (e->type == Z_OUTBOX_LIKE || e->type == Z_OUTBOX_UNLIKE) {
                method = (e->type == Z_OUTBOX_LIKE) ? "POST" : "DELETE";
                snprintf(url, sizeof(url), "%s/v1/posts/%s/like", z_ink_space_api_base_url(), e->target_id);
            } else if (e->type == Z_OUTBOX_REACT) {
                static const char *const k_r[] = {"want_to_read", "finished", "thanks_rec"};
                snprintf(url, sizeof(url), "%s/v1/posts/%s/react", z_ink_space_api_base_url(), e->target_id);
                snprintf(body, sizeof(body), "{\"reaction\":\"%s\"}", k_r[e->reaction % 3u]);
            } else if (e->type == Z_OUTBOX_REPORT) {
                snprintf(url, sizeof(url), "%s/v1/posts/%s/report", z_ink_space_api_base_url(), e->target_id);
                snprintf(body, sizeof(body), "{\"reason\":\"%s\"}", e->commentary);
            } else if (e->type == Z_OUTBOX_DELETE_POST) {
                method = "DELETE";
                snprintf(url, sizeof(url), "%s/v1/posts/%s", z_ink_space_api_base_url(), e->target_id);
            }

            size_t rlen = 0;
            int code = -1;
            for (int attempt = 0; attempt < 2; ++attempt) {
                code = do_http_req(method, url, body[0] ? body : NULL,
                                   e->idempotency_key, scratch, Z_INK_MAX_RESP_BYTES, &rlen);
                if (code >= 200) break;
            }

            if (code >= 200 && code < 300) {
                e->state = Z_OUTBOX_SENT;
                status.outbox_sent++;
            } else if (code >= 400 && code < 500 && code != 429) {
                e->state = Z_OUTBOX_REJECTED;
            } else {
                e->attempts++;
                if (e->attempts >= 3) e->state = Z_OUTBOX_DEAD_LETTER;
            }
        }
        outbox_compact_sent();
        save_blob("ink_outbox.bin", s_outbox, sizeof(*s_outbox), offsetof(z_outbox_queue_t, crc32));
        for (uint16_t i = 0; i < s_outbox->count; ++i) {
            if (s_outbox->entries[i].state == Z_OUTBOX_PENDING) status.outbox_pending++;
            else if (s_outbox->entries[i].state == Z_OUTBOX_DEAD_LETTER) status.outbox_dead_letter++;
        }
    }

    if (fetch_feed && s_feed_cache) {
        static const char *const k_modes[] = {"new", "liked", "random", "category"};
        char url[384];
        if (book_ref_filter && book_ref_filter[0]) {
            snprintf(url, sizeof(url), "%s/v1/books/%s/posts?limit=%u",
                     z_ink_space_api_base_url(), book_ref_filter, (unsigned)Z_INK_FEED_PAGE_LIMIT);
        } else {
            snprintf(url, sizeof(url), "%s/v1/feed?mode=%s&limit=%u%s%s",
                     z_ink_space_api_base_url(), k_modes[mode % 4u],
                     (unsigned)Z_INK_FEED_PAGE_LIMIT,
                     (cursor && cursor[0]) ? "&cursor=" : "",
                     (cursor && cursor[0]) ? cursor : "");
        }
        size_t rlen = 0;
        int code = do_http_req("GET", url, NULL, NULL, scratch, Z_INK_MAX_RESP_BYTES, &rlen);
        if (code == 200 && rlen > 0) {
            z_book_post_t page_posts[Z_INK_FEED_PAGE_LIMIT];
            size_t cnt = 0;
            char next_cur[64] = {0};
            if (z_ink_parse_feed_json(scratch, rlen, page_posts, Z_INK_FEED_PAGE_LIMIT,
                                      &cnt, next_cur, sizeof(next_cur))) {
                s_feed_cache->count = (uint16_t)cnt;
                for (size_t i = 0; i < cnt; ++i) s_feed_cache->posts[i] = page_posts[i];
                snprintf(s_feed_cache->next_cursor, sizeof(s_feed_cache->next_cursor), "%s", next_cur);
                s_feed_cache->offline_snapshot = false;
                save_blob("ink_feed.bin", s_feed_cache, sizeof(*s_feed_cache), offsetof(z_feed_cache_t, crc32));
                status.online_ok = true;
                snprintf(status.status_msg, sizeof(status.status_msg), "Đã cập nhật Không gian Mực (%zu tin)", cnt);
            }
        }
    } else {
        status.online_ok = true;
    }

    if (!status.online_ok) {
        if (s_feed_cache) s_feed_cache->offline_snapshot = true;
        status.using_cached_offline = true;
        snprintf(status.status_msg, sizeof(status.status_msg), "Không gian Mực — bản đã lưu");
    }

    free(scratch);
    return status;
}

size_t z_ink_space_book_posts(const char *book_ref, z_book_post_t *out, size_t max_out) {
    ensure_buffers();
    if (!s_feed_cache || !book_ref || !book_ref[0] || !out || max_out == 0) return 0;
    size_t n = 0;
    for (uint16_t i = 0; i < s_feed_cache->count && n < max_out; ++i) {
        if (strcmp(s_feed_cache->posts[i].book_ref, book_ref) == 0) {
            out[n++] = s_feed_cache->posts[i];
        }
    }
    return n;
}
