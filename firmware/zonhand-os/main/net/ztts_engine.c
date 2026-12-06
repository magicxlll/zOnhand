/* SPDX-License-Identifier: Apache-2.0 */
#include "ztts_engine.h"
#include "bh1098g_bt.h"
#include "zonhand_audio.h"

#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#include "minimp3.h"

#if defined(CONFIG_ZONHAND_ENABLE_VTTS) || defined(ZONHAND_SIM)
#define ZTTS_HAVE_VTTS 1
#include "vtts.h"
#include "vtts_lex.h"
#include "vtts_runtime.h"
#include "vtts_text.h"
#else
#define ZTTS_HAVE_VTTS 0
#endif

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "read_pico_sd.h"
#include "zip_reader.h"

#ifndef ZONHAND_NO_NVS
#include "nvs.h"
#endif

#ifdef ZONHAND_SIM
#include <curl/curl.h>
#include <pthread.h>
#else
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "read_pico_transfer.h"
#endif

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *TAG = "ztts";

#define ZTTS_NVS_NS            "zonhand_tts"
#define ZTTS_MAX_SENTENCES     256
#define ZTTS_MP3_INBUF_BYTES   (16 * 1024)
#define ZTTS_HTTP_TIMEOUT_MS   6000
#define ZTTS_GOOGLE_TIMEOUT_MS 12000
#define ZTTS_WIFI_WAIT_MS      12000
#define ZTTS_VTTS_MAX_FILE     (32 * 1024 * 1024)

typedef struct {
    char *text;
    int64_t start_ms;
    int64_t end_ms;
} ztts_segment_t;

static struct {
    bool prefs_loaded;
    ztts_mode_t mode;
    char hub_url[160];
    char voice[64];
    char gemini_key[128];
    char offline_voice_path[256];

    /* Active playback state */
    volatile bool running;
    volatile bool worker_active;
    volatile bool stop_req;
    volatile bool paused;
    volatile int skip_delta; /* +1 next, -1 prev */
    volatile uint32_t session_gen;
    ztts_state_t state;
    ztts_mode_t active_tier;

    char title[128];
    char current_line[256];
    char status_text[128];
    char *text_copy;

    ztts_segment_t *segments;
    int segment_count;
    int segment_idx;
    int progress_pct;

    char studio_mp3[256];
    char studio_sync[256];

    ztts_event_cb_t cb;
    void *cb_user;

#ifdef ZONHAND_SIM
    pthread_mutex_t mu;
    bool mu_init;
#else
    SemaphoreHandle_t mu;
#endif
} s_tts = {
    .mode = ZTTS_MODE_AUTO,
    .hub_url = ZTTS_DEFAULT_HUB_URL,
    .voice = ZTTS_DEFAULT_VOICE,
    .status_text = "Sẵn sàng đọc sách",
};

static void lock_tts(void) {
#ifdef ZONHAND_SIM
    if (!s_tts.mu_init) {
        pthread_mutex_init(&s_tts.mu, NULL);
        s_tts.mu_init = true;
    }
    pthread_mutex_lock(&s_tts.mu);
#else
    if (!s_tts.mu) s_tts.mu = xSemaphoreCreateMutex();
    if (s_tts.mu) xSemaphoreTake(s_tts.mu, portMAX_DELAY);
#endif
}

static void unlock_tts(void) {
#ifdef ZONHAND_SIM
    if (s_tts.mu_init) pthread_mutex_unlock(&s_tts.mu);
#else
    if (s_tts.mu) xSemaphoreGive(s_tts.mu);
#endif
}

static void prefs_load_once(void) {
    if (s_tts.prefs_loaded) return;
    s_tts.prefs_loaded = true;
#ifndef ZONHAND_NO_NVS
    nvs_handle_t h = 0;
    if (nvs_open(ZTTS_NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        uint8_t m = 0;
        if (nvs_get_u8(h, "mode", &m) == ESP_OK && m < ZTTS_MODE_COUNT) {
            s_tts.mode = (ztts_mode_t)m;
        }
        size_t len = sizeof(s_tts.hub_url);
        if (nvs_get_str(h, "hub_url", s_tts.hub_url, &len) != ESP_OK || !s_tts.hub_url[0]) {
            snprintf(s_tts.hub_url, sizeof(s_tts.hub_url), "%s", ZTTS_DEFAULT_HUB_URL);
        }
        len = sizeof(s_tts.voice);
        if (nvs_get_str(h, "voice", s_tts.voice, &len) != ESP_OK || !s_tts.voice[0]) {
            snprintf(s_tts.voice, sizeof(s_tts.voice), "%s", ZTTS_DEFAULT_VOICE);
        }
        len = sizeof(s_tts.gemini_key);
        (void)nvs_get_str(h, "gem_key", s_tts.gemini_key, &len);
        len = sizeof(s_tts.offline_voice_path);
        (void)nvs_get_str(h, "vtts_path", s_tts.offline_voice_path, &len);
        nvs_close(h);
    }
#endif
}

static void prefs_save_u8(const char *key, uint8_t val) {
#ifndef ZONHAND_NO_NVS
    nvs_handle_t h = 0;
    if (nvs_open(ZTTS_NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        if (nvs_set_u8(h, key, val) == ESP_OK) (void)nvs_commit(h);
        nvs_close(h);
    }
#else
    (void)key;
    (void)val;
#endif
}

static void prefs_save_str(const char *key, const char *val) {
#ifndef ZONHAND_NO_NVS
    nvs_handle_t h = 0;
    if (nvs_open(ZTTS_NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        if (nvs_set_str(h, key, val ? val : "") == ESP_OK) (void)nvs_commit(h);
        nvs_close(h);
    }
#else
    (void)key;
    (void)val;
#endif
}

static void notify_state(ztts_state_t st, int idx, const char *caption, const char *status_msg) {
    lock_tts();
    s_tts.state = st;
    if (idx >= 0) s_tts.segment_idx = idx;
    if (caption) snprintf(s_tts.current_line, sizeof(s_tts.current_line), "%s", caption);
    if (status_msg) snprintf(s_tts.status_text, sizeof(s_tts.status_text), "%s", status_msg);
    if (s_tts.segment_count > 0 && s_tts.segment_idx >= 0) {
        int pct = ((s_tts.segment_idx + 1) * 100) / s_tts.segment_count;
        if (pct > 100) pct = 100;
        s_tts.progress_pct = pct;
    }
    ztts_event_cb_t cb = s_tts.cb;
    void *user = s_tts.cb_user;
    char line_copy[sizeof(s_tts.current_line)];
    snprintf(line_copy, sizeof(line_copy), "%s", s_tts.current_line);
    int cur_idx = s_tts.segment_idx;
    unlock_tts();

    if (cb) cb(st, cur_idx, line_copy, user);
}

static void free_segments(void) {
    if (s_tts.segments) {
        for (int i = 0; i < s_tts.segment_count; ++i) {
            free(s_tts.segments[i].text);
        }
        heap_caps_free(s_tts.segments);
        s_tts.segments = NULL;
    }
    s_tts.segment_count = 0;
    s_tts.segment_idx = 0;
    free(s_tts.text_copy);
    s_tts.text_copy = NULL;
}

static void sleep_ms(uint32_t ms) {
    vTaskDelay(pdMS_TO_TICKS(ms));
}

/* Wait while paused; returns true if playback should abort (stop or skip) */
static bool check_pause_or_abort(void) {
    while (s_tts.paused && !s_tts.stop_req && s_tts.skip_delta == 0) {
        sleep_ms(30);
    }
    return s_tts.stop_req || s_tts.skip_delta != 0;
}

/* ---- Sentence Splitter for UTF-8 Vietnamese/English text ---- */

static bool is_sentence_punct(char c) {
    return c == '.' || c == '!' || c == '?' || c == ';' || c == '\n';
}

static int split_sentences(const char *utf8) {
    free_segments();
    if (!utf8 || !utf8[0]) return 0;

    s_tts.segments = heap_caps_calloc(ZTTS_MAX_SENTENCES, sizeof(ztts_segment_t),
                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_tts.segments) return 0;

    const char *p = utf8;
    while (*p && s_tts.segment_count < ZTTS_MAX_SENTENCES) {
        while (*p && (unsigned char)*p <= ' ') ++p;
        if (!*p) break;

        const char *start = p;
        const char *end = p;
        size_t len = 0;
        while (*p) {
            char c = *p++;
            end = p;
            len = (size_t)(end - start);
            if (is_sentence_punct(c) && len >= 12) {
                /* Keep trailing closing quotes/brackets attached */
                while (*p == '"' || *p == '\'' || *p == ')') {
                    ++p;
                    end = p;
                }
                break;
            }
            if (len >= 280 && c == ' ') {
                break;
            }
        }
        while (end > start && (unsigned char)end[-1] <= ' ') --end;
        len = (size_t)(end - start);
        if (len > 0) {
            char *seg = malloc(len + 1);
            if (!seg) break;
            memcpy(seg, start, len);
            seg[len] = '\0';
            s_tts.segments[s_tts.segment_count++].text = seg;
        }
    }
    return s_tts.segment_count;
}

/* ---- Streaming MP3 -> minimp3 -> zonhand_audio helper ---- */

typedef struct {
    mp3dec_t dec;
    uint8_t *inbuf;
    size_t inlen;
    size_t incap;
    int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    bool audio_opened;
    int sample_rate;
    int channels;
    uint64_t decoded_frames;
    bool aborted;
    void (*on_progress)(uint64_t elapsed_ms, void *ctx);
    void *progress_ctx;
} mp3_stream_t;

static void *ztts_alloc_psram(size_t sz) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM) && !defined(ZONHAND_HOST_TEST)
    void *p = heap_caps_calloc(1, sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) return p;
#endif
    return calloc(1, sz);
}

static void *ztts_alloc_psram_aligned16(size_t sz) {
    if (sz == 0) sz = 16;
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM) && !defined(ZONHAND_HOST_TEST)
    size_t aligned_sz = (sz + 15u) & ~(size_t)15u;
    void *p = heap_caps_aligned_alloc(16, aligned_sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) {
        memset(p, 0, sz);
        return p;
    }
#endif
    return calloc(1, sz);
}

static void *ztts_alloc_sram_aligned16(size_t sz) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM) && !defined(ZONHAND_HOST_TEST)
    if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) >= (136u * 1024u + sz)) {
        return heap_caps_aligned_alloc(16, (sz + 15u) & ~(size_t)15u, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
#endif
    (void)sz;
    return NULL;
}

static bool mp3_stream_init(mp3_stream_t *st) {
    memset(st, 0, sizeof(*st));
    mp3dec_init(&st->dec);
    st->incap = ZTTS_MP3_INBUF_BYTES;
    st->inbuf = heap_caps_malloc(st->incap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return st->inbuf != NULL;
}

static void mp3_stream_deinit(mp3_stream_t *st) {
    if (st->audio_opened) {
        zonhand_audio_flush();
    }
    heap_caps_free(st->inbuf);
    st->inbuf = NULL;
}

static void mp3_stream_drain(mp3_stream_t *st, bool eof) {
    while (st->inlen > 0) {
        if (check_pause_or_abort()) {
            st->aborted = true;
            return;
        }
        if (!eof && st->inlen < 2048) break;

        mp3dec_frame_info_t info;
        memset(&info, 0, sizeof(info));
        int samples = mp3dec_decode_frame(&st->dec, st->inbuf, (int)st->inlen, st->pcm, &info);
        if (info.frame_bytes <= 0) {
            if (eof) {
                st->inlen = 0;
            }
            break;
        }
        if (samples > 0 && info.hz > 0) {
            if (!st->audio_opened || st->sample_rate != info.hz || st->channels != info.channels) {
                if (zonhand_audio_open(info.hz, info.channels) == ESP_OK) {
                    st->audio_opened = true;
                    st->sample_rate = info.hz;
                    st->channels = info.channels;
                }
            }
            if (st->audio_opened) {
                (void)zonhand_audio_write_pcm(st->pcm, (size_t)samples);
                st->decoded_frames += (uint64_t)samples;
                if (st->on_progress && st->sample_rate > 0) {
                    uint64_t elapsed_ms = (st->decoded_frames * 1000ULL) / (uint64_t)st->sample_rate;
                    st->on_progress(elapsed_ms, st->progress_ctx);
                }
            }
        }
        size_t rem = st->inlen - (size_t)info.frame_bytes;
        if (rem > 0) memmove(st->inbuf, st->inbuf + info.frame_bytes, rem);
        st->inlen = rem;
    }
}

static bool mp3_stream_feed(mp3_stream_t *st, const uint8_t *data, size_t len) {
    size_t off = 0;
    while (off < len) {
        if (check_pause_or_abort()) {
            st->aborted = true;
            return false;
        }
        size_t space = st->incap - st->inlen;
        if (space == 0) {
            mp3_stream_drain(st, false);
            if (st->aborted) return false;
            space = st->incap - st->inlen;
            if (space == 0) {
                /* Unsync'd stream: drop oldest byte chunk to recover */
                memmove(st->inbuf, st->inbuf + 512, st->inlen - 512);
                st->inlen -= 512;
                space = 512;
            }
        }
        size_t take = (len - off) < space ? (len - off) : space;
        memcpy(st->inbuf + st->inlen, data + off, take);
        st->inlen += take;
        off += take;
        if (st->inlen >= 4096) {
            mp3_stream_drain(st, false);
            if (st->aborted) return false;
        }
    }
    return true;
}

/* ---- Base64 decoder (for Gemini BYOK inlineData) ---- */

static int b64_val(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static size_t b64_decode(const char *src, size_t src_len, uint8_t *dst, size_t dst_cap) {
    size_t out = 0;
    uint32_t acc = 0;
    int bits = 0;
    for (size_t i = 0; i < src_len; ++i) {
        unsigned char c = (unsigned char)src[i];
        if (c == '=') break;
        int v = b64_val(c);
        if (v < 0) continue;
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (out < dst_cap) dst[out++] = (uint8_t)((acc >> bits) & 0xFF);
        }
    }
    return out;
}

/* ---- HTTP Transport Helpers (libcurl on SIM, esp_http_client on ESP32-S31) ---- */

static bool wifi_available_for_tts(void) {
#if defined(ZONHAND_SIM) && !defined(ZONHAND_HOST_TEST)
    extern bool sim_net_is_online(void);
    return sim_net_is_online();
#else
    read_pico_transfer_status_t net = {0};
    read_pico_transfer_get_status(&net);
    return net.network_ready;
#endif
}

#ifdef ZONHAND_SIM
typedef struct {
    mp3_stream_t *mp3;
    uint8_t *buf;
    size_t len;
    size_t cap;
    bool overflow;
} curl_rx_t;

static size_t curl_mp3_cb(void *ptr, size_t size, size_t nmemb, void *userdata) {
    size_t n = size * nmemb;
    mp3_stream_t *mp3 = (mp3_stream_t *)userdata;
    if (!mp3_stream_feed(mp3, (const uint8_t *)ptr, n)) return 0;
    return n;
}

static size_t curl_buf_cb(void *ptr, size_t size, size_t nmemb, void *userdata) {
    size_t n = size * nmemb;
    curl_rx_t *rx = (curl_rx_t *)userdata;
    if (s_tts.stop_req || s_tts.skip_delta != 0) return 0;
    if (rx->len + n >= rx->cap) {
        rx->overflow = true;
        return 0;
    }
    memcpy(rx->buf + rx->len, ptr, n);
    rx->len += n;
    rx->buf[rx->len] = '\0';
    return n;
}
#endif

static esp_err_t stream_edge_neural_sentence(const char *sentence) {
    char url[224];
    lock_tts();
    size_t blen = strlen(s_tts.hub_url);
    while (blen > 0 && s_tts.hub_url[blen - 1] == '/') --blen;
    snprintf(url, sizeof(url), "%.*s/api/eink/tts", (int)blen, s_tts.hub_url);
    char voice[64];
    snprintf(voice, sizeof(voice), "%s", s_tts.voice);
    unlock_tts();

    cJSON *root = cJSON_CreateObject();
    if (!root) return ESP_ERR_NO_MEM;
    cJSON_AddStringToObject(root, "text", sentence);
    cJSON_AddStringToObject(root, "voice", voice);
    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!body) return ESP_ERR_NO_MEM;

    mp3_stream_t *mp3 = (mp3_stream_t *)ztts_alloc_psram(sizeof(*mp3));
    if (!mp3 || !mp3_stream_init(mp3)) {
        free(mp3);
        free(body);
        return ESP_ERR_NO_MEM;
    }

    esp_err_t res = ESP_FAIL;

#ifdef ZONHAND_SIM
    CURL *curl = curl_easy_init();
    if (curl) {
        struct curl_slist *hdrs = NULL;
        hdrs = curl_slist_append(hdrs, "Content-Type: application/json");
        curl_easy_setopt(curl, CURLOPT_URL, url);
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdrs);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_mp3_cb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, mp3);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, (long)ZTTS_HTTP_TIMEOUT_MS);
        CURLcode rc = curl_easy_perform(curl);
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        curl_slist_free_all(hdrs);
        curl_easy_cleanup(curl);
        if (rc == CURLE_OK && status == 200) {
            mp3_stream_drain(mp3, true);
            res = ESP_OK;
        } else if (mp3->aborted) {
            res = ESP_OK;
        } else {
            ESP_LOGW(TAG, "Edge TTS HTTP rc=%d status=%ld", (int)rc, status);
        }
    }
#else
    if (!wifi_available_for_tts()) {
        mp3_stream_deinit(mp3);
        free(mp3);
        free(body);
        return ESP_ERR_INVALID_STATE;
    }
    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = ZTTS_HTTP_TIMEOUT_MS,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 2048,
        .buffer_size_tx = 1024,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (client) {
        esp_http_client_set_header(client, "Content-Type", "application/json");
        int bl = (int)strlen(body);
        esp_err_t err = esp_http_client_open(client, bl);
        if (err == ESP_OK && esp_http_client_write(client, body, bl) == bl) {
            (void)esp_http_client_fetch_headers(client);
            int status = esp_http_client_get_status_code(client);
            if (status == 200) {
                uint8_t *rx = heap_caps_malloc(2048, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                if (rx) {
                    for (;;) {
                        int n = esp_http_client_read(client, (char *)rx, 2048);
                        if (n <= 0) break;
                        if (!mp3_stream_feed(mp3, rx, (size_t)n)) break;
                    }
                    heap_caps_free(rx);
                    if (!mp3->aborted) mp3_stream_drain(mp3, true);
                    res = ESP_OK;
                } else {
                    res = ESP_ERR_NO_MEM;
                }
            } else {
                ESP_LOGW(TAG, "Edge TTS status=%d", status);
            }
        }
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
    }
#endif

    mp3_stream_deinit(mp3);
    free(mp3);
    free(body);
    return res;
}

static size_t google_url_encode(const char *src, char *dst, size_t dst_cap) {
    static const char hex[] = "0123456789ABCDEF";
    size_t j = 0;
    for (const unsigned char *p = (const unsigned char *)src; *p && j + 4 < dst_cap; ++p) {
        unsigned char c = *p;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            dst[j++] = (char)c;
        } else if (c == ' ') {
            dst[j++] = '+';
        } else {
            dst[j++] = '%';
            dst[j++] = hex[(c >> 4) & 0x0Fu];
            dst[j++] = hex[c & 0x0Fu];
        }
    }
    dst[j] = '\0';
    return j;
}

static esp_err_t stream_google_tts_chunk(const char *chunk, const char *tl) {
    size_t chunk_len = strlen(chunk);
    if (chunk_len == 0) return ESP_OK;

    size_t enc_cap = chunk_len * 3 + 16;
    char *encoded = (char *)ztts_alloc_psram(enc_cap);
    size_t url_cap = enc_cap + 128;
    char *url = (char *)ztts_alloc_psram(url_cap);
    mp3_stream_t *mp3 = (mp3_stream_t *)ztts_alloc_psram(sizeof(*mp3));
    if (!encoded || !url || !mp3 || !mp3_stream_init(mp3)) {
        free(encoded);
        free(url);
        free(mp3);
        return ESP_ERR_NO_MEM;
    }

    (void)google_url_encode(chunk, encoded, enc_cap);
    snprintf(url, url_cap,
             "https://translate.google.com/translate_tts?ie=UTF-8&client=tw-ob&tl=%s&q=%s",
             tl, encoded);
    free(encoded);

    esp_err_t res = ESP_FAIL;
#ifdef ZONHAND_SIM
    CURL *curl = curl_easy_init();
    if (curl) {
        curl_easy_setopt(curl, CURLOPT_URL, url);
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "Mozilla/5.0");
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_mp3_cb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, mp3);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, (long)ZTTS_GOOGLE_TIMEOUT_MS);
        CURLcode rc = curl_easy_perform(curl);
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        curl_easy_cleanup(curl);
        if (rc == CURLE_OK && status == 200) {
            mp3_stream_drain(mp3, true);
            res = ESP_OK;
        } else if (mp3->aborted) {
            res = ESP_OK;
        } else {
            ESP_LOGW(TAG, "Google TTS HTTP rc=%d status=%ld", (int)rc, status);
        }
    }
#else
    if (!wifi_available_for_tts()) {
        mp3_stream_deinit(mp3);
        free(mp3);
        free(url);
        return ESP_ERR_INVALID_STATE;
    }
    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_GET,
        .user_agent = "Mozilla/5.0",
        .timeout_ms = ZTTS_GOOGLE_TIMEOUT_MS,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 2048,
        .buffer_size_tx = 1024,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (client) {
        esp_err_t err = esp_http_client_open(client, 0);
        if (err == ESP_OK) {
            (void)esp_http_client_fetch_headers(client);
            int status = esp_http_client_get_status_code(client);
            if (status == 200) {
                uint8_t *rx = heap_caps_malloc(2048, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                if (rx) {
                    for (;;) {
                        int n = esp_http_client_read(client, (char *)rx, 2048);
                        if (n <= 0) break;
                        if (!mp3_stream_feed(mp3, rx, (size_t)n)) break;
                    }
                    heap_caps_free(rx);
                    if (!mp3->aborted) mp3_stream_drain(mp3, true);
                    res = ESP_OK;
                } else {
                    res = ESP_ERR_NO_MEM;
                }
            } else {
                ESP_LOGW(TAG, "Google TTS status=%d", status);
            }
        } else {
            ESP_LOGW(TAG, "Google TTS connect err=%s", esp_err_to_name(err));
        }
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
    }
#endif

    mp3_stream_deinit(mp3);
    free(mp3);
    free(url);
    return res;
}

static esp_err_t stream_google_tts_sentence(const char *sentence) {
    if (!sentence || !sentence[0]) return ESP_OK;
    char voice[64];
    lock_tts();
    snprintf(voice, sizeof(voice), "%s", s_tts.voice);
    unlock_tts();
    const char *tl = (strncmp(voice, "en", 2) == 0) ? "en" : "vi";

    /* Split long sentences into <= 160 Unicode codepoint chunks */
    char *chunk = (char *)ztts_alloc_psram(512);
    if (!chunk) return ESP_ERR_NO_MEM;

    esp_err_t res = ESP_OK;
    const char *p = sentence;
    while (*p && !s_tts.stop_req && s_tts.skip_delta == 0) {
        while (*p == ' ' || *p == '\t') ++p;
        if (!*p) break;

        size_t chars = 0, bytes = 0, last_break = 0;
        const char *q = p;
        while (*q && chars < 160) {
            unsigned char lead = (unsigned char)*q;
            size_t cb = lead < 0x80 ? 1 : ((lead & 0xE0) == 0xC0) ? 2 : ((lead & 0xF0) == 0xE0) ? 3 : 4;
            if (bytes + cb >= 480 || strnlen(q, cb) < cb) break;
            if (*q == ' ' || *q == ',' || *q == ';') {
                last_break = bytes + cb;
            }
            bytes += cb;
            q += cb;
            chars++;
        }
        if (*q && last_break > 24) {
            bytes = last_break;
        }
        memcpy(chunk, p, bytes);
        chunk[bytes] = '\0';
        res = stream_google_tts_chunk(chunk, tl);
        if (res != ESP_OK) break;
        p += bytes;
    }

    free(chunk);
    return res;
}

static esp_err_t play_gemini_tts_sentence(const char *sentence) {
    char api_key[128];
    lock_tts();
    snprintf(api_key, sizeof(api_key), "%s", s_tts.gemini_key);
    unlock_tts();
    if (!api_key[0]) return ESP_ERR_INVALID_STATE;

    char url[256];
    snprintf(url, sizeof(url),
             "https://generativelanguage.googleapis.com/v1beta/models/"
             "gemini-2.5-flash-preview-tts:generateContent?key=%s",
             api_key);

    cJSON *root = cJSON_CreateObject();
    cJSON *contents = cJSON_AddArrayToObject(root, "contents");
    cJSON *msg = cJSON_CreateObject();
    cJSON *parts = cJSON_AddArrayToObject(msg, "parts");
    cJSON *part = cJSON_CreateObject();
    cJSON_AddStringToObject(part, "text", sentence);
    cJSON_AddItemToArray(parts, part);
    cJSON_AddItemToArray(contents, msg);

    cJSON *gen = cJSON_AddObjectToObject(root, "generationConfig");
    cJSON *mods = cJSON_AddArrayToObject(gen, "responseModalities");
    cJSON_AddItemToArray(mods, cJSON_CreateString("AUDIO"));
    cJSON *speech = cJSON_AddObjectToObject(gen, "speechConfig");
    cJSON *vcfg = cJSON_AddObjectToObject(speech, "voiceConfig");
    cJSON *pvc = cJSON_AddObjectToObject(vcfg, "prebuiltVoiceConfig");
    cJSON_AddStringToObject(pvc, "voiceName", "Aoede");

    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!body) return ESP_ERR_NO_MEM;

    const size_t rx_cap = 1536 * 1024;
    uint8_t *rx_buf = heap_caps_malloc(rx_cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!rx_buf) {
        free(body);
        return ESP_ERR_NO_MEM;
    }

    size_t rx_len = 0;
    long status = 0;

#ifdef ZONHAND_SIM
    CURL *curl = curl_easy_init();
    if (curl) {
        curl_rx_t rx = { .buf = rx_buf, .len = 0, .cap = rx_cap };
        struct curl_slist *hdrs = curl_slist_append(NULL, "Content-Type: application/json");
        curl_easy_setopt(curl, CURLOPT_URL, url);
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdrs);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_buf_cb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &rx);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, (long)ZTTS_HTTP_TIMEOUT_MS);
        CURLcode rc = curl_easy_perform(curl);
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        curl_slist_free_all(hdrs);
        curl_easy_cleanup(curl);
        if (rc == CURLE_OK) rx_len = rx.len;
    }
#else
    if (wifi_available_for_tts()) {
        esp_http_client_config_t cfg = {
            .url = url,
            .method = HTTP_METHOD_POST,
            .timeout_ms = ZTTS_HTTP_TIMEOUT_MS,
            .crt_bundle_attach = esp_crt_bundle_attach,
            .buffer_size = 4096,
            .buffer_size_tx = 1024,
        };
        esp_http_client_handle_t client = esp_http_client_init(&cfg);
        if (client) {
            esp_http_client_set_header(client, "Content-Type", "application/json");
            int bl = (int)strlen(body);
            if (esp_http_client_open(client, bl) == ESP_OK &&
                esp_http_client_write(client, body, bl) == bl) {
                (void)esp_http_client_fetch_headers(client);
                status = esp_http_client_get_status_code(client);
                while (rx_len + 1 < rx_cap) {
                    int n = esp_http_client_read(client, (char *)rx_buf + rx_len,
                                                 (int)(rx_cap - 1 - rx_len));
                    if (n <= 0) break;
                    rx_len += (size_t)n;
                    if (s_tts.stop_req || s_tts.skip_delta != 0) break;
                }
                rx_buf[rx_len] = '\0';
            }
            esp_http_client_close(client);
            esp_http_client_cleanup(client);
        }
    }
#endif
    free(body);

    esp_err_t res = ESP_FAIL;
    if (status == 200 && rx_len > 0 && !s_tts.stop_req && s_tts.skip_delta == 0) {
        cJSON *resp = cJSON_Parse((const char *)rx_buf);
        if (resp) {
            cJSON *cands = cJSON_GetObjectItem(resp, "candidates");
            cJSON *c0 = cJSON_IsArray(cands) ? cJSON_GetArrayItem(cands, 0) : NULL;
            cJSON *content = c0 ? cJSON_GetObjectItem(c0, "content") : NULL;
            cJSON *rparts = content ? cJSON_GetObjectItem(content, "parts") : NULL;
            cJSON *p0 = cJSON_IsArray(rparts) ? cJSON_GetArrayItem(rparts, 0) : NULL;
            cJSON *inline_data = p0 ? cJSON_GetObjectItem(p0, "inlineData") : NULL;
            cJSON *data_item = inline_data ? cJSON_GetObjectItem(inline_data, "data") : NULL;
            cJSON *mime_item = inline_data ? cJSON_GetObjectItem(inline_data, "mimeType") : NULL;
            if (cJSON_IsString(data_item) && data_item->valuestring) {
                size_t b64_len = strlen(data_item->valuestring);
                size_t raw_cap = (b64_len * 3) / 4 + 16;
                uint8_t *raw = heap_caps_malloc(raw_cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                if (raw) {
                    size_t raw_len = b64_decode(data_item->valuestring, b64_len, raw, raw_cap);
                    int hz = 24000;
                    if (cJSON_IsString(mime_item) && mime_item->valuestring) {
                        const char *rp = strstr(mime_item->valuestring, "rate=");
                        if (rp) {
                            int parsed = atoi(rp + 5);
                            if (parsed >= 8000 && parsed <= 48000) hz = parsed;
                        }
                    }
                    if (raw_len > 44 && memcmp(raw, "RIFF", 4) == 0 && memcmp(raw + 8, "WAVE", 4) == 0) {
                        if (zonhand_audio_open(hz, 1) == ESP_OK) {
                            (void)zonhand_audio_write_pcm((const int16_t *)(raw + 44), (raw_len - 44) / 2);
                            zonhand_audio_flush();
                            res = ESP_OK;
                        }
                    } else if (raw_len >= 2) {
                        if (zonhand_audio_open(hz, 1) == ESP_OK) {
                            size_t off = 0;
                            size_t total_frames = raw_len / 2;
                            const int16_t *pcm = (const int16_t *)raw;
                            while (off < total_frames) {
                                if (check_pause_or_abort()) break;
                                size_t chunk = total_frames - off;
                                if (chunk > 1024) chunk = 1024;
                                (void)zonhand_audio_write_pcm(pcm + off, chunk);
                                off += chunk;
                            }
                            zonhand_audio_flush();
                            res = ESP_OK;
                        }
                    }
                    heap_caps_free(raw);
                }
            }
            cJSON_Delete(resp);
        }
    }

    heap_caps_free(rx_buf);
    return res;
}

/* ---- Tier 3: Offline vtts C99 synthesis (Core 1, PSRAM arena & stack) ---- */

#define ZTTS_VIENEU_ZIP_URL    "https://github.com/hva-org/echopoint/releases/download/2.3.0-echo.1/echopoint-voices-2.3.0-echo.1.zip"
#define ZTTS_VIENEU_ZIP_TMP    "/sdcard/voices/_vieneu.zip.tmp"
#define ZTTS_VOICE_CATALOG_MAX 24

typedef struct {
    char name[64];
    char path[256];
} ztts_voice_entry_t;

typedef struct {
    char sub[256];
    char full[256];
} vtts_scan_scratch_t;

static ztts_voice_entry_t *s_voice_catalog = NULL;
static int s_voice_catalog_count = 0;

static struct {
    bool active;
    bool done;
    bool ok;
    int pct;
    int installed_count;
    bool count_valid;
    char status[128];
} s_dl = {
    .status = "Chưa tải giọng VieNeu SD",
};

static const char *ci_strstr(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return hay;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; ++p) {
        if (strncasecmp(p, needle, nlen) == 0) return p;
    }
    return NULL;
}

static bool vtts_filename_valid(const char *name) {
    if (!name || !name[0] || name[0] == '.') return false;
    size_t len = strlen(name);
    return len > 5 && strcasecmp(name + len - 5, ".vtts") == 0;
}

static bool vtts_file_valid(const char *full_path) {
    if (!full_path || !full_path[0]) return false;
    struct stat st;
    if (stat(full_path, &st) != 0 || !S_ISREG(st.st_mode)) return false;
#ifdef ZONHAND_SIM
    if (st.st_size <= 0) return false;
    if (st.st_size <= 64) return false; /* Reject mock/dummy stubs in sim cleanly */
#else
    if (st.st_size < 65536 || st.st_size > 16777216) return false;
#endif
    FILE *fp = fopen(full_path, "rb");
    if (!fp) return false;
    uint8_t magic[4] = {0};
    bool ok = (fread(magic, 1, 4, fp) == 4 && memcmp(magic, "VTTS", 4) == 0);
    fclose(fp);
    return ok;
}

static int vtts_filename_priority(const char *name) {
    if (!name) return 9;
    if (ci_strstr(name, "vtts-vien-nuen-m")) return 0;
    if (ci_strstr(name, "vtts-vien-nuen-s")) return 1;
    if (ci_strstr(name, "vtts-vien-nu10-m")) return 2;
    if (ci_strstr(name, "vtts-vien-nu10-s")) return 3;
    if (ci_strstr(name, "vien")) return 4;
    if (strncasecmp(name, "vi-", 3) == 0 || ci_strstr(name, "vi-")) return 4;
    if (ci_strstr(name, "vtts-en-")) return 5;
    return 6;
}

static void add_catalog_entry(ztts_voice_entry_t *cat, int *count, const char *name, const char *full) {
    if (!cat || !count || !name || !full) return;
    if (*count >= ZTTS_VOICE_CATALOG_MAX) return;
    for (int i = 0; i < *count; ++i) {
        if (strcmp(cat[i].name, name) == 0) return;
    }
    if (!vtts_file_valid(full)) return;
    snprintf(cat[*count].name, sizeof(cat[*count].name), "%s", name);
    snprintf(cat[*count].path, sizeof(cat[*count].path), "%s", full);
    (*count)++;
}

static void scan_vtts_dir_flat(const char *dir_path, ztts_voice_entry_t *cat,
                               int *count, vtts_scan_scratch_t *sc) {
    if (!dir_path || !sc || *count >= ZTTS_VOICE_CATALOG_MAX) return;
    DIR *dir = opendir(dir_path);
    if (!dir) return;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        const char *name = ent->d_name;
        if (!vtts_filename_valid(name)) continue;
        int n = snprintf(sc->full, sizeof(sc->full), "%s/%s", dir_path, name);
        if (n > 0 && (size_t)n < sizeof(sc->full)) {
            add_catalog_entry(cat, count, name, sc->full);
        }
    }
    closedir(dir);
}

static void scan_vtts_dir_tree(const char *root_dir, ztts_voice_entry_t *cat,
                               int *count, vtts_scan_scratch_t *sc) {
    if (!root_dir || !sc || *count >= ZTTS_VOICE_CATALOG_MAX) return;
    scan_vtts_dir_flat(root_dir, cat, count, sc);

    DIR *dir = opendir(root_dir);
    if (!dir) return;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        if (*count >= ZTTS_VOICE_CATALOG_MAX) break;
        const char *name = ent->d_name;
        if (!name || !name[0] || name[0] == '.') continue;
        int n = snprintf(sc->sub, sizeof(sc->sub), "%s/%s", root_dir, name);
        if (n <= 0 || (size_t)n >= sizeof(sc->sub)) continue;
        struct stat st;
        if (stat(sc->sub, &st) == 0 && S_ISDIR(st.st_mode)) {
            scan_vtts_dir_flat(sc->sub, cat, count, sc);
        }
    }
    closedir(dir);
}

void ztts_invalidate_offline_cache(void) {
    lock_tts();
    s_dl.count_valid = false;
    unlock_tts();
}

static bool resolve_vtts_full_path(const char *basename, char *out_path, size_t cap) {
    if (!basename || !basename[0] || !out_path || cap == 0) return false;
    lock_tts();
    if (s_voice_catalog) {
        for (int i = 0; i < s_voice_catalog_count; ++i) {
            if (strcmp(s_voice_catalog[i].name, basename) == 0) {
                snprintf(out_path, cap, "%s", s_voice_catalog[i].path);
                unlock_tts();
                return vtts_file_valid(out_path);
            }
        }
    }
    unlock_tts();

    (void)ztts_list_offline_voices(NULL, 0);
    lock_tts();
    if (s_voice_catalog) {
        for (int i = 0; i < s_voice_catalog_count; ++i) {
            if (strcmp(s_voice_catalog[i].name, basename) == 0) {
                snprintf(out_path, cap, "%s", s_voice_catalog[i].path);
                unlock_tts();
                return true;
            }
        }
    }
    unlock_tts();
    return false;
}

int ztts_list_offline_voices(char out_names[][64], int max_items) {
    ztts_voice_entry_t *cat = (ztts_voice_entry_t *)ztts_alloc_psram(
        sizeof(ztts_voice_entry_t) * ZTTS_VOICE_CATALOG_MAX);
    vtts_scan_scratch_t *sc = (vtts_scan_scratch_t *)ztts_alloc_psram(sizeof(vtts_scan_scratch_t));
    if (!cat || !sc) {
        free(cat);
        free(sc);
        return 0;
    }
    int count = 0;

    static const char *const k_dirs[] = {
        "/sdcard/voices",
        "/sdcard/tts",
        "/sdcard/vtts",
        "/flash/voices",
        "/flash/tts",
    };
    for (size_t d = 0; d < sizeof(k_dirs) / sizeof(k_dirs[0]); ++d) {
        scan_vtts_dir_tree(k_dirs[d], cat, &count, sc);
    }

    /* Also detect manually extracted /sdcard/echopoint-voices* folders */
    DIR *sd = opendir("/sdcard");
    if (sd) {
        struct dirent *ent;
        while ((ent = readdir(sd)) != NULL && count < ZTTS_VOICE_CATALOG_MAX) {
            const char *name = ent->d_name;
            if (!name || strncasecmp(name, "echopoint", 9) != 0) continue;
            int n = snprintf(sc->sub, sizeof(sc->sub), "/sdcard/%s", name);
            if (n > 0 && (size_t)n < sizeof(sc->sub)) {
                struct stat st;
                if (stat(sc->sub, &st) == 0 && S_ISDIR(st.st_mode)) {
                    scan_vtts_dir_tree(sc->sub, cat, &count, sc);
                }
            }
        }
        closedir(sd);
    }

    for (int i = 0; i < count; ++i) {
        for (int j = i + 1; j < count; ++j) {
            int pi = vtts_filename_priority(cat[i].name);
            int pj = vtts_filename_priority(cat[j].name);
            if (pj < pi || (pj == pi && strcmp(cat[j].name, cat[i].name) < 0)) {
                ztts_voice_entry_t tmp = cat[i];
                cat[i] = cat[j];
                cat[j] = tmp;
            }
        }
    }

    lock_tts();
    if (!s_voice_catalog) {
        s_voice_catalog = (ztts_voice_entry_t *)ztts_alloc_psram(
            sizeof(ztts_voice_entry_t) * ZTTS_VOICE_CATALOG_MAX);
    }
    if (s_voice_catalog) {
        memcpy(s_voice_catalog, cat, sizeof(ztts_voice_entry_t) * (size_t)count);
        s_voice_catalog_count = count;
    }
    s_dl.installed_count = count;
    s_dl.count_valid = true;
    /* Heal active voice path if unset or missing */
    if (count > 0) {
        bool cur_valid = (s_tts.offline_voice_path[0] != '\0' && vtts_file_valid(s_tts.offline_voice_path));
        if (!cur_valid) {
            snprintf(s_tts.offline_voice_path, sizeof(s_tts.offline_voice_path), "%s", cat[0].path);
        }
    }
    unlock_tts();

    int ret = count;
    if (out_names && max_items > 0) {
        int copy_n = count < max_items ? count : max_items;
        for (int i = 0; i < copy_n; ++i) {
            snprintf(out_names[i], 64, "%s", cat[i].name);
        }
        ret = copy_n;
    }
    free(cat);
    free(sc);
    return ret;
}

bool ztts_cycle_offline_voice(void) {
    prefs_load_once();
    ztts_invalidate_offline_cache();
    char (*names)[64] = calloc(16, 64);
    if (!names) return false;
    int cnt = ztts_list_offline_voices(names, 16);
    if (cnt <= 0) {
        free(names);
        return false;
    }

    char cur_base[64] = {0};
    lock_tts();
    if (s_tts.offline_voice_path[0]) {
        const char *slash = strrchr(s_tts.offline_voice_path, '/');
        snprintf(cur_base, sizeof(cur_base), "%.63s", slash ? slash + 1 : s_tts.offline_voice_path);
    }
    unlock_tts();

    int cur_idx = -1;
    for (int i = 0; i < cnt; ++i) {
        if (strcmp(names[i], cur_base) == 0) {
            cur_idx = i;
            break;
        }
    }
    int next_idx = (cur_idx >= 0) ? ((cur_idx + 1) % cnt) : 0;

    char full[256];
    bool ok = resolve_vtts_full_path(names[next_idx], full, sizeof(full));
    free(names);
    if (!ok) return false;

    ztts_set_offline_voice_path(full);
    return true;
}

static bool find_first_vtts_file(char *out_path, size_t cap) {
    lock_tts();
    if (s_tts.offline_voice_path[0] && vtts_file_valid(s_tts.offline_voice_path)) {
        snprintf(out_path, cap, "%s", s_tts.offline_voice_path);
        unlock_tts();
        return true;
    }
    unlock_tts();

    char first[1][64] = {{0}};
    if (ztts_list_offline_voices(first, 1) > 0) {
        if (resolve_vtts_full_path(first[0], out_path, cap)) {
            ztts_set_offline_voice_path(out_path);
            return true;
        }
    }
    return false;
}

#if ZTTS_HAVE_VTTS

typedef struct {
    const vtts_model *model;
    void *arena;
    size_t arena_bytes;
    bool aborted;
} vtts_synth_ctx_t;

static int on_vtts_pcm_chunk(const float *pcm, long n, void *user) {
    vtts_synth_ctx_t *ctx = (vtts_synth_ctx_t *)user;
    if (check_pause_or_abort()) {
        ctx->aborted = true;
        return 1;
    }
    if (n > 0) {
        (void)zonhand_audio_write_float(pcm, (size_t)n);
    }
    return 0;
}

static int on_vtts_ids_chunk(const int32_t *ids, int n, void *user) {
    vtts_synth_ctx_t *ctx = (vtts_synth_ctx_t *)user;
    if (check_pause_or_abort()) {
        ctx->aborted = true;
        return 1;
    }
    float spd = zonhand_audio_get_speed();
    if (spd < ZONHAND_AUDIO_SPEED_MIN) spd = ZONHAND_AUDIO_SPEED_MIN;
    if (spd > ZONHAND_AUDIO_SPEED_MAX) spd = ZONHAND_AUDIO_SPEED_MAX;
    float length_scale = 1.0f / spd;
    long rc = vtts_synthesize_stream_ex(
        ctx->model, ids, n, length_scale, 16, 64,
        on_vtts_pcm_chunk, ctx, ctx->arena, ctx->arena_bytes);
    if (rc < 0 || ctx->aborted) return 1;
    return 0;
}

typedef struct {
    void *model_blob;
    size_t model_bytes;
    void *lex_blob;
    size_t lex_bytes;
    void *rt_raw;
    vtts_model model;
    vtts_lex lex;
    bool has_lex;
    vtts_text_ws *ws;
    void *arena;
    size_t arena_bytes;
    void *fast_scratch;
    vtts_lang lang;
    bool valid;
} vtts_session_t;

static void vtts_session_free(vtts_session_t *vs) {
    if (!vs) return;
    if (vs->fast_scratch) {
        vtts_set_fast_scratch(NULL, 0);
        heap_caps_free(vs->fast_scratch);
    }
    if (vs->rt_raw) {
        vtts_runtime_bind(NULL, 0);
        heap_caps_free(vs->rt_raw);
    }
    heap_caps_free(vs->arena);
    heap_caps_free(vs->ws);
    heap_caps_free(vs->lex_blob);
    heap_caps_free(vs->model_blob);
    memset(vs, 0, sizeof(*vs));
}

static FILE *open_lex_file(const char *voice_path, size_t *out_size) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM) && !defined(ZONHAND_HOST_TEST)
    if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) < (3u * 1024u * 1024u)) {
        (void)voice_path;
        (void)out_size;
        return NULL;
    }
#endif
    char *cand = (char *)ztts_alloc_psram(256);
    if (!cand) return NULL;

    static const char *const k_lex_paths[] = {
        "/sdcard/voices/lex_en.bin",
        "/sdcard/tts/lex_en.bin",
        "/flash/voices/lex_en.bin",
        "/flash/tts/lex_en.bin",
    };

    const char *slash = voice_path ? strrchr(voice_path, '/') : NULL;
    if (slash && (size_t)(slash - voice_path) + 12 < 256) {
        size_t dir_len = (size_t)(slash - voice_path);
        memcpy(cand, voice_path, dir_len);
        snprintf(cand + dir_len, 256 - dir_len, "/lex_en.bin");
        struct stat st;
        if (stat(cand, &st) == 0 && st.st_size > 0 && st.st_size < 4 * 1024 * 1024) {
            FILE *fp = fopen(cand, "rb");
            if (fp) {
                *out_size = (size_t)st.st_size;
                free(cand);
                return fp;
            }
        }
    }

    for (size_t i = 0; i < sizeof(k_lex_paths) / sizeof(k_lex_paths[0]); ++i) {
        struct stat st;
        if (stat(k_lex_paths[i], &st) == 0 && st.st_size > 0 && st.st_size < 4 * 1024 * 1024) {
            FILE *fp = fopen(k_lex_paths[i], "rb");
            if (fp) {
                *out_size = (size_t)st.st_size;
                free(cand);
                return fp;
            }
        }
    }
    free(cand);
    return NULL;
}

static bool vtts_session_load(vtts_session_t *vs, const char *voice_path) {
    memset(vs, 0, sizeof(*vs));
    struct stat st;
    if (stat(voice_path, &st) != 0 || st.st_size <= 0 || st.st_size > ZTTS_VTTS_MAX_FILE) {
        return false;
    }
    vs->model_bytes = (size_t)st.st_size;
    vs->model_blob = ztts_alloc_psram_aligned16(vs->model_bytes);
    if (!vs->model_blob) return false;

    FILE *fp = fopen(voice_path, "rb");
    if (!fp || fread(vs->model_blob, 1, vs->model_bytes, fp) != vs->model_bytes) {
        if (fp) fclose(fp);
        vtts_session_free(vs);
        return false;
    }
    fclose(fp);

    if (vtts_init(&vs->model, vs->model_blob, vs->model_bytes) != VTTS_OK) {
        vtts_session_free(vs);
        return false;
    }

    size_t lex_sz = 0;
    FILE *lfp = open_lex_file(voice_path, &lex_sz);
    if (lfp) {
        vs->lex_bytes = lex_sz;
        vs->lex_blob = ztts_alloc_psram_aligned16(vs->lex_bytes);
        if (vs->lex_blob && fread(vs->lex_blob, 1, vs->lex_bytes, lfp) == vs->lex_bytes &&
            vtts_lex_init(&vs->lex, vs->lex_blob, vs->lex_bytes) == 0) {
            vs->has_lex = true;
        }
        fclose(lfp);
    }

    size_t rt_bytes = vtts_runtime_bytes();
    vs->rt_raw = ztts_alloc_psram_aligned16(rt_bytes);
    if (!vs->rt_raw || vtts_runtime_bind(vs->rt_raw, rt_bytes) != VTTS_OK) {
        vtts_session_free(vs);
        return false;
    }

    vs->ws = (vtts_text_ws *)ztts_alloc_psram_aligned16(sizeof(vtts_text_ws));
    vs->arena_bytes = vtts_stream_arena_bytes(&vs->model, VTTS_TEXT_MAX_IDS, 64);
    ESP_LOGI(TAG, "vtts stream arena=%u bytes (sr=%d tok=%d)",
             (unsigned)vs->arena_bytes, vs->model.sample_rate, vtts_token_set(&vs->model));
    vs->arena = ztts_alloc_psram_aligned16(vs->arena_bytes);
    if (!vs->ws || !vs->arena) {
        vtts_session_free(vs);
        return false;
    }

    vs->fast_scratch = ztts_alloc_sram_aligned16(16384);
    if (vs->fast_scratch) {
        vtts_set_fast_scratch(vs->fast_scratch, 16384);
    }

    int tokset = vtts_token_set(&vs->model);
    if (vtts_text_model_lang(tokset, vs->model.text_mode, &vs->lang) != 0) {
        vs->lang = (tokset == VTTS_TOKSET_V1) ? VTTS_LANG_V1 : VTTS_LANG_VI;
    }
    vs->valid = true;
    return true;
}

#endif /* ZTTS_HAVE_VTTS */

/* ---- Tier 4: Plan C Studio (.mp3 + .sync.json) ---- */

static int parse_sync_json(const char *path) {
    free_segments();
    if (!path || !path[0]) return 0;
    struct stat st;
    if (stat(path, &st) != 0 || st.st_size <= 0 || st.st_size > 512 * 1024) return 0;

    char *buf = heap_caps_malloc((size_t)st.st_size + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) return 0;
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        heap_caps_free(buf);
        return 0;
    }
    size_t got = fread(buf, 1, (size_t)st.st_size, fp);
    fclose(fp);
    buf[got] = '\0';

    cJSON *root = cJSON_Parse(buf);
    heap_caps_free(buf);
    if (!root) return 0;

    cJSON *t = cJSON_GetObjectItem(root, "title");
    if (!cJSON_IsString(t)) t = cJSON_GetObjectItem(root, "book");
    if (cJSON_IsString(t) && t->valuestring && t->valuestring[0]) {
        lock_tts();
        snprintf(s_tts.title, sizeof(s_tts.title), "%s", t->valuestring);
        unlock_tts();
    }

    cJSON *arr = cJSON_GetObjectItem(root, "segments");
    if (!cJSON_IsArray(arr)) arr = cJSON_GetObjectItem(root, "sentences");
    if (!cJSON_IsArray(arr)) arr = cJSON_GetObjectItem(root, "chunks");

    if (cJSON_IsArray(arr)) {
        int count = cJSON_GetArraySize(arr);
        if (count > ZTTS_MAX_SENTENCES) count = ZTTS_MAX_SENTENCES;
        s_tts.segments = heap_caps_calloc((size_t)(count > 0 ? count : 1), sizeof(ztts_segment_t),
                                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (s_tts.segments) {
            for (int i = 0; i < count; ++i) {
                cJSON *item = cJSON_GetArrayItem(arr, i);
                cJSON *txt = item ? cJSON_GetObjectItem(item, "text") : NULL;
                if (!cJSON_IsString(txt) || !txt->valuestring) continue;
                cJSON *s_ms = cJSON_GetObjectItem(item, "start_ms");
                cJSON *e_ms = cJSON_GetObjectItem(item, "end_ms");
                int64_t start_v = cJSON_IsNumber(s_ms) ? (int64_t)s_ms->valuedouble : -1;
                int64_t end_v = cJSON_IsNumber(e_ms) ? (int64_t)e_ms->valuedouble : -1;
                if (start_v < 0) {
                    cJSON *s_sec = cJSON_GetObjectItem(item, "start");
                    cJSON *e_sec = cJSON_GetObjectItem(item, "end");
                    start_v = cJSON_IsNumber(s_sec) ? (int64_t)(s_sec->valuedouble * 1000.0) : 0;
                    end_v = cJSON_IsNumber(e_sec) ? (int64_t)(e_sec->valuedouble * 1000.0) : (start_v + 3000);
                }
                size_t slen = strlen(txt->valuestring);
                char *copy = malloc(slen + 1);
                if (!copy) break;
                memcpy(copy, txt->valuestring, slen + 1);
                s_tts.segments[s_tts.segment_count].text = copy;
                s_tts.segments[s_tts.segment_count].start_ms = start_v;
                s_tts.segments[s_tts.segment_count].end_ms = end_v;
                s_tts.segment_count++;
            }
        }
    }
    cJSON_Delete(root);
    return s_tts.segment_count;
}

typedef struct {
    int last_idx;
} studio_sync_ctx_t;

static void on_studio_progress(uint64_t elapsed_ms, void *ctx) {
    studio_sync_ctx_t *sc = (studio_sync_ctx_t *)ctx;
    if (s_tts.segment_count <= 0) return;

    int found = sc->last_idx;
    if (found < 0 || found >= s_tts.segment_count) found = 0;

    for (int i = 0; i < s_tts.segment_count; ++i) {
        if ((int64_t)elapsed_ms >= s_tts.segments[i].start_ms &&
            ((int64_t)elapsed_ms <= s_tts.segments[i].end_ms || i == s_tts.segment_count - 1)) {
            found = i;
            break;
        }
    }
    if (found != sc->last_idx) {
        sc->last_idx = found;
        notify_state(ZTTS_STATE_PLAYING, found, s_tts.segments[found].text, "Đang phát Studio Audiobook");
    }
}

static bool find_first_studio_chapter(char *mp3_out, size_t mp3_cap,
                                      char *sync_out, size_t sync_cap) {
    DIR *root = opendir("/sdcard/audiobooks");
    if (!root) return false;
    struct dirent *book_ent;
    while ((book_ent = readdir(root)) != NULL) {
        if (book_ent->d_name[0] == '.') continue;
        char bdir[280];
        snprintf(bdir, sizeof(bdir), "/sdcard/audiobooks/%s", book_ent->d_name);
        DIR *bd = opendir(bdir);
        if (!bd) continue;
        struct dirent *fent;
        while ((fent = readdir(bd)) != NULL) {
            size_t flen = strlen(fent->d_name);
            if (flen > 4 && strcasecmp(fent->d_name + flen - 4, ".mp3") == 0) {
                int n1 = snprintf(mp3_out, mp3_cap, "%s/%s", bdir, fent->d_name);
                int n2 = snprintf(sync_out, sync_cap, "%s/%.*s.sync.json",
                                  bdir, (int)(flen - 4), fent->d_name);
                if (n1 > 0 && (size_t)n1 < mp3_cap && n2 > 0 && (size_t)n2 < sync_cap) {
                    closedir(bd);
                    closedir(root);
                    return true;
                }
            }
        }
        closedir(bd);
    }
    closedir(root);
    return false;
}

/* ---- Background Playback / Synthesis Workers ---- */

static void studio_worker(void *arg) {
    (void)arg;
    notify_state(ZTTS_STATE_LOADING, 0, "Đang mở sách nói Studio...", "Đang tải tệp Studio...");

    char mp3_path[256], sync_path[256];
    lock_tts();
    snprintf(mp3_path, sizeof(mp3_path), "%s", s_tts.studio_mp3);
    snprintf(sync_path, sizeof(sync_path), "%s", s_tts.studio_sync);
    unlock_tts();

    (void)parse_sync_json(sync_path);
    FILE *fp = fopen(mp3_path, "rb");
    if (!fp) {
        notify_state(ZTTS_STATE_ERROR, -1, "", "Không mở được tệp MP3 Studio");
        s_tts.running = false;
        vTaskDelete(NULL);
        return;
    }

    mp3_stream_t *mp3 = (mp3_stream_t *)ztts_alloc_psram(sizeof(*mp3));
    if (!mp3 || !mp3_stream_init(mp3)) {
        free(mp3);
        fclose(fp);
        notify_state(ZTTS_STATE_ERROR, -1, "", "Thiếu PSRAM giải mã Studio MP3");
        s_tts.running = false;
        vTaskDelete(NULL);
        return;
    }

    uint8_t *buf = (uint8_t *)ztts_alloc_psram(2048);
    if (!buf) {
        fclose(fp);
        mp3_stream_deinit(mp3);
        free(mp3);
        notify_state(ZTTS_STATE_ERROR, -1, "", "Thiếu PSRAM đọc Studio MP3");
        s_tts.running = false;
        vTaskDelete(NULL);
        return;
    }

    studio_sync_ctx_t sc = { .last_idx = -1 };
    mp3->on_progress = on_studio_progress;
    mp3->progress_ctx = &sc;

    if (s_tts.segment_count > 0) {
        notify_state(ZTTS_STATE_PLAYING, 0, s_tts.segments[0].text, "Đang phát Studio Audiobook");
    } else {
        notify_state(ZTTS_STATE_PLAYING, 0, "Đang phát Studio MP3", "Đang phát Studio Audiobook");
    }

    while (!s_tts.stop_req) {
        size_t n = fread(buf, 1, 2048, fp);
        if (n == 0) break;
        if (!mp3_stream_feed(mp3, buf, n)) {
            if (s_tts.skip_delta != 0 && s_tts.segment_count > 0) {
                int delta = s_tts.skip_delta;
                s_tts.skip_delta = 0;
                int target = s_tts.segment_idx + delta;
                if (target < 0) target = 0;
                if (target >= s_tts.segment_count) target = s_tts.segment_count - 1;
                struct stat st;
                if (fstat(fileno(fp), &st) == 0 && st.st_size > 0 &&
                    s_tts.segments[s_tts.segment_count - 1].end_ms > 0) {
                    int64_t total_ms = s_tts.segments[s_tts.segment_count - 1].end_ms;
                    long off = (long)((s_tts.segments[target].start_ms * st.st_size) / total_ms);
                    fseek(fp, off, SEEK_SET);
                    mp3->inlen = 0;
                    mp3dec_init(&mp3->dec);
                    mp3->decoded_frames = (uint64_t)((s_tts.segments[target].start_ms *
                                                      (mp3->sample_rate > 0 ? mp3->sample_rate : 24000)) / 1000LL);
                    sc.last_idx = target;
                    notify_state(ZTTS_STATE_PLAYING, target, s_tts.segments[target].text,
                                 "Đang phát Studio Audiobook");
                    continue;
                }
            }
            break;
        }
    }
    if (!mp3->aborted && !s_tts.stop_req) {
        mp3_stream_drain(mp3, true);
    }

    free(buf);
    fclose(fp);
    mp3_stream_deinit(mp3);
    free(mp3);
    zonhand_audio_set_speed_bypass(false);
    zonhand_audio_close_ex(false);
    notify_state(ZTTS_STATE_IDLE, -1, "", s_tts.stop_req ? "Đã dừng phát" : "Đã đọc xong chương");
    s_tts.worker_active = false;
    s_tts.running = false;
    vTaskDelete(NULL);
}

typedef struct {
    bool use_vtts;
    bool wait_wifi;
    bool test_chime;
    uint32_t gen;
    char vtts_path[256];
} tts_worker_cfg_t;

static void report_audio_open_error(esp_err_t err) {
    const char *aerr = zonhand_audio_last_error();
    char msg[128];
    if (err == ESP_ERR_INVALID_STATE) {
        snprintf(msg, sizeof(msg), "Đã dừng âm thanh");
    } else if (aerr && aerr[0]) {
        snprintf(msg, sizeof(msg), "Lỗi âm thanh: %.96s", aerr);
    } else {
        snprintf(msg, sizeof(msg), "Không mở được bộ giải mã âm thanh BH1098G");
    }
    notify_state(ZTTS_STATE_ERROR, -1, "", msg);
}

static bool wait_prior_worker_done(uint32_t my_gen) {
    for (int i = 0; i < 150 && s_tts.worker_active; ++i) {
        if (my_gen != s_tts.session_gen || s_tts.stop_req) {
            return false;
        }
        sleep_ms(20);
    }
    return (my_gen == s_tts.session_gen && !s_tts.stop_req && !s_tts.worker_active);
}

static void tts_worker(void *arg) {
    tts_worker_cfg_t *cfg = (tts_worker_cfg_t *)arg;
    bool use_vtts = cfg->use_vtts;
    bool wait_wifi = cfg->wait_wifi;
    bool test_chime = cfg->test_chime;
    uint32_t my_gen = cfg->gen;
    char *vtts_path = (char *)ztts_alloc_psram(256);
    if (vtts_path) {
        snprintf(vtts_path, 256, "%s", cfg->vtts_path);
    }
    free(cfg);

    if (!vtts_path || !wait_prior_worker_done(my_gen)) {
        free(vtts_path);
        if (my_gen == s_tts.session_gen) s_tts.running = false;
        vTaskDelete(NULL);
        return;
    }
    s_tts.worker_active = true;

    if (test_chime) {
        notify_state(ZTTS_STATE_LOADING, 0, "Đang kiểm tra loa & Bluetooth...",
                     "Đang khởi động âm thanh...");
        esp_err_t cerr = zonhand_audio_play_test_chime();
        if (cerr == ESP_OK) {
            notify_state(ZTTS_STATE_IDLE, 0, "Đã phát âm báo thử loa thành công",
                         "Âm thanh phần cứng hoạt động bình thường");
        } else {
            report_audio_open_error(cerr);
        }
        zonhand_audio_close_ex(false);
        free(vtts_path);
        s_tts.worker_active = false;
        if (my_gen == s_tts.session_gen) s_tts.running = false;
        vTaskDelete(NULL);
        return;
    }

    if (wait_wifi && !use_vtts) {
        notify_state(ZTTS_STATE_LOADING, 0, "Đang kết nối Wi-Fi...", "Đang kết nối Wi-Fi...");
        int elapsed = 0;
        while (!s_tts.stop_req && my_gen == s_tts.session_gen &&
               !wifi_available_for_tts() && elapsed < ZTTS_WIFI_WAIT_MS) {
            sleep_ms(200);
            elapsed += 200;
        }
        if (s_tts.stop_req || my_gen != s_tts.session_gen) {
            free(vtts_path);
            s_tts.worker_active = false;
            if (my_gen == s_tts.session_gen) s_tts.running = false;
            vTaskDelete(NULL);
            return;
        }
    }

    notify_state(ZTTS_STATE_LOADING, 0, "Đang khởi động âm thanh...", "Đang khởi động âm thanh...");
    esp_err_t aerr = zonhand_audio_open(use_vtts ? 22050 : 24000, 1);
    if (aerr != ESP_OK) {
        report_audio_open_error(aerr);
        zonhand_audio_close_ex(false);
        free(vtts_path);
        s_tts.worker_active = false;
        if (my_gen == s_tts.session_gen) s_tts.running = false;
        vTaskDelete(NULL);
        return;
    }

#if ZTTS_HAVE_VTTS
    vtts_session_t *vs = (vtts_session_t *)ztts_alloc_psram(sizeof(*vs));
    if (!vs) {
        notify_state(ZTTS_STATE_ERROR, -1, "", "Thiếu PSRAM khởi tạo VieNeu SD");
        zonhand_audio_set_speed_bypass(false);
        zonhand_audio_close_ex(false);
        free(vtts_path);
        s_tts.worker_active = false;
        if (my_gen == s_tts.session_gen) s_tts.running = false;
        vTaskDelete(NULL);
        return;
    }
    if (use_vtts) {
        notify_state(ZTTS_STATE_LOADING, 0, "Đang nạp giọng đọc ngoại tuyến...", "Đang nạp giọng VieNeu SD...");
        if (!vtts_session_load(vs, vtts_path)) {
            if (s_tts.mode == ZTTS_MODE_AUTO) {
                vtts_session_free(vs);
                use_vtts = false;
            } else {
                free(vs);
                notify_state(ZTTS_STATE_ERROR, -1, "", "Lỗi nạp gói giọng VieNeu SD");
                zonhand_audio_set_speed_bypass(false);
                zonhand_audio_close_ex(false);
                free(vtts_path);
                s_tts.worker_active = false;
                if (my_gen == s_tts.session_gen) s_tts.running = false;
                vTaskDelete(NULL);
                return;
            }
        }
    }
#endif

    int idx = 0;
    while (!s_tts.stop_req && my_gen == s_tts.session_gen && idx < s_tts.segment_count) {
        if (s_tts.skip_delta != 0) {
            idx += s_tts.skip_delta;
            s_tts.skip_delta = 0;
            if (idx < 0) idx = 0;
            if (idx >= s_tts.segment_count) break;
        }
        while (s_tts.paused && !s_tts.stop_req && my_gen == s_tts.session_gen && s_tts.skip_delta == 0) {
            sleep_ms(30);
        }
        if (s_tts.stop_req || my_gen != s_tts.session_gen) break;
        if (s_tts.skip_delta != 0) continue;

        const char *sentence = s_tts.segments[idx].text;
        ztts_mode_t mode = s_tts.mode;

        if (use_vtts || mode == ZTTS_MODE_VTTS_OFFLINE) {
#if ZTTS_HAVE_VTTS
            if (!vs->valid) {
                notify_state(ZTTS_STATE_ERROR, -1, "",
                             "Chưa có giọng VieNeu SD · Bấm Tải VieNeu");
                break;
            }
            s_tts.active_tier = ZTTS_MODE_VTTS_OFFLINE;
            zonhand_audio_set_speed_bypass(true);
            notify_state(ZTTS_STATE_PLAYING, idx, sentence, "Đang đọc ngoại tuyến (VieNeu SD)");
            vtts_synth_ctx_t sctx = {
                .model = &vs->model,
                .arena = vs->arena,
                .arena_bytes = vs->arena_bytes,
            };
            vtts_text_opts opts = {
                .lang = vs->lang,
                .lex = vs->has_lex ? &vs->lex : NULL,
            };
            (void)vtts_text_to_ids_ex(sentence, vs->ws, &opts, on_vtts_ids_chunk, &sctx);
            if (!sctx.aborted && !s_tts.stop_req && s_tts.skip_delta == 0) {
                zonhand_audio_flush();
            }
#else
            notify_state(ZTTS_STATE_ERROR, -1, "", "VieNeu SD chưa bật trong cấu hình");
            break;
#endif
        } else if (mode == ZTTS_MODE_EDGE_ONLINE) {
            s_tts.active_tier = ZTTS_MODE_EDGE_ONLINE;
            zonhand_audio_set_speed_bypass(false);
            notify_state(ZTTS_STATE_PLAYING, idx, sentence, "Đang đọc trực tuyến");
            esp_err_t err = stream_edge_neural_sentence(sentence);
            if (err != ESP_OK && !s_tts.stop_req && s_tts.skip_delta == 0) {
                err = stream_google_tts_sentence(sentence);
                if (err == ESP_OK) {
                    notify_state(ZTTS_STATE_PLAYING, idx, sentence, "Đang đọc trực tuyến (Google)");
                } else {
                    notify_state(ZTTS_STATE_ERROR, idx, sentence,
                                 wifi_available_for_tts() ? "Không kết nối được máy chủ đọc sách"
                                                          : "Chưa có kết nối Wi-Fi");
                    break;
                }
            }
        } else if (mode == ZTTS_MODE_GEMINI_TTS) {
            s_tts.active_tier = ZTTS_MODE_GEMINI_TTS;
            zonhand_audio_set_speed_bypass(false);
            notify_state(ZTTS_STATE_PLAYING, idx, sentence, "Đang đọc giọng Gemini (BYOK)");
            if (play_gemini_tts_sentence(sentence) != ESP_OK && !s_tts.stop_req && s_tts.skip_delta == 0) {
                notify_state(ZTTS_STATE_ERROR, idx, sentence, "Lỗi giọng Gemini hoặc thiếu API key");
                break;
            }
        } else { /* ZTTS_MODE_AUTO */
            esp_err_t err = ESP_FAIL;
            if (wifi_available_for_tts()) {
                s_tts.active_tier = ZTTS_MODE_EDGE_ONLINE;
                zonhand_audio_set_speed_bypass(false);
                notify_state(ZTTS_STATE_PLAYING, idx, sentence, "Đang đọc trực tuyến (Z-Hub)");
                err = stream_edge_neural_sentence(sentence);
                if (err != ESP_OK && !s_tts.stop_req && s_tts.skip_delta == 0) {
                    notify_state(ZTTS_STATE_PLAYING, idx, sentence, "Đang đọc trực tuyến (Google)");
                    err = stream_google_tts_sentence(sentence);
                }
                if (err != ESP_OK && s_tts.gemini_key[0] && !s_tts.stop_req && s_tts.skip_delta == 0) {
                    s_tts.active_tier = ZTTS_MODE_GEMINI_TTS;
                    notify_state(ZTTS_STATE_PLAYING, idx, sentence, "Chuyển sang giọng Gemini...");
                    err = play_gemini_tts_sentence(sentence);
                }
            }
            if (err != ESP_OK && !s_tts.stop_req && s_tts.skip_delta == 0) {
#if ZTTS_HAVE_VTTS
                if (!vs->valid && find_first_vtts_file(vtts_path, 256)) {
                    if (zonhand_audio_open(22050, 1) == ESP_OK) {
                        (void)vtts_session_load(vs, vtts_path);
                    }
                }
                if (vs->valid) {
                    s_tts.active_tier = ZTTS_MODE_VTTS_OFFLINE;
                    zonhand_audio_set_speed_bypass(true);
                    notify_state(ZTTS_STATE_PLAYING, idx, sentence, "Đang đọc ngoại tuyến (VieNeu SD)");
                    vtts_synth_ctx_t sctx = {
                        .model = &vs->model,
                        .arena = vs->arena,
                        .arena_bytes = vs->arena_bytes,
                    };
                    vtts_text_opts opts = {
                        .lang = vs->lang,
                        .lex = vs->has_lex ? &vs->lex : NULL,
                    };
                    (void)vtts_text_to_ids_ex(sentence, vs->ws, &opts, on_vtts_ids_chunk, &sctx);
                    if (!sctx.aborted) zonhand_audio_flush();
                    err = ESP_OK;
                }
#endif
                if (err != ESP_OK) {
                    notify_state(ZTTS_STATE_ERROR, idx, sentence,
                                 wifi_available_for_tts() ? "Lỗi kết nối dịch vụ đọc sách"
                                                          : "Chưa có Wi-Fi và chưa tải VieNeu SD");
                    break;
                }
            }
        }

        if (s_tts.skip_delta == 0 && !s_tts.stop_req && my_gen == s_tts.session_gen) {
            ++idx;
        }
    }

#if ZTTS_HAVE_VTTS
    vtts_session_free(vs);
    free(vs);
#endif
    free(vtts_path);
    zonhand_audio_set_speed_bypass(false);
    zonhand_audio_close_ex(false);
    if (my_gen == s_tts.session_gen && s_tts.state != ZTTS_STATE_ERROR) {
        notify_state(ZTTS_STATE_IDLE, -1, "", s_tts.stop_req ? "Đã dừng đọc" : "Đã đọc xong");
    }
    s_tts.worker_active = false;
    if (my_gen == s_tts.session_gen) {
        s_tts.running = false;
    }
    vTaskDelete(NULL);
}

/* ---- Public API ---- */

esp_err_t ztts_play_test_chime(ztts_event_cb_t callback) {
    prefs_load_once();
    zonhand_audio_preload_prefs();
    ztts_stop();

    lock_tts();
    snprintf(s_tts.title, sizeof(s_tts.title), "Thử nghiệm âm thanh");
    s_tts.cb = callback;
    s_tts.cb_user = NULL;
    s_tts.stop_req = false;
    s_tts.paused = false;
    s_tts.skip_delta = 0;
    s_tts.progress_pct = 0;
    uint32_t gen = ++s_tts.session_gen;
    unlock_tts();

    tts_worker_cfg_t *cfg = calloc(1, sizeof(tts_worker_cfg_t));
    if (!cfg) return ESP_ERR_NO_MEM;
    cfg->test_chime = true;
    cfg->gen = gen;

    s_tts.running = true;
    BaseType_t ok;
#ifndef ZONHAND_SIM
    ok = xTaskCreatePinnedToCoreWithCaps(
        tts_worker, "ztts_chime", 16384, cfg, 4, NULL, 0,
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    ok = xTaskCreatePinnedToCore(tts_worker, "ztts_chime", 16384, cfg, 4, NULL, 0);
#endif
    if (ok != pdPASS) {
        free(cfg);
        s_tts.running = false;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t ztts_speak_text(const char *title, const char *text, ztts_event_cb_t callback) {
    return ztts_speak_text_ex(title, text, callback, NULL);
}

esp_err_t ztts_speak_text_ex(const char *title, const char *text,
                             ztts_event_cb_t callback, void *user) {
    prefs_load_once();
    zonhand_audio_preload_prefs();
    ztts_stop();

    if (s_tts.mode == ZTTS_MODE_STUDIO_SYNC) {
        char mp3[256], sync[256];
        if (find_first_studio_chapter(mp3, sizeof(mp3), sync, sizeof(sync))) {
            s_tts.cb_user = user;
            return ztts_play_studio(mp3, sync, callback);
        }
        notify_state(ZTTS_STATE_ERROR, -1, "", "Chưa có sách nói trong /sdcard/audiobooks/");
        return ESP_ERR_NOT_FOUND;
    }

    if (!text || !text[0]) return ESP_ERR_INVALID_ARG;

    lock_tts();
    snprintf(s_tts.title, sizeof(s_tts.title), "%s", (title && title[0]) ? title : "Đọc sách");
    s_tts.cb = callback;
    s_tts.cb_user = user;
    s_tts.stop_req = false;
    s_tts.paused = false;
    s_tts.skip_delta = 0;
    s_tts.progress_pct = 0;
    uint32_t gen = ++s_tts.session_gen;
    unlock_tts();

    if (split_sentences(text) <= 0) {
        notify_state(ZTTS_STATE_ERROR, -1, "", "Không có văn bản hợp lệ để đọc");
        return ESP_ERR_INVALID_ARG;
    }

    tts_worker_cfg_t *cfg = calloc(1, sizeof(tts_worker_cfg_t));
    if (!cfg) return ESP_ERR_NO_MEM;
    cfg->gen = gen;

    bool has_vtts_file = find_first_vtts_file(cfg->vtts_path, sizeof(cfg->vtts_path));
    if (s_tts.mode == ZTTS_MODE_VTTS_OFFLINE) {
        if (!has_vtts_file) {
            free(cfg);
            notify_state(ZTTS_STATE_ERROR, -1, "",
                         "Chưa có giọng VieNeu SD · Bấm Tải VieNeu");
            return ESP_ERR_NOT_FOUND;
        }
        cfg->use_vtts = true;
    } else if (!wifi_available_for_tts()) {
#ifndef ZONHAND_SIM
        char ssid[33] = {0};
        bool configured = false;
        if (read_pico_transfer_get_saved_wifi(ssid, &configured) == ESP_OK && configured) {
            if (read_pico_transfer_preempt_for_network() == ESP_OK) {
                cfg->wait_wifi = true;
            }
        }
        if (!cfg->wait_wifi && s_tts.mode == ZTTS_MODE_AUTO && has_vtts_file) {
            cfg->use_vtts = true;
        } else if (!cfg->wait_wifi && !has_vtts_file) {
            free(cfg);
            notify_state(ZTTS_STATE_ERROR, -1, "",
                         "Chưa có Wi-Fi · Bấm Tải VieNeu hoặc nối mạng");
            return ESP_ERR_INVALID_STATE;
        }
#else
        if (s_tts.mode == ZTTS_MODE_AUTO && has_vtts_file) {
            cfg->use_vtts = true;
        }
#endif
    }

    s_tts.running = true;
    BaseType_t ok;
#ifndef ZONHAND_SIM
    if (cfg->use_vtts || s_tts.mode == ZTTS_MODE_AUTO) {
        ok = xTaskCreatePinnedToCoreWithCaps(
            tts_worker, "ztts_core1", 28672, cfg, 4, NULL, 1,
            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    } else {
        ok = xTaskCreatePinnedToCoreWithCaps(
            tts_worker, "ztts_net", 28672, cfg, 4, NULL, 0,
            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
#else
    ok = xTaskCreatePinnedToCore(tts_worker, "ztts_sim", 28672, cfg, 4, NULL, 1);
#endif
    if (ok != pdPASS) {
        free(cfg);
        s_tts.running = false;
        notify_state(ZTTS_STATE_ERROR, -1, "", "Không khởi tạo được luồng Nghe sách");
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t ztts_play_studio(const char *mp3_path, const char *sync_json_path,
                           ztts_event_cb_t callback) {
    prefs_load_once();
    zonhand_audio_preload_prefs();
    ztts_stop();
    if (!mp3_path || !mp3_path[0]) return ESP_ERR_INVALID_ARG;

    lock_tts();
    snprintf(s_tts.studio_mp3, sizeof(s_tts.studio_mp3), "%s", mp3_path);
    snprintf(s_tts.studio_sync, sizeof(s_tts.studio_sync), "%s", sync_json_path ? sync_json_path : "");
    snprintf(s_tts.title, sizeof(s_tts.title), "Studio Audiobook");
    s_tts.cb = callback;
    s_tts.stop_req = false;
    s_tts.paused = false;
    s_tts.skip_delta = 0;
    s_tts.progress_pct = 0;
    s_tts.active_tier = ZTTS_MODE_STUDIO_SYNC;
    ++s_tts.session_gen;
    unlock_tts();

    s_tts.running = true;
    s_tts.worker_active = true;
#ifndef ZONHAND_SIM
    BaseType_t ok = xTaskCreatePinnedToCoreWithCaps(
        studio_worker, "ztts_studio", 28672, NULL, 4, NULL, 0,
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    BaseType_t ok = xTaskCreatePinnedToCore(studio_worker, "ztts_studio", 28672, NULL, 4, NULL, 0);
#endif
    if (ok != pdPASS) {
        s_tts.worker_active = false;
        s_tts.running = false;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void ztts_stop(void) {
    lock_tts();
    ++s_tts.session_gen;
    s_tts.stop_req = true;
    s_tts.paused = false;
    unlock_tts();
    bh1098g_cancel_pending();

    if (!s_tts.running && !s_tts.worker_active) {
        if (zonhand_audio_is_open()) {
            zonhand_audio_close_ex(false);
        }
        return;
    }
    /* Non-blocking bound: wait at most ~250ms on UI thread so UI never freezes */
    for (int i = 0; i < 12 && (s_tts.running || s_tts.worker_active); ++i) {
        sleep_ms(20);
    }
    if (!s_tts.worker_active && zonhand_audio_is_open()) {
        zonhand_audio_close_ex(false);
    }
    lock_tts();
    s_tts.running = false;
    s_tts.state = ZTTS_STATE_IDLE;
    snprintf(s_tts.status_text, sizeof(s_tts.status_text), "Đã dừng đọc");
    unlock_tts();
}

void ztts_pause_resume(void) {
    if (!s_tts.running) return;
    s_tts.paused = !s_tts.paused;
    zonhand_audio_set_paused(s_tts.paused);
    notify_state(s_tts.paused ? ZTTS_STATE_PAUSED : ZTTS_STATE_PLAYING,
                 s_tts.segment_idx, NULL,
                 s_tts.paused ? "Đang tạm dừng" : "Đang tiếp tục đọc");
}

void ztts_next_sentence(void) {
    if (!s_tts.running) return;
    s_tts.paused = false;
    zonhand_audio_set_paused(false);
    s_tts.skip_delta += 1;
}

void ztts_prev_sentence(void) {
    if (!s_tts.running) return;
    s_tts.paused = false;
    zonhand_audio_set_paused(false);
    s_tts.skip_delta -= 1;
}

bool ztts_is_playing(void) {
    return s_tts.running && !s_tts.paused;
}

bool ztts_is_paused(void) {
    return s_tts.running && s_tts.paused;
}

bool ztts_is_active(void) {
    return s_tts.running;
}

ztts_state_t ztts_get_state(void) {
    return s_tts.state;
}

bool ztts_get_current_caption(char *book_out, size_t cap_b,
                              char *line_out, size_t cap_l,
                              int *progress_pct) {
    lock_tts();
    bool active = s_tts.running && s_tts.current_line[0] != '\0';
    if (book_out && cap_b > 0) snprintf(book_out, cap_b, "%s", s_tts.title);
    if (line_out && cap_l > 0) snprintf(line_out, cap_l, "%s", s_tts.current_line);
    if (progress_pct) *progress_pct = s_tts.progress_pct;
    unlock_tts();
    return active;
}

void ztts_get_status_text(char *out, size_t cap) {
    if (!out || cap == 0) return;
    lock_tts();
    snprintf(out, cap, "%s", s_tts.status_text);
    unlock_tts();
}

int ztts_get_sentence_index(void) { return s_tts.segment_idx; }
int ztts_get_sentence_count(void) { return s_tts.segment_count; }

void ztts_set_mode(ztts_mode_t mode) {
    prefs_load_once();
    if (mode >= ZTTS_MODE_COUNT) mode = ZTTS_MODE_AUTO;
    s_tts.mode = mode;
    prefs_save_u8("mode", (uint8_t)mode);
}

ztts_mode_t ztts_get_mode(void) {
    prefs_load_once();
    return s_tts.mode;
}

const char *ztts_mode_name(ztts_mode_t mode) {
    switch (mode) {
        case ZTTS_MODE_AUTO: return "Tự động";
        case ZTTS_MODE_EDGE_ONLINE: return "Trực tuyến";
        case ZTTS_MODE_GEMINI_TTS: return "Gemini";
        case ZTTS_MODE_VTTS_OFFLINE: return "VieNeu SD";
        case ZTTS_MODE_STUDIO_SYNC: return "Studio MP3";
        default: return "Tự động";
    }
}

void ztts_set_hub_url(const char *url) {
    prefs_load_once();
    snprintf(s_tts.hub_url, sizeof(s_tts.hub_url), "%s",
             (url && url[0]) ? url : ZTTS_DEFAULT_HUB_URL);
    prefs_save_str("hub_url", s_tts.hub_url);
}

const char *ztts_get_hub_url(void) {
    prefs_load_once();
    return s_tts.hub_url;
}

void ztts_set_voice(const char *voice) {
    prefs_load_once();
    snprintf(s_tts.voice, sizeof(s_tts.voice), "%s",
             (voice && voice[0]) ? voice : ZTTS_DEFAULT_VOICE);
    prefs_save_str("voice", s_tts.voice);
}

const char *ztts_get_voice(void) {
    prefs_load_once();
    return s_tts.voice;
}

void ztts_set_gemini_key(const char *api_key) {
    prefs_load_once();
    snprintf(s_tts.gemini_key, sizeof(s_tts.gemini_key), "%s", api_key ? api_key : "");
    prefs_save_str("gem_key", s_tts.gemini_key);
}

bool ztts_has_gemini_key(void) {
    prefs_load_once();
    return s_tts.gemini_key[0] != '\0';
}

void ztts_set_offline_voice_path(const char *vtts_path) {
    prefs_load_once();
    snprintf(s_tts.offline_voice_path, sizeof(s_tts.offline_voice_path), "%s",
             vtts_path ? vtts_path : "");
    prefs_save_str("vtts_path", s_tts.offline_voice_path);
}

const char *ztts_get_offline_voice_path(void) {
    prefs_load_once();
    return s_tts.offline_voice_path;
}

/* ---- 1-Tap VieNeu (.vtts) Offline Voice Pack Installer ---- */

void ztts_vieneu_get_status(ztts_voice_pack_status_t *out) {
    if (!out) return;
    prefs_load_once();
    memset(out, 0, sizeof(*out));
    if (!s_dl.count_valid) {
        (void)ztts_list_offline_voices(NULL, 0);
    }

    char best_name[64] = {0};
    lock_tts();
    out->active = s_dl.active;
    out->done = s_dl.done;
    out->ok = s_dl.ok;
    out->pct = s_dl.pct;
    out->installed_count = s_dl.installed_count;
    if (s_tts.offline_voice_path[0]) {
        const char *slash = strrchr(s_tts.offline_voice_path, '/');
        snprintf(best_name, sizeof(best_name), "%.63s", slash ? slash + 1 : s_tts.offline_voice_path);
    }
    snprintf(out->status, sizeof(out->status), "%s", s_dl.status);
    unlock_tts();

    if (!best_name[0] && out->installed_count > 0) {
        char first[1][64] = {{0}};
        if (ztts_list_offline_voices(first, 1) > 0) {
            snprintf(best_name, sizeof(best_name), "%s", first[0]);
        } else {
            snprintf(best_name, sizeof(best_name), "vtts-vien-nuen-m-v0.13.q8.vtts");
        }
    }
    snprintf(out->active_model, sizeof(out->active_model), "%s", best_name);
    if (!out->active && !out->done && out->installed_count > 0 &&
        strcmp(out->status, "Chưa tải giọng VieNeu SD") == 0) {
        snprintf(out->status, sizeof(out->status), "VieNeu SD sẵn sàng (%d giọng)",
                 out->installed_count);
    }
}

#ifdef ZONHAND_SIM

esp_err_t ztts_vieneu_download_start(void) {
    prefs_load_once();
    struct stat st = {0};
    if (stat("/sdcard/voices/vtts-vien-nuen-m-v0.13.q8.vtts", &st) == 0 && st.st_size <= 64) {
        unlink("/sdcard/voices/vtts-vien-nuen-m-v0.13.q8.vtts");
    }
    int real_cnt = ztts_list_offline_voices(NULL, 0);
    char best[192] = {0};
    if (find_first_vtts_file(best, sizeof(best))) {
        ztts_set_offline_voice_path(best);
    } else {
        ztts_set_offline_voice_path("/sdcard/voices/vtts-vien-nuen-m-v0.13.q8.vtts");
    }

    lock_tts();
    s_dl.installed_count = real_cnt > 0 ? real_cnt : 1;
    s_dl.count_valid = true;
    s_dl.active = false;
    s_dl.done = true;
    s_dl.ok = true;
    s_dl.pct = 100;
    snprintf(s_dl.status, sizeof(s_dl.status), "Giọng VieNeu SD đã sẵn sàng");
    unlock_tts();
    return ESP_OK;
}

#else /* !ZONHAND_SIM */

typedef struct {
    char current_url[2048];
    char location[2048];
    bool location_overflow;
    char tmp_path[192];
    char dst_path[192];
} dl_work_t;

static void dl_set_progress(int pct, const char *msg) {
    lock_tts();
    s_dl.pct = pct;
    if (msg) snprintf(s_dl.status, sizeof(s_dl.status), "%s", msg);
    unlock_tts();
}

static void dl_finish(bool ok, int pct, const char *msg) {
    lock_tts();
    s_dl.active = false;
    s_dl.done = true;
    s_dl.ok = ok;
    s_dl.pct = pct;
    if (msg) snprintf(s_dl.status, sizeof(s_dl.status), "%s", msg);
    unlock_tts();
}

static bool dl_redirect_allowed(const char *url) {
    static const char *const prefixes[] = {
        "https://github.com/",
        "https://objects.githubusercontent.com/",
        "https://release-assets.githubusercontent.com/",
        "https://raw.githubusercontent.com/",
    };
    if (!url || !url[0] || strlen(url) >= 2048) return false;
    bool prefix_ok = false;
    for (size_t i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); ++i) {
        if (strncmp(url, prefixes[i], strlen(prefixes[i])) == 0) {
            prefix_ok = true;
            break;
        }
    }
    if (!prefix_ok) return false;
    const char *query = strchr(url, '?');
    for (const unsigned char *p = (const unsigned char *)url; *p; ++p) {
        if (*p <= 0x20 || *p >= 0x7f || *p == '\\') return false;
        if ((!query || (const char *)p < query) && p[0] == '.' && p[1] == '.') return false;
    }
    return true;
}

static esp_err_t dl_http_event(esp_http_client_event_t *evt) {
    if (!evt || evt->event_id != HTTP_EVENT_ON_HEADER || !evt->user_data ||
        !evt->header_key || !evt->header_value) {
        return ESP_OK;
    }
    dl_work_t *w = (dl_work_t *)evt->user_data;
    if (strcasecmp(evt->header_key, "Location") == 0) {
        size_t len = strnlen(evt->header_value, sizeof(w->location));
        if (len == 0 || len >= sizeof(w->location)) {
            w->location_overflow = true;
            w->location[0] = '\0';
        } else {
            memcpy(w->location, evt->header_value, len + 1);
            w->location_overflow = false;
        }
    }
    return ESP_OK;
}

static void vieneu_dl_worker(void *arg) {
    (void)arg;
    read_pico_sd_info_t sd = {0};
    if (read_pico_sd_get_info(&sd) != ESP_OK || !sd.mounted) {
        dl_finish(false, 0, "Cần gắn thẻ nhớ microSD");
        vTaskDelete(NULL);
        return;
    }

    if (!wifi_available_for_tts()) {
        char ssid[33] = {0};
        bool configured = false;
        if (read_pico_transfer_get_saved_wifi(ssid, &configured) != ESP_OK || !configured ||
            read_pico_transfer_preempt_for_network() != ESP_OK) {
            dl_finish(false, 0, "Cần kết nối Wi-Fi để tải VieNeu");
            vTaskDelete(NULL);
            return;
        }
        dl_set_progress(2, "Đang kết nối Wi-Fi để tải VieNeu...");
        int elapsed = 0;
        while (!wifi_available_for_tts() && elapsed < 15000) {
            read_pico_transfer_service_poll();
            sleep_ms(200);
            elapsed += 200;
        }
        if (!wifi_available_for_tts()) {
            dl_finish(false, 0, "Cần kết nối Wi-Fi để tải VieNeu");
            vTaskDelete(NULL);
            return;
        }
    }

    if (mkdir("/sdcard/voices", 0755) != 0 && errno != EEXIST) {
        dl_finish(false, 0, "Không tạo được thư mục /sdcard/voices");
        vTaskDelete(NULL);
        return;
    }

    dl_work_t *w = (dl_work_t *)ztts_alloc_psram(sizeof(dl_work_t));
    uint8_t *rx = heap_caps_malloc(4096, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!w || !rx) {
        free(w);
        heap_caps_free(rx);
        dl_finish(false, 0, "Thiếu PSRAM để tải VieNeu");
        vTaskDelete(NULL);
        return;
    }

    snprintf(w->current_url, sizeof(w->current_url), "%s", ZTTS_VIENEU_ZIP_URL);
    esp_http_client_handle_t client = NULL;
    int64_t content_len = -1;
    int status = 0;

    for (unsigned hop = 0; hop <= 4; ++hop) {
        w->location[0] = '\0';
        w->location_overflow = false;
        esp_http_client_config_t cfg = {
            .url = w->current_url,
            .method = HTTP_METHOD_GET,
            .timeout_ms = 20000,
            .buffer_size = 4096,
            .buffer_size_tx = 4096,
            .crt_bundle_attach = esp_crt_bundle_attach,
            .disable_auto_redirect = true,
            .keep_alive_enable = true,
            .event_handler = dl_http_event,
            .user_data = w,
        };
        client = esp_http_client_init(&cfg);
        if (!client) break;
        esp_http_client_set_header(client, "User-Agent", "zOnhand/0.0.13 (Metalio47; ESP32-S31)");
        esp_http_client_set_header(client, "Accept-Encoding", "identity");
        if (esp_http_client_open(client, 0) != ESP_OK) {
            esp_http_client_cleanup(client);
            client = NULL;
            break;
        }
        content_len = esp_http_client_fetch_headers(client);
        status = esp_http_client_get_status_code(client);
        bool is_redir = (status == 301 || status == 302 || status == 303 ||
                         status == 307 || status == 308);
        if (is_redir) {
            esp_http_client_close(client);
            esp_http_client_cleanup(client);
            client = NULL;
            if (hop >= 4 || w->location_overflow || !dl_redirect_allowed(w->location)) {
                break;
            }
            snprintf(w->current_url, sizeof(w->current_url), "%s", w->location);
            continue;
        }
        break;
    }

    if (!client || status != 200) {
        if (client) {
            esp_http_client_close(client);
            esp_http_client_cleanup(client);
        }
        free(w);
        heap_caps_free(rx);
        char msg[80];
        snprintf(msg, sizeof(msg), status > 0 ? "Lỗi tải VieNeu (HTTP %d)" : "Không nối được máy chủ VieNeu", status);
        dl_finish(false, 0, msg);
        vTaskDelete(NULL);
        return;
    }

    (void)unlink(ZTTS_VIENEU_ZIP_TMP);
    FILE *zfp = fopen(ZTTS_VIENEU_ZIP_TMP, "wb");
    if (!zfp) {
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        free(w);
        heap_caps_free(rx);
        dl_finish(false, 0, "Không ghi được tệp tạm trên thẻ nhớ");
        vTaskDelete(NULL);
        return;
    }

    esp_http_client_set_timeout_ms(client, 3000);
    int64_t total_written = 0;
    int64_t idle_deadline = esp_timer_get_time() + 30000000LL;
    bool dl_ok = false;
    int last_reported_pct = -1;

    dl_set_progress(5, "Đang tải gói giọng VieNeu (5%)...");
    for (;;) {
        read_pico_transfer_service_poll();
        int n = esp_http_client_read(client, (char *)rx, 4096);
        if (n > 0) {
            if (fwrite(rx, 1, (size_t)n, zfp) != (size_t)n) {
                break;
            }
            total_written += n;
            idle_deadline = esp_timer_get_time() + 30000000LL;
            int pct = (content_len > 0)
                      ? (int)((total_written * 80LL) / content_len)
                      : (int)(5 + (total_written / (256 * 1024)) * 5);
            if (pct > 80) pct = 80;
            if (pct != last_reported_pct) {
                last_reported_pct = pct;
                char msg[64];
                snprintf(msg, sizeof(msg), "Đang tải gói giọng VieNeu (%d%%)...", pct);
                dl_set_progress(pct, msg);
            }
        } else if (n == 0 && esp_http_client_is_complete_data_received(client)) {
            dl_ok = (total_written > 1024);
            break;
        } else if (n < 0 && n != -ESP_ERR_HTTP_EAGAIN) {
            break;
        } else {
            if (esp_timer_get_time() >= idle_deadline) break;
            sleep_ms(20);
        }
    }

    fclose(zfp);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    heap_caps_free(rx);

    if (!dl_ok) {
        (void)unlink(ZTTS_VIENEU_ZIP_TMP);
        free(w);
        dl_finish(false, 0, "Tải gói giọng VieNeu bị gián đoạn");
        vTaskDelete(NULL);
        return;
    }

    dl_set_progress(82, "Đang giải nén giọng VieNeu SD...");
    zip_reader_t *zr = NULL;
    if (zip_open(ZTTS_VIENEU_ZIP_TMP, &zr) != ESP_OK || !zr) {
        (void)unlink(ZTTS_VIENEU_ZIP_TMP);
        free(w);
        dl_finish(false, 0, "Tệp nén VieNeu không hợp lệ");
        vTaskDelete(NULL);
        return;
    }

    int extracted_vtts = 0;
    int extracted_total = 0;
    size_t n_entries = zip_entry_count(zr);

    for (size_t i = 0; i < n_entries; ++i) {
        const char *ename = zip_entry_name(zr, (int)i);
        if (!ename) continue;
        const char *slash = strrchr(ename, '/');
        const char *base = slash ? slash + 1 : ename;
        if (!base[0] || base[0] == '.') continue;
        bool is_vtts = vtts_filename_valid(base);
        bool is_lex = (strcmp(base, "lex_en.bin") == 0);
        if (!is_vtts && !is_lex) continue;

        size_t esize = zip_entry_size(zr, (int)i);
        if (esize == 0 || esize > ZIP_OUTPUT_MAX) continue;
        uint8_t *ebuf = (uint8_t *)ztts_alloc_psram_aligned16(esize);
        if (!ebuf) continue;

        bool entry_ok = (zip_extract(zr, (int)i, ebuf, esize) == ESP_OK);
        if (entry_ok && is_vtts) {
            entry_ok = (esize >= 4 && memcmp(ebuf, "VTTS", 4) == 0);
#if ZTTS_HAVE_VTTS
            if (entry_ok) {
                vtts_model *vm = (vtts_model *)ztts_alloc_psram(sizeof(vtts_model));
                if (!vm || vtts_init(vm, ebuf, esize) != VTTS_OK) {
                    entry_ok = false;
                }
                free(vm);
            }
#endif
        }

        if (entry_ok) {
            snprintf(w->tmp_path, sizeof(w->tmp_path), "/sdcard/voices/%s.tmp", base);
            snprintf(w->dst_path, sizeof(w->dst_path), "/sdcard/voices/%s", base);
            FILE *efp = fopen(w->tmp_path, "wb");
            if (efp) {
                size_t wr = fwrite(ebuf, 1, esize, efp);
                fflush(efp);
                fclose(efp);
                if (wr == esize) {
                    (void)unlink(w->dst_path);
                    if (rename(w->tmp_path, w->dst_path) == 0) {
                        extracted_total++;
                        if (is_vtts) extracted_vtts++;
                    } else {
                        (void)unlink(w->tmp_path);
                    }
                } else {
                    (void)unlink(w->tmp_path);
                }
            }
        }
        heap_caps_free(ebuf);

        int pct = 80 + ((extracted_total * 19) / 7);
        if (pct > 99) pct = 99;
        dl_set_progress(pct, "Đang cài đặt giọng VieNeu SD...");
    }

    zip_close(zr);
    (void)unlink(ZTTS_VIENEU_ZIP_TMP);

    if (extracted_vtts > 0) {
        ztts_invalidate_offline_cache();
        (void)ztts_list_offline_voices(NULL, 0);
        if (vtts_file_valid("/sdcard/voices/vtts-vien-nuen-m-v0.13.q8.vtts")) {
            ztts_set_offline_voice_path("/sdcard/voices/vtts-vien-nuen-m-v0.13.q8.vtts");
        } else if (find_first_vtts_file(w->dst_path, sizeof(w->dst_path))) {
            ztts_set_offline_voice_path(w->dst_path);
        }
        free(w);
        dl_finish(true, 100, "Đã cài đặt giọng VieNeu SD");
    } else {
        ztts_invalidate_offline_cache();
        (void)ztts_list_offline_voices(NULL, 0);
        free(w);
        dl_finish(false, 0, "Không giải nén được tệp .vtts hợp lệ");
    }
    vTaskDelete(NULL);
}

esp_err_t ztts_vieneu_download_start(void) {
    prefs_load_once();
    lock_tts();
    if (s_dl.active) {
        unlock_tts();
        return ESP_OK;
    }
    s_dl.active = true;
    s_dl.done = false;
    s_dl.ok = false;
    s_dl.pct = 0;
    snprintf(s_dl.status, sizeof(s_dl.status), "Đang chuẩn bị tải VieNeu SD...");
    unlock_tts();

    if (xTaskCreatePinnedToCoreWithCaps(
            vieneu_dl_worker, "ztts_dl", 10240, NULL, 3, NULL, 0,
            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        dl_finish(false, 0, "Không đủ bộ nhớ tạo tác vụ tải");
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

#endif /* ZONHAND_SIM */
