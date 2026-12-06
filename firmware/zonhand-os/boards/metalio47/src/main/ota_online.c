/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：HTTPS 分块下载、完整性校验和可取消升级任务。/ English: streamed HTTPS updates, integrity checks and cancellable workers.
 * 冻结：禁止覆盖当前槽；离页或锁屏先等待任务结束。/ Frozen: never overwrite the running slot; join before leaving or locking.
 * 用户修订：分段擦除并串行化闪存与屏幕推送，启动前检查连续内存，低内存安全失败。
 * User revision: erase incrementally and serialize flash with display output; require memory headroom and fail safely on shortage.
 */
#include "ble_page_turner.h"
#include "kosync_client.h"
#include "ota_online.h"
#include "esp_private/cache_utils.h"
#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_ota_ops.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "read_pico_transfer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "psa/crypto.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>

static SemaphoreHandle_t s_mutex, s_done;
static pico_update_status_t *s_status;
static atomic_bool s_cancel;
static bool s_joinable, s_download;
static const esp_partition_t *s_verified;

static bool initialize(void) {
    if (!s_status) s_status = heap_caps_calloc(1, sizeof(*s_status), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_mutex) s_mutex = xSemaphoreCreateMutex();
    if (!s_done) s_done = xSemaphoreCreateBinary();
    return s_status && s_mutex && s_done;
}
bool pico_online_display_begin(void) {
    // 与 S31 SDK 的其他 Flash 写入共用递归锁，首次 OTA 前也保护供屏。
    // Share the S31 SDK recursive flash lock, protecting display scans before OTA initialization too.
    spi_flash_op_lock();
    return true;
}
void pico_online_display_end(bool held) {
    if (held) spi_flash_op_unlock();
}
static bool memory_available(size_t internal_min, size_t internal_block, size_t external_min) {
    const unsigned internal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    const unsigned external = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    return heap_caps_get_free_size(internal) >= internal_min &&
        heap_caps_get_largest_free_block(internal) >= internal_block &&
        heap_caps_get_free_size(external) >= external_min &&
        heap_caps_get_largest_free_block(external) >= 32768;
}
// 锁只覆盖闪存操作，不覆盖网络等待、状态互斥锁或任务收尾，避免取消/刷屏互相等待。
// Lock flash operations only, excluding network waits, status locks and joins to avoid cancellation/display deadlocks.
static esp_err_t flash_begin(const esp_partition_t *target, esp_ota_handle_t *handle) {
    bool held = pico_online_display_begin();
    esp_err_t error = esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, handle);
    pico_online_display_end(held);
    return error;
}
static esp_err_t flash_write(esp_ota_handle_t handle, const void *data, size_t size) {
    bool held = pico_online_display_begin();
    esp_err_t error = esp_ota_write(handle, data, size);
    pico_online_display_end(held);
    return error;
}
static esp_err_t flash_finish(esp_ota_handle_t handle, bool aborting) {
    bool held = pico_online_display_begin();
    esp_err_t error = aborting ? esp_ota_abort(handle) : esp_ota_end(handle);
    pico_online_display_end(held);
    return error;
}
static void state(pico_update_state_t value, const char *message) {
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_status->state = value;
    snprintf(s_status->message, sizeof(s_status->message), "%s", message);
    ++s_status->revision;
    xSemaphoreGive(s_mutex);
}
bool pico_online_update_busy(void) {
    if (!s_status || !s_mutex) return false;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool busy = s_status->busy;
    xSemaphoreGive(s_mutex); return busy;
}
bool pico_online_busy(void) { return kosync_busy() || pico_online_update_busy(); }
void pico_online_get_status(pico_update_status_t *status) {
    if (!status) return;
    memset(status, 0, sizeof(*status));
    if (!s_status || !s_mutex) return;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    memcpy(status, s_status, sizeof(*status));
    xSemaphoreGive(s_mutex);
}
static bool layout_valid(void) {
    const esp_partition_t *a = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, NULL);
    const esp_partition_t *b = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1, NULL);
    const esp_partition_t *data = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, NULL);
    const bool valid_addrs = a && b &&
        ((a->address == 0x10000 && b->address == 0x510000) ||
         (a->address == 0x80000 && b->address == 0x580000));
    return valid_addrs && data &&
        a->size == 0x500000 && b->size == 0x500000 && data->address == 0xd000 && data->size == 0x2000;
}
static bool online(bool *owned) {
    read_pico_transfer_status_t status;
    read_pico_transfer_get_status(&status);
    if (!(status.mode == READ_PICO_TRANSFER_MODE_STA && status.network_ready)) {
        char ssid[33]; bool saved = false;
        if (read_pico_transfer_get_saved_wifi(ssid, &saved) != ESP_OK || !saved) {
            state(PICO_UPDATE_FAILED, "Vui lòng kết nối WiFi trong Cài đặt trước"); return false;
        }
        if (status.state != READ_PICO_TRANSFER_STOPPED) {
            read_pico_transfer_stop();
            int64_t wait_stop = esp_timer_get_time() + 4000000LL;
            while (esp_timer_get_time() < wait_stop) {
                read_pico_transfer_service_poll();
                read_pico_transfer_get_status(&status);
                if (status.state == READ_PICO_TRANSFER_STOPPED) break;
                vTaskDelay(pdMS_TO_TICKS(50));
            }
            vTaskDelay(pdMS_TO_TICKS(150));
        }
        read_pico_transfer_cfg_t cfg = {
            .mode = READ_PICO_TRANSFER_MODE_STA,
            .exclusive_radio = true,
            .network_only = true,
        };
        *owned = true;
        if (read_pico_transfer_start(&cfg) != ESP_OK) {
            state(PICO_UPDATE_FAILED, "Kết nối WiFi thất bại, vui lòng thử lại"); return false;
        }
    }
    int64_t deadline = esp_timer_get_time() + 30000000;
    while (!atomic_load(&s_cancel)) {
        read_pico_transfer_service_poll();
        read_pico_transfer_get_status(&status);
        if (status.mode == READ_PICO_TRANSFER_MODE_STA && status.network_ready) {
            if (time(NULL) < 1704067200) {
                uint32_t utc = 0;
                (void)read_pico_transfer_sync_time_online(&utc);
            }
            return !atomic_load(&s_cancel);
        }
        if (status.state == READ_PICO_TRANSFER_ERROR || esp_timer_get_time() >= deadline) break;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (!atomic_load(&s_cancel)) state(PICO_UPDATE_FAILED, "Quá thời gian kết nối mạng, vui lòng thử lại");
    return false;
}
typedef struct {
    uint32_t start, end, size;
    bool valid;
} download_range_t;
typedef struct {
    download_range_t *range;
    char location[2048];
    char current_url[2048];
    bool location_overflow;
} http_ctx_t;
static bool redirect_url_allowed(const char *url) {
    static const char *const prefixes[] = {
        "https://github.com/magicxlll/zOnhand/",
        "https://objects.githubusercontent.com/",
        "https://release-assets.githubusercontent.com/",
        "https://raw.githubusercontent.com/magicxlll/zOnhand/",
        "https://cdn.jsdelivr.net/gh/magicxlll/zOnhand@main/"
    };
    if (!url || !*url || strlen(url) >= 2048) return false;
    bool prefix_ok = false;
    for (size_t i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); ++i) {
        if (!strncmp(url, prefixes[i], strlen(prefixes[i]))) {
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
static esp_err_t range_header(esp_http_client_event_t *event) {
    if (!event || event->event_id != HTTP_EVENT_ON_HEADER || !event->user_data ||
        !event->header_key || !event->header_value)
        return ESP_OK;
    http_ctx_t *ctx = event->user_data;
    if (!strcasecmp(event->header_key, "Content-Range") && ctx->range) {
        download_range_t *range = ctx->range;
        unsigned long start, end, size; char tail;
        range->valid = strnlen(event->header_value, 96) < 96 &&
            sscanf(event->header_value, "bytes %lu-%lu/%lu%c", &start, &end, &size, &tail) == 3 &&
            start <= end && end < size && size <= UINT32_MAX;
        if (range->valid) { range->start = start; range->end = end; range->size = size; }
    } else if (!strcasecmp(event->header_key, "Location")) {
        size_t len = strnlen(event->header_value, sizeof(ctx->location));
        if (len == 0 || len >= sizeof(ctx->location)) {
            ctx->location_overflow = true;
            ctx->location[0] = 0;
        } else {
            memcpy(ctx->location, event->header_value, len + 1);
            ctx->location_overflow = false;
        }
    }
    return ESP_OK;
}
static esp_http_client_handle_t open_http_range(const char *url, uint32_t offset,
        download_range_t *range, int *status, int64_t *length) {
    if (!url || !status || !length || strlen(url) >= 2048) return NULL;
    http_ctx_t *ctx = heap_caps_calloc(1, sizeof(*ctx), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!ctx) return NULL;
    ctx->range = range;
    snprintf(ctx->current_url, sizeof(ctx->current_url), "%s", url);

    for (unsigned hop = 0; hop <= 4; ++hop) {
        if (range) memset(range, 0, sizeof(*range));
        ctx->location[0] = 0;
        ctx->location_overflow = false;
        esp_http_client_config_t cfg = {
            .url = ctx->current_url,
            .timeout_ms = 15000,
            .buffer_size = 4096,
            .buffer_size_tx = 4096,
            .crt_bundle_attach = esp_crt_bundle_attach,
            .disable_auto_redirect = true,
            .keep_alive_enable = true,
            .event_handler = range_header,
            .user_data = ctx
        };
        esp_http_client_handle_t client = esp_http_client_init(&cfg);
        if (!client) break;
        esp_http_client_set_header(client, "User-Agent", PICO_OTA_CAPABILITY);
        esp_http_client_set_header(client, "Accept-Encoding", "identity");
        esp_http_client_set_header(client, "Cache-Control", "no-cache");
        if (offset) {
            char value[48]; snprintf(value, sizeof(value), "bytes=%lu-", (unsigned long)offset);
            if (esp_http_client_set_header(client, "Range", value) != ESP_OK) {
                esp_http_client_cleanup(client); break;
            }
        }
        if (esp_http_client_open(client, 0) != ESP_OK || atomic_load(&s_cancel)) {
            esp_http_client_cleanup(client); break;
        }
        int64_t hdr_len = -ESP_ERR_HTTP_EAGAIN;
        for (int hdr_try = 0; hdr_try < 3 && !atomic_load(&s_cancel); ++hdr_try) {
            hdr_len = esp_http_client_fetch_headers(client);
            if (hdr_len != -ESP_ERR_HTTP_EAGAIN) break;
            vTaskDelay(pdMS_TO_TICKS(50));
        }
        *length = hdr_len;
        *status = esp_http_client_get_status_code(client);
        bool is_redirect = (*status == 301 || *status == 302 || *status == 303 ||
                            *status == 307 || *status == 308);
        if (is_redirect) {
            esp_http_client_cleanup(client);
            if (atomic_load(&s_cancel) || hop >= 4 || ctx->location_overflow ||
                !redirect_url_allowed(ctx->location)) {
                break;
            }
            memcpy(ctx->current_url, ctx->location, strlen(ctx->location) + 1);
            continue;
        }
        if ((*length < 0 && !esp_http_client_is_chunked_response(client)) || atomic_load(&s_cancel)) {
            esp_http_client_cleanup(client); break;
        }
        esp_http_client_set_timeout_ms(client, 1500);
        heap_caps_free(ctx);
        return client;
    }
    heap_caps_free(ctx);
    return NULL;
}
static esp_http_client_handle_t open_http(const char *url, int *status, int64_t *length) {
    return open_http_range(url, 0, NULL, status, length);
}
// 复用连接管理器等待短暂断网恢复，允许取消，不重启整个无线服务。
// Wait for the connection manager to recover a short outage, with cancellation and no radio restart.
static bool wait_network(void) {
    int64_t deadline = esp_timer_get_time() + 30000000;
    while (!atomic_load(&s_cancel) && esp_timer_get_time() < deadline) {
        read_pico_transfer_service_poll();
        read_pico_transfer_status_t status;
        read_pico_transfer_get_status(&status);
        if (status.mode == READ_PICO_TRANSFER_MODE_STA && status.network_ready) return true;
        if (status.state == READ_PICO_TRANSFER_ERROR) return false;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    return false;
}
// 读超时可重试；每次收到数据续期，避免慢速网络被总时长截断。
// Retry temporary read timeouts and renew the idle deadline after each chunk.
static int read_chunk(esp_http_client_handle_t client, uint8_t *buffer, int cap, int64_t *idle) {
    while (!atomic_load(&s_cancel) && esp_timer_get_time() < *idle) {
        read_pico_transfer_service_poll();
        int n = esp_http_client_read(client, (char *)buffer, cap);
        if (n > 0) { *idle = esp_timer_get_time() + 30000000; return n; }
        if (!n && esp_http_client_is_complete_data_received(client)) return 0;
        if (n < 0 && n != -ESP_ERR_HTTP_EAGAIN) return -1;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return -1;
}
static bool check_feed(void) {
    char *json = heap_caps_malloc(8193, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    pico_release_t *release = heap_caps_calloc(1, sizeof(*release), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!json || !release) { state(PICO_UPDATE_FAILED, "Không đủ bộ nhớ, hãy thoát truyền sách rồi thử lại"); goto failed; }
    // GitHub Pages清单优先，官网清单备用；同一缓冲区顺序请求，无并发TLS连接。
    // Prefer GitHub Pages metadata, falling back to the website with one shared buffer and no concurrent TLS clients.
    static const char *const feeds[] = {PICO_OTA_FEED_URL, PICO_OTA_FEED_FALLBACK_URL};
    bool valid = false;
    int last_code = 0;
    for (size_t source = 0; source < sizeof(feeds) / sizeof(feeds[0]) && !atomic_load(&s_cancel); ++source) {
        char url[192]; snprintf(url, sizeof(url), "%s?t=%lld", feeds[source], (long long)time(NULL));
        int code = 0; int64_t length = -1;
        esp_http_client_handle_t client = NULL;
        for (int i = 0; i < 2 && !atomic_load(&s_cancel); ++i) {
            if (wait_network()) client = open_http(url, &code, &length);
            if (code > 0) last_code = code;
            if (client) break;
            vTaskDelay(pdMS_TO_TICKS(250));
        }
        if (!client) continue;
        if (code != 200 || (length > 0 && length > 8192)) { esp_http_client_cleanup(client); continue; }
        size_t received = 0;
        int64_t idle = esp_timer_get_time() + 30000000;
        int n = -1;
        while (received < 8192 && (n = read_chunk(client, (uint8_t *)json + received, (int)(8192 - received), &idle)) > 0)
            received += n;
        bool complete = esp_http_client_is_complete_data_received(client);
        esp_http_client_cleanup(client);
        json[received] = 0;
        if (n >= 0 && complete && pico_release_parse(json, received, release) == ESP_OK) { valid = true; break; }
    }
    if (!valid) {
        char msg[96];
        if (last_code > 0) snprintf(msg, sizeof(msg), "Không kết nối máy chủ cập nhật (HTTP %d)", last_code);
        else snprintf(msg, sizeof(msg), "Không kết nối máy chủ cập nhật (mạng/TLS)");
        state(PICO_UPDATE_FAILED, msg); goto failed;
    }
    const esp_app_desc_t *running = esp_app_get_description();
    bool project_matches = !strcmp(release->project, running->project_name) ||
        (!strcmp(running->project_name, "Kiikoread_Metalio_S31") &&
         (!strcmp(release->project, "dpReader") || !strcmp(release->project, "zOnhand")));
    bool legacy_zn = !strncmp(running->version, "2.0.0-zn", 8);
    if (!project_matches || !layout_valid() ||
        (!legacy_zn && pico_version_compare(running->version, release->minimum_base_version) < 0)) {
        state(PICO_UPDATE_FAILED, "Gói cơ sở không tương thích, cần nạp lại toàn bộ ROM"); goto failed;
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    memcpy(&s_status->release, release, sizeof(*release));
    xSemaphoreGive(s_mutex);
    bool newer = legacy_zn || pico_version_compare(release->version, running->version) > 0;
    state(newer ? PICO_UPDATE_AVAILABLE : PICO_UPDATE_LATEST,
          newer ? "Có phiên bản mới, sẵn sàng tải và cài đặt" : "Đang ở phiên bản mới nhất");
    heap_caps_free(json); heap_caps_free(release);
    return true;
failed:
    heap_caps_free(json); heap_caps_free(release);
    return false;
}
static bool header_valid(const uint8_t *data, const pico_release_t *release) {
    const esp_image_header_t *header = (const esp_image_header_t *)data;
    const esp_app_desc_t *desc = (const esp_app_desc_t *)(data + sizeof(*header) + sizeof(esp_image_segment_header_t));
    const esp_app_desc_t *current = esp_app_get_description();
    return header->magic == ESP_IMAGE_HEADER_MAGIC && header->chip_id == ESP_CHIP_ID_ESP32S31 &&
        desc->magic_word == ESP_APP_DESC_MAGIC_WORD &&
        memchr(desc->project_name, 0, sizeof(desc->project_name)) && memchr(desc->version, 0, sizeof(desc->version)) &&
        !strcmp(desc->project_name, current->project_name) && !strcmp(desc->version, release->version);
}
static bool download(void) {
    pico_release_t *release = heap_caps_malloc(sizeof(*release), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint8_t *buffer = heap_caps_malloc(4096, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint8_t *header = heap_caps_malloc(288, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!release || !buffer || !header) { state(PICO_UPDATE_FAILED, "Không đủ bộ nhớ để tải gói cập nhật"); goto failed; }
    xSemaphoreTake(s_mutex, portMAX_DELAY); *release = s_status->release; xSemaphoreGive(s_mutex);
    const esp_partition_t *target = esp_ota_get_next_update_partition(NULL);
    if (!layout_valid() || !target || target == esp_ota_get_running_partition() || release->size > target->size) {
        state(PICO_UPDATE_FAILED, "Gói cơ sở không tương thích, cần nạp lại toàn bộ ROM"); goto failed;
    }
    // Tải trực tiếp URL từ GitHub Releases (có theo dõi chuyển hướng 302 CDN), dự phòng latest release.
    if (!pico_release_url_valid(release->url)) goto failed;
    const char *download_urls[2] = {
        release->url,
        "https://github.com/magicxlll/zOnhand/releases/latest/download/zOnhand_metalio47_firmware.bin"
    };
    unsigned download_source = 0;
    int code = 0; int64_t length = -1;
    esp_http_client_handle_t client = NULL;
    download_range_t range;
    esp_ota_handle_t handle = 0;
    psa_hash_operation_t hash = PSA_HASH_OPERATION_INIT;
    bool begun = false;
    esp_err_t error = ESP_OK;
    enum { FAIL_NET = 0, FAIL_HTTP, FAIL_RANGE, FAIL_HEADER, FAIL_SHA, FAIL_SIZE } fail_reason = FAIL_NET;
    int fail_code = 0;
    if (psa_crypto_init() != PSA_SUCCESS || psa_hash_setup(&hash, PSA_ALG_SHA_256) != PSA_SUCCESS) error = ESP_FAIL;
    size_t total = 0, header_size = 0;
    int64_t idle = esp_timer_get_time() + 30000000;
    int n = -1;
    unsigned retries = 0;
    bool complete = false;
    while (error == ESP_OK && !atomic_load(&s_cancel)) {
        if (!client) {
            code = 0;
            if (wait_network()) client = open_http_range(download_urls[download_source], total, &range, &code, &length);
            if (!client) {
                if (code > 0) fail_code = code;
                fail_reason = (code >= 400 || (code > 0 && code != 200 && code != 206)) ? FAIL_HTTP : FAIL_NET;
                download_source = (download_source + 1) % 2;
                if (atomic_load(&s_cancel) || retries++ >= 3) { error = ESP_FAIL; break; }
                vTaskDelay(pdMS_TO_TICKS(250 * retries)); continue;
            }
            // 续传必须严格匹配起点与全文件长度；最终仍验证整本镜像的 SHA256。
            // Resumed responses must match their offset and full length; the whole image still gets SHA256 verification.
            bool response_ok = total ? code == 206 && range.valid && range.start == total &&
                range.size == release->size && range.end == release->size - 1 : code == 200;
            if (!response_ok || (length > 0 && (uint64_t)length != release->size - total)) {
                fail_code = code;
                fail_reason = (code >= 400 || (total == 0 && code != 200) || (total > 0 && code != 206))
                    ? FAIL_HTTP : FAIL_RANGE;
                error = ESP_ERR_INVALID_RESPONSE; break;
            }
            idle = esp_timer_get_time() + 30000000;
        }
        n = read_chunk(client, buffer, 4096, &idle);
        if (n <= 0) {
            complete = esp_http_client_is_complete_data_received(client);
            esp_http_client_cleanup(client); client = NULL;
            if (n == 0 && complete && total == release->size) break;
            complete = false;
            fail_reason = FAIL_NET;
            download_source = (download_source + 1) % 2;
            if (total >= release->size || atomic_load(&s_cancel) || retries++ >= 3) { error = ESP_FAIL; break; }
            vTaskDelay(pdMS_TO_TICKS(250 * retries));
            continue;
        }
        if (total + n > release->size) { fail_reason = FAIL_SIZE; error = ESP_ERR_INVALID_SIZE; break; }
        size_t used = 0;
        if (!begun) {
            size_t needed = 288 - header_size;
            used = (size_t)n < needed ? (size_t)n : needed;
            memcpy(header + header_size, buffer, used); header_size += used;
            if (header_size == 288) {
                if (!header_valid(header, release)) { fail_reason = FAIL_HEADER; error = ESP_ERR_INVALID_RESPONSE; break; }
                error = flash_begin(target, &handle);
                begun = error == ESP_OK;
                if (begun) error = flash_write(handle, header, header_size);
            }
        }
        if (error == ESP_OK && begun && (size_t)n > used) error = flash_write(handle, buffer + used, n - used);
        if (error != ESP_OK || psa_hash_update(&hash, buffer, n) != PSA_SUCCESS) { error = ESP_FAIL; break; }
        total += n;
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        s_status->received = total; ++s_status->revision;
        xSemaphoreGive(s_mutex);
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    if (client) esp_http_client_cleanup(client);
    uint8_t digest[32]; size_t digest_size = 0; char hex[65];
    if (error == ESP_OK && (!begun || n < 0 || !complete || total != release->size || atomic_load(&s_cancel))) error = ESP_FAIL;
    if (error == ESP_OK && psa_hash_finish(&hash, digest, sizeof(digest), &digest_size) != PSA_SUCCESS) error = ESP_FAIL;
    psa_hash_abort(&hash);
    if (error == ESP_OK) {
        for (unsigned i = 0; i < 32; ++i) snprintf(hex + i * 2, 3, "%02x", digest[i]);
        if (digest_size != 32 || strcasecmp(hex, release->sha256)) {
            fail_reason = FAIL_SHA;
            error = ESP_ERR_INVALID_RESPONSE;
        }
    }
    if (error != ESP_OK) {
        if (begun) flash_finish(handle, true);
        char msg[96];
        switch (fail_reason) {
            case FAIL_HEADER: snprintf(msg, sizeof(msg), "Gói firmware không khớp thiết bị/phiên bản"); break;
            case FAIL_SHA:    snprintf(msg, sizeof(msg), "Lỗi kiểm tra SHA-256 gói cập nhật"); break;
            case FAIL_SIZE:   snprintf(msg, sizeof(msg), "Kích thước gói firmware không hợp lệ"); break;
            case FAIL_RANGE:  snprintf(msg, sizeof(msg), "Máy chủ không hỗ trợ tiếp tục tải (Range)"); break;
            case FAIL_HTTP:   snprintf(msg, sizeof(msg), "Máy chủ tải báo lỗi HTTP %d", fail_code); break;
            default:
                if (fail_code > 0) snprintf(msg, sizeof(msg), "Tải gián đoạn giữa chừng (HTTP %d)", fail_code);
                else snprintf(msg, sizeof(msg), "Mất kết nối khi tải firmware (mạng/TLS)");
                break;
        }
        state(PICO_UPDATE_FAILED, msg); goto failed;
    }
    error = flash_finish(handle, false);
    if (error != ESP_OK) { state(PICO_UPDATE_FAILED, "Xác thực firmware thất bại, giữ nguyên bản hiện tại"); goto failed; }
    // 后台仅验证镜像；主线程处理最终启动切换，取消时不影响当前槽。
    // The worker verifies only; the main task commits boot, so cancellation cannot change the running slot.
    xSemaphoreTake(s_mutex, portMAX_DELAY); s_verified = target; xSemaphoreGive(s_mutex);
    state(PICO_UPDATE_READY, "Xác thực thành công, sắp khởi động lại để cài đặt");
    heap_caps_free(release); heap_caps_free(buffer); heap_caps_free(header);
    return true;
failed:
    heap_caps_free(release); heap_caps_free(buffer); heap_caps_free(header);
    return false;
}
static void worker(void *unused) {
    (void)unused;
    bool owned = false;
    bool ble_was_on = ble_pt_running();
    bool ble_lease = (ble_pt_network_acquire() == ESP_OK);
    if (ble_was_on && ble_lease) vTaskDelay(pdMS_TO_TICKS(120));
    wifi_ps_type_t previous_ps = WIFI_PS_MIN_MODEM;
    bool restore_ps = false;
    if (online(&owned) && !atomic_load(&s_cancel)) {
        // 更新期间关闭无线省电；完成、取消和失败均恢复原策略。
        // Disable radio power saving for updates, then restore it on success, cancellation or failure.
        restore_ps = esp_wifi_get_ps(&previous_ps) == ESP_OK && esp_wifi_set_ps(WIFI_PS_NONE) == ESP_OK;
        if (!memory_available(32768, 8192, 262144))
            state(PICO_UPDATE_FAILED, "Không đủ bộ nhớ, hãy thoát truyền sách rồi thử lại");
        else if (s_download) (void)download(); else (void)check_feed();
    }
    if (restore_ps) (void)esp_wifi_set_ps(previous_ps);
    if (owned) read_pico_transfer_stop();
    if (ble_lease) ble_pt_network_release();
    if (atomic_load(&s_cancel)) state(PICO_UPDATE_CANCELLED, "Đã hủy cập nhật, giữ nguyên bản hiện tại");
    xSemaphoreTake(s_mutex, portMAX_DELAY); s_status->busy = false; ++s_status->revision; xSemaphoreGive(s_mutex);
    xSemaphoreGive(s_done);
    vTaskDelete(NULL);
}
static esp_err_t start(bool downloading) {
    if(kosync_busy())return ESP_ERR_INVALID_STATE;
    if (!initialize()) return ESP_ERR_NO_MEM;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool busy = s_status->busy;
    bool available = s_status->state == PICO_UPDATE_AVAILABLE;
    xSemaphoreGive(s_mutex);
    if (busy || (downloading && !available)) return ESP_ERR_INVALID_STATE;
    if (s_joinable) { xSemaphoreTake(s_done, portMAX_DELAY); s_joinable = false; }
    bool headroom_ok = ble_pt_running()
        ? memory_available(20480, 12288, 393216)
        : memory_available(49152, 16384, 524288);
    if (!headroom_ok) {
        state(PICO_UPDATE_FAILED, "Không đủ bộ nhớ, hãy thoát truyền sách rồi thử lại");
        return ESP_ERR_NO_MEM;
    }
    atomic_store(&s_cancel, false);
    s_download = downloading; s_verified = NULL;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_status->busy = true; s_status->received = 0;
    xSemaphoreGive(s_mutex);
    state(downloading ? PICO_UPDATE_DOWNLOADING : PICO_UPDATE_CHECKING,
          downloading ? "Đang tải xuống, sẽ tự kết nối lại nếu mạng chập chờn" : "Đang kết nối và kiểm tra bản cập nhật");
    if (xTaskCreate(worker, "kiikoread_ota", 12288, NULL, 4, NULL) != pdPASS) {
        xSemaphoreTake(s_mutex, portMAX_DELAY); s_status->busy = false; xSemaphoreGive(s_mutex);
        state(PICO_UPDATE_FAILED, "Không đủ bộ nhớ để bắt đầu cập nhật"); return ESP_ERR_NO_MEM;
    }
    s_joinable = true;
    return ESP_OK;
}
esp_err_t pico_online_check(void) { return start(false); }
esp_err_t pico_online_download(void) { return start(true); }
void pico_online_cancel_join(void) {
    if (s_joinable) {
        atomic_store(&s_cancel, true);
        xSemaphoreTake(s_done, portMAX_DELAY); s_joinable = false;
    }
    s_verified = NULL;
    if (s_status && s_status->state == PICO_UPDATE_READY) state(PICO_UPDATE_CANCELLED, "Đã hủy cập nhật, giữ nguyên bản hiện tại");
}
esp_err_t pico_online_commit(void) {
    if (s_joinable) { xSemaphoreTake(s_done, portMAX_DELAY); s_joinable = false; }
    if (!s_verified || atomic_load(&s_cancel)) return ESP_ERR_INVALID_STATE;
    bool held = pico_online_display_begin();
    esp_err_t error = esp_ota_set_boot_partition(s_verified);
    pico_online_display_end(held);
    s_verified = NULL;
    if (error != ESP_OK) state(PICO_UPDATE_FAILED, "Chuyển phân vùng khởi động thất bại, giữ nguyên bản hiện tại");
    return error;
}
