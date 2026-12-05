/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 */

#include "zrecap_chapter.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "book_source.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "zai_client.h"

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "read_pico_transfer.h"
#else
#include <pthread.h>
#endif

static const char *const TAG = "zrecap";

#define ZRECAP_CACHE_DIR  "/sdcard/.metalio_s31"
#define ZRECAP_CACHE_PATH "/sdcard/.metalio_s31/last_recap.txt"
#define ZRECAP_EXCERPT_MAX 4600

static EXT_RAM_BSS_ATTR zrecap_view_t s_view;
static char s_cache_key[192];
static volatile bool s_dirty;

typedef struct {
    char cache_key[192];
    char book_title[128];
    char chapter_title[128];
    char excerpt[ZRECAP_EXCERPT_MAX];
    uint16_t chapter_no;
    uint8_t pct;
    zai_provider_t provider;
} zrecap_worker_arg_t;

static size_t snap_utf8_end(const char *s, size_t max_bytes) {
    if (!s) return 0;
    size_t n = strlen(s);
    if (n <= max_bytes) return n;
    size_t i = max_bytes;
    while (i > 0 && ((unsigned char)s[i] & 0xC0u) == 0x80u) --i;
    return i;
}

static size_t snap_utf8_start(const char *s, size_t total, size_t off) {
    if (!s || off >= total) return total;
    size_t i = off;
    while (i < total && ((unsigned char)s[i] & 0xC0u) == 0x80u) ++i;
    return i;
}

static void clean_text_inplace(char *s) {
    if (!s) return;
    size_t r = 0, w = 0;
    bool prev_nl = false;
    while (s[r]) {
        char c = s[r++];
        if (c == '\r') continue;
        if (c == '\n') {
            if (!prev_nl) s[w++] = '\n';
            prev_nl = true;
        } else {
            s[w++] = c;
            prev_nl = false;
        }
    }
    while (w > 0 && (s[w - 1] == '\n' || s[w - 1] == ' ')) --w;
    s[w] = '\0';
}

static void build_cache_key(const char *path, uint16_t chap, uint32_t byte_off, char *out, size_t cap) {
    uint32_t h = 2166136261u;
    if (path) {
        for (const unsigned char *p = (const unsigned char *)path; *p; ++p) {
            h = (h ^ *p) * 16777619u;
        }
    }
    snprintf(out, cap, "%08lx|%u|%lu", (unsigned long)h, (unsigned)chap, (unsigned long)(byte_off / 2048u));
}

static bool cache_load_match(const char *key) {
    FILE *f = fopen(ZRECAP_CACHE_PATH, "r");
    if (!f) return false;
    char hdr[200] = {0};
    if (!fgets(hdr, sizeof(hdr), f)) {
        fclose(f);
        return false;
    }
    size_t hl = strlen(hdr);
    while (hl > 0 && (hdr[hl - 1] == '\n' || hdr[hl - 1] == '\r')) hdr[--hl] = '\0';
    if (strcmp(hdr, key) != 0) {
        fclose(f);
        return false;
    }
    size_t nr = fread(s_view.body, 1, sizeof(s_view.body) - 1, f);
    fclose(f);
    if (nr < 16) return false;
    s_view.body[nr] = '\0';
    clean_text_inplace(s_view.body);
    s_view.is_ai = true;
    snprintf(s_view.status, sizeof(s_view.status), "Bản tóm tắt AI đã lưu · Không lộ nội dung sau");
    return true;
}

static void cache_save(const char *key, const char *body) {
    (void)mkdir(ZRECAP_CACHE_DIR, 0777);
    FILE *f = fopen(ZRECAP_CACHE_PATH, "w");
    if (!f) return;
    fprintf(f, "%s\n%s\n", key ? key : "", body ? body : "");
    fclose(f);
}

static bool network_ready_for_ai(void) {
    zai_provider_t prov = zai_get_provider();
    if (!zai_has_api_key(prov)) return false;
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
    read_pico_transfer_status_t net = {0};
    read_pico_transfer_get_status(&net);
    return net.network_ready && net.mode == READ_PICO_TRANSFER_MODE_STA;
#else
    return true;
#endif
}

static void extract_chapter_until_offset(const char *utf8, size_t len, uint32_t byte_off,
                                         char *out, size_t cap) {
    if (!out || !cap) return;
    out[0] = '\0';
    if (!utf8 || !len) return;

    size_t upto = (byte_off >= 120u && byte_off < len) ? (size_t)byte_off : (len < 3600u ? len : 3600u);
    if (upto < cap - 64u) {
        size_t copy_n = snap_utf8_end(utf8, upto);
        memcpy(out, utf8, copy_n);
        out[copy_n] = '\0';
    } else {
        size_t head_n = snap_utf8_end(utf8, 1200u);
        size_t tail_budget = (cap - 64u) > head_n ? (cap - 64u - head_n) : 1000u;
        size_t tail_start = (upto > tail_budget) ? snap_utf8_start(utf8, upto, upto - tail_budget) : head_n;
        if (tail_start < head_n) tail_start = head_n;
        size_t tail_n = upto - tail_start;
        size_t pos = 0;
        memcpy(out, utf8, head_n);
        pos += head_n;
        pos += (size_t)snprintf(out + pos, cap - pos, "\n[...]\n");
        if (tail_n > cap - 1u - pos) tail_n = snap_utf8_end(utf8 + tail_start, cap - 1u - pos);
        memcpy(out + pos, utf8 + tail_start, tail_n);
        out[pos + tail_n] = '\0';
    }
    clean_text_inplace(out);
}

static void build_offline_recap(const char *chapter_title, uint16_t chap_no,
                                uint8_t pct, const char *excerpt) {
    if (!excerpt || !excerpt[0]) {
        snprintf(s_view.body, sizeof(s_view.body),
                 "Chưa trích được nội dung chương %u của cuốn sách này.\n\n"
                 "Bạn có thể chạm nút [Đọc tiếp từ vị trí này] bên dưới để mở sách đọc ngay, "
                 "hoặc cấu hình Gemini / Groq trong Cài đặt > Kết nối > Trợ lý AI để AI tóm tắt chi tiết.",
                 (unsigned)chap_no);
        return;
    }

    size_t elen = strlen(excerpt);
    const char *mid = strstr(excerpt, "\n[...]\n");
    if (mid) {
        char *head = (char *)calloc(1u, 1200u);
        char *tail = (char *)calloc(1u, 1200u);
        if (!head || !tail) {
            free(head);
            free(tail);
            snprintf(s_view.body, sizeof(s_view.body), "Thiếu bộ nhớ tạm để tóm tắt chương.");
            return;
        }
        size_t hlen = (size_t)(mid - excerpt);
        if (hlen >= 1200u) hlen = 1199u;
        memcpy(head, excerpt, snap_utf8_end(excerpt, hlen));
        const char *tp = mid + 7;
        size_t tlen = strlen(tp);
        if (tlen >= 1200u) {
            tp = tp + snap_utf8_start(tp, tlen, tlen - 1199u);
        }
        snprintf(tail, 1200u, "%.1190s", tp);
        snprintf(s_view.body, sizeof(s_view.body),
                 "— MỞ ĐẦU CHƯƠNG %u (%.100s)\n%.1190s\n\n— DIỄN BIẾN ĐẾN VỊ TRÍ ĐỌC (%u%%)\n%.1190s",
                 (unsigned)chap_no,
                 chapter_title[0] ? chapter_title : "Đang đọc",
                 head,
                 (unsigned)pct,
                 tail);
        free(head);
        free(tail);
    } else {
        size_t take = snap_utf8_end(excerpt, 2400u);
        char *clip = (char *)calloc(1u, 2420u);
        if (!clip) {
            snprintf(s_view.body, sizeof(s_view.body), "Thiếu bộ nhớ tạm để tóm tắt chương.");
            return;
        }
        if (take >= 2420u) take = 2419u;
        memcpy(clip, excerpt, take);
        snprintf(s_view.body, sizeof(s_view.body),
                 "— TÓM LƯỢC TỪ ĐẦU CHƯƠNG %u ĐẾN VỊ TRÍ HIỆN TẠI (%u%%)\n%.2400s%s",
                 (unsigned)chap_no,
                 (unsigned)pct,
                 clip,
                 (elen > take) ? "..." : "");
        free(clip);
    }
}

static void run_ai_worker(zrecap_worker_arg_t *arg) {
    if (!arg) {
        s_view.is_loading = false;
        return;
    }

    const char *sys_prompt =
        "Bạn là biên tập viên văn học cho máy đọc sách zOnhand OS. "
        "Nhiệm vụ: Tóm tắt súc tích bằng tiếng Việt diễn biến TỪ ĐẦU CHƯƠNG ĐẾN ĐÚNG ĐOẠN NGƯỜI DÙNG ĐANG ĐỌC DỞ. "
        "Tuyệt đối KHÔNG suy đoán hay tiết lộ phần sau. "
        "Trình bày rõ ràng gồm 2-3 đoạn ngắn: Bối cảnh đầu chương, Diễn biến chính, Điểm dừng hiện tại.";

    size_t prompt_cap = 5200u;
    char *user_prompt = (char *)malloc(prompt_cap);
    char *reply = (char *)malloc(ZRECAP_BODY_MAX);
    if (!user_prompt || !reply) {
        free(user_prompt);
        free(reply);
        snprintf(s_view.status, sizeof(s_view.status), "Thiếu bộ nhớ tạm để gọi AI");
        s_view.is_loading = false;
        s_dirty = true;
        free(arg);
        return;
    }
    reply[0] = '\0';

    snprintf(user_prompt, prompt_cap,
             "Sách: %.96s\nChương %u (%.64s) — Tiến độ đọc: %u%%\n\n"
             "Nội dung trích từ đầu chương đến vị trí dừng:\n\"\"\"\n%.4200s\n\"\"\"",
             arg->book_title[0] ? arg->book_title : "Chưa đặt tên",
             (unsigned)arg->chapter_no,
             arg->chapter_title[0] ? arg->chapter_title : "Chương",
             (unsigned)arg->pct,
             arg->excerpt);

    char err_msg[128] = {0};
    esp_err_t err = zai_ask(arg->provider, sys_prompt, user_prompt,
                            reply, ZRECAP_BODY_MAX, err_msg, sizeof(err_msg));
    if (err == ESP_OK && reply[0]) {
        clean_text_inplace(reply);
        snprintf(s_view.body, sizeof(s_view.body), "%s", reply);
        snprintf(s_cache_key, sizeof(s_cache_key), "%s", arg->cache_key);
        s_view.is_ai = true;
        snprintf(s_view.status, sizeof(s_view.status),
                 "Tóm tắt bởi %s · Từ đầu chương đến vị trí đang đọc",
                 zai_provider_name(arg->provider));
        cache_save(s_cache_key, s_view.body);
        ESP_LOGI(TAG, "Chapter recap ready (%u bytes)", (unsigned)strlen(s_view.body));
    } else {
        snprintf(s_view.status, sizeof(s_view.status), "%.90s",
                 err_msg[0] ? err_msg : "Hiển thị trích đoạn chương (chưa kết nối AI)");
        ESP_LOGW(TAG, "AI recap fallback: %s", s_view.status);
    }

    free(user_prompt);
    free(reply);
    s_view.is_loading = false;
    s_dirty = true;
    free(arg);
}

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
static void worker_task_fn(void *pv) {
    run_ai_worker((zrecap_worker_arg_t *)pv);
    vTaskDelete(NULL);
}
#else
static void *worker_pthread_fn(void *pv) {
    run_ai_worker((zrecap_worker_arg_t *)pv);
    return NULL;
}
#endif

void zrecap_chapter_start(const char *book_path, const char *book_title,
                          uint16_t chapter_idx, uint32_t byte_off,
                          uint8_t pct, bool force_refresh) {
    memset(&s_view, 0, sizeof(s_view));
    snprintf(s_view.book_title, sizeof(s_view.book_title), "%s",
             (book_title && book_title[0]) ? book_title : "Sách đang đọc");
    s_view.chapter_no = (uint16_t)(chapter_idx + 1u);
    s_view.pct = pct;
    s_dirty = false;

    if (!book_path || !book_path[0]) {
        snprintf(s_view.body, sizeof(s_view.body), "Chưa có cuốn sách nào đang mở để tóm tắt.");
        snprintf(s_view.status, sizeof(s_view.status), "Chọn sách từ Thư viện để bắt đầu");
        return;
    }

    char cache_key[192] = {0};
    build_cache_key(book_path, chapter_idx, byte_off, cache_key, sizeof(cache_key));

    char *excerpt = (char *)calloc(1, ZRECAP_EXCERPT_MAX);
    if (!excerpt) {
        snprintf(s_view.body, sizeof(s_view.body), "Không đủ bộ nhớ đọc nội dung chương.");
        return;
    }

    if (book_open(book_path) == ESP_OK) {
        (void)book_chapter_title(chapter_idx, s_view.chapter_title, sizeof(s_view.chapter_title));
        char *chap_utf8 = NULL;
        size_t chap_len = 0;
        if (book_chapter_load(chapter_idx, &chap_utf8, &chap_len) == ESP_OK && chap_utf8) {
            extract_chapter_until_offset(chap_utf8, chap_len, byte_off, excerpt, ZRECAP_EXCERPT_MAX);
            free(chap_utf8);
        }
        book_close();
    }
    if (!s_view.chapter_title[0]) {
        snprintf(s_view.chapter_title, sizeof(s_view.chapter_title), "Chương %u", (unsigned)s_view.chapter_no);
    }

    if (!force_refresh && cache_load_match(cache_key)) {
        free(excerpt);
        return;
    }

    build_offline_recap(s_view.chapter_title, s_view.chapter_no, pct, excerpt);

    if (network_ready_for_ai() && excerpt[0]) {
        zrecap_worker_arg_t *arg = (zrecap_worker_arg_t *)calloc(1, sizeof(*arg));
        if (arg) {
            snprintf(arg->cache_key, sizeof(arg->cache_key), "%s", cache_key);
            snprintf(arg->book_title, sizeof(arg->book_title), "%s", s_view.book_title);
            snprintf(arg->chapter_title, sizeof(arg->chapter_title), "%s", s_view.chapter_title);
            snprintf(arg->excerpt, sizeof(arg->excerpt), "%s", excerpt);
            arg->chapter_no = s_view.chapter_no;
            arg->pct = pct;
            arg->provider = zai_get_provider();
            s_view.is_loading = true;
            snprintf(s_view.status, sizeof(s_view.status),
                     "Đang nhờ %s tóm tắt từ đầu chương...", zai_provider_name(arg->provider));
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
            if (xTaskCreate(worker_task_fn, "zrecap_ai", 10240, arg, 3, NULL) != pdPASS) {
                s_view.is_loading = false;
                free(arg);
            }
#else
            pthread_t th;
            if (pthread_create(&th, NULL, worker_pthread_fn, arg) != 0) {
                s_view.is_loading = false;
                free(arg);
            } else {
                pthread_detach(th);
            }
#endif
        }
    } else {
        snprintf(s_view.status, sizeof(s_view.status),
                 "Tóm lược tại chỗ (thêm API key Gemini/Groq để bật AI)");
    }
    free(excerpt);
}

bool zrecap_chapter_take_dirty(void) {
    if (!s_dirty) return false;
    s_dirty = false;
    return true;
}

void zrecap_chapter_get(zrecap_view_t *out) {
    if (out) *out = s_view;
}
