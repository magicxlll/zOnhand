/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 */

#include "zhub_client.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "read_pico_transfer.h"
#else
#include <curl/curl.h>
#endif

static const char *TAG = "zhub";

#ifdef ZONHAND_SIM
#define ZHUB_DEFAULT_CLOUD_URL "http://127.0.0.1:8787"
#else
#define ZHUB_DEFAULT_CLOUD_URL "https://hub.zit.io.vn"
#endif
#define ZHUB_DEFAULT_LAN_URL "http://192.168.1.100:8080"

#define ZHUB_NVS_NS "zhub"
#define ZHUB_JSON_CAP (512u * 1024u)
#define ZHUB_CHUNK_SIZE 8192u

static bool s_cfg_loaded = false;
static zhub_mode_t s_mode = ZHUB_MODE_CLOUD;
static char s_cloud_url[ZHUB_URL_MAX] = ZHUB_DEFAULT_CLOUD_URL;
static char s_lan_url[ZHUB_URL_MAX] = ZHUB_DEFAULT_LAN_URL;

static void set_err(char *err_msg, size_t err_cap, const char *msg) {
    if (err_msg && err_cap > 0) {
        snprintf(err_msg, err_cap, "%s", msg ? msg : "");
    }
}

static void trim_trailing_slashes(char *url) {
    if (!url) return;
    size_t n = strlen(url);
    while (n > 0 && url[n - 1] == '/') {
        url[--n] = '\0';
    }
}

static bool valid_http_url(const char *url) {
    if (!url || !url[0]) return false;
    return strncasecmp(url, "http://", 7) == 0 || strncasecmp(url, "https://", 8) == 0;
}

static void cfg_ensure_loaded(void) {
    if (s_cfg_loaded) return;
    s_cfg_loaded = true;
    nvs_handle_t h = 0;
    if (nvs_open(ZHUB_NVS_NS, NVS_READONLY, &h) != ESP_OK) return;
    uint8_t m = 0;
    if (nvs_get_u8(h, "mode", &m) == ESP_OK && m <= ZHUB_MODE_LAN) {
        s_mode = (zhub_mode_t)m;
    }
    char buf[ZHUB_URL_MAX];
    size_t len = sizeof(buf);
    if (nvs_get_str(h, "base_url", buf, &len) == ESP_OK && valid_http_url(buf)) {
        snprintf(s_cloud_url, sizeof(s_cloud_url), "%s", buf);
        trim_trailing_slashes(s_cloud_url);
    }
    len = sizeof(buf);
    if (nvs_get_str(h, "lan_url", buf, &len) == ESP_OK && valid_http_url(buf)) {
        snprintf(s_lan_url, sizeof(s_lan_url), "%s", buf);
        trim_trailing_slashes(s_lan_url);
    }
    nvs_close(h);
}

static esp_err_t cfg_save_u8(const char *key, uint8_t val) {
    nvs_handle_t h = 0;
    esp_err_t err = nvs_open(ZHUB_NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_u8(h, key, val);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

static esp_err_t cfg_save_str(const char *key, const char *val) {
    nvs_handle_t h = 0;
    esp_err_t err = nvs_open(ZHUB_NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_str(h, key, val);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

zhub_mode_t zhub_get_mode(void) {
    cfg_ensure_loaded();
    return s_mode;
}

esp_err_t zhub_set_mode(zhub_mode_t mode) {
    cfg_ensure_loaded();
    if (mode != ZHUB_MODE_CLOUD && mode != ZHUB_MODE_LAN) return ESP_ERR_INVALID_ARG;
    s_mode = mode;
    esp_err_t err = cfg_save_u8("mode", (uint8_t)mode);
    return (err == ESP_ERR_NVS_NOT_INITIALIZED) ? ESP_OK : err;
}

const char *zhub_get_base_url(void) {
    cfg_ensure_loaded();
    return s_cloud_url;
}

esp_err_t zhub_set_base_url(const char *url) {
    cfg_ensure_loaded();
    if (!url || !url[0]) {
        snprintf(s_cloud_url, sizeof(s_cloud_url), "%s", ZHUB_DEFAULT_CLOUD_URL);
    } else if (!valid_http_url(url)) {
        return ESP_ERR_INVALID_ARG;
    } else {
        snprintf(s_cloud_url, sizeof(s_cloud_url), "%s", url);
        trim_trailing_slashes(s_cloud_url);
    }
    esp_err_t err = cfg_save_str("base_url", s_cloud_url);
    return (err == ESP_ERR_NVS_NOT_INITIALIZED) ? ESP_OK : err;
}

const char *zhub_get_lan_url(void) {
    cfg_ensure_loaded();
    return s_lan_url;
}

esp_err_t zhub_set_lan_url(const char *url) {
    cfg_ensure_loaded();
    if (!url || !url[0]) {
        snprintf(s_lan_url, sizeof(s_lan_url), "%s", ZHUB_DEFAULT_LAN_URL);
    } else if (!valid_http_url(url)) {
        return ESP_ERR_INVALID_ARG;
    } else {
        snprintf(s_lan_url, sizeof(s_lan_url), "%s", url);
        trim_trailing_slashes(s_lan_url);
    }
    esp_err_t err = cfg_save_str("lan_url", s_lan_url);
    return (err == ESP_ERR_NVS_NOT_INITIALIZED) ? ESP_OK : err;
}

const char *zhub_active_base_url(void) {
    cfg_ensure_loaded();
    return (s_mode == ZHUB_MODE_LAN) ? s_lan_url : s_cloud_url;
}

/* ---- URL & String Helpers ---- */
static void url_encode(const char *src, char *dst, size_t dst_cap) {
    if (!dst || !dst_cap) return;
    size_t o = 0;
    static const char hex[] = "0123456789ABCDEF";
    for (size_t i = 0; src && src[i] && o + 4 < dst_cap; ++i) {
        unsigned char c = (unsigned char)src[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            dst[o++] = (char)c;
        } else {
            dst[o++] = '%';
            dst[o++] = hex[(c >> 4) & 0x0F];
            dst[o++] = hex[c & 0x0F];
        }
    }
    dst[o] = '\0';
}

static void resolve_url(const char *base, const char *path_or_url, char *out, size_t out_cap) {
    if (!out || !out_cap) return;
    out[0] = '\0';
    if (!path_or_url || !path_or_url[0]) return;
    if (valid_http_url(path_or_url)) {
        snprintf(out, out_cap, "%s", path_or_url);
        return;
    }
    if (!base || !base[0]) base = zhub_active_base_url();
    if (path_or_url[0] == '/') {
        snprintf(out, out_cap, "%s%s", base, path_or_url);
    } else {
        snprintf(out, out_cap, "%s/%s", base, path_or_url);
    }
}

static void copy_json_str(const cJSON *obj, const char *key, char *dst, size_t cap) {
    if (!dst || !cap) return;
    dst[0] = '\0';
    if (!obj) return;
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (cJSON_IsString(item) && item->valuestring) {
        snprintf(dst, cap, "%s", item->valuestring);
    }
}

static void *psram_alloc(size_t size) {
    void *p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = malloc(size);
    return p;
}

static void *psram_realloc(void *ptr, size_t size) {
    void *p = heap_caps_realloc(ptr, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = realloc(ptr, size);
    return p;
}

/* ---- Dual-Transport HTTP Layer ---- */
typedef struct {
    uint8_t *data;
    size_t len;
    size_t cap;
    size_t max_cap;
    bool overflow;
} http_mem_buf_t;

static bool mem_buf_append(http_mem_buf_t *b, const void *chunk, size_t n) {
    if (!b || !chunk || n == 0) return true;
    if (b->len + n + 1 > b->max_cap) {
        b->overflow = true;
        return false;
    }
    if (b->len + n + 1 > b->cap) {
        size_t new_cap = b->cap ? b->cap * 2u : 16384u;
        while (new_cap < b->len + n + 1) {
            if (new_cap >= b->max_cap) { new_cap = b->max_cap; break; }
            new_cap *= 2u;
        }
        if (new_cap > b->max_cap) new_cap = b->max_cap;
        uint8_t *nb = (uint8_t *)psram_realloc(b->data, new_cap);
        if (!nb) return false;
        b->data = nb;
        b->cap = new_cap;
    }
    memcpy(b->data + b->len, chunk, n);
    b->len += n;
    b->data[b->len] = '\0';
    return true;
}

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)

static esp_err_t zhub_acquire_network(bool *started_by_us, char *err_msg, size_t err_cap) {
    *started_by_us = false;
    read_pico_transfer_status_t st = {0};
    read_pico_transfer_get_status(&st);
    if (st.mode == READ_PICO_TRANSFER_MODE_STA && st.network_ready) return ESP_OK;
    if (st.state == READ_PICO_TRANSFER_UPLOADING) {
        set_err(err_msg, err_cap, "Đang truyền tệp qua WiFi");
        return ESP_ERR_INVALID_STATE;
    }

    char ssid[33] = {0};
    bool configured = false;
    if (read_pico_transfer_get_saved_wifi(ssid, &configured) != ESP_OK || !configured || !ssid[0]) {
        set_err(err_msg, err_cap, "Chưa cấu hình mạng WiFi");
        return ESP_ERR_NOT_FOUND;
    }
    esp_err_t err = read_pico_transfer_preempt_for_network();
    if (err != ESP_OK) {
        set_err(err_msg, err_cap, "WiFi đang bận hoặc không thể bật");
        return err;
    }
    *started_by_us = true;
    int64_t deadline = esp_timer_get_time() + 5000000LL;
    while (esp_timer_get_time() < deadline) {
        read_pico_transfer_service_poll();
        read_pico_transfer_get_status(&st);
        if (st.network_ready) {
            uint32_t utc = 0;
            (void)read_pico_transfer_sync_time_online(&utc);
            return ESP_OK;
        }
        if (st.state == READ_PICO_TRANSFER_ERROR || st.state == READ_PICO_TRANSFER_STOPPED) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    read_pico_transfer_stop();
    *started_by_us = false;
    set_err(err_msg, err_cap, "Không kết nối được WiFi");
    return (st.state == READ_PICO_TRANSFER_ERROR && st.last_error != ESP_OK)
           ? st.last_error : ESP_ERR_TIMEOUT;
}

static void zhub_release_network(bool started_by_us) {
    if (started_by_us) read_pico_transfer_stop();
}

static esp_err_t http_mem_event(esp_http_client_event_t *evt) {
    if (evt->event_id == HTTP_EVENT_ON_DATA && evt->user_data && evt->data && evt->data_len > 0) {
        http_mem_buf_t *b = (http_mem_buf_t *)evt->user_data;
        if (!mem_buf_append(b, evt->data, (size_t)evt->data_len)) {
            return ESP_ERR_NO_MEM;
        }
    }
    return ESP_OK;
}

static esp_err_t http_get_buffer(const char *url, uint8_t **out_data, size_t *out_len,
                                 size_t max_bytes, int *out_status,
                                 char *err_msg, size_t err_cap) {
    bool started_wifi = false;
    esp_err_t err = zhub_acquire_network(&started_wifi, err_msg, err_cap);
    if (err != ESP_OK) return err;

    http_mem_buf_t rx = { .data = NULL, .len = 0, .cap = 0, .max_cap = max_bytes };
    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_GET,
        .timeout_ms = 6000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .event_handler = http_mem_event,
        .user_data = &rx,
        .buffer_size = 4096,
        .buffer_size_tx = 1024,
        .max_redirection_count = 4,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) {
        zhub_release_network(started_wifi);
        set_err(err_msg, err_cap, "Thiếu bộ nhớ khởi tạo HTTP");
        return ESP_ERR_NO_MEM;
    }
    esp_http_client_set_header(client, "User-Agent", "zOnhandOS/2.0 (Metalio47; ESP32-S31)");
    esp_http_client_set_header(client, "Accept", "application/json, application/atom+xml, */*");

    err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    zhub_release_network(started_wifi);

    if (out_status) *out_status = status;
    if (err != ESP_OK || rx.overflow) {
        free(rx.data);
        set_err(err_msg, err_cap, rx.overflow ? "Phản hồi quá lớn" : "Không kết nối được máy chủ");
        return err != ESP_OK ? err : ESP_ERR_NO_MEM;
    }
    *out_data = rx.data;
    *out_len = rx.len;
    return ESP_OK;
}

#else /* ZONHAND_SIM / POSIX libcurl */

static size_t curl_mem_write_cb(void *contents, size_t size, size_t nmemb, void *userp) {
    size_t total = size * nmemb;
    http_mem_buf_t *b = (http_mem_buf_t *)userp;
    if (!mem_buf_append(b, contents, total)) return 0;
    return total;
}

static esp_err_t http_get_buffer(const char *url, uint8_t **out_data, size_t *out_len,
                                 size_t max_bytes, int *out_status,
                                 char *err_msg, size_t err_cap) {
#if defined(ZONHAND_SIM) && !defined(ZONHAND_HOST_TEST)
    extern bool sim_net_is_online(void);
    if (!sim_net_is_online()) {
        if (out_status) *out_status = 0;
        set_err(err_msg, err_cap, "Chưa bật WiFi (chế độ ngoại tuyến)");
        return ESP_ERR_INVALID_STATE;
    }
#endif
    CURL *curl = curl_easy_init();
    if (!curl) {
        set_err(err_msg, err_cap, "Không khởi tạo được libcurl");
        return ESP_ERR_NO_MEM;
    }
    http_mem_buf_t rx = { .data = NULL, .len = 0, .cap = 0, .max_cap = max_bytes };
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 4L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 6000L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 4000L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "zOnhandOS/2.0 (Sim)");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_mem_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &rx);

    CURLcode res = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(curl);

    if (out_status) *out_status = (int)code;
    if (res != CURLE_OK || rx.overflow) {
        free(rx.data);
        if (rx.overflow) set_err(err_msg, err_cap, "Dữ liệu vượt giới hạn bộ nhớ");
        else set_err(err_msg, err_cap, "Lỗi kết nối máy chủ");
        return ESP_FAIL;
    }
    *out_data = rx.data;
    *out_len = rx.len;
    return ESP_OK;
}

#endif

static esp_err_t fetch_json(const char *url, cJSON **out_root, int *out_status,
                            char *err_msg, size_t err_cap) {
    uint8_t *buf = NULL;
    size_t len = 0;
    int status = 0;
    esp_err_t err = http_get_buffer(url, &buf, &len, ZHUB_JSON_CAP, &status, err_msg, err_cap);
    if (out_status) *out_status = status;
    if (err != ESP_OK) return err;
    if (!buf || len == 0) {
        free(buf);
        set_err(err_msg, err_cap, "Phản hồi rỗng từ máy chủ");
        return ESP_FAIL;
    }
    cJSON *root = cJSON_ParseWithLength((const char *)buf, len);
    free(buf);
    if (!root) {
        set_err(err_msg, err_cap, "Dữ liệu không phải JSON hợp lệ");
        return ESP_FAIL;
    }
    if (status >= 400) {
        const cJSON *err_obj = cJSON_GetObjectItemCaseSensitive(root, "error");
        const cJSON *msg = err_obj ? cJSON_GetObjectItemCaseSensitive(err_obj, "message") : NULL;
        if (cJSON_IsString(msg) && msg->valuestring) {
            set_err(err_msg, err_cap, msg->valuestring);
        } else {
            char tmp[64];
            snprintf(tmp, sizeof(tmp), "Máy chủ trả mã lỗi HTTP %d", status);
            set_err(err_msg, err_cap, tmp);
        }
        cJSON_Delete(root);
        return ESP_FAIL;
    }
    *out_root = root;
    return ESP_OK;
}

/* ---- Minimal OPDS XML Fallback for Plan C LAN Z-Truyen ---- */
static void xml_strip_into(const char *s, size_t n, char *dst, size_t cap) {
    if (!dst || !cap) return;
    size_t o = 0;
    bool sp = true;
    for (size_t i = 0; i < n && o + 1 < cap; ++i) {
        if (s[i] == '<') {
            while (i < n && s[i] != '>') ++i;
            continue;
        }
        char c = s[i];
        if (c == '\r' || c == '\n' || c == '\t' || c == ' ') {
            if (!sp) { dst[o++] = ' '; sp = true; }
        } else {
            dst[o++] = c;
            sp = false;
        }
    }
    while (o > 0 && dst[o - 1] == ' ') --o;
    dst[o] = '\0';
}

static bool xml_find_tag(const char *start, const char *end, const char *tag, char *out, size_t cap) {
    char open_pat[32], close_pat[32];
    snprintf(open_pat, sizeof(open_pat), "<%s", tag);
    snprintf(close_pat, sizeof(close_pat), "</%s>", tag);
    const char *p = start;
    while (p && p < end) {
        const char *hit = strstr(p, open_pat);
        if (!hit || hit >= end) return false;
        char next = hit[strlen(open_pat)];
        if (next != '>' && next != ' ' && next != '\t') { p = hit + 1; continue; }
        const char *gt = strchr(hit, '>');
        if (!gt || gt >= end) return false;
        const char *cl = strstr(gt + 1, close_pat);
        if (!cl || cl > end) return false;
        xml_strip_into(gt + 1, (size_t)(cl - (gt + 1)), out, cap);
        return true;
    }
    return false;
}

static void parse_opds_books_fallback(const char *base, const char *xml, zhub_book_list_t *out) {
    const char *p = xml;
    while (p && out->count < ZHUB_MAX_BOOKS) {
        const char *e0 = strstr(p, "<entry");
        if (!e0) break;
        const char *e1 = strstr(e0, "</entry>");
        if (!e1) break;
        zhub_book_item_t *b = &out->items[out->count];
        memset(b, 0, sizeof(*b));
        (void)xml_find_tag(e0, e1, "id", b->id, sizeof(b->id));
        (void)xml_find_tag(e0, e1, "title", b->title, sizeof(b->title));
        (void)xml_find_tag(e0, e1, "name", b->author, sizeof(b->author));
        if (!b->author[0]) snprintf(b->author, sizeof(b->author), "Z-Truyen LAN");
        (void)xml_find_tag(e0, e1, "summary", b->summary, sizeof(b->summary));
        snprintf(b->kind, sizeof(b->kind), "novel");
        const char *lp = e0;
        while ((lp = strstr(lp, "<link")) != NULL && lp < e1) {
            const char *lend = strchr(lp, '>');
            if (!lend || lend > e1) break;
            const char *href = strstr(lp, "href=");
            if (href && href < lend) {
                char q = href[5];
                if (q == '"' || q == '\'') {
                    const char *v0 = href + 6;
                    const char *v1 = strchr(v0, q);
                    if (v1 && v1 < lend) {
                        char raw[256];
                        size_t rlen = (size_t)(v1 - v0);
                        if (rlen >= sizeof(raw)) rlen = sizeof(raw) - 1;
                        memcpy(raw, v0, rlen);
                        raw[rlen] = '\0';
                        if (!b->url[0]) resolve_url(base, raw, b->url, sizeof(b->url));
                    }
                }
            }
            lp = lend + 1;
        }
        if (b->title[0]) ++out->count;
        p = e1 + 8;
    }
    out->total = (int)out->count;
}

/* ---- Public API Implementations ---- */

esp_err_t zhub_fetch_sources(zhub_source_list_t *out, char *err_msg, size_t err_cap) {
    if (!out) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    set_err(err_msg, err_cap, "");

    char url[320];
    snprintf(url, sizeof(url), "%s/api/eink/sources", zhub_active_base_url());
    cJSON *root = NULL;
    int status = 0;
    esp_err_t err = fetch_json(url, &root, &status, err_msg, err_cap);
    if (err != ESP_OK) {
        if (zhub_get_mode() == ZHUB_MODE_LAN && status == 404) {
            /* Direct Z-Truyen shelf_server without /api/eink/sources */
            zhub_source_t *s = &out->items[0];
            snprintf(s->id, sizeof(s->id), "ztruyen_lan");
            snprintf(s->name, sizeof(s->name), "Z-Truyen LAN (OPDS)");
            snprintf(s->type, sizeof(s->type), "opds");
            snprintf(s->kind, sizeof(s->kind), "novel+comic");
            snprintf(s->description, sizeof(s->description), "Kệ sách LAN trực tiếp qua Plan C");
            s->enabled = true;
            out->count = 1;
            set_err(err_msg, err_cap, "");
            return ESP_OK;
        }
        return err;
    }
    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(root, "sources");
    if (cJSON_IsArray(arr)) {
        const cJSON *el = NULL;
        cJSON_ArrayForEach(el, arr) {
            if (out->count >= ZHUB_MAX_SOURCES) break;
            if (!cJSON_IsObject(el)) continue;
            zhub_source_t *s = &out->items[out->count];
            copy_json_str(el, "id", s->id, sizeof(s->id));
            copy_json_str(el, "name", s->name, sizeof(s->name));
            copy_json_str(el, "type", s->type, sizeof(s->type));
            copy_json_str(el, "kind", s->kind, sizeof(s->kind));
            copy_json_str(el, "description", s->description, sizeof(s->description));
            const cJSON *en = cJSON_GetObjectItemCaseSensitive(el, "enabled");
            s->enabled = cJSON_IsBool(en) ? cJSON_IsTrue(en) : true;
            if (s->id[0]) ++out->count;
        }
    }
    cJSON_Delete(root);
    return ESP_OK;
}

esp_err_t zhub_fetch_books(const char *source, const char *tab, const char *query,
                           int page, zhub_book_list_t *out, char *err_msg, size_t err_cap) {
    if (!out) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    set_err(err_msg, err_cap, "");

    const char *src = (source && source[0]) ? source : "demo_ztruyen";
    const char *tb = (tab && tab[0]) ? tab : "hot";
    if (page < 1) page = 1;

    char *q_enc = (char *)psram_alloc(192);
    char *url = (char *)psram_alloc(512);
    if (!q_enc || !url) {
        free(q_enc);
        free(url);
        set_err(err_msg, err_cap, "Thiếu bộ nhớ tạo URL");
        return ESP_ERR_NO_MEM;
    }
    char src_enc[96] = {0};
    url_encode(src, src_enc, sizeof(src_enc));
    url_encode(query ? query : "", q_enc, 192);

    const char *base = zhub_active_base_url();
    snprintf(url, 512, "%s/api/eink/books?source=%s&tab=%s&q=%s&page=%d&limit=12",
             base, src_enc, tb, q_enc, page);

    cJSON *root = NULL;
    int status = 0;
    esp_err_t err = fetch_json(url, &root, &status, err_msg, err_cap);
    if (err != ESP_OK && zhub_get_mode() == ZHUB_MODE_LAN) {
        /* Fallback to Z-Truyen shelf_server /opds/catalog */
        if (query && query[0]) {
            snprintf(url, 512, "%s/opds/search?q=%s", base, q_enc);
        } else {
            snprintf(url, 512, "%s/opds/catalog", base);
        }
        uint8_t *raw = NULL;
        size_t raw_len = 0;
        int opds_status = 0;
        if (http_get_buffer(url, &raw, &raw_len, ZHUB_JSON_CAP, &opds_status, err_msg, err_cap) == ESP_OK &&
            opds_status == 200 && raw && raw_len > 0) {
            if (raw[0] == '{') {
                root = cJSON_ParseWithLength((const char *)raw, raw_len);
                free(raw);
                if (root) { err = ESP_OK; set_err(err_msg, err_cap, ""); }
            } else {
                parse_opds_books_fallback(base, (const char *)raw, out);
                out->page = page;
                free(raw);
                free(q_enc);
                free(url);
                set_err(err_msg, err_cap, "");
                return ESP_OK;
            }
        } else {
            free(raw);
        }
    }
    free(q_enc);
    free(url);
    if (err != ESP_OK) return err;

    const cJSON *pg = cJSON_GetObjectItemCaseSensitive(root, "page");
    const cJSON *tot = cJSON_GetObjectItemCaseSensitive(root, "total");
    out->page = cJSON_IsNumber(pg) ? pg->valueint : page;
    out->total = cJSON_IsNumber(tot) ? tot->valueint : 0;

    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(root, "books");
    if (!cJSON_IsArray(arr)) arr = cJSON_GetObjectItemCaseSensitive(root, "entries");
    if (cJSON_IsArray(arr)) {
        const cJSON *el = NULL;
        cJSON_ArrayForEach(el, arr) {
            if (out->count >= ZHUB_MAX_BOOKS) break;
            if (!cJSON_IsObject(el)) continue;
            zhub_book_item_t *b = &out->items[out->count];
            copy_json_str(el, "id", b->id, sizeof(b->id));
            copy_json_str(el, "title", b->title, sizeof(b->title));
            copy_json_str(el, "author", b->author, sizeof(b->author));
            copy_json_str(el, "kind", b->kind, sizeof(b->kind));
            if (!b->kind[0]) snprintf(b->kind, sizeof(b->kind), "novel");
            copy_json_str(el, "latestChapter", b->latest_chapter, sizeof(b->latest_chapter));
            copy_json_str(el, "summary", b->summary, sizeof(b->summary));
            char raw_url[256] = {0}, raw_cov[256] = {0};
            copy_json_str(el, "url", raw_url, sizeof(raw_url));
            copy_json_str(el, "cover", raw_cov, sizeof(raw_cov));
            if (strncmp(raw_url, "demo://", 7) == 0 || valid_http_url(raw_url)) {
                snprintf(b->url, sizeof(b->url), "%s", raw_url);
            } else {
                resolve_url(base, raw_url, b->url, sizeof(b->url));
            }
            resolve_url(base, raw_cov, b->cover, sizeof(b->cover));
            if (b->title[0]) ++out->count;
        }
    }
    cJSON_Delete(root);
    return ESP_OK;
}

esp_err_t zhub_fetch_book_detail(const char *source, const char *url,
                                 zhub_book_detail_t *out, char *err_msg, size_t err_cap) {
    if (!out || !url || !url[0]) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    set_err(err_msg, err_cap, "");

    const char *src = (source && source[0]) ? source : "demo_ztruyen";
    char src_enc[96];
    char *url_enc = (char *)psram_alloc(384);
    char *req_url = (char *)psram_alloc(768);
    if (!url_enc || !req_url) {
        free(url_enc);
        free(req_url);
        set_err(err_msg, err_cap, "Thiếu bộ nhớ tạo URL");
        return ESP_ERR_NO_MEM;
    }
    url_encode(src, src_enc, sizeof(src_enc));
    url_encode(url, url_enc, 384);

    const char *base = zhub_active_base_url();
    snprintf(req_url, 768, "%.255s/api/eink/book?source=%.95s&url=%.383s",
             base, src_enc, url_enc);

    cJSON *root = NULL;
    esp_err_t err = fetch_json(req_url, &root, NULL, err_msg, err_cap);
    free(url_enc);
    free(req_url);
    if (err != ESP_OK) return err;

    const cJSON *bk = cJSON_GetObjectItemCaseSensitive(root, "book");
    if (!cJSON_IsObject(bk)) bk = root;

    copy_json_str(bk, "id", out->id, sizeof(out->id));
    copy_json_str(bk, "title", out->title, sizeof(out->title));
    copy_json_str(bk, "author", out->author, sizeof(out->author));
    copy_json_str(bk, "kind", out->kind, sizeof(out->kind));
    if (!out->kind[0]) snprintf(out->kind, sizeof(out->kind), "novel");
    copy_json_str(bk, "url", out->url, sizeof(out->url));
    copy_json_str(bk, "description", out->description, sizeof(out->description));
    char raw_cov[256] = {0};
    copy_json_str(bk, "cover", raw_cov, sizeof(raw_cov));
    resolve_url(base, raw_cov, out->cover, sizeof(out->cover));

    const cJSON *chs = cJSON_GetObjectItemCaseSensitive(bk, "chapters");
    if (cJSON_IsArray(chs)) {
        int n = cJSON_GetArraySize(chs);
        if (n > ZHUB_MAX_CHAPTERS) n = ZHUB_MAX_CHAPTERS;
        if (n > 0) {
            out->chapters = (zhub_chapter_ref_t *)psram_alloc((size_t)n * sizeof(zhub_chapter_ref_t));
            if (!out->chapters) {
                cJSON_Delete(root);
                set_err(err_msg, err_cap, "Thiếu bộ nhớ PSRAM cho mục lục");
                return ESP_ERR_NO_MEM;
            }
            memset(out->chapters, 0, (size_t)n * sizeof(zhub_chapter_ref_t));
            const cJSON *el = NULL;
            cJSON_ArrayForEach(el, chs) {
                if (out->chapter_count >= (size_t)n) break;
                if (!cJSON_IsObject(el)) continue;
                zhub_chapter_ref_t *c = &out->chapters[out->chapter_count];
                const cJSON *idx = cJSON_GetObjectItemCaseSensitive(el, "index");
                c->index = cJSON_IsNumber(idx) ? idx->valueint : (int)(out->chapter_count + 1);
                copy_json_str(el, "id", c->id, sizeof(c->id));
                copy_json_str(el, "title", c->title, sizeof(c->title));
                copy_json_str(el, "url", c->url, sizeof(c->url));
                if (c->url[0] || c->title[0]) ++out->chapter_count;
            }
        }
    }
    cJSON_Delete(root);
    return ESP_OK;
}

void zhub_book_detail_free(zhub_book_detail_t *detail) {
    if (!detail) return;
    free(detail->chapters);
    detail->chapters = NULL;
    detail->chapter_count = 0;
}

esp_err_t zhub_fetch_chapter_text(const char *source, const char *url,
                                  zhub_chapter_text_t *out, char *err_msg, size_t err_cap) {
    if (!out || !url || !url[0]) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    set_err(err_msg, err_cap, "");

    const char *src = (source && source[0]) ? source : "demo_ztruyen";
    char src_enc[96];
    char *url_enc = (char *)psram_alloc(384);
    char *req_url = (char *)psram_alloc(768);
    if (!url_enc || !req_url) {
        free(url_enc);
        free(req_url);
        set_err(err_msg, err_cap, "Thiếu bộ nhớ tạo URL");
        return ESP_ERR_NO_MEM;
    }
    url_encode(src, src_enc, sizeof(src_enc));
    url_encode(url, url_enc, 384);

    snprintf(req_url, 768, "%.255s/api/eink/chapter?source=%.95s&url=%.383s",
             zhub_active_base_url(), src_enc, url_enc);

    cJSON *root = NULL;
    esp_err_t err = fetch_json(req_url, &root, NULL, err_msg, err_cap);
    free(url_enc);
    free(req_url);
    if (err != ESP_OK) return err;

    const cJSON *ch = cJSON_GetObjectItemCaseSensitive(root, "chapter");
    if (!cJSON_IsObject(ch)) ch = root;

    copy_json_str(ch, "id", out->id, sizeof(out->id));
    copy_json_str(ch, "title", out->title, sizeof(out->title));
    copy_json_str(ch, "url", out->url, sizeof(out->url));
    copy_json_str(ch, "prevUrl", out->prev_url, sizeof(out->prev_url));
    copy_json_str(ch, "nextUrl", out->next_url, sizeof(out->next_url));

    const cJSON *cc = cJSON_GetObjectItemCaseSensitive(ch, "charCount");
    const cJSON *txt = cJSON_GetObjectItemCaseSensitive(ch, "content");
    if (cJSON_IsString(txt) && txt->valuestring) {
        size_t len = strlen(txt->valuestring);
        out->content = (char *)psram_alloc(len + 1u);
        if (!out->content) {
            cJSON_Delete(root);
            set_err(err_msg, err_cap, "Thiếu bộ nhớ tải nội dung chương");
            return ESP_ERR_NO_MEM;
        }
        memcpy(out->content, txt->valuestring, len + 1u);
        out->content_len = len;
        out->char_count = cJSON_IsNumber(cc) ? (size_t)cc->valueint : len;
    } else {
        out->content = (char *)psram_alloc(1);
        if (out->content) out->content[0] = '\0';
        out->content_len = 0;
    }

    cJSON_Delete(root);
    return ESP_OK;
}

void zhub_chapter_text_free(zhub_chapter_text_t *chapter) {
    if (!chapter) return;
    free(chapter->content);
    chapter->content = NULL;
    chapter->content_len = 0;
}

esp_err_t zhub_fetch_comic_chapter(const char *source, const char *url,
                                   int width, int bpp,
                                   zhub_comic_chapter_t *out, char *err_msg, size_t err_cap) {
    if (!out || !url || !url[0]) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    set_err(err_msg, err_cap, "");

    if (width <= 0) width = 684;
    if (bpp != 1 && bpp != 4 && bpp != 8) bpp = 4;

    const char *src = (source && source[0]) ? source : "demo_ztruyen";
    char src_enc[96];
    char *url_enc = (char *)psram_alloc(384);
    char *req_url = (char *)psram_alloc(832);
    if (!url_enc || !req_url) {
        free(url_enc);
        free(req_url);
        set_err(err_msg, err_cap, "Thiếu bộ nhớ tạo URL");
        return ESP_ERR_NO_MEM;
    }
    url_encode(src, src_enc, sizeof(src_enc));
    url_encode(url, url_enc, 384);

    const char *base = zhub_active_base_url();
    snprintf(req_url, 832, "%.255s/api/eink/comic/chapter?source=%.95s&url=%.383s&w=%d&bpp=%d",
             base, src_enc, url_enc, width, bpp);

    cJSON *root = NULL;
    esp_err_t err = fetch_json(req_url, &root, NULL, err_msg, err_cap);
    free(url_enc);
    free(req_url);
    if (err != ESP_OK) return err;

    copy_json_str(root, "title", out->title, sizeof(out->title));
    copy_json_str(root, "url", out->url, sizeof(out->url));
    const cJSON *jw = cJSON_GetObjectItemCaseSensitive(root, "width");
    const cJSON *jb = cJSON_GetObjectItemCaseSensitive(root, "bpp");
    out->width = cJSON_IsNumber(jw) ? jw->valueint : width;
    out->bpp = cJSON_IsNumber(jb) ? jb->valueint : bpp;

    const cJSON *strips = cJSON_GetObjectItemCaseSensitive(root, "strips");
    if (cJSON_IsArray(strips)) {
        int n = cJSON_GetArraySize(strips);
        if (n > ZHUB_MAX_STRIPS) n = ZHUB_MAX_STRIPS;
        if (n > 0) {
            out->strips = (zhub_comic_strip_t *)psram_alloc((size_t)n * sizeof(zhub_comic_strip_t));
            if (!out->strips) {
                cJSON_Delete(root);
                set_err(err_msg, err_cap, "Thiếu bộ nhớ danh sách trang truyện tranh");
                return ESP_ERR_NO_MEM;
            }
            memset(out->strips, 0, (size_t)n * sizeof(zhub_comic_strip_t));
            const cJSON *el = NULL;
            cJSON_ArrayForEach(el, strips) {
                if (out->strip_count >= (size_t)n) break;
                if (!cJSON_IsObject(el)) continue;
                zhub_comic_strip_t *s = &out->strips[out->strip_count];
                const cJSON *ji = cJSON_GetObjectItemCaseSensitive(el, "index");
                const cJSON *sw = cJSON_GetObjectItemCaseSensitive(el, "w");
                const cJSON *sh = cJSON_GetObjectItemCaseSensitive(el, "h");
                s->index = cJSON_IsNumber(ji) ? ji->valueint : (int)out->strip_count;
                s->width = cJSON_IsNumber(sw) ? sw->valueint : out->width;
                s->height = cJSON_IsNumber(sh) ? sh->valueint : 960;
                char raw_u[320] = {0};
                copy_json_str(el, "url", raw_u, sizeof(raw_u));
                resolve_url(base, raw_u, s->url, sizeof(s->url));
                if (s->url[0]) ++out->strip_count;
            }
        }
    }
    cJSON_Delete(root);
    return ESP_OK;
}

void zhub_comic_chapter_free(zhub_comic_chapter_t *comic) {
    if (!comic) return;
    free(comic->strips);
    comic->strips = NULL;
    comic->strip_count = 0;
}

esp_err_t zhub_gdrive_list_folder(const char *folder_id,
                                  zhub_gdrive_list_t *out, char *err_msg, size_t err_cap) {
    if (!out || !folder_id || !folder_id[0]) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    set_err(err_msg, err_cap, "");

    char id_enc[192];
    char *url = (char *)psram_alloc(512);
    if (!url) {
        set_err(err_msg, err_cap, "Thiếu bộ nhớ tạo URL");
        return ESP_ERR_NO_MEM;
    }
    url_encode(folder_id, id_enc, sizeof(id_enc));
    const char *base = zhub_active_base_url();
    snprintf(url, 512, "%.255s/api/eink/gdrive/folder?id=%.191s", base, id_enc);

    cJSON *root = NULL;
    int status = 0;
    esp_err_t err = fetch_json(url, &root, &status, err_msg, err_cap);
    if (err != ESP_OK && zhub_get_mode() == ZHUB_MODE_LAN) {
        snprintf(url, 512, "%.255s/opds/gdrive?id=%.191s", base, id_enc);
        err = fetch_json(url, &root, &status, err_msg, err_cap);
    }
    free(url);
    if (err != ESP_OK) return err;

    copy_json_str(root, "folderId", out->folder_id, sizeof(out->folder_id));
    if (!out->folder_id[0]) snprintf(out->folder_id, sizeof(out->folder_id), "%s", folder_id);

    const cJSON *files = cJSON_GetObjectItemCaseSensitive(root, "files");
    if (!cJSON_IsArray(files)) files = cJSON_GetObjectItemCaseSensitive(root, "items");
    if (cJSON_IsArray(files)) {
        const cJSON *el = NULL;
        cJSON_ArrayForEach(el, files) {
            if (out->count >= ZHUB_MAX_GDRIVE_FILES) break;
            if (!cJSON_IsObject(el)) continue;
            zhub_gdrive_file_t *f = &out->items[out->count];
            copy_json_str(el, "id", f->id, sizeof(f->id));
            copy_json_str(el, "name", f->name, sizeof(f->name));
            copy_json_str(el, "ext", f->ext, sizeof(f->ext));
            copy_json_str(el, "sizeHint", f->size_hint, sizeof(f->size_hint));
            if (f->id[0]) {
                char fid_enc[192];
                url_encode(f->id, fid_enc, sizeof(fid_enc));
                snprintf(f->download_url, sizeof(f->download_url),
                         "%.160s/api/eink/gdrive/download?id=%.120s", base, fid_enc);
                ++out->count;
            }
        }
    }
    cJSON_Delete(root);
    return ESP_OK;
}

/* ---- Magic Bytes & Anti-HTML Validation ---- */
static bool looks_like_html_or_json_error(const uint8_t *head, size_t len) {
    if (!head || len == 0) return true;
    size_t i = 0;
    while (i < len && (head[i] == ' ' || head[i] == '\t' || head[i] == '\r' || head[i] == '\n')) ++i;
    if (i >= len) return true;
    const char *p = (const char *)(head + i);
    size_t rem = len - i;
    if ((rem >= 9 && strncasecmp(p, "<!doctype", 9) == 0) ||
        (rem >= 5 && strncasecmp(p, "<html", 5) == 0) ||
        (rem >= 5 && strncasecmp(p, "<head", 5) == 0) ||
        (rem >= 5 && strncasecmp(p, "<body", 5) == 0) ||
        (rem >= 7 && strncasecmp(p, "<script", 7) == 0) ||
        (rem >= 6 && strncasecmp(p, "<title", 6) == 0)) {
        return true;
    }
    if (rem >= 16 && strncmp(p, "{\"success\":false", 16) == 0) return true;
    return false;
}

static bool has_valid_download_magic(const uint8_t *head, size_t len, const char *dest_path) {
    if (!head || len < 4) return false;
    if (looks_like_html_or_json_error(head, len)) return false;

    /* PK\x03\x04 (ZIP / EPUB / CBZ) */
    if (head[0] == 0x50 && head[1] == 0x4B && head[2] == 0x03 && head[3] == 0x04) return true;
    /* %PDF */
    if (head[0] == 0x25 && head[1] == 0x50 && head[2] == 0x44 && head[3] == 0x46) return true;
    /* BM (BMP) */
    if (head[0] == 'B' && head[1] == 'M') return true;
    /* PNG */
    if (len >= 8 && head[0] == 0x89 && head[1] == 0x50 && head[2] == 0x4E && head[3] == 0x47 &&
        head[4] == 0x0D && head[5] == 0x0A && head[6] == 0x1A && head[7] == 0x0A) return true;
    /* JPEG */
    if (head[0] == 0xFF && head[1] == 0xD8 && head[2] == 0xFF) return true;
    /* BOOKMOBI at 0 or 60 */
    if ((len >= 8 && memcmp(head, "BOOKMOBI", 8) == 0) ||
        (len >= 68 && memcmp(head + 60, "BOOKMOBI", 8) == 0)) return true;

    /* Allow plain UTF-8 .txt files if no NUL bytes */
    const char *ext = dest_path ? strrchr(dest_path, '.') : NULL;
    if (ext && strcasecmp(ext, ".txt") == 0) {
        for (size_t i = 0; i < len; ++i) {
            if (head[i] == 0) return false;
        }
        return true;
    }
    return false;
}

typedef struct {
    FILE *fp;
    uint8_t head[128];
    size_t head_len;
    size_t received;
    size_t total;
    bool magic_checked;
    bool rejected;
    const char *dest_path;
    zhub_progress_cb_t progress_cb;
    void *user_ctx;
    int64_t last_cb_us;
} stream_dl_t;

static bool stream_dl_consume(stream_dl_t *dl, const uint8_t *buf, size_t n) {
    if (!dl || !dl->fp || dl->rejected) return false;
    if (n == 0) return true;

    if (dl->head_len < sizeof(dl->head)) {
        size_t take = sizeof(dl->head) - dl->head_len;
        if (take > n) take = n;
        memcpy(dl->head + dl->head_len, buf, take);
        dl->head_len += take;
    }
    if (!dl->magic_checked && dl->head_len >= 68) {
        dl->magic_checked = true;
        if (!has_valid_download_magic(dl->head, dl->head_len, dl->dest_path)) {
            dl->rejected = true;
            return false;
        }
    }
    if (fwrite(buf, 1, n, dl->fp) != n) {
        dl->rejected = true;
        return false;
    }
    dl->received += n;
    int64_t now_us = esp_timer_get_time();
    if (dl->progress_cb && (now_us - dl->last_cb_us >= 250000 || (dl->total && dl->received >= dl->total))) {
        dl->last_cb_us = now_us;
        dl->progress_cb(dl->received, dl->total, dl->user_ctx);
    }
    return true;
}

#if !defined(ESP_PLATFORM) || defined(ZONHAND_SIM)
static size_t curl_dl_write_cb(void *contents, size_t size, size_t nmemb, void *userp) {
    size_t n = size * nmemb;
    stream_dl_t *dl = (stream_dl_t *)userp;
    return stream_dl_consume(dl, (const uint8_t *)contents, n) ? n : 0;
}
#endif

esp_err_t zhub_download_file(const char *url, const char *dest_path,
                             zhub_progress_cb_t progress_cb, void *user_ctx,
                             char *err_msg, size_t err_cap) {
    if (!url || !url[0] || !dest_path || !dest_path[0]) return ESP_ERR_INVALID_ARG;
    set_err(err_msg, err_cap, "");

    char *full_url = (char *)psram_alloc(512);
    char *part_path = (char *)psram_alloc(320);
    stream_dl_t *dl = (stream_dl_t *)psram_alloc(sizeof(stream_dl_t));
    if (!full_url || !part_path || !dl) {
        free(full_url);
        free(part_path);
        free(dl);
        set_err(err_msg, err_cap, "Thiếu bộ nhớ tải tệp");
        return ESP_ERR_NO_MEM;
    }
    memset(dl, 0, sizeof(*dl));
    resolve_url(zhub_active_base_url(), url, full_url, 512);
    snprintf(part_path, 320, "%s.part", dest_path);

    FILE *fp = fopen(part_path, "wb");
    if (!fp) {
        free(full_url);
        free(part_path);
        free(dl);
        set_err(err_msg, err_cap, "Không thể tạo file tạm trên thẻ nhớ");
        return ESP_FAIL;
    }

    dl->fp = fp;
    dl->dest_path = dest_path;
    dl->progress_cb = progress_cb;
    dl->user_ctx = user_ctx;

    bool ok = false;
    int status = 0;

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
    bool started_wifi = false;
    if (zhub_acquire_network(&started_wifi, err_msg, err_cap) != ESP_OK) {
        fclose(fp);
        unlink(part_path);
        free(full_url);
        free(part_path);
        free(dl);
        return ESP_FAIL;
    }
    esp_http_client_config_t cfg = {
        .url = full_url,
        .method = HTTP_METHOD_GET,
        .timeout_ms = 20000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 4096,
        .buffer_size_tx = 1024,
        .max_redirection_count = 4,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    uint8_t *chunk = (uint8_t *)psram_alloc(ZHUB_CHUNK_SIZE);
    if (client && chunk) {
        esp_http_client_set_header(client, "User-Agent", "zOnhandOS/2.0");
        if (esp_http_client_open(client, 0) == ESP_OK) {
            int64_t clen = esp_http_client_fetch_headers(client);
            status = esp_http_client_get_status_code(client);
            dl->total = clen > 0 ? (size_t)clen : 0;
            if (status == 200) {
                ok = true;
                while (1) {
                    int r = esp_http_client_read(client, (char *)chunk, (int)ZHUB_CHUNK_SIZE);
                    if (r < 0) { ok = false; break; }
                    if (r == 0) break;
                    if (!stream_dl_consume(dl, chunk, (size_t)r)) { ok = false; break; }
                }
            }
            esp_http_client_close(client);
        }
    }
    free(chunk);
    if (client) esp_http_client_cleanup(client);
    zhub_release_network(started_wifi);
#else
    CURL *curl = curl_easy_init();
    if (curl) {
        curl_easy_setopt(curl, CURLOPT_URL, full_url);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 4L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 25000L);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 6000L);
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "zOnhandOS/2.0 (Sim)");
        curl_easy_setopt(curl, CURLOPT_BUFFERSIZE, (long)ZHUB_CHUNK_SIZE);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_dl_write_cb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, dl);
        CURLcode res = curl_easy_perform(curl);
        long code = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
        status = (int)code;
        ok = (res == CURLE_OK && status == 200);
        curl_easy_cleanup(curl);
    }
#endif
    free(full_url);

    fflush(fp);
    fclose(fp);

    if (ok && !dl->magic_checked) {
        dl->magic_checked = true;
        if (!has_valid_download_magic(dl->head, dl->head_len, dest_path)) {
            dl->rejected = true;
            ok = false;
        }
    }

    bool rejected = dl->rejected;
    size_t received = dl->received;
    free(dl);

    if (!ok || rejected || received == 0) {
        unlink(part_path);
        free(part_path);
        if (rejected) {
            set_err(err_msg, err_cap, "Từ chối tệp: định dạng không hợp lệ hoặc trang HTML lỗi");
        } else if (status >= 400) {
            char msg[64];
            snprintf(msg, sizeof(msg), "Tải thất bại (HTTP %d)", status);
            set_err(err_msg, err_cap, msg);
        } else {
            set_err(err_msg, err_cap, "Tải tệp thất bại hoặc bị gián đoạn");
        }
        return ESP_FAIL;
    }

    unlink(dest_path);
    if (rename(part_path, dest_path) != 0) {
        unlink(part_path);
        free(part_path);
        set_err(err_msg, err_cap, "Không thể lưu tệp vào thư mục đích");
        return ESP_FAIL;
    }
    free(part_path);

    ESP_LOGI(TAG, "Downloaded %u bytes -> %s", (unsigned)received, dest_path);
    return ESP_OK;
}

esp_err_t zhub_fetch_bytes(const char *url, uint8_t **out_data, size_t *out_len,
                           size_t max_bytes, char *err_msg, size_t err_cap) {
    if (!url || !url[0] || !out_data || !out_len) return ESP_ERR_INVALID_ARG;
    *out_data = NULL;
    *out_len = 0;
    set_err(err_msg, err_cap, "");

    char *full_url = (char *)psram_alloc(512);
    if (!full_url) {
        set_err(err_msg, err_cap, "Thiếu bộ nhớ tạo URL");
        return ESP_ERR_NO_MEM;
    }
    resolve_url(zhub_active_base_url(), url, full_url, 512);

    int status = 0;
    esp_err_t err = http_get_buffer(full_url, out_data, out_len,
                                    max_bytes ? max_bytes : (8u * 1024u * 1024u),
                                    &status, err_msg, err_cap);
    free(full_url);
    if (err != ESP_OK) return err;
    if (status != 200 || *out_len == 0) {
        free(*out_data);
        *out_data = NULL;
        *out_len = 0;
        char msg[64];
        snprintf(msg, sizeof(msg), "Tải dữ liệu thất bại (HTTP %d)", status);
        set_err(err_msg, err_cap, msg);
        return ESP_FAIL;
    }
    return ESP_OK;
}
