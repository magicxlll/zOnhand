/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 */

#include "zai_client.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static const char *TAG = "zai";

#define ZAI_NVS_NS "zai"
#define ZAI_GEMINI_URL_FMT "https://generativelanguage.googleapis.com/v1beta/models/gemini-2.5-flash:generateContent?key=%s"
#define ZAI_GROQ_URL       "https://api.groq.com/openai/v1/chat/completions"
#define ZAI_GROQ_MODEL     "llama-3.3-70b-versatile"
#define ZAI_RESP_MAX       (64u * 1024u)
#define ZAI_PROMPT_MAX     12288u

static bool s_loaded = false;
static zai_provider_t s_provider = ZAI_PROVIDER_GEMINI;
static char s_gemini_key[ZAI_API_KEY_MAX];
static char s_groq_key[ZAI_API_KEY_MAX];

static void set_err(char *err_msg, size_t err_cap, const char *msg) {
    if (err_msg && err_cap > 0) snprintf(err_msg, err_cap, "%s", msg ? msg : "");
}

static void cfg_load(void) {
    if (s_loaded) return;
    s_loaded = true;
    nvs_handle_t h = 0;
    if (nvs_open(ZAI_NVS_NS, NVS_READONLY, &h) != ESP_OK) return;
    uint8_t p = 0;
    if (nvs_get_u8(h, "provider", &p) == ESP_OK && p <= ZAI_PROVIDER_GROQ) {
        s_provider = (zai_provider_t)p;
    }
    size_t len = sizeof(s_gemini_key);
    if (nvs_get_str(h, "gemini_key", s_gemini_key, &len) != ESP_OK) s_gemini_key[0] = '\0';
    len = sizeof(s_groq_key);
    if (nvs_get_str(h, "groq_key", s_groq_key, &len) != ESP_OK) s_groq_key[0] = '\0';
    nvs_close(h);
}

zai_provider_t zai_get_provider(void) {
    cfg_load();
    return s_provider;
}

esp_err_t zai_set_provider(zai_provider_t provider) {
    cfg_load();
    if (provider != ZAI_PROVIDER_GEMINI && provider != ZAI_PROVIDER_GROQ) return ESP_ERR_INVALID_ARG;
    s_provider = provider;
    nvs_handle_t h = 0;
    esp_err_t err = nvs_open(ZAI_NVS_NS, NVS_READWRITE, &h);
    if (err == ESP_ERR_NVS_NOT_INITIALIZED) return ESP_OK;
    if (err != ESP_OK) return err;
    err = nvs_set_u8(h, "provider", (uint8_t)provider);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

const char *zai_provider_name(zai_provider_t provider) {
    return (provider == ZAI_PROVIDER_GROQ) ? "Groq Llama-3.3" : "Gemini 2.5 Flash";
}

esp_err_t zai_set_api_key(zai_provider_t provider, const char *api_key) {
    cfg_load();
    if (provider != ZAI_PROVIDER_GEMINI && provider != ZAI_PROVIDER_GROQ) return ESP_ERR_INVALID_ARG;
    char *dst = (provider == ZAI_PROVIDER_GEMINI) ? s_gemini_key : s_groq_key;
    const char *nvs_key = (provider == ZAI_PROVIDER_GEMINI) ? "gemini_key" : "groq_key";
    if (!api_key) api_key = "";
    if (strlen(api_key) >= ZAI_API_KEY_MAX) return ESP_ERR_INVALID_SIZE;
    snprintf(dst, ZAI_API_KEY_MAX, "%s", api_key);

    nvs_handle_t h = 0;
    esp_err_t err = nvs_open(ZAI_NVS_NS, NVS_READWRITE, &h);
    if (err == ESP_ERR_NVS_NOT_INITIALIZED) return ESP_OK;
    if (err != ESP_OK) return err;
    err = nvs_set_str(h, nvs_key, dst);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

bool zai_has_api_key(zai_provider_t provider) {
    cfg_load();
    const char *k = (provider == ZAI_PROVIDER_GROQ) ? s_groq_key : s_gemini_key;
    return k[0] != '\0';
}

void zai_get_api_key_masked(zai_provider_t provider, char *out, size_t out_cap) {
    if (!out || !out_cap) return;
    cfg_load();
    const char *k = (provider == ZAI_PROVIDER_GROQ) ? s_groq_key : s_gemini_key;
    size_t n = strlen(k);
    if (n == 0) {
        out[0] = '\0';
        return;
    }
    if (n <= 8) {
        snprintf(out, out_cap, "••••••••");
        return;
    }
    snprintf(out, out_cap, "%.4s••••%.4s", k, k + n - 4);
}

/* ---- Response Buffer & Transport ---- */
typedef struct {
    char *buf;
    size_t len;
    size_t cap;
    bool overflow;
} zai_rx_t;

static bool rx_append(zai_rx_t *rx, const char *data, size_t n) {
    if (!rx || !data || n == 0) return true;
    if (rx->len + n + 1 > ZAI_RESP_MAX) {
        rx->overflow = true;
        return false;
    }
    if (rx->len + n + 1 > rx->cap) {
        size_t nc = rx->cap ? rx->cap * 2u : 8192u;
        while (nc < rx->len + n + 1) nc *= 2u;
        if (nc > ZAI_RESP_MAX) nc = ZAI_RESP_MAX;
        char *nb = (char *)heap_caps_realloc(rx->buf, nc, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!nb) nb = (char *)realloc(rx->buf, nc);
        if (!nb) return false;
        rx->buf = nb;
        rx->cap = nc;
    }
    memcpy(rx->buf + rx->len, data, n);
    rx->len += n;
    rx->buf[rx->len] = '\0';
    return true;
}

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)

static esp_err_t zai_http_event(esp_http_client_event_t *evt) {
    if (evt->event_id == HTTP_EVENT_ON_DATA && evt->user_data && evt->data && evt->data_len > 0) {
        zai_rx_t *rx = (zai_rx_t *)evt->user_data;
        if (!rx_append(rx, (const char *)evt->data, (size_t)evt->data_len)) {
            return ESP_ERR_NO_MEM;
        }
    }
    return ESP_OK;
}

static esp_err_t zai_http_post(const char *url, const char *auth_bearer, const char *body,
                               size_t body_len, zai_rx_t *rx, int *out_status,
                               char *err_msg, size_t err_cap) {
    bool started_wifi = false;
    read_pico_transfer_status_t st = {0};
    read_pico_transfer_get_status(&st);
    if (!(st.mode == READ_PICO_TRANSFER_MODE_STA && st.network_ready)) {
        char ssid[33] = {0};
        bool configured = false;
        if (read_pico_transfer_get_saved_wifi(ssid, &configured) != ESP_OK || !configured) {
            set_err(err_msg, err_cap, "Chưa cấu hình WiFi");
            return ESP_ERR_NOT_FOUND;
        }
        if (read_pico_transfer_preempt_for_network() != ESP_OK) {
            set_err(err_msg, err_cap, "WiFi đang bận");
            return ESP_ERR_INVALID_STATE;
        }
        started_wifi = true;
        int64_t deadline = esp_timer_get_time() + 12000000LL;
        while (esp_timer_get_time() < deadline) {
            read_pico_transfer_service_poll();
            read_pico_transfer_get_status(&st);
            if (st.network_ready) {
                uint32_t utc = 0;
                (void)read_pico_transfer_sync_time_online(&utc);
                break;
            }
            if (st.state == READ_PICO_TRANSFER_ERROR) break;
            vTaskDelay(pdMS_TO_TICKS(100));
        }
        if (!st.network_ready) {
            read_pico_transfer_stop();
            set_err(err_msg, err_cap, "Không kết nối được WiFi");
            return ESP_ERR_TIMEOUT;
        }
    }

    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 20000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .event_handler = zai_http_event,
        .user_data = rx,
        .buffer_size = 4096,
        .buffer_size_tx = 2048,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) {
        if (started_wifi) read_pico_transfer_stop();
        set_err(err_msg, err_cap, "Thiếu bộ nhớ kết nối AI");
        return ESP_ERR_NO_MEM;
    }
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "User-Agent", "zOnhandOS/2.0");
    if (auth_bearer && auth_bearer[0]) {
        esp_http_client_set_header(client, "Authorization", auth_bearer);
    }
    esp_http_client_set_post_field(client, body, (int)body_len);

    esp_err_t err = esp_http_client_perform(client);
    *out_status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    if (started_wifi) read_pico_transfer_stop();

    if (err != ESP_OK || rx->overflow) {
        set_err(err_msg, err_cap, rx->overflow ? "Phản hồi AI quá dài" : "Lỗi kết nối HTTPS tới AI");
        return err != ESP_OK ? err : ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

#else /* ZONHAND_SIM */

static size_t zai_curl_write_cb(void *contents, size_t size, size_t nmemb, void *userp) {
    size_t n = size * nmemb;
    zai_rx_t *rx = (zai_rx_t *)userp;
    return rx_append(rx, (const char *)contents, n) ? n : 0;
}

static esp_err_t zai_http_post(const char *url, const char *auth_bearer, const char *body,
                               size_t body_len, zai_rx_t *rx, int *out_status,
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
    struct curl_slist *hdrs = NULL;
    hdrs = curl_slist_append(hdrs, "Content-Type: application/json");
    if (auth_bearer && auth_bearer[0]) {
        char auth_hdr[ZAI_API_KEY_MAX + 32];
        snprintf(auth_hdr, sizeof(auth_hdr), "Authorization: %s", auth_bearer);
        hdrs = curl_slist_append(hdrs, auth_hdr);
        memset(auth_hdr, 0, sizeof(auth_hdr));
    }

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)body_len);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdrs);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 20000L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 6000L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "zOnhandOS/2.0 (Sim)");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, zai_curl_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, rx);

    CURLcode res = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    *out_status = (int)code;

    curl_slist_free_all(hdrs);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK || rx->overflow) {
        set_err(err_msg, err_cap, rx->overflow ? "Phản hồi AI quá dài" : "Lỗi kết nối HTTPS tới AI");
        return ESP_FAIL;
    }
    return ESP_OK;
}

#endif

static char *build_gemini_payload(const char *sys_prompt, const char *user_prompt) {
    cJSON *root = cJSON_CreateObject();
    if (!root) return NULL;
    if (sys_prompt && sys_prompt[0]) {
        cJSON *sys_obj = cJSON_AddObjectToObject(root, "systemInstruction");
        cJSON *parts = cJSON_AddArrayToObject(sys_obj, "parts");
        cJSON *p0 = cJSON_CreateObject();
        cJSON_AddStringToObject(p0, "text", sys_prompt);
        cJSON_AddItemToArray(parts, p0);
    }
    cJSON *contents = cJSON_AddArrayToObject(root, "contents");
    cJSON *c0 = cJSON_CreateObject();
    cJSON *parts = cJSON_AddArrayToObject(c0, "parts");
    cJSON *p0 = cJSON_CreateObject();
    cJSON_AddStringToObject(p0, "text", user_prompt);
    cJSON_AddItemToArray(parts, p0);
    cJSON_AddItemToArray(contents, c0);

    cJSON *gen = cJSON_AddObjectToObject(root, "generationConfig");
    cJSON_AddNumberToObject(gen, "maxOutputTokens", 1024);
    cJSON_AddNumberToObject(gen, "temperature", 0.4);

    char *out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return out;
}

static char *build_groq_payload(const char *sys_prompt, const char *user_prompt) {
    cJSON *root = cJSON_CreateObject();
    if (!root) return NULL;
    cJSON_AddStringToObject(root, "model", ZAI_GROQ_MODEL);
    cJSON_AddNumberToObject(root, "max_tokens", 1024);
    cJSON_AddNumberToObject(root, "temperature", 0.4);
    cJSON *msgs = cJSON_AddArrayToObject(root, "messages");
    if (sys_prompt && sys_prompt[0]) {
        cJSON *m0 = cJSON_CreateObject();
        cJSON_AddStringToObject(m0, "role", "system");
        cJSON_AddStringToObject(m0, "content", sys_prompt);
        cJSON_AddItemToArray(msgs, m0);
    }
    cJSON *m1 = cJSON_CreateObject();
    cJSON_AddStringToObject(m1, "role", "user");
    cJSON_AddStringToObject(m1, "content", user_prompt);
    cJSON_AddItemToArray(msgs, m1);

    char *out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return out;
}

esp_err_t zai_ask(zai_provider_t provider, const char *system_prompt, const char *user_prompt,
                  char *out_reply, size_t out_cap, char *err_msg, size_t err_cap) {
    if (!user_prompt || !user_prompt[0] || !out_reply || out_cap == 0) return ESP_ERR_INVALID_ARG;
    out_reply[0] = '\0';
    set_err(err_msg, err_cap, "");
    cfg_load();

    const char *key = (provider == ZAI_PROVIDER_GROQ) ? s_groq_key : s_gemini_key;
    if (!key[0]) {
        set_err(err_msg, err_cap, provider == ZAI_PROVIDER_GROQ
                ? "Chưa nhập Groq API Key (BYOK)"
                : "Chưa nhập Gemini API Key (BYOK)");
        return ESP_ERR_NOT_FOUND;
    }

    /* Bound prompt length so PSRAM / TLS stay safe */
    char *bounded_prompt = NULL;
    size_t ulen = strlen(user_prompt);
    const char *use_prompt = user_prompt;
    if (ulen > ZAI_PROMPT_MAX) {
        bounded_prompt = (char *)malloc(ZAI_PROMPT_MAX + 1u);
        if (!bounded_prompt) return ESP_ERR_NO_MEM;
        memcpy(bounded_prompt, user_prompt, ZAI_PROMPT_MAX);
        bounded_prompt[ZAI_PROMPT_MAX] = '\0';
        use_prompt = bounded_prompt;
    }

    char *payload = (provider == ZAI_PROVIDER_GROQ)
        ? build_groq_payload(system_prompt, use_prompt)
        : build_gemini_payload(system_prompt, use_prompt);
    free(bounded_prompt);
    if (!payload) {
        set_err(err_msg, err_cap, "Thiếu bộ nhớ tạo yêu cầu AI");
        return ESP_ERR_NO_MEM;
    }

    char url[ZAI_API_KEY_MAX + 128];
    char bearer[ZAI_API_KEY_MAX + 16];
    url[0] = '\0';
    bearer[0] = '\0';
    if (provider == ZAI_PROVIDER_GROQ) {
        snprintf(url, sizeof(url), "%s", ZAI_GROQ_URL);
        snprintf(bearer, sizeof(bearer), "Bearer %s", key);
    } else {
        snprintf(url, sizeof(url), ZAI_GEMINI_URL_FMT, key);
    }

    zai_rx_t rx = {0};
    int status = 0;
    ESP_LOGI(TAG, "Sending BYOK request to %s (%u bytes)", zai_provider_name(provider),
             (unsigned)strlen(payload));
    esp_err_t err = zai_http_post(url, bearer[0] ? bearer : NULL, payload, strlen(payload),
                                  &rx, &status, err_msg, err_cap);
    /* Wipe sensitive buffers immediately */
    memset(url, 0, sizeof(url));
    memset(bearer, 0, sizeof(bearer));
    cJSON_free(payload);

    if (err != ESP_OK) {
        free(rx.buf);
        return err;
    }
    if (!rx.buf || rx.len == 0) {
        free(rx.buf);
        set_err(err_msg, err_cap, "AI trả về phản hồi rỗng");
        return ESP_FAIL;
    }

    cJSON *root = cJSON_ParseWithLength(rx.buf, rx.len);
    free(rx.buf);
    if (!root) {
        set_err(err_msg, err_cap, "Không phân tích được phản hồi JSON từ AI");
        return ESP_FAIL;
    }

    if (status < 200 || status >= 300) {
        const cJSON *eobj = cJSON_GetObjectItemCaseSensitive(root, "error");
        const cJSON *emsg = eobj ? cJSON_GetObjectItemCaseSensitive(eobj, "message") : NULL;
        if (cJSON_IsString(emsg) && emsg->valuestring) {
            set_err(err_msg, err_cap, emsg->valuestring);
        } else {
            char msg[64];
            snprintf(msg, sizeof(msg), "Lỗi máy chủ AI (HTTP %d)", status);
            set_err(err_msg, err_cap, msg);
        }
        cJSON_Delete(root);
        return ESP_FAIL;
    }

    const char *reply_text = NULL;
    if (provider == ZAI_PROVIDER_GROQ) {
        const cJSON *choices = cJSON_GetObjectItemCaseSensitive(root, "choices");
        const cJSON *c0 = cJSON_GetArrayItem(choices, 0);
        const cJSON *msg = c0 ? cJSON_GetObjectItemCaseSensitive(c0, "message") : NULL;
        const cJSON *cnt = msg ? cJSON_GetObjectItemCaseSensitive(msg, "content") : NULL;
        if (cJSON_IsString(cnt)) reply_text = cnt->valuestring;
    } else {
        const cJSON *cands = cJSON_GetObjectItemCaseSensitive(root, "candidates");
        const cJSON *c0 = cJSON_GetArrayItem(cands, 0);
        const cJSON *content = c0 ? cJSON_GetObjectItemCaseSensitive(c0, "content") : NULL;
        const cJSON *parts = content ? cJSON_GetObjectItemCaseSensitive(content, "parts") : NULL;
        const cJSON *p0 = cJSON_GetArrayItem(parts, 0);
        const cJSON *txt = p0 ? cJSON_GetObjectItemCaseSensitive(p0, "text") : NULL;
        if (cJSON_IsString(txt)) reply_text = txt->valuestring;
    }

    if (!reply_text || !reply_text[0]) {
        cJSON_Delete(root);
        set_err(err_msg, err_cap, "Không có nội dung trả lời từ AI");
        return ESP_FAIL;
    }

    snprintf(out_reply, out_cap, "%s", reply_text);
    cJSON_Delete(root);
    return ESP_OK;
}
