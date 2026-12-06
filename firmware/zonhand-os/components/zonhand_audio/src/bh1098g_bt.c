/* SPDX-License-Identifier: Apache-2.0 */
#include "bh1098g_bt.h"

#include <ctype.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "bh1098g";

#ifndef ZONHAND_SIM

#include "driver/gpio.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "metalio_hw.h"

#define BH_UART_PORT       UART_NUM_1
#define BH_RX_BUF_BYTES    1024
#define BH_TX_BUF_BYTES    256
#define BH_LINE_MAX        160
#define BH_PRE_WAIT_MS     700
#define BH_ACK_TIMEOUT_MS  1200
#define BH_CONN_TIMEOUT_MS 12000
#define BH_CMD_QUEUE_LEN   8
#define BH_CMD_STACK_BYTES 4096

typedef enum {
    BH_CMD_SET_MODE = 0,
    BH_CMD_SCAN,
    BH_CMD_CONNECT,
    BH_CMD_DEINIT,
} bh_cmd_type_t;

typedef struct {
    bh_cmd_type_t type;
    bh1098g_mode_t mode;
    char addr[BH1098G_ADDR_LEN + 1];
    char name[64];
} bh_cmd_t;

static struct {
    SemaphoreHandle_t lock;
    SemaphoreHandle_t op_lock;
    QueueHandle_t cmd_queue;
    TaskHandle_t cmd_task;
    TaskHandle_t rx_task;
    volatile bool rx_running;
    atomic_bool cancel_req;
    bool initialized;
    bool powered;
    bool pa_enabled;
    bool mode_acked;
    bh1098g_mode_t mode;
    bh1098g_mode_t pending_mode;
    bh1098g_conn_state_t conn_state;
    int64_t power_on_ms;

    /* Handshake flags protected by lock */
    bool ack_mode1;
    bool ack_mode2;
    bool ack_cmd_err;
    bool ack_conn_ok;
    bool ack_conn_fail;

    char connected_addr[BH1098G_ADDR_LEN + 1];
    char connected_name[64];
    char status_text[96];

    bh1098g_device_t devices[BH1098G_MAX_DEVICES];
    int device_count;
} s_bt = {
    .status_text = "Chưa bật âm thanh",
};

static bool ci_contains(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; ++p) {
        if (strncasecmp(p, needle, nlen) == 0) return true;
    }
    return false;
}

static int64_t now_ms(void) {
    return esp_timer_get_time() / 1000LL;
}

static bool is_hex12(const char *s) {
    if (!s) return false;
    for (int i = 0; i < BH1098G_ADDR_LEN; ++i) {
        if (!isxdigit((unsigned char)s[i])) return false;
    }
    return true;
}

static void lock_bt(void) {
    if (!s_bt.lock) s_bt.lock = xSemaphoreCreateMutex();
    if (s_bt.lock) xSemaphoreTake(s_bt.lock, portMAX_DELAY);
}

static void unlock_bt(void) {
    if (s_bt.lock) xSemaphoreGive(s_bt.lock);
}

static void op_lock_take(void) {
    if (!s_bt.op_lock) s_bt.op_lock = xSemaphoreCreateMutex();
    if (s_bt.op_lock) xSemaphoreTake(s_bt.op_lock, portMAX_DELAY);
}

static void op_lock_give(void) {
    if (s_bt.op_lock) xSemaphoreGive(s_bt.op_lock);
}

static void set_status_locked(const char *msg) {
    snprintf(s_bt.status_text, sizeof(s_bt.status_text), "%s", msg ? msg : "");
}

static void handle_line(const char *raw) {
    char line[BH_LINE_MAX];
    size_t len = strlen(raw);
    while (len > 0 && (raw[len - 1] == '\r' || raw[len - 1] == '\n' || raw[len - 1] == ' ')) {
        --len;
    }
    size_t start = 0;
    while (start < len && raw[start] == ' ') ++start;
    if (start >= len) return;
    size_t copy = len - start;
    if (copy >= sizeof(line)) copy = sizeof(line) - 1;
    memcpy(line, raw + start, copy);
    line[copy] = '\0';

    ESP_LOGI(TAG, "RX: %s", line);

    lock_bt();
    if (ci_contains(line, "SET MODE 1") || ci_contains(line, "MODE=1") ||
        ci_contains(line, "MODE:1") || ci_contains(line, "AT+RX=") ||
        ((strcmp(line, "OK") == 0 || strcmp(line, "+OK") == 0) &&
         s_bt.pending_mode == BH1098G_MODE_SPEAKER)) {
        s_bt.mode = BH1098G_MODE_SPEAKER;
        s_bt.conn_state = BH1098G_CONN_IDLE;
        s_bt.ack_mode1 = true;
        set_status_locked("Loa máy sẵn sàng");
    } else if (ci_contains(line, "SET MODE 2") || ci_contains(line, "MODE=2") ||
               ci_contains(line, "MODE:2") || ci_contains(line, "AT+TX=") ||
               ((strcmp(line, "OK") == 0 || strcmp(line, "+OK") == 0) &&
                s_bt.pending_mode == BH1098G_MODE_BT_HEADSET)) {
        s_bt.mode = BH1098G_MODE_BT_HEADSET;
        s_bt.ack_mode2 = true;
        set_status_locked("Chế độ tai nghe Bluetooth");
    } else if (ci_contains(line, "INQUIRING START") || ci_contains(line, "INQ START")) {
        s_bt.conn_state = BH1098G_CONN_SCANNING;
        s_bt.device_count = 0;
        set_status_locked("Đang quét thiết bị Bluetooth...");
    } else if (strncasecmp(line, "AT+BT:", 6) == 0) {
        const char *payload = line + 6;
        if (strlen(payload) >= BH1098G_ADDR_LEN && is_hex12(payload)) {
            char addr[BH1098G_ADDR_LEN + 1];
            memcpy(addr, payload, BH1098G_ADDR_LEN);
            addr[BH1098G_ADDR_LEN] = '\0';
            const char *name = payload + BH1098G_ADDR_LEN;
            bool dup = false;
            for (int i = 0; i < s_bt.device_count; ++i) {
                if (strcasecmp(s_bt.devices[i].addr, addr) == 0) {
                    dup = true;
                    break;
                }
            }
            if (!dup && s_bt.device_count < BH1098G_MAX_DEVICES) {
                bh1098g_device_t *d = &s_bt.devices[s_bt.device_count++];
                snprintf(d->addr, sizeof(d->addr), "%s", addr);
                snprintf(d->name, sizeof(d->name), "%.*s", (int)(sizeof(d->name) - 1),
                         name[0] ? name : addr);
            }
        }
    } else if (ci_contains(line, "INQ COMPLETE") || ci_contains(line, "INQUIRING COMPLETE")) {
        if (s_bt.conn_state == BH1098G_CONN_SCANNING) {
            s_bt.conn_state = BH1098G_CONN_IDLE;
        }
        char msg[96];
        snprintf(msg, sizeof(msg), "Tìm thấy %d thiết bị Bluetooth", s_bt.device_count);
        set_status_locked(msg);
    } else if (ci_contains(line, "CONNECTING")) {
        s_bt.conn_state = BH1098G_CONN_CONNECTING;
        set_status_locked("Đang kết nối tai nghe...");
    } else if (ci_contains(line, "CONNECT SUCCESS") || ci_contains(line, "RECONNECT")) {
        s_bt.conn_state = BH1098G_CONN_CONNECTED;
        s_bt.ack_conn_ok = true;
        set_status_locked("Đã kết nối tai nghe Bluetooth");
    } else if (ci_contains(line, "CONNECT TIMEOUT")) {
        s_bt.conn_state = BH1098G_CONN_TIMEOUT;
        s_bt.ack_conn_fail = true;
        set_status_locked("Kết nối Bluetooth quá thời gian");
    } else if (ci_contains(line, "DISCONNECT")) {
        if (s_bt.conn_state == BH1098G_CONN_CONNECTED) {
            s_bt.conn_state = BH1098G_CONN_IDLE;
        }
        s_bt.ack_conn_fail = true;
        set_status_locked("Đã ngắt kết nối tai nghe Bluetooth");
    } else if (ci_contains(line, "CONNECT FAIL") || ci_contains(line, "ERROR") || ci_contains(line, "FAIL")) {
        s_bt.ack_cmd_err = true;
        s_bt.ack_conn_fail = true;
        set_status_locked("Lỗi lệnh mô-đun BH1098G");
    }
    unlock_bt();
}

static void rx_worker(void *arg) {
    (void)arg;
    uint8_t chunk[128];
    char line[BH_LINE_MAX];
    size_t pos = 0;

    while (s_bt.rx_running) {
        int n = uart_read_bytes(BH_UART_PORT, chunk, sizeof(chunk), pdMS_TO_TICKS(50));
        if (n <= 0) continue;
        for (int i = 0; i < n; ++i) {
            uint8_t c = chunk[i];
            if (c == '\n' || c == '\r') {
                if (pos > 0) {
                    line[pos] = '\0';
                    handle_line(line);
                    pos = 0;
                }
            } else if (c >= 32 && c < 127) {
                if (pos + 1 < sizeof(line)) {
                    line[pos++] = (char)c;
                } else {
                    pos = 0;
                }
            }
        }
    }
    vTaskDelete(NULL);
}

static esp_err_t uart_send_str(const char *cmd) {
    if (!s_bt.initialized || !cmd) return ESP_ERR_INVALID_STATE;
    size_t len = strlen(cmd);
    int written = uart_write_bytes(BH_UART_PORT, cmd, len);
    if (written != (int)len) return ESP_FAIL;
    ESP_LOGI(TAG, "TX: %.*s", (int)(len >= 2 ? len - 2 : len), cmd);
    return ESP_OK;
}

static bool wait_ms_cancellable(uint32_t ms) {
    uint32_t elapsed = 0;
    while (elapsed < ms) {
        if (atomic_load(&s_bt.cancel_req)) return false;
        uint32_t step = (ms - elapsed) > 20U ? 20U : (ms - elapsed);
        vTaskDelay(pdMS_TO_TICKS(step));
        elapsed += step;
    }
    return !atomic_load(&s_bt.cancel_req);
}

static bool wait_boot_settle(void) {
    int64_t elapsed = now_ms() - s_bt.power_on_ms;
    if (elapsed < BH1098G_BOOT_SETTLE_MS) {
        return wait_ms_cancellable((uint32_t)(BH1098G_BOOT_SETTLE_MS - elapsed));
    }
    return !atomic_load(&s_bt.cancel_req);
}

static void prepare_uart_pins(void) {
    static const gpio_num_t pins[2] = { BH1098G_TX_PIN, BH1098G_RX_PIN };
    for (size_t i = 0; i < 2; ++i) {
        (void)gpio_hold_dis(pins[i]);
        (void)gpio_sleep_sel_dis(pins[i]);
        (void)gpio_set_pull_mode(pins[i], GPIO_PULLUP_ONLY);
    }
}

static void quiesce_uart_pins(void) {
    (void)gpio_reset_pin(BH1098G_TX_PIN);
    (void)gpio_set_direction(BH1098G_TX_PIN, GPIO_MODE_INPUT);
    (void)gpio_set_pull_mode(BH1098G_TX_PIN, GPIO_PULLUP_ONLY);
    (void)gpio_reset_pin(BH1098G_RX_PIN);
    (void)gpio_set_direction(BH1098G_RX_PIN, GPIO_MODE_INPUT);
    (void)gpio_set_pull_mode(BH1098G_RX_PIN, GPIO_FLOATING);
}

static esp_err_t uart_open_driver_only(void) {
    prepare_uart_pins();
    uart_config_t cfg = {
        .baud_rate = BH1098G_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_XTAL,
    };
    esp_err_t err = uart_driver_install(BH_UART_PORT, BH_RX_BUF_BYTES, BH_TX_BUF_BYTES, 0, NULL, 0);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "uart_driver_install failed: %s", esp_err_to_name(err));
        return err;
    }
    err = uart_param_config(BH_UART_PORT, &cfg);
    if (err == ESP_OK) {
        err = uart_set_pin(BH_UART_PORT, BH1098G_TX_PIN, BH1098G_RX_PIN,
                           UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    }
    if (err == ESP_OK) {
        (void)gpio_set_pull_mode(BH1098G_TX_PIN, GPIO_PULLUP_ONLY);
        (void)gpio_set_pull_mode(BH1098G_RX_PIN, GPIO_PULLUP_ONLY);
        s_bt.rx_running = true;
        if (xTaskCreatePinnedToCore(rx_worker, "bh1098g_rx", 3072, NULL, 5, &s_bt.rx_task, 0) != pdPASS) {
            s_bt.rx_running = false;
            s_bt.rx_task = NULL;
            err = ESP_ERR_NO_MEM;
        }
    }
    if (err != ESP_OK) {
        (void)uart_driver_delete(BH_UART_PORT);
        return err;
    }
    return ESP_OK;
}

static void uart_close_driver_only(void) {
    if (s_bt.rx_running) {
        s_bt.rx_running = false;
        vTaskDelay(pdMS_TO_TICKS(70));
    }
    s_bt.rx_task = NULL;
    if (s_bt.initialized) {
        (void)uart_driver_delete(BH_UART_PORT);
    }
}

esp_err_t bh1098g_init(void) {
    if (!s_bt.lock) {
        s_bt.lock = xSemaphoreCreateMutex();
        if (!s_bt.lock) return ESP_ERR_NO_MEM;
    }

    lock_bt();
    if (s_bt.initialized) {
        if (!s_bt.powered) {
            (void)metalio_io_set(BH1098G_IO_BT_PA_PWR, true);
            s_bt.powered = true;
            s_bt.power_on_ms = now_ms();
        }
        unlock_bt();
        return ESP_OK;
    }

    /* Cut speaker PA first; shared BT_PA_PWR rail stays active */
    (void)metalio_io_set(BH1098G_IO_PA_EN, false);
    s_bt.pa_enabled = false;
    if (!s_bt.powered) {
        (void)metalio_io_set(BH1098G_IO_BT_PA_PWR, true);
        s_bt.powered = true;
        s_bt.power_on_ms = now_ms();
    }
    unlock_bt();

    esp_err_t err = uart_open_driver_only();
    if (err != ESP_OK) {
        return err;
    }

    lock_bt();
    s_bt.initialized = true;
    set_status_locked("Mô-đun âm thanh đã khởi tạo");
    unlock_bt();
    return ESP_OK;
}

static void bh1098g_deinit_impl(void) {
    (void)metalio_io_set(BH1098G_IO_PA_EN, false);
    uart_close_driver_only();
    quiesce_uart_pins();
    /* Keep P14 (BT_PA_PWR) high — it feeds shared peripherals cleanly like dpReader v1.9.2 */

    lock_bt();
    s_bt.rx_task = NULL;
    s_bt.initialized = false;
    s_bt.pa_enabled = false;
    s_bt.mode_acked = false;
    s_bt.mode = BH1098G_MODE_OFF;
    s_bt.pending_mode = BH1098G_MODE_OFF;
    s_bt.conn_state = BH1098G_CONN_IDLE;
    s_bt.connected_addr[0] = '\0';
    s_bt.connected_name[0] = '\0';
    set_status_locked("Chế độ nghỉ tiết kiệm pin");
    unlock_bt();
}

void bh1098g_deinit(void) {
    op_lock_take();
    bh1098g_deinit_impl();
    op_lock_give();
}

esp_err_t bh1098g_set_pa(bool enable) {
    if (!s_bt.initialized) {
        if (!enable) return ESP_OK;
        esp_err_t err = bh1098g_init();
        if (err != ESP_OK) return err;
    }
    lock_bt();
    if (enable && s_bt.mode == BH1098G_MODE_BT_HEADSET) {
        enable = false; /* Never drive local speaker while routing to BT headset */
    }
    esp_err_t err = metalio_io_set(BH1098G_IO_PA_EN, enable);
    if (err == ESP_OK) s_bt.pa_enabled = enable;
    unlock_bt();
    return err;
}

static esp_err_t bh1098g_reopen_uart(void) {
    uart_close_driver_only();
    lock_bt();
    s_bt.initialized = false;
    unlock_bt();
    esp_err_t err = uart_open_driver_only();
    if (err == ESP_OK) {
        lock_bt();
        s_bt.initialized = true;
        unlock_bt();
    }
    return err;
}

static esp_err_t send_mode_sequence(bh1098g_mode_t mode, uint32_t pre_wait_ms, uint32_t ack_wait_ms) {
    lock_bt();
    s_bt.ack_mode1 = false;
    s_bt.ack_mode2 = false;
    s_bt.ack_cmd_err = false;
    s_bt.pending_mode = mode;
    unlock_bt();

    const char *pre_cmd = (mode == BH1098G_MODE_SPEAKER) ? "AT+RX=2\r\n" : "AT+TX=1\r\n";
    const char *mode_cmd = (mode == BH1098G_MODE_SPEAKER) ? "AT+MODE=1\r\n" : "AT+MODE=2\r\n";

    esp_err_t err = uart_send_str(pre_cmd);
    if (err != ESP_OK) return err;
    if (!wait_ms_cancellable(pre_wait_ms)) return ESP_ERR_INVALID_STATE;

    lock_bt();
    bool cmd_err = s_bt.ack_cmd_err;
    unlock_bt();
    if (cmd_err) return ESP_FAIL;

    err = uart_send_str(mode_cmd);
    if (err != ESP_OK) return err;

    int64_t deadline = now_ms() + (int64_t)ack_wait_ms;
    while (now_ms() < deadline) {
        if (atomic_load(&s_bt.cancel_req)) return ESP_ERR_INVALID_STATE;
        lock_bt();
        bool ack = (mode == BH1098G_MODE_SPEAKER) ? s_bt.ack_mode1 : s_bt.ack_mode2;
        bool failed = s_bt.ack_cmd_err;
        unlock_bt();
        if (ack) {
            if (!wait_ms_cancellable(150)) return ESP_ERR_INVALID_STATE;
            lock_bt();
            s_bt.mode = mode;
            s_bt.mode_acked = true;
            s_bt.pending_mode = BH1098G_MODE_OFF;
            set_status_locked(mode == BH1098G_MODE_SPEAKER
                              ? "Loa máy sẵn sàng"
                              : "Chế độ tai nghe Bluetooth");
            unlock_bt();
            return ESP_OK;
        }
        if (failed) return ESP_FAIL;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return ESP_ERR_TIMEOUT;
}

static esp_err_t bh1098g_set_mode_impl(bh1098g_mode_t mode) {
    if (mode == BH1098G_MODE_OFF) {
        bh1098g_deinit_impl();
        return ESP_OK;
    }
    if (atomic_load(&s_bt.cancel_req)) return ESP_ERR_INVALID_STATE;

    esp_err_t err = bh1098g_init();
    if (err != ESP_OK) return err;

    lock_bt();
    if (s_bt.mode == mode && s_bt.mode_acked) {
        set_status_locked(mode == BH1098G_MODE_SPEAKER
                          ? "Loa máy sẵn sàng"
                          : "Chế độ tai nghe Bluetooth");
        unlock_bt();
        return ESP_OK;
    }
    unlock_bt();

    if (mode == BH1098G_MODE_BT_HEADSET) {
        (void)bh1098g_set_pa(false);
    }

    if (!wait_boot_settle()) return ESP_ERR_INVALID_STATE;
    uart_flush_input(BH_UART_PORT);

    err = send_mode_sequence(mode, BH_PRE_WAIT_MS, BH_ACK_TIMEOUT_MS);
    if (err == ESP_OK || err == ESP_ERR_INVALID_STATE) {
        return err;
    }

    /* Wake / resync UART once without power-cycling shared P14 rail */
    (void)uart_send_str("\r\n");
    if (!wait_ms_cancellable(40)) return ESP_ERR_INVALID_STATE;
    uart_flush_input(BH_UART_PORT);
    if (bh1098g_reopen_uart() == ESP_OK) {
        err = send_mode_sequence(mode, BH_PRE_WAIT_MS, BH_ACK_TIMEOUT_MS);
        if (err == ESP_OK || err == ESP_ERR_INVALID_STATE) {
            return err;
        }
    }

    lock_bt();
    s_bt.mode = mode; /* Allow I2S clock probe even when UART RX wire is silent */
    s_bt.mode_acked = false;
    s_bt.pending_mode = BH1098G_MODE_OFF;
    set_status_locked(mode == BH1098G_MODE_SPEAKER
                      ? "Đang kiểm tra loa BH1098G..."
                      : "Đang kiểm tra Bluetooth BH1098G...");
    unlock_bt();
    ESP_LOGW(TAG, "Mode %d UART ACK silent after UART reopen; proceeding to I2S clock probe", (int)mode);
    return ESP_ERR_TIMEOUT;
}

esp_err_t bh1098g_mode_bounce_recovery(bh1098g_mode_t want_mode) {
    if (want_mode != BH1098G_MODE_SPEAKER && want_mode != BH1098G_MODE_BT_HEADSET) {
        return ESP_ERR_INVALID_ARG;
    }
    op_lock_take();
    if (atomic_load(&s_bt.cancel_req)) {
        op_lock_give();
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t err = bh1098g_init();
    if (err == ESP_OK) {
        (void)bh1098g_set_pa(false);
        (void)bh1098g_reopen_uart();
        const char *bounce = (want_mode == BH1098G_MODE_SPEAKER) ? "AT+MODE=2\r\n" : "AT+MODE=1\r\n";
        (void)uart_send_str(bounce);
        if (!wait_ms_cancellable(300)) {
            op_lock_give();
            return ESP_ERR_INVALID_STATE;
        }
        uart_flush_input(BH_UART_PORT);
        err = send_mode_sequence(want_mode, 500, 900);
        if (err == ESP_ERR_TIMEOUT) {
            lock_bt();
            s_bt.mode = want_mode;
            s_bt.pending_mode = BH1098G_MODE_OFF;
            unlock_bt();
        }
    }
    op_lock_give();
    return err;
}

esp_err_t bh1098g_set_mode(bh1098g_mode_t mode) {
    atomic_store(&s_bt.cancel_req, false);
    op_lock_take();
    esp_err_t err = bh1098g_set_mode_impl(mode);
    op_lock_give();
    return err;
}

esp_err_t bh1098g_scan_start(void) {
    atomic_store(&s_bt.cancel_req, false);
    op_lock_take();
    esp_err_t err = bh1098g_set_mode_impl(BH1098G_MODE_BT_HEADSET);
    if (err != ESP_OK && err != ESP_ERR_TIMEOUT) {
        op_lock_give();
        return err;
    }

    lock_bt();
    s_bt.device_count = 0;
    s_bt.conn_state = BH1098G_CONN_SCANNING;
    set_status_locked("Đang quét tai nghe Bluetooth...");
    unlock_bt();

    err = uart_send_str("AT+INQUIRING\r\n");
    op_lock_give();
    return err;
}

esp_err_t bh1098g_connect(const char *addr_hex, const char *opt_name) {
    if (!addr_hex || strlen(addr_hex) != BH1098G_ADDR_LEN || !is_hex12(addr_hex)) {
        return ESP_ERR_INVALID_ARG;
    }
    atomic_store(&s_bt.cancel_req, false);
    op_lock_take();
    esp_err_t err = bh1098g_set_mode_impl(BH1098G_MODE_BT_HEADSET);
    if (err != ESP_OK && err != ESP_ERR_TIMEOUT) {
        op_lock_give();
        return err;
    }

    lock_bt();
    s_bt.ack_conn_ok = false;
    s_bt.ack_conn_fail = false;
    s_bt.conn_state = BH1098G_CONN_CONNECTING;
    snprintf(s_bt.connected_addr, sizeof(s_bt.connected_addr), "%s", addr_hex);
    snprintf(s_bt.connected_name, sizeof(s_bt.connected_name), "%s",
             (opt_name && opt_name[0]) ? opt_name : addr_hex);
    set_status_locked("Đang ghép đôi Bluetooth...");
    unlock_bt();

    char cmd[48];
    snprintf(cmd, sizeof(cmd), "AT+CONNECT=%s\r\n", addr_hex);
    err = uart_send_str(cmd);
    if (err != ESP_OK) {
        op_lock_give();
        return err;
    }

    int64_t deadline = now_ms() + BH_CONN_TIMEOUT_MS;
    while (now_ms() < deadline) {
        if (atomic_load(&s_bt.cancel_req)) {
            lock_bt();
            s_bt.conn_state = BH1098G_CONN_IDLE;
            set_status_locked("Đã hủy ghép đôi Bluetooth");
            unlock_bt();
            op_lock_give();
            return ESP_ERR_INVALID_STATE;
        }
        lock_bt();
        bool ok = s_bt.ack_conn_ok;
        bool fail = s_bt.ack_conn_fail;
        unlock_bt();
        if (ok) {
            op_lock_give();
            return ESP_OK;
        }
        if (fail) {
            op_lock_give();
            return ESP_FAIL;
        }
        vTaskDelay(pdMS_TO_TICKS(40));
    }

    lock_bt();
    s_bt.conn_state = BH1098G_CONN_TIMEOUT;
    set_status_locked("Kết nối tai nghe thất bại");
    unlock_bt();
    op_lock_give();
    return ESP_ERR_TIMEOUT;
}

static void bh_cmd_worker(void *arg) {
    (void)arg;
    bh_cmd_t cmd;
    for (;;) {
        if (xQueueReceive(s_bt.cmd_queue, &cmd, portMAX_DELAY) != pdTRUE) continue;
        switch (cmd.type) {
            case BH_CMD_SET_MODE:
                (void)bh1098g_set_mode(cmd.mode);
                break;
            case BH_CMD_SCAN:
                (void)bh1098g_scan_start();
                break;
            case BH_CMD_CONNECT:
                (void)bh1098g_connect(cmd.addr, cmd.name);
                break;
            case BH_CMD_DEINIT:
                bh1098g_deinit();
                break;
        }
    }
}

static esp_err_t bh_ensure_cmd_worker(void) {
    lock_bt();
    if (!s_bt.cmd_queue) {
        s_bt.cmd_queue = xQueueCreate(BH_CMD_QUEUE_LEN, sizeof(bh_cmd_t));
    }
    if (s_bt.cmd_queue && !s_bt.cmd_task) {
        if (xTaskCreatePinnedToCore(bh_cmd_worker, "bh1098g_cmd",
                                    BH_CMD_STACK_BYTES, NULL, 4,
                                    &s_bt.cmd_task, 0) != pdPASS) {
            s_bt.cmd_task = NULL;
        }
    }
    bool ready = (s_bt.cmd_queue != NULL && s_bt.cmd_task != NULL);
    unlock_bt();
    return ready ? ESP_OK : ESP_ERR_NO_MEM;
}

void bh1098g_cancel_pending(void) {
    atomic_store(&s_bt.cancel_req, true);
    if (s_bt.cmd_queue) {
        (void)xQueueReset(s_bt.cmd_queue);
    }
}

void bh1098g_reset_after_sleep(void) {
    if (!s_bt.lock) return;
    lock_bt();
    s_bt.mode = BH1098G_MODE_OFF;
    s_bt.pending_mode = BH1098G_MODE_OFF;
    s_bt.mode_acked = false;
    s_bt.pa_enabled = false;
    if (s_bt.conn_state != BH1098G_CONN_IDLE) {
        s_bt.conn_state = BH1098G_CONN_IDLE;
    }
    unlock_bt();
}

void bh1098g_deinit_async(void) {
    if (!s_bt.initialized && !s_bt.rx_running) return;
    if (bh_ensure_cmd_worker() != ESP_OK) return;
    bh_cmd_t cmd = { .type = BH_CMD_DEINIT };
    (void)xQueueSend(s_bt.cmd_queue, &cmd, 0);
}

esp_err_t bh1098g_set_mode_async(bh1098g_mode_t mode) {
    esp_err_t err = bh_ensure_cmd_worker();
    if (err != ESP_OK) return err;

    atomic_store(&s_bt.cancel_req, false);
    lock_bt();
    if (mode == BH1098G_MODE_SPEAKER) {
        set_status_locked("Đang chuyển sang loa máy...");
    } else if (mode == BH1098G_MODE_BT_HEADSET) {
        set_status_locked("Đang bật chế độ tai nghe BT...");
    } else {
        set_status_locked("Đang nghỉ tiết kiệm pin...");
    }
    unlock_bt();

    bh_cmd_t cmd = { .type = BH_CMD_SET_MODE, .mode = mode };
    if (xQueueSend(s_bt.cmd_queue, &cmd, 0) != pdTRUE) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t bh1098g_scan_start_async(void) {
    esp_err_t err = bh_ensure_cmd_worker();
    if (err != ESP_OK) return err;

    atomic_store(&s_bt.cancel_req, false);
    lock_bt();
    s_bt.device_count = 0;
    s_bt.conn_state = BH1098G_CONN_SCANNING;
    set_status_locked("Đang chuẩn bị quét tai nghe BT...");
    unlock_bt();

    bh_cmd_t cmd = { .type = BH_CMD_SCAN };
    if (xQueueSend(s_bt.cmd_queue, &cmd, 0) != pdTRUE) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t bh1098g_connect_async(const char *addr_hex, const char *opt_name) {
    if (!addr_hex || strlen(addr_hex) != BH1098G_ADDR_LEN || !is_hex12(addr_hex)) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t err = bh_ensure_cmd_worker();
    if (err != ESP_OK) return err;

    atomic_store(&s_bt.cancel_req, false);
    lock_bt();
    s_bt.conn_state = BH1098G_CONN_CONNECTING;
    snprintf(s_bt.connected_addr, sizeof(s_bt.connected_addr), "%s", addr_hex);
    snprintf(s_bt.connected_name, sizeof(s_bt.connected_name), "%s",
             (opt_name && opt_name[0]) ? opt_name : addr_hex);
    set_status_locked("Đang ghép đôi Bluetooth...");
    unlock_bt();

    bh_cmd_t cmd = { .type = BH_CMD_CONNECT };
    snprintf(cmd.addr, sizeof(cmd.addr), "%s", addr_hex);
    snprintf(cmd.name, sizeof(cmd.name), "%s", (opt_name && opt_name[0]) ? opt_name : "");
    if (xQueueSend(s_bt.cmd_queue, &cmd, 0) != pdTRUE) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t bh1098g_disconnect(void) {
    lock_bt();
    s_bt.connected_addr[0] = '\0';
    s_bt.connected_name[0] = '\0';
    s_bt.conn_state = BH1098G_CONN_IDLE;
    unlock_bt();
    return bh1098g_set_mode_async(BH1098G_MODE_SPEAKER);
}

void bh1098g_get_status(bh1098g_status_t *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    lock_bt();
    out->initialized = s_bt.initialized;
    out->powered = s_bt.powered;
    out->pa_enabled = s_bt.pa_enabled;
    out->mode = s_bt.mode;
    out->conn_state = s_bt.conn_state;
    snprintf(out->connected_addr, sizeof(out->connected_addr), "%s", s_bt.connected_addr);
    snprintf(out->connected_name, sizeof(out->connected_name), "%s", s_bt.connected_name);
    snprintf(out->status_text, sizeof(out->status_text), "%s", s_bt.status_text);
    out->device_count = s_bt.device_count;
    unlock_bt();
}

int bh1098g_get_devices(bh1098g_device_t *out, int max_count) {
    if (!out || max_count <= 0) return 0;
    lock_bt();
    int n = s_bt.device_count < max_count ? s_bt.device_count : max_count;
    for (int i = 0; i < n; ++i) out[i] = s_bt.devices[i];
    unlock_bt();
    return n;
}

#else /* ZONHAND_SIM mock driver */

static bh1098g_status_t s_sim_bt = {
    .mode = BH1098G_MODE_OFF,
    .conn_state = BH1098G_CONN_IDLE,
    .status_text = "Loa máy (Mô phỏng)",
};

static const bh1098g_device_t s_sim_devices[2] = {
    { .addr = "A4C138112233", .name = "AirPods Pro (Sim)" },
    { .addr = "B8D7A5445566", .name = "Sony WH-1000XM5 (Sim)" },
};

esp_err_t bh1098g_init(void) {
    s_sim_bt.initialized = true;
    s_sim_bt.powered = true;
    if (s_sim_bt.mode == BH1098G_MODE_OFF) {
        s_sim_bt.mode = BH1098G_MODE_SPEAKER;
        snprintf(s_sim_bt.status_text, sizeof(s_sim_bt.status_text), "Loa máy sẵn sàng (Sim)");
    }
    return ESP_OK;
}

void bh1098g_deinit(void) {
    s_sim_bt.initialized = false;
    s_sim_bt.powered = false;
    s_sim_bt.pa_enabled = false;
    s_sim_bt.mode = BH1098G_MODE_OFF;
    s_sim_bt.conn_state = BH1098G_CONN_IDLE;
    snprintf(s_sim_bt.status_text, sizeof(s_sim_bt.status_text), "Đã tắt nguồn âm thanh (Sim)");
}

esp_err_t bh1098g_set_pa(bool enable) {
    if (!s_sim_bt.initialized && enable) bh1098g_init();
    s_sim_bt.pa_enabled = (s_sim_bt.mode != BH1098G_MODE_BT_HEADSET) ? enable : false;
    return ESP_OK;
}

esp_err_t bh1098g_set_mode(bh1098g_mode_t mode) {
    if (mode == BH1098G_MODE_OFF) {
        bh1098g_deinit();
        return ESP_OK;
    }
    bh1098g_init();
    s_sim_bt.mode = mode;
    if (mode == BH1098G_MODE_SPEAKER) {
        snprintf(s_sim_bt.status_text, sizeof(s_sim_bt.status_text), "Loa máy sẵn sàng (Sim)");
    } else {
        s_sim_bt.pa_enabled = false;
        snprintf(s_sim_bt.status_text, sizeof(s_sim_bt.status_text), "Chế độ tai nghe BT (Sim)");
    }
    return ESP_OK;
}

esp_err_t bh1098g_scan_start(void) {
    bh1098g_set_mode(BH1098G_MODE_BT_HEADSET);
    s_sim_bt.device_count = 2;
    s_sim_bt.conn_state = BH1098G_CONN_IDLE;
    snprintf(s_sim_bt.status_text, sizeof(s_sim_bt.status_text), "Tìm thấy 2 thiết bị BT (Sim)");
    return ESP_OK;
}

esp_err_t bh1098g_connect(const char *addr_hex, const char *opt_name) {
    if (!addr_hex || strlen(addr_hex) != BH1098G_ADDR_LEN) return ESP_ERR_INVALID_ARG;
    bh1098g_set_mode(BH1098G_MODE_BT_HEADSET);
    s_sim_bt.conn_state = BH1098G_CONN_CONNECTED;
    snprintf(s_sim_bt.connected_addr, sizeof(s_sim_bt.connected_addr), "%s", addr_hex);
    snprintf(s_sim_bt.connected_name, sizeof(s_sim_bt.connected_name), "%s",
             (opt_name && opt_name[0]) ? opt_name : addr_hex);
    snprintf(s_sim_bt.status_text, sizeof(s_sim_bt.status_text), "Đã nối: %s", s_sim_bt.connected_name);
    ESP_LOGI(TAG, "Mock connected to %s (%s)", s_sim_bt.connected_name, s_sim_bt.connected_addr);
    return ESP_OK;
}

esp_err_t bh1098g_disconnect(void) {
    s_sim_bt.connected_addr[0] = '\0';
    s_sim_bt.connected_name[0] = '\0';
    s_sim_bt.conn_state = BH1098G_CONN_IDLE;
    return bh1098g_set_mode(BH1098G_MODE_SPEAKER);
}

esp_err_t bh1098g_set_mode_async(bh1098g_mode_t mode) {
    return bh1098g_set_mode(mode);
}

esp_err_t bh1098g_scan_start_async(void) {
    return bh1098g_scan_start();
}

esp_err_t bh1098g_connect_async(const char *addr_hex, const char *opt_name) {
    return bh1098g_connect(addr_hex, opt_name);
}

void bh1098g_deinit_async(void) {
    bh1098g_deinit();
}

esp_err_t bh1098g_mode_bounce_recovery(bh1098g_mode_t want_mode) {
    return bh1098g_set_mode(want_mode);
}

void bh1098g_cancel_pending(void) {
}

void bh1098g_reset_after_sleep(void) {
    s_sim_bt.mode = BH1098G_MODE_OFF;
    s_sim_bt.pa_enabled = false;
    s_sim_bt.conn_state = BH1098G_CONN_IDLE;
}

void bh1098g_get_status(bh1098g_status_t *out) {
    if (out) *out = s_sim_bt;
}

int bh1098g_get_devices(bh1098g_device_t *out, int max_count) {
    if (!out || max_count <= 0 || s_sim_bt.device_count <= 0) return 0;
    int n = s_sim_bt.device_count < max_count ? s_sim_bt.device_count : max_count;
    for (int i = 0; i < n; ++i) out[i] = s_sim_devices[i];
    return n;
}

#endif /* ZONHAND_SIM */
