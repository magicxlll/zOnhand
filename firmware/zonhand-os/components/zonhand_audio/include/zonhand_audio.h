/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Unified Audio Facade for zOnhand OS
 * - Fixed 16 kHz output (I2S0 Slave on ESP32-S31, SDL2 + optional WAV capture on ZONHAND_SIM)
 * - Software DSP pipeline: 4th-order Butterworth 6.5 kHz LPF + Sonic speed/resample + volume
 * - Output routing: Built-in NS4150B speaker vs BH1098G Bluetooth A2DP headset
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ZONHAND_AUDIO_OUTPUT_RATE_HZ 16000
#define ZONHAND_AUDIO_SPEED_MIN      0.70f
#define ZONHAND_AUDIO_SPEED_MAX      2.00f
#define ZONHAND_AUDIO_IDLE_OFF_MS    30000LL

typedef enum {
    ZONHAND_AUDIO_ROUTE_SPEAKER = 0,
    ZONHAND_AUDIO_ROUTE_BT_HEADSET = 1,
} zonhand_audio_route_t;

/** Preload audio preferences from NVS on a safe internal-RAM task before spawning PSRAM workers. */
void zonhand_audio_preload_prefs(void);

/** Open audio pipeline & hardware output lazily at source_rate_hz / channels (1 or 2). */
esp_err_t zonhand_audio_open(int source_rate_hz, int channels);

/** Play a short synthesized 2-tone speaker/BT test chime (100% offline, works without Wi-Fi). */
esp_err_t zonhand_audio_play_test_chime(void);

/** Flush pending resampler/sonic samples and release I2S/SDL audio stream. */
void zonhand_audio_close(void);
void zonhand_audio_close_ex(bool flush_pending);

/** Flush any deferred NVS audio preference writes immediately (e.g. on page exit). */
void zonhand_audio_flush_prefs(void);

/** Last human-readable hardware/pipeline error message (empty if none). */
const char *zonhand_audio_last_error(void);

/** Write PCM16 frames (frame_count samples per channel) through LPF + Sonic + volume to sink. */
int zonhand_audio_write_pcm(const int16_t *samples, size_t frame_count);

/** Write float [-1.0, 1.0] frames (frame_count samples per channel) through pipeline to sink. */
int zonhand_audio_write_float(const float *samples, size_t frame_count);

/** Flush remaining buffered audio in Sonic without closing the hardware sink. */
void zonhand_audio_flush(void);

/** Switch output route (Speaker vs BT Headset) with separate persisted volume per route. */
esp_err_t zonhand_audio_set_route(zonhand_audio_route_t route);
zonhand_audio_route_t zonhand_audio_get_route(void);

/** Set/get volume 0..100 for the active route (persisted in NVS). */
void zonhand_audio_set_volume(int volume_pct);
int zonhand_audio_get_volume(void);

/** Set/get pitch-preserving playback speed 0.70..2.00 (persisted in NVS). */
void zonhand_audio_set_speed(float speed);
float zonhand_audio_get_speed(void);
void zonhand_audio_set_speed_bypass(bool bypass);

/** Pause/resume output (mutes speaker PA immediately when paused; tracks 30s idle auto-off). */
void zonhand_audio_set_paused(bool paused);
bool zonhand_audio_is_open(void);

/** Poll idle timer; powers off BH1098G rail after 30s of paused/idle state. */
void zonhand_audio_poll_idle(int64_t now_ms);

#ifdef ZONHAND_SIM
typedef struct {
    uint64_t total_frames;
    uint64_t non_silent_frames;
    int16_t peak_abs;
    bool sdl_active;
    bool wav_active;
} zonhand_sim_audio_stats_t;

void zonhand_sim_audio_set_capture_path(const char *wav_path);
void zonhand_sim_audio_get_stats(zonhand_sim_audio_stats_t *out);
void zonhand_sim_audio_reset_stats(void);

typedef void (*zonhand_sim_audio_stream_cb_t)(const int16_t *mono_samples,
                                              size_t frame_count,
                                              int sample_rate_hz,
                                              void *ctx);
void zonhand_sim_audio_set_stream_cb(zonhand_sim_audio_stream_cb_t cb, void *ctx);
#endif

#ifdef __cplusplus
}
#endif
