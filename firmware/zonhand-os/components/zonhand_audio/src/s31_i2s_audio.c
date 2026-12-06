/* SPDX-License-Identifier: Apache-2.0 */
#ifndef ZONHAND_SIM

#include "audio_internal.h"
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_private/esp_gpio_reserve.h"
#include "freertos/FreeRTOS.h"

#include <stdio.h>
#include <string.h>

#define S31_I2S_BCLK         GPIO_NUM_42
#define S31_I2S_WS           GPIO_NUM_43
#define S31_I2S_DOUT         GPIO_NUM_44
#define S31_I2S_DMA_DESC     4
#define S31_I2S_DMA_FRAMES   240
#define S31_I2S_WRITE_MS     500
#define S31_I2S_PROBE_MS     250
#define S31_I2S_PROBE_CHUNKS 5
#define S31_I2S_CHUNK_FRAMES 240

static const char *TAG = "s31_i2s";
static i2s_chan_handle_t s_tx_chan = NULL;
static bool s_tx_enabled = false;
static char s_last_err[64] = {0};
static EXT_RAM_BSS_ATTR int32_t s_stereo_buf[S31_I2S_CHUNK_FRAMES * 2];

static void set_last_err(const char *stage, esp_err_t err) {
    if (err == ESP_OK) {
        s_last_err[0] = '\0';
        return;
    }
    snprintf(s_last_err, sizeof(s_last_err), "%s: %s",
             stage ? stage : "i2s", esp_err_to_name(err));
}

static void prepare_i2s_pins(void) {
    static const gpio_num_t pins[3] = { S31_I2S_BCLK, S31_I2S_WS, S31_I2S_DOUT };
    (void)esp_gpio_revoke(1ULL << (unsigned)S31_I2S_DOUT);
    for (size_t i = 0; i < 3; ++i) {
        (void)gpio_hold_dis(pins[i]);
        (void)gpio_sleep_sel_dis(pins[i]);
        (void)gpio_set_pull_mode(pins[i], GPIO_FLOATING);
    }
}

static void quiesce_i2s_pins(void) {
    static const gpio_num_t pins[3] = { S31_I2S_BCLK, S31_I2S_WS, S31_I2S_DOUT };
    for (size_t i = 0; i < 3; ++i) {
        (void)gpio_reset_pin(pins[i]);
        (void)gpio_set_direction(pins[i], GPIO_MODE_INPUT);
        (void)gpio_set_pull_mode(pins[i], GPIO_FLOATING);
    }
}

const char *zonhand_audio_sink_last_error(void) {
    return s_last_err;
}

esp_err_t zonhand_audio_sink_open(int sample_rate_hz) {
    if (s_tx_chan && s_tx_enabled) {
        s_last_err[0] = '\0';
        return ESP_OK;
    }
    if (s_tx_chan) zonhand_audio_sink_close();

    prepare_i2s_pins();

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_SLAVE);
    chan_cfg.dma_desc_num = S31_I2S_DMA_DESC;
    chan_cfg.dma_frame_num = S31_I2S_DMA_FRAMES;
    chan_cfg.auto_clear = true;

    esp_err_t err = i2s_new_channel(&chan_cfg, &s_tx_chan, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2s_new_channel TX failed: %s", esp_err_to_name(err));
        set_last_err("i2s_new_channel", err);
        s_tx_chan = NULL;
        return err;
    }

    uint32_t rate = (uint32_t)(sample_rate_hz > 0 ? sample_rate_hz : 16000);
    i2s_std_config_t std_cfg = {
        .clk_cfg = {
            .sample_rate_hz = rate,
            .clk_src = I2S_CLK_SRC_XTAL,
#if SOC_I2S_HW_VERSION_2
            .ext_clk_freq_hz = 0,
#endif
            .mclk_multiple = I2S_MCLK_MULTIPLE_256,
            .bclk_div = 8,
        },
        .slot_cfg = {
            .data_bit_width = I2S_DATA_BIT_WIDTH_32BIT,
            .slot_bit_width = I2S_SLOT_BIT_WIDTH_AUTO,
            .slot_mode = I2S_SLOT_MODE_STEREO,
            .slot_mask = I2S_STD_SLOT_BOTH,
            .ws_width = I2S_DATA_BIT_WIDTH_32BIT,
            .ws_pol = false,
            .bit_shift = true,
#if SOC_I2S_HW_VERSION_2
            .left_align = true,
            .big_endian = false,
            .bit_order_lsb = false,
#endif
        },
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = S31_I2S_BCLK,
            .ws = S31_I2S_WS,
            .dout = S31_I2S_DOUT,
            .din = I2S_GPIO_UNUSED,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };

    const char *stage = "tx_init";
    err = i2s_channel_init_std_mode(s_tx_chan, &std_cfg);
    if (err == ESP_OK) {
        stage = "tx_enable";
        err = i2s_channel_enable(s_tx_chan);
        s_tx_enabled = (err == ESP_OK);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2S TX-only failed stage=%s err=%s", stage, esp_err_to_name(err));
        set_last_err(stage, err);
        zonhand_audio_sink_close();
        return err;
    }
    s_last_err[0] = '\0';
    ESP_LOGI(TAG, "I2S0 Slave TX-only ready (%u Hz, 32-bit stereo, bclk_div=8)", (unsigned)rate);
    return ESP_OK;
}

esp_err_t zonhand_audio_sink_probe_clock(void) {
    if (!s_tx_chan || !s_tx_enabled) {
        set_last_err("probe", ESP_ERR_INVALID_STATE);
        return ESP_ERR_INVALID_STATE;
    }
    memset(s_stereo_buf, 0, sizeof(s_stereo_buf));
    for (int i = 0; i < S31_I2S_PROBE_CHUNKS; ++i) {
        size_t written = 0;
        esp_err_t err = i2s_channel_write(
            s_tx_chan,
            s_stereo_buf,
            sizeof(s_stereo_buf),
            &written,
            pdMS_TO_TICKS(S31_I2S_PROBE_MS));
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "I2S clock probe chunk %d/%d err=%s",
                     i + 1, S31_I2S_PROBE_CHUNKS, esp_err_to_name(err));
            set_last_err("i2s_probe", err);
            return err;
        }
    }
    s_last_err[0] = '\0';
    return ESP_OK;
}

void zonhand_audio_sink_close(void) {
    bool had_chan = (s_tx_chan != NULL);
    if (s_tx_chan) {
        if (s_tx_enabled) {
            (void)i2s_channel_disable(s_tx_chan);
            s_tx_enabled = false;
        }
        (void)i2s_del_channel(s_tx_chan);
        s_tx_chan = NULL;
    }
    if (had_chan) {
        quiesce_i2s_pins();
    }
}

int zonhand_audio_sink_write(const int16_t *mono_samples, size_t frame_count) {
    if (!s_tx_chan || !s_tx_enabled || !mono_samples || frame_count == 0) return 0;

    size_t offset = 0;
    while (offset < frame_count) {
        size_t chunk = frame_count - offset;
        if (chunk > S31_I2S_CHUNK_FRAMES) chunk = S31_I2S_CHUNK_FRAMES;
        for (size_t i = 0; i < chunk; ++i) {
            int32_t s32 = ((int32_t)mono_samples[offset + i]) << 16;
            s_stereo_buf[i * 2] = s32;
            s_stereo_buf[i * 2 + 1] = s32;
        }
        size_t bytes_written = 0;
        esp_err_t err = i2s_channel_write(
            s_tx_chan,
            s_stereo_buf,
            chunk * 2 * sizeof(int32_t),
            &bytes_written,
            pdMS_TO_TICKS(S31_I2S_WRITE_MS));
        offset += bytes_written / (2 * sizeof(int32_t));
        if (err == ESP_ERR_TIMEOUT) {
            ESP_LOGW(TAG, "i2s_channel_write timeout (%d ms); BH1098G clock missing?", S31_I2S_WRITE_MS);
            set_last_err("i2s_write", err);
            return -1;
        }
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "i2s_channel_write err: %s", esp_err_to_name(err));
            set_last_err("i2s_write", err);
            return -1;
        }
    }
    return (int)offset;
}

#endif /* !ZONHAND_SIM */
