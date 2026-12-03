/* SPDX-License-Identifier: Apache-2.0 */
#ifndef ZONHAND_SIM

#include "audio_internal.h"
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

#define S31_I2S_BCLK        GPIO_NUM_42
#define S31_I2S_WS          GPIO_NUM_43
#define S31_I2S_DOUT        GPIO_NUM_44
#define S31_I2S_DIN         GPIO_NUM_45
#define S31_I2S_DMA_DESC    4
#define S31_I2S_DMA_FRAMES  256
#define S31_I2S_WRITE_MS    100
#define S31_I2S_CHUNK_FRAMES 256

static const char *TAG = "s31_i2s";
static i2s_chan_handle_t s_tx_chan = NULL;
static bool s_tx_enabled = false;
static int32_t s_stereo_buf[S31_I2S_CHUNK_FRAMES * 2];

esp_err_t zonhand_audio_sink_open(int sample_rate_hz) {
    if (s_tx_chan) return ESP_OK;

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_SLAVE);
    chan_cfg.dma_desc_num = S31_I2S_DMA_DESC;
    chan_cfg.dma_frame_num = S31_I2S_DMA_FRAMES;
    chan_cfg.auto_clear = true;

    esp_err_t err = i2s_new_channel(&chan_cfg, &s_tx_chan, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2s_new_channel failed: %s", esp_err_to_name(err));
        s_tx_chan = NULL;
        return err;
    }

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG((uint32_t)(sample_rate_hz > 0 ? sample_rate_hz : 16000)),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = S31_I2S_BCLK,
            .ws = S31_I2S_WS,
            .dout = S31_I2S_DOUT,
            .din = S31_I2S_DIN,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };
    std_cfg.slot_cfg.bit_shift = true;

    err = i2s_channel_init_std_mode(s_tx_chan, &std_cfg);
    if (err == ESP_OK) {
        err = i2s_channel_enable(s_tx_chan);
        if (err == ESP_OK) s_tx_enabled = true;
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2S std init/enable failed: %s", esp_err_to_name(err));
        zonhand_audio_sink_close();
        return err;
    }
    return ESP_OK;
}

void zonhand_audio_sink_close(void) {
    if (!s_tx_chan) return;
    if (s_tx_enabled) {
        (void)i2s_channel_disable(s_tx_chan);
        s_tx_enabled = false;
    }
    (void)i2s_del_channel(s_tx_chan);
    s_tx_chan = NULL;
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
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "i2s_channel_write timeout/err: %s", esp_err_to_name(err));
            break;
        }
    }
    return (int)offset;
}

#endif /* !ZONHAND_SIM */
