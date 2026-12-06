/* SPDX-License-Identifier: Apache-2.0 */
/*
 * BH1098G Bluetooth A2DP / Speaker Codec AT Driver (ESP32-S31 Metalio 4.7)
 * - UART1: TX=GPIO39, RX=GPIO38 @ 115200 bps
 * - TCA9555 P04 (pin 4): NS4150B PA_EN (active high)
 * - TCA9555 P14 (pin 12): BT_PA_PWR shared rail (active high)
 * - LAZY INIT ONLY: rail & UART remain off until audio/BT is explicitly requested.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BH1098G_TX_PIN         39
#define BH1098G_RX_PIN         38
#define BH1098G_BAUD_RATE      115200
#define BH1098G_IO_PA_EN       4   /* TCA9555 P04 */
#define BH1098G_IO_BT_PA_PWR   12  /* TCA9555 P14 */

#define BH1098G_BOOT_SETTLE_MS 700
#define BH1098G_MODE_GAP_MS    2000

#define BH1098G_MAX_DEVICES    16
#define BH1098G_ADDR_LEN       12  /* 12 hex chars, no colons */

typedef enum {
    BH1098G_MODE_OFF = 0,
    BH1098G_MODE_SPEAKER = 1,    /* AT+RX=2 + AT+MODE=1 (Local NS4150B speaker) */
    BH1098G_MODE_BT_HEADSET = 2, /* AT+TX=1 + AT+MODE=2 (A2DP TX to BT headset) */
} bh1098g_mode_t;

typedef enum {
    BH1098G_CONN_IDLE = 0,
    BH1098G_CONN_SCANNING,
    BH1098G_CONN_CONNECTING,
    BH1098G_CONN_CONNECTED,
    BH1098G_CONN_TIMEOUT,
    BH1098G_CONN_ERROR,
} bh1098g_conn_state_t;

typedef struct {
    char addr[BH1098G_ADDR_LEN + 1];
    char name[64];
} bh1098g_device_t;

typedef struct {
    bool initialized;
    bool powered;
    bool pa_enabled;
    bh1098g_mode_t mode;
    bh1098g_conn_state_t conn_state;
    char connected_addr[BH1098G_ADDR_LEN + 1];
    char connected_name[64];
    char status_text[96];
    int device_count;
} bh1098g_status_t;

/** Lazily power up rail + UART + RX worker (safe to call repeatedly). */
esp_err_t bh1098g_init(void);

/** Power off PA, BT_PA_PWR rail (kept safe on shared rail), and tear down UART/worker cleanly. */
void bh1098g_deinit(void);
void bh1098g_deinit_async(void);

/** Single mode-bounce recovery (MODE opposite -> RX/TX -> target MODE) when I2S clock absent. */
esp_err_t bh1098g_mode_bounce_recovery(bh1098g_mode_t want_mode);

/** Cancel any in-flight blocking BH1098G mode/scan/connect operation quickly (non-blocking). */
void bh1098g_cancel_pending(void);

/** Reset cached BH1098G mode/PA state right after light sleep restores hardware rails. */
void bh1098g_reset_after_sleep(void);

/** Enable or disable NS4150B speaker amplifier (P04). Disabled automatically in BT headset mode. */
esp_err_t bh1098g_set_pa(bool enable);

/** Switch BH1098G mode with strict 700ms settle and 2000ms mode gap. */
esp_err_t bh1098g_set_mode(bh1098g_mode_t mode);

/** Non-blocking versions queued onto background worker task (< 5ms return). */
esp_err_t bh1098g_set_mode_async(bh1098g_mode_t mode);
esp_err_t bh1098g_scan_start_async(void);
esp_err_t bh1098g_connect_async(const char *addr_hex, const char *opt_name);

/** Start inquiry scan (switches to MODE_BT_HEADSET if needed, sends AT+INQUIRING). */
esp_err_t bh1098g_scan_start(void);

/** Connect to a 12-hex-char BT address, then switch to A2DP music (AT+BTSCO=0 + AT+PP=1). */
esp_err_t bh1098g_connect(const char *addr_hex, const char *opt_name);

/** Disconnect / return to speaker route. */
esp_err_t bh1098g_disconnect(void);

/** Snapshot current driver status & discovered device list. */
void bh1098g_get_status(bh1098g_status_t *out);
int bh1098g_get_devices(bh1098g_device_t *out, int max_count);

#ifdef __cplusplus
}
#endif
