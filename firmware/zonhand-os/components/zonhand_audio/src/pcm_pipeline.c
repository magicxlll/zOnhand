/* SPDX-License-Identifier: Apache-2.0 */
#include "zonhand_audio.h"
#include "audio_internal.h"
#include "bh1098g_bt.h"
#include "sonic.h"

#include <math.h>
#include <string.h>
#include "esp_log.h"
#include "esp_timer.h"

#ifndef ZONHAND_NO_NVS
#include "nvs.h"
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define AUDIO_NVS_NS       "zonhand_aud"
#define AUDIO_LPF_CUTOFF   6500.0f
#define AUDIO_CHUNK_FRAMES 512

typedef struct {
    float b0, b1, b2, a1, a2;
    float z1, z2;
} biquad_t;

static struct {
    bool initialized;
    bool open;
    bool paused;
    bool pa_active;
    bool sink_failed;
    bool speed_bypass;
    bool prefs_dirty_vol_spk;
    bool prefs_dirty_vol_bt;
    bool prefs_dirty_spd;
    bool prefs_dirty_route;
    int source_rate_hz;
    int channels;
    zonhand_audio_route_t route;
    zonhand_audio_route_t opened_route;
    int vol_speaker;
    int vol_bt;
    float speed;
    int64_t idle_since_ms;
    int64_t prefs_dirty_ms;
    char last_error[96];

    bool lpf_active;
    biquad_t lpf[2]; /* 4th-order Butterworth = two cascaded 2nd-order sections */
    sonicStream sonic;
    int16_t mono_buf[AUDIO_CHUNK_FRAMES];
} s_pipe = {
    .route = ZONHAND_AUDIO_ROUTE_SPEAKER,
    .vol_speaker = 80,
    .vol_bt = 80,
    .speed = 1.00f,
};

static const char *TAG = "pcm_pipe";

static void set_pipe_error(const char *msg) {
    snprintf(s_pipe.last_error, sizeof(s_pipe.last_error), "%s", msg ? msg : "");
}

const char *zonhand_audio_last_error(void) {
    return s_pipe.last_error;
}

static void biquad_design_lpf(biquad_t *bq, float fs, float fc, float q) {
    float w0 = 2.0f * (float)M_PI * fc / fs;
    float cos_w0 = cosf(w0);
    float sin_w0 = sinf(w0);
    float alpha = sin_w0 / (2.0f * q);
    float a0 = 1.0f + alpha;
    bq->b0 = ((1.0f - cos_w0) * 0.5f) / a0;
    bq->b1 = (1.0f - cos_w0) / a0;
    bq->b2 = bq->b0;
    bq->a1 = (-2.0f * cos_w0) / a0;
    bq->a2 = (1.0f - alpha) / a0;
    bq->z1 = 0.0f;
    bq->z2 = 0.0f;
}

static inline float biquad_step(biquad_t *bq, float x) {
    float y = bq->b0 * x + bq->z1;
    bq->z1 = bq->b1 * x - bq->a1 * y + bq->z2;
    bq->z2 = bq->b2 * x - bq->a2 * y;
    return y;
}

static void init_lpf(int source_rate_hz) {
    if (source_rate_hz > ZONHAND_AUDIO_OUTPUT_RATE_HZ && source_rate_hz > (int)(AUDIO_LPF_CUTOFF * 2.1f)) {
        /* 4th-order Butterworth Q values: 1/(2*cos(pi/8)) and 1/(2*cos(3*pi/8)) */
        biquad_design_lpf(&s_pipe.lpf[0], (float)source_rate_hz, AUDIO_LPF_CUTOFF, 0.54119610f);
        biquad_design_lpf(&s_pipe.lpf[1], (float)source_rate_hz, AUDIO_LPF_CUTOFF, 1.30656296f);
        s_pipe.lpf_active = true;
    } else {
        s_pipe.lpf_active = false;
    }
}

static void load_prefs_once(void) {
    if (s_pipe.initialized) return;
    s_pipe.initialized = true;
#ifndef ZONHAND_NO_NVS
    nvs_handle_t h = 0;
    if (nvs_open(AUDIO_NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        uint8_t v = 0;
        if (nvs_get_u8(h, "vol_spk", &v) == ESP_OK && v <= 100) s_pipe.vol_speaker = v;
        if (nvs_get_u8(h, "vol_bt", &v) == ESP_OK && v <= 100) s_pipe.vol_bt = v;
        if (nvs_get_u8(h, "spd_x10", &v) == ESP_OK && v >= 7 && v <= 20) s_pipe.speed = (float)v / 10.0f;
        if (nvs_get_u8(h, "route", &v) == ESP_OK && v <= 1) s_pipe.route = (zonhand_audio_route_t)v;
        nvs_close(h);
    }
#endif
}

void zonhand_audio_preload_prefs(void) {
    load_prefs_once();
}

void zonhand_audio_flush_prefs(void) {
    if (!s_pipe.prefs_dirty_vol_spk && !s_pipe.prefs_dirty_vol_bt &&
        !s_pipe.prefs_dirty_spd && !s_pipe.prefs_dirty_route) {
        return;
    }
#ifndef ZONHAND_NO_NVS
    nvs_handle_t h = 0;
    if (nvs_open(AUDIO_NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        if (s_pipe.prefs_dirty_vol_spk) {
            (void)nvs_set_u8(h, "vol_spk", (uint8_t)s_pipe.vol_speaker);
        }
        if (s_pipe.prefs_dirty_vol_bt) {
            (void)nvs_set_u8(h, "vol_bt", (uint8_t)s_pipe.vol_bt);
        }
        if (s_pipe.prefs_dirty_spd) {
            int tenths = (int)(s_pipe.speed * 10.0f + 0.5f);
            if (tenths < 7) tenths = 7;
            if (tenths > 20) tenths = 20;
            (void)nvs_set_u8(h, "spd_x10", (uint8_t)tenths);
        }
        if (s_pipe.prefs_dirty_route) {
            (void)nvs_set_u8(h, "route", (uint8_t)s_pipe.route);
        }
        (void)nvs_commit(h);
        nvs_close(h);
    }
#endif
    s_pipe.prefs_dirty_vol_spk = false;
    s_pipe.prefs_dirty_vol_bt = false;
    s_pipe.prefs_dirty_spd = false;
    s_pipe.prefs_dirty_route = false;
}

static float clamp_speed(float spd) {
    if (spd < ZONHAND_AUDIO_SPEED_MIN) return ZONHAND_AUDIO_SPEED_MIN;
    if (spd > ZONHAND_AUDIO_SPEED_MAX) return ZONHAND_AUDIO_SPEED_MAX;
    return spd;
}

static inline int16_t float_to_s16(float v) {
    if (v >= 1.0f) return 32767;
    if (v <= -1.0f) return -32767;
    return (int16_t)(v * 32767.0f);
}

static bh1098g_mode_t route_to_bh_mode(zonhand_audio_route_t route) {
    return (route == ZONHAND_AUDIO_ROUTE_BT_HEADSET)
           ? BH1098G_MODE_BT_HEADSET : BH1098G_MODE_SPEAKER;
}

static void ensure_pa_live(void) {
    if (!s_pipe.paused && s_pipe.route == ZONHAND_AUDIO_ROUTE_SPEAKER && !s_pipe.pa_active) {
        (void)bh1098g_set_pa(true);
        s_pipe.pa_active = true;
    }
}

static void drain_sonic_to_sink(void) {
    if (!s_pipe.sonic || s_pipe.sink_failed) return;

    for (;;) {
        if (s_pipe.paused || s_pipe.sink_failed) break;
        if (s_pipe.opened_route != s_pipe.route) {
            bh1098g_mode_t want_mode = route_to_bh_mode(s_pipe.route);
            (void)bh1098g_set_pa(false);
            s_pipe.pa_active = false;
            (void)bh1098g_set_mode(want_mode);
            s_pipe.opened_route = s_pipe.route;
        }
        int got = sonicReadShortFromStream(s_pipe.sonic, s_pipe.mono_buf, AUDIO_CHUNK_FRAMES);
        if (got <= 0) break;

        int vol = (s_pipe.route == ZONHAND_AUDIO_ROUTE_BT_HEADSET) ? s_pipe.vol_bt : s_pipe.vol_speaker;
        float gain = (float)vol / 100.0f;
        gain *= gain; /* Perceptual quadratic taper */
        int32_t scale_q16 = (int32_t)(gain * 65536.0f + 0.5f);

        ensure_pa_live();
        if (vol < 100) {
            for (int i = 0; i < got; ++i) {
                int32_t scaled = (int32_t)(((int64_t)s_pipe.mono_buf[i] * scale_q16) >> 16);
                if (scaled > 32767) scaled = 32767;
                if (scaled < -32768) scaled = -32768;
                s_pipe.mono_buf[i] = (int16_t)scaled;
            }
        }
        int wr = zonhand_audio_sink_write(s_pipe.mono_buf, (size_t)got);
        if (wr < 0) {
            const char *sink_err = zonhand_audio_sink_last_error();
            set_pipe_error((sink_err && sink_err[0]) ? sink_err : "Mất xung I2S BH1098G");
            s_pipe.sink_failed = true;
            break;
        }
    }
}

static esp_err_t rebuild_sonic(int source_rate_hz) {
    if (s_pipe.sonic) {
        sonicDestroyStream(s_pipe.sonic);
        s_pipe.sonic = NULL;
    }
    s_pipe.sonic = sonicCreateStream(source_rate_hz, 1);
    if (!s_pipe.sonic) return ESP_ERR_NO_MEM;
    sonicSetSpeed(s_pipe.sonic, s_pipe.speed_bypass ? 1.0f : s_pipe.speed);
    sonicSetPitch(s_pipe.sonic, 1.0f);
    sonicSetRate(s_pipe.sonic, (float)source_rate_hz / (float)ZONHAND_AUDIO_OUTPUT_RATE_HZ);
    sonicSetQuality(s_pipe.sonic, 0);
    return ESP_OK;
}

esp_err_t zonhand_audio_open(int source_rate_hz, int channels) {
    load_prefs_once();
    set_pipe_error("");
    s_pipe.sink_failed = false;
    if (source_rate_hz <= 0) source_rate_hz = ZONHAND_AUDIO_OUTPUT_RATE_HZ;
    if (channels != 1 && channels != 2) channels = 1;

    bh1098g_mode_t want_mode = route_to_bh_mode(s_pipe.route);
    if (s_pipe.open && s_pipe.source_rate_hz == source_rate_hz &&
        s_pipe.channels == channels && s_pipe.opened_route == s_pipe.route) {
        bh1098g_status_t bt = {0};
        bh1098g_get_status(&bt);
        if (!bt.initialized || bt.mode != want_mode) {
            esp_err_t merr = bh1098g_set_mode(want_mode);
            if (merr == ESP_ERR_INVALID_STATE) {
                set_pipe_error("Đã hủy khởi động âm thanh");
                return merr;
            }
            (void)bh1098g_set_pa(false);
            s_pipe.pa_active = false;
        }
        s_pipe.paused = false;
        s_pipe.idle_since_ms = 0;
        return ESP_OK;
    }

    if (s_pipe.open) {
        zonhand_audio_flush();
        if (s_pipe.sonic) {
            sonicDestroyStream(s_pipe.sonic);
            s_pipe.sonic = NULL;
        }
        (void)bh1098g_set_pa(false);
        s_pipe.pa_active = false;
        zonhand_audio_sink_close();
        s_pipe.open = false;
    }

    s_pipe.source_rate_hz = source_rate_hz;
    s_pipe.channels = channels;
    init_lpf(source_rate_hz);

    esp_err_t err = rebuild_sonic(source_rate_hz);
    if (err != ESP_OK) {
        set_pipe_error("Thiếu RAM bộ chuyển tần số Sonic");
        return err;
    }

    /* Step 1: Switch BH1098G mode first (chip drives I2S0 Slave BCLK/WS clock) */
    err = bh1098g_set_mode(want_mode);
    if (err == ESP_ERR_INVALID_STATE) {
        sonicDestroyStream(s_pipe.sonic);
        s_pipe.sonic = NULL;
        set_pipe_error("Đã hủy khởi động âm thanh");
        return err;
    }
    s_pipe.opened_route = s_pipe.route;

    /* Step 2: Configure PA_EN & open I2S0 TX-only Slave + probe BCLK/WS clock */
    bool want_pa = (s_pipe.route == ZONHAND_AUDIO_ROUTE_SPEAKER);
    (void)bh1098g_set_pa(want_pa);
    s_pipe.pa_active = want_pa;

    err = zonhand_audio_sink_open(ZONHAND_AUDIO_OUTPUT_RATE_HZ);
    if (err != ESP_OK) {
        (void)bh1098g_set_pa(false);
        s_pipe.pa_active = false;
        const char *sink_err = zonhand_audio_sink_last_error();
        set_pipe_error((sink_err && sink_err[0]) ? sink_err : "Lỗi mở cổng I2S0 TX");
        sonicDestroyStream(s_pipe.sonic);
        s_pipe.sonic = NULL;
        return err;
    }

    err = zonhand_audio_sink_probe_clock();
    if (err == ESP_ERR_TIMEOUT) {
        ESP_LOGW(TAG, "I2S clock absent on route=%d; running single mode-bounce recovery", (int)s_pipe.route);
        zonhand_audio_sink_close();
        (void)bh1098g_set_pa(false);
        s_pipe.pa_active = false;

        esp_err_t rec = bh1098g_mode_bounce_recovery(want_mode);
        if (rec == ESP_ERR_INVALID_STATE) {
            set_pipe_error("Đã hủy khởi động âm thanh");
            sonicDestroyStream(s_pipe.sonic);
            s_pipe.sonic = NULL;
            return rec;
        }
        (void)bh1098g_set_pa(want_pa);
        s_pipe.pa_active = want_pa;
        err = zonhand_audio_sink_open(ZONHAND_AUDIO_OUTPUT_RATE_HZ);
        if (err == ESP_OK) {
            err = zonhand_audio_sink_probe_clock();
        }
    }
    if (err != ESP_OK) {
        zonhand_audio_sink_close();
        (void)bh1098g_set_pa(false);
        s_pipe.pa_active = false;
        const char *sink_err = zonhand_audio_sink_last_error();
        if (err == ESP_ERR_TIMEOUT) {
            set_pipe_error("Không có xung I2S từ chip BH1098G");
        } else {
            set_pipe_error((sink_err && sink_err[0]) ? sink_err : "Lỗi khởi tạo bộ giải mã BH1098G");
        }
        sonicDestroyStream(s_pipe.sonic);
        s_pipe.sonic = NULL;
        return err;
    }

    s_pipe.open = true;
    s_pipe.paused = false;
    s_pipe.sink_failed = false;
    s_pipe.idle_since_ms = 0;
    ESP_LOGI(TAG, "Opened audio pipeline %d Hz (%d ch) -> 16000 Hz, speed=%.2fx",
             source_rate_hz, channels, (double)s_pipe.speed);
    return ESP_OK;
}

void zonhand_audio_close_ex(bool flush_pending) {
    if (!s_pipe.open) {
        zonhand_audio_flush_prefs();
        return;
    }
    if (flush_pending && !s_pipe.sink_failed) {
        zonhand_audio_flush();
    }
    if (s_pipe.sonic) {
        sonicDestroyStream(s_pipe.sonic);
        s_pipe.sonic = NULL;
    }
    zonhand_audio_sink_close();
    (void)bh1098g_set_pa(false);
    s_pipe.pa_active = false;
    s_pipe.open = false;
    s_pipe.paused = false;
    s_pipe.sink_failed = false;
    s_pipe.idle_since_ms = esp_timer_get_time() / 1000LL;
    zonhand_audio_flush_prefs();
}

void zonhand_audio_close(void) {
    zonhand_audio_close_ex(true);
}

esp_err_t zonhand_audio_play_test_chime(void) {
    esp_err_t err = zonhand_audio_open(ZONHAND_AUDIO_OUTPUT_RATE_HZ, 1);
    if (err != ESP_OK) return err;

    /* Two gentle harmonic chimes: C5 (523.25 Hz) + G5 (783.99 Hz), ~0.55 s total */
    const int rate = ZONHAND_AUDIO_OUTPUT_RATE_HZ;
    const int total = (rate * 55) / 100;
    int16_t buf[128];
    int pos = 0;
    while (pos < total && !s_pipe.sink_failed) {
        int n = total - pos;
        if (n > 128) n = 128;
        for (int i = 0; i < n; ++i) {
            int idx = pos + i;
            float t = (float)idx / (float)rate;
            bool second = (idx >= total / 2);
            float local_t = second ? (float)(idx - total / 2) / (float)(total / 2)
                                   : (float)idx / (float)(total / 2);
            float env = sinf((float)M_PI * local_t);
            float freq = second ? 783.99f : 523.25f;
            float val = sinf(2.0f * (float)M_PI * freq * t) * env * 0.42f;
            buf[i] = float_to_s16(val);
        }
        (void)zonhand_audio_write_pcm(buf, (size_t)n);
        pos += n;
    }
    if (!s_pipe.sink_failed) {
        zonhand_audio_flush();
    }
    if (s_pipe.sink_failed) {
        return ESP_ERR_TIMEOUT;
    }
    return ESP_OK;
}

int zonhand_audio_write_pcm(const int16_t *samples, size_t frame_count) {
    if (!s_pipe.open || !s_pipe.sonic || !samples || frame_count == 0) return 0;

    size_t offset = 0;
    while (offset < frame_count) {
        size_t chunk = frame_count - offset;
        if (chunk > AUDIO_CHUNK_FRAMES) chunk = AUDIO_CHUNK_FRAMES;
        for (size_t i = 0; i < chunk; ++i) {
            float x;
            if (s_pipe.channels == 2) {
                size_t idx = (offset + i) * 2;
                x = ((float)samples[idx] + (float)samples[idx + 1]) * (0.5f / 32768.0f);
            } else {
                x = (float)samples[offset + i] * (1.0f / 32768.0f);
            }
            if (s_pipe.lpf_active) {
                x = biquad_step(&s_pipe.lpf[0], x);
                x = biquad_step(&s_pipe.lpf[1], x);
            }
            s_pipe.mono_buf[i] = float_to_s16(x);
        }
        if (!sonicWriteShortToStream(s_pipe.sonic, s_pipe.mono_buf, (int)chunk)) {
            return (int)offset;
        }
        drain_sonic_to_sink();
        offset += chunk;
    }
    return (int)offset;
}

int zonhand_audio_write_float(const float *samples, size_t frame_count) {
    if (!s_pipe.open || !s_pipe.sonic || !samples || frame_count == 0) return 0;

    size_t offset = 0;
    while (offset < frame_count) {
        size_t chunk = frame_count - offset;
        if (chunk > AUDIO_CHUNK_FRAMES) chunk = AUDIO_CHUNK_FRAMES;
        for (size_t i = 0; i < chunk; ++i) {
            float x;
            if (s_pipe.channels == 2) {
                size_t idx = (offset + i) * 2;
                x = (samples[idx] + samples[idx + 1]) * 0.5f;
            } else {
                x = samples[offset + i];
            }
            if (s_pipe.lpf_active) {
                x = biquad_step(&s_pipe.lpf[0], x);
                x = biquad_step(&s_pipe.lpf[1], x);
            }
            s_pipe.mono_buf[i] = float_to_s16(x);
        }
        if (!sonicWriteShortToStream(s_pipe.sonic, s_pipe.mono_buf, (int)chunk)) {
            return (int)offset;
        }
        drain_sonic_to_sink();
        offset += chunk;
    }
    return (int)offset;
}

void zonhand_audio_flush(void) {
    if (!s_pipe.open || !s_pipe.sonic) return;
    (void)sonicFlushStream(s_pipe.sonic);
    drain_sonic_to_sink();
}

esp_err_t zonhand_audio_set_route(zonhand_audio_route_t route) {
    load_prefs_once();
    s_pipe.route = route;
    s_pipe.prefs_dirty_route = true;
    s_pipe.prefs_dirty_ms = esp_timer_get_time() / 1000LL;
    if (route == ZONHAND_AUDIO_ROUTE_BT_HEADSET || !s_pipe.open || s_pipe.paused) {
        (void)bh1098g_set_pa(false);
        s_pipe.pa_active = false;
    } else {
        s_pipe.pa_active = false;
    }
    return bh1098g_set_mode_async(route_to_bh_mode(route));
}

zonhand_audio_route_t zonhand_audio_get_route(void) {
    load_prefs_once();
    return s_pipe.route;
}

void zonhand_audio_set_volume(int volume_pct) {
    load_prefs_once();
    if (volume_pct < 0) volume_pct = 0;
    if (volume_pct > 100) volume_pct = 100;
    if (s_pipe.route == ZONHAND_AUDIO_ROUTE_BT_HEADSET) {
        s_pipe.vol_bt = volume_pct;
        s_pipe.prefs_dirty_vol_bt = true;
    } else {
        s_pipe.vol_speaker = volume_pct;
        s_pipe.prefs_dirty_vol_spk = true;
    }
    s_pipe.prefs_dirty_ms = esp_timer_get_time() / 1000LL;
}

int zonhand_audio_get_volume(void) {
    load_prefs_once();
    return (s_pipe.route == ZONHAND_AUDIO_ROUTE_BT_HEADSET) ? s_pipe.vol_bt : s_pipe.vol_speaker;
}

void zonhand_audio_set_speed(float speed) {
    load_prefs_once();
    speed = clamp_speed(speed);
    s_pipe.speed = speed;
    if (s_pipe.sonic) {
        sonicSetSpeed(s_pipe.sonic, s_pipe.speed_bypass ? 1.0f : speed);
    }
    s_pipe.prefs_dirty_spd = true;
    s_pipe.prefs_dirty_ms = esp_timer_get_time() / 1000LL;
}

void zonhand_audio_set_speed_bypass(bool bypass) {
    s_pipe.speed_bypass = bypass;
    if (s_pipe.sonic) {
        sonicSetSpeed(s_pipe.sonic, bypass ? 1.0f : s_pipe.speed);
    }
}

float zonhand_audio_get_speed(void) {
    load_prefs_once();
    return s_pipe.speed;
}

void zonhand_audio_set_paused(bool paused) {
    s_pipe.paused = paused;
    if (paused) {
        (void)bh1098g_set_pa(false);
        s_pipe.pa_active = false;
        s_pipe.idle_since_ms = esp_timer_get_time() / 1000LL;
    } else {
        s_pipe.idle_since_ms = 0;
        if (s_pipe.open) {
            bh1098g_status_t bt = {0};
            bh1098g_get_status(&bt);
            if (!bt.initialized) {
                (void)bh1098g_set_mode_async(route_to_bh_mode(s_pipe.route));
            }
            if (s_pipe.route == ZONHAND_AUDIO_ROUTE_SPEAKER) {
                (void)bh1098g_set_pa(true);
                s_pipe.pa_active = true;
            }
        }
    }
}

bool zonhand_audio_is_open(void) {
    return s_pipe.open;
}

void zonhand_audio_poll_idle(int64_t now_ms) {
    if ((s_pipe.prefs_dirty_vol_spk || s_pipe.prefs_dirty_vol_bt ||
         s_pipe.prefs_dirty_spd || s_pipe.prefs_dirty_route) &&
        s_pipe.prefs_dirty_ms > 0 && (now_ms - s_pipe.prefs_dirty_ms) >= 1200LL) {
        zonhand_audio_flush_prefs();
    }
    if (s_pipe.open && !s_pipe.paused) return;
    if (s_pipe.idle_since_ms <= 0) return;
    if (now_ms - s_pipe.idle_since_ms >= ZONHAND_AUDIO_IDLE_OFF_MS) {
        s_pipe.idle_since_ms = 0;
        bh1098g_deinit_async();
    }
}
