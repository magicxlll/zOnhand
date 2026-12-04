/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 */

#include "zquote_daily.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "esp_log.h"
#include "read_pico_pmu.h"
#include "zai_client.h"

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "read_pico_transfer.h"
#else
#include <pthread.h>
#endif

static const char *TAG = "zquote";

#define ZQUOTE_CACHE_DIR  "/sdcard/.metalio_s31"
#define ZQUOTE_CACHE_PATH "/sdcard/.metalio_s31/daily_quote.txt"
#define ZQUOTE_TEXT_MAX   160
#define ZQUOTE_AUTH_MAX   80

typedef struct {
    const char *quote;
    const char *author;
} quote_entry_t;

static const quote_entry_t k_anthology[] = {
    { "Đọc sách là cách âm thầm nhất để đi qua nhiều cuộc đời.", "Khuyết danh" },
    { "Một cuốn sách hay là ánh sáng dịu dàng giữa đêm tĩnh lặng.", "Victor Hugo" },
    { "Sách không đòi hỏi vội vã; mỗi trang mở ra một khoảng lặng.", "Thạch Lam" },
    { "Ta đọc để biết mình không cô độc giữa thế gian rộng lớn.", "C.S. Lewis" },
    { "Văn chương không cần ồn ào, chỉ cần chạm đúng nhịp tim người đọc.", "Nam Cao" },
    { "Mỗi trang sách là một ô cửa nhỏ nhìn thẳng vào tâm hồn nhân loại.", "Maxim Gorky" },
    { "Thư viện chính là phiên bản hữu hình của thiên đường.", "Jorge Luis Borges" },
    { "Hãy giữ một cuốn sách bên gối như giữ một người bạn tri âm.", "Nguyễn Nhật Ánh" },
    { "Không có người bạn nào trung thành bằng một cuốn sách tốt.", "Ernest Hemingway" },
    { "Đọc chậm lại một nhịp để chữ nghĩa kịp lắng xuống thành suy tư.", "Sơn Nam" },
    { "Sách là giấc mơ bạn có thể cầm trọn trong lòng bàn tay.", "Neil Gaiman" },
    { "Người đọc sách sống hàng nghìn cuộc đời trước khi nhắm mắt.", "George R.R. Martin" },
    { "Từng con chữ bình dị đôi khi cất giữ cả một mùa ký ức.", "Tô Hoài" },
    { "Đừng đọc nhiều đến mức quên nghĩ; hãy đọc để tâm trí sâu hơn.", "Seneca" },
    { "Mỗi buổi sáng mở vài trang sách giúp cả ngày đi đúng hướng.", "Marcus Aurelius" },
    { "Chữ trên trang giấy đứng yên, nhưng thế giới bên trong thì chuyển động.", "Umberto Eco" },
    { "Nếu chỉ đọc những cuốn ai cũng đọc, ta sẽ nghĩ giống mọi người.", "Haruki Murakami" },
    { "Sự bình yên đôi khi chỉ cách bạn một trang giấy đen mực trắng.", "zOnhand Anthology" },
    { "Sách dạy ta biết lắng nghe cả những điều chưa từng được nói thành lời.", "Vũ Bằng" },
    { "Một căn phòng không có sách chẳng khác gì thân xác thiếu linh hồn.", "Cicero" },
    { "Khi cuộc sống hối hả quá, hãy tìm lại nhịp thở ở cuối mỗi chương sách.", "Xuân Diệu" },
    { "Sách là ngọn rìu phá tan lớp băng đóng cứng trong tâm hồn ta.", "Franz Kafka" },
    { "Đọc ít mà ngẫm sâu còn quý hơn lướt trăm trang không đọng chữ nào.", "Lê Quý Đôn" },
    { "Một chữ hay có thể neo lại trong trí nhớ suốt nhiều thập kỷ.", "Nguyễn Tuân" },
    { "Tri thức bắt đầu từ những trang sách nhỏ được mở đều đặn mỗi ngày.", "Francis Bacon" },
    { "Ánh mực xám trên nền giấy tĩnh là bạn đồng hành bền bỉ của đôi mắt.", "zOnhand Anthology" },
    { "Người biết đọc giữa các dòng chữ mới thấy hết chiều sâu tác phẩm.", "Albert Camus" },
    { "Mỗi lần đọc lại một cuốn sách cũ, ta lại gặp một phiên bản mới của mình.", "Italo Calvino" },
    { "Sách hay không cho ta câu trả lời dễ dãi, mà đặt cho ta câu hỏi đúng.", "Milan Kundera" },
    { "Chỉ cần mười lăm phút mỗi tối bên sách cũng đủ làm giàu cả năm tháng.", "Montaigne" },
    { "Nghệ thuật đọc là nghệ thuật trò chuyện lặng lẽ với những trí tuệ lớn.", "Descartes" },
    { "Sách giúp người đi xa dù bước chân vẫn đang ở bên hiên nhà.", "Emily Dickinson" },
    { "Ngôn từ có sức mạnh hàn gắn những vết xước thầm lặng nhất.", "Trịnh Công Sơn" },
    { "Mười trang sách trước khi ngủ bằng một giờ gột rửa bụi bặm thường nhật.", "Nguyễn Hiến Lê" },
    { "Hãy chọn sách như chọn bạn: ít thôi, nhưng thật sự đáng tin cậy.", "Voltaire" },
    { "Mỗi cuốn sách hoàn thành đều để lại một dấu mốc nhỏ trong ta.", "Hermann Hesse" },
    { "Im lặng của trang sách là thứ âm thanh vang vọng nhất trong tư duy.", "Arthur Schopenhauer" },
    { "Chân trời mở rộng ra ngay từ lúc bạn lật trang đầu tiên.", "Gustave Flaubert" },
    { "Viết là gieo hạt, còn đọc là đợi mùa hoa nở trong tâm trí.", "Tagore" },
    { "Kỷ luật đọc mỗi ngày không tạo áp lực, mà nuôi dưỡng tự do.", "Epictetus" },
    { "Trong thế giới nhiều tiếng ồn, sự chú tâm vào một chương sách là xa xỉ.", "Simone Weil" },
    { "Những câu chuyện tử tế làm lòng người mềm mại và vững chãi hơn.", "Tố Hữu" },
    { "Sách không cũ đi theo năm tháng, chỉ có góc nhìn của ta lớn dần lên.", "C.S. Lewis" },
    { "Đọc sách là gửi thư cho chính bản thân mình ở tương lai.", "zOnhand Anthology" },
    { "Gập sách lại không phải kết thúc, mà là lúc câu chuyện bắt đầu sống.", "Rainer Maria Rilke" },
    { "Một trang chữ rõ ràng và yên tĩnh là món quà đẹp nhất cho đôi mắt.", "zOnhand Anthology" },
    { "Suy nghĩ rõ ràng thường nảy mầm từ thói quen đọc kỹ lưỡng.", "George Orwell" },
    { "Bất kỳ ngày nào bạn đọc được vài trang hay, ngày ấy không hề uổng phí.", "Mark Twain" },
};

#define ANTHOLOGY_COUNT ((int)(sizeof(k_anthology) / sizeof(k_anthology[0])))

static bool s_inited = false;
static bool s_loading = false;
static bool s_is_ai = false;
static volatile bool s_dirty = false;
static int s_offline_offset = 0;
static char s_today[40];
static char s_quote[ZQUOTE_TEXT_MAX];
static char s_author[ZQUOTE_AUTH_MAX];
static char s_cached_key[128];

typedef struct {
    char date_key[128];
    char book_title[128];
    char book_author[96];
    zai_provider_t provider;
} zquote_worker_arg_t;

static bool today_str_and_yday(char *out, size_t cap, int *yday_out) {
    time_t now = time(NULL);
    if (now < 1704067200) {
        const pmu_snapshot_t *pmu = read_pico_pmu_get();
        if (pmu && pmu->time_synced && pmu->unix_sec >= 1704067200) now = pmu->unix_sec;
    }
    if (now < 1704067200) {
        snprintf(out, cap, "offline-day");
        if (yday_out) *yday_out = 0;
        return false;
    }
    time_t vn = now + 7 * 3600;
    struct tm tm_vn;
    if (!gmtime_r(&vn, &tm_vn)) {
        snprintf(out, cap, "offline-day");
        if (yday_out) *yday_out = 0;
        return false;
    }
    snprintf(out, cap, "%04d-%02d-%02d", tm_vn.tm_year + 1900, tm_vn.tm_mon + 1, tm_vn.tm_mday);
    if (yday_out) *yday_out = tm_vn.tm_yday;
    return true;
}

static void trim_line(char *s) {
    if (!s) return;
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r' || s[len - 1] == ' ' || s[len - 1] == '"')) {
        s[--len] = '\0';
    }
    char *p = s;
    while (*p == ' ' || *p == '"' || *p == '\t') ++p;
    if (p != s) memmove(s, p, strlen(p) + 1);
}

static void set_offline_quote(int yday) {
    int idx = (yday + s_offline_offset) % ANTHOLOGY_COUNT;
    if (idx < 0) idx += ANTHOLOGY_COUNT;
    snprintf(s_quote, sizeof(s_quote), "%s", k_anthology[idx].quote);
    snprintf(s_author, sizeof(s_author), "%s", k_anthology[idx].author);
    s_is_ai = false;
}

static void make_cache_key(const char *date_str, const char *book_title, char *out, size_t cap) {
    const char *bt = (book_title && book_title[0]) ? book_title : "general";
    snprintf(out, cap, "%.15s|%.96s", date_str ? date_str : "offline-day", bt);
}

static bool cache_load_if_match(const char *expected_key) {
    FILE *f = fopen(ZQUOTE_CACHE_PATH, "r");
    if (!f) return false;
    char l1[160] = {0}, l2[200] = {0}, l3[112] = {0};
    bool ok = fgets(l1, sizeof(l1), f) != NULL &&
              fgets(l2, sizeof(l2), f) != NULL &&
              fgets(l3, sizeof(l3), f) != NULL;
    fclose(f);
    if (!ok) return false;
    trim_line(l1);
    trim_line(l2);
    trim_line(l3);
    if (!l2[0] || strcmp(l1, expected_key) != 0) return false;
    snprintf(s_cached_key, sizeof(s_cached_key), "%s", l1);
    snprintf(s_quote, sizeof(s_quote), "%s", l2);
    snprintf(s_author, sizeof(s_author), "%s", l3[0] ? l3 : "AI · Tuyển dẫn");
    s_is_ai = true;
    return true;
}

static void cache_save(const char *key, const char *quote, const char *author) {
    (void)mkdir(ZQUOTE_CACHE_DIR, 0777);
    FILE *f = fopen(ZQUOTE_CACHE_PATH, "w");
    if (!f) return;
    fprintf(f, "%s\n%s\n%s\n", key ? key : "", quote ? quote : "", author ? author : "");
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

static void run_ai_worker(zquote_worker_arg_t *arg) {
    if (!arg) {
        s_loading = false;
        return;
    }

    const char *sys_prompt =
        "Bạn là biên tập viên văn học cho máy đọc sách e-paper zOnhand. "
        "Chỉ trả lời đúng 1 dòng theo mẫu: Nội dung câu châm ngôn | Tác giả. "
        "Câu tiếng Việt sâu sắc, ngắn dưới 95 ký tự, không dấu ngoặc kép, không markdown.";

    char user_prompt[384];
    if (arg->book_title[0]) {
        snprintf(user_prompt, sizeof(user_prompt),
                 "Hãy viết hoặc trích một câu châm ngôn hay về niềm vui đọc sách, "
                 "lấy cảm hứng tinh tế từ cuốn '%.80s'%s%.48s.",
                 arg->book_title,
                 arg->book_author[0] ? " của " : "",
                 arg->book_author[0] ? arg->book_author : "");
    } else {
        snprintf(user_prompt, sizeof(user_prompt),
                 "Hãy viết hoặc trích một câu châm ngôn hay, tĩnh lặng bằng tiếng Việt về việc đọc sách mỗi ngày.");
    }

    char reply[512] = {0};
    char err_msg[128] = {0};
    esp_err_t err = zai_ask(arg->provider, sys_prompt, user_prompt,
                            reply, sizeof(reply), err_msg, sizeof(err_msg));
    if (err == ESP_OK && reply[0]) {
        for (size_t i = 0; reply[i]; ++i) {
            if (reply[i] == '\n' || reply[i] == '\r') {
                reply[i] = '\0';
                break;
            }
        }
        char qbuf[ZQUOTE_TEXT_MAX] = {0};
        char abuf[ZQUOTE_AUTH_MAX] = {0};
        char *sep = strchr(reply, '|');
        if (sep) {
            *sep = '\0';
            snprintf(qbuf, sizeof(qbuf), "%s", reply);
            snprintf(abuf, sizeof(abuf), "%s", sep + 1);
        } else {
            snprintf(qbuf, sizeof(qbuf), "%s", reply);
            snprintf(abuf, sizeof(abuf), "AI · Cảm hứng đọc");
        }
        trim_line(qbuf);
        trim_line(abuf);
        if (strlen(qbuf) >= 12) {
            /* Trim cleanly on UTF-8 boundary if still long for 2 lines */
            if (strlen(qbuf) > 135) {
                size_t cut = 132;
                while (cut > 0 && ((unsigned char)qbuf[cut] & 0xC0u) == 0x80u) --cut;
                qbuf[cut] = '\0';
                strcat(qbuf, "...");
            }
            snprintf(s_quote, sizeof(s_quote), "%s", qbuf);
            snprintf(s_author, sizeof(s_author), "%s", abuf[0] ? abuf : "AI · Tuyển dẫn");
            snprintf(s_cached_key, sizeof(s_cached_key), "%s", arg->date_key);
            s_is_ai = true;
            cache_save(s_cached_key, s_quote, s_author);
            s_dirty = true;
            ESP_LOGI(TAG, "AI quote refreshed (%s)", s_author);
        }
    } else {
        ESP_LOGW(TAG, "AI quote skipped/failed: %s", err_msg);
    }

    s_loading = false;
    s_dirty = true;
    free(arg);
}

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
static void worker_task_fn(void *pv) {
    run_ai_worker((zquote_worker_arg_t *)pv);
    vTaskDelete(NULL);
}
#else
static void *worker_pthread_fn(void *pv) {
    run_ai_worker((zquote_worker_arg_t *)pv);
    return NULL;
}
#endif

static bool launch_ai_worker(const char *date_key, const char *book_title, const char *book_author) {
    if (s_loading || !network_ready_for_ai()) return false;
    zquote_worker_arg_t *arg = (zquote_worker_arg_t *)calloc(1, sizeof(*arg));
    if (!arg) return false;
    snprintf(arg->date_key, sizeof(arg->date_key), "%s", date_key ? date_key : "offline-day|general");
    if (book_title && book_title[0]) snprintf(arg->book_title, sizeof(arg->book_title), "%s", book_title);
    if (book_author && book_author[0]) snprintf(arg->book_author, sizeof(arg->book_author), "%s", book_author);
    arg->provider = zai_get_provider();
    s_loading = true;

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
    if (xTaskCreate(worker_task_fn, "zquote_ai", 8192, arg, 3, NULL) != pdPASS) {
        s_loading = false;
        free(arg);
        return false;
    }
#else
    pthread_t th;
    if (pthread_create(&th, NULL, worker_pthread_fn, arg) != 0) {
        s_loading = false;
        free(arg);
        return false;
    }
    pthread_detach(th);
#endif
    return true;
}

void zquote_daily_init(void) {
    if (s_inited) return;
    s_inited = true;
    int yday = 0;
    (void)today_str_and_yday(s_today, sizeof(s_today), &yday);
    set_offline_quote(yday);
}

void zquote_daily_get(char *quote_out, size_t q_cap,
                      char *author_out, size_t a_cap,
                      bool *is_ai, bool *is_loading) {
    zquote_daily_init();
    if (quote_out && q_cap) snprintf(quote_out, q_cap, "%s", s_quote);
    if (author_out && a_cap) snprintf(author_out, a_cap, "%s", s_author);
    if (is_ai) *is_ai = s_is_ai;
    if (is_loading) *is_loading = s_loading;
}

void zquote_daily_maybe_auto_refresh(const char *book_title, const char *book_author) {
    zquote_daily_init();
    int yday = 0;
    (void)today_str_and_yday(s_today, sizeof(s_today), &yday);
    char wanted[128];
    make_cache_key(s_today, book_title, wanted, sizeof(wanted));

    if (strcmp(s_cached_key, wanted) == 0 && s_is_ai) return;
    if (cache_load_if_match(wanted)) return;

    if (!s_is_ai) set_offline_quote(yday);
    if (network_ready_for_ai()) {
        (void)launch_ai_worker(wanted, book_title, book_author);
    }
}

bool zquote_daily_trigger_refresh(const char *book_title, const char *book_author) {
    zquote_daily_init();
    int yday = 0;
    (void)today_str_and_yday(s_today, sizeof(s_today), &yday);
    char wanted[128];
    make_cache_key(s_today, book_title, wanted, sizeof(wanted));

    if (network_ready_for_ai()) {
        return launch_ai_worker(wanted, book_title, book_author);
    }
    s_offline_offset = (s_offline_offset + 1) % ANTHOLOGY_COUNT;
    set_offline_quote(yday);
    return true;
}

bool zquote_daily_take_dirty(void) {
    if (!s_dirty) return false;
    s_dirty = false;
    return true;
}
