/* SPDX-License-Identifier: Apache-2.0 */
#ifdef ZONHAND_SIM

#include "audio_internal.h"
#include "zonhand_audio.h"

#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct {
    SDL_AudioDeviceID dev;
    int rate_hz;
    bool open;
    FILE *wav_fp;
    uint32_t wav_data_bytes;
    char wav_path[256];
    zonhand_sim_audio_stats_t stats;
    zonhand_sim_audio_stream_cb_t stream_cb;
    void *stream_ctx;
} s_sim = {0};

static void write_le16(uint8_t *dst, uint16_t v) {
    dst[0] = (uint8_t)(v & 0xFF);
    dst[1] = (uint8_t)((v >> 8) & 0xFF);
}

static void write_le32(uint8_t *dst, uint32_t v) {
    dst[0] = (uint8_t)(v & 0xFF);
    dst[1] = (uint8_t)((v >> 8) & 0xFF);
    dst[2] = (uint8_t)((v >> 16) & 0xFF);
    dst[3] = (uint8_t)((v >> 24) & 0xFF);
}

static void wav_open_if_requested(int sample_rate_hz) {
    if (s_sim.wav_fp) return;
    const char *path = s_sim.wav_path[0] ? s_sim.wav_path : getenv("ZONHAND_SIM_AUDIO_OUT");
    if (!path || !path[0]) return;
    FILE *fp = fopen(path, "wb");
    if (!fp) return;
    uint8_t hdr[44];
    memcpy(hdr + 0, "RIFF", 4);
    write_le32(hdr + 4, 36);
    memcpy(hdr + 8, "WAVE", 4);
    memcpy(hdr + 12, "fmt ", 4);
    write_le32(hdr + 16, 16);
    write_le16(hdr + 20, 1); /* PCM */
    write_le16(hdr + 22, 1); /* Mono */
    write_le32(hdr + 24, (uint32_t)sample_rate_hz);
    write_le32(hdr + 28, (uint32_t)sample_rate_hz * 2U);
    write_le16(hdr + 32, 2);
    write_le16(hdr + 34, 16);
    memcpy(hdr + 36, "data", 4);
    write_le32(hdr + 40, 0);
    if (fwrite(hdr, 1, sizeof(hdr), fp) != sizeof(hdr)) {
        fclose(fp);
        return;
    }
    s_sim.wav_fp = fp;
    s_sim.wav_data_bytes = 0;
    s_sim.stats.wav_active = true;
}

static void wav_close(void) {
    if (!s_sim.wav_fp) return;
    uint8_t sz[4];
    if (fseek(s_sim.wav_fp, 4, SEEK_SET) == 0) {
        write_le32(sz, 36U + s_sim.wav_data_bytes);
        fwrite(sz, 1, 4, s_sim.wav_fp);
    }
    if (fseek(s_sim.wav_fp, 40, SEEK_SET) == 0) {
        write_le32(sz, s_sim.wav_data_bytes);
        fwrite(sz, 1, 4, s_sim.wav_fp);
    }
    fclose(s_sim.wav_fp);
    s_sim.wav_fp = NULL;
    s_sim.stats.wav_active = false;
}

void zonhand_sim_audio_set_capture_path(const char *wav_path) {
    if (wav_path && wav_path[0]) {
        snprintf(s_sim.wav_path, sizeof(s_sim.wav_path), "%s", wav_path);
    } else {
        s_sim.wav_path[0] = '\0';
    }
}

void zonhand_sim_audio_get_stats(zonhand_sim_audio_stats_t *out) {
    if (out) *out = s_sim.stats;
}

void zonhand_sim_audio_reset_stats(void) {
    bool sdl = s_sim.stats.sdl_active;
    bool wav = s_sim.stats.wav_active;
    memset(&s_sim.stats, 0, sizeof(s_sim.stats));
    s_sim.stats.sdl_active = sdl;
    s_sim.stats.wav_active = wav;
}

void zonhand_sim_audio_set_stream_cb(zonhand_sim_audio_stream_cb_t cb, void *ctx) {
    s_sim.stream_cb = cb;
    s_sim.stream_ctx = ctx;
}

esp_err_t zonhand_audio_sink_open(int sample_rate_hz) {
    if (s_sim.open) return ESP_OK;
    s_sim.rate_hz = sample_rate_hz > 0 ? sample_rate_hz : ZONHAND_AUDIO_OUTPUT_RATE_HZ;
    wav_open_if_requested(s_sim.rate_hz);

    const char *no_sdl = getenv("ZONHAND_SIM_NO_SDL_AUDIO");
    if (!no_sdl || atoi(no_sdl) == 0) {
        if ((SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) == 0) {
            (void)SDL_InitSubSystem(SDL_INIT_AUDIO);
        }
        SDL_AudioSpec want = {0};
        want.freq = s_sim.rate_hz;
        want.format = AUDIO_S16SYS;
        want.channels = 1;
        want.samples = 1024;
        s_sim.dev = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
        if (s_sim.dev > 0) {
            SDL_PauseAudioDevice(s_sim.dev, 0);
            s_sim.stats.sdl_active = true;
        }
    }
    s_sim.open = true;
    return ESP_OK;
}

esp_err_t zonhand_audio_sink_probe_clock(void) {
    return ESP_OK;
}

const char *zonhand_audio_sink_last_error(void) {
    return "";
}

void zonhand_audio_sink_close(void) {
    if (!s_sim.open) return;
    if (s_sim.dev > 0) {
        SDL_ClearQueuedAudio(s_sim.dev);
        SDL_CloseAudioDevice(s_sim.dev);
        s_sim.dev = 0;
        s_sim.stats.sdl_active = false;
    }
    wav_close();
    s_sim.open = false;
}

int zonhand_audio_sink_write(const int16_t *mono_samples, size_t frame_count) {
    if (!s_sim.open || !mono_samples || frame_count == 0) return 0;

    for (size_t i = 0; i < frame_count; ++i) {
        int32_t v = mono_samples[i];
        int16_t a = (int16_t)(v < 0 ? -v : v);
        if (a > 16) s_sim.stats.non_silent_frames++;
        if (a > s_sim.stats.peak_abs) s_sim.stats.peak_abs = a;
    }
    s_sim.stats.total_frames += frame_count;

    if (s_sim.wav_fp) {
        size_t bytes = frame_count * sizeof(int16_t);
        if (fwrite(mono_samples, 1, bytes, s_sim.wav_fp) == bytes) {
            s_sim.wav_data_bytes += (uint32_t)bytes;
        }
    }

    if (s_sim.stream_cb) {
        s_sim.stream_cb(mono_samples, frame_count, s_sim.rate_hz, s_sim.stream_ctx);
    }

    if (s_sim.dev > 0) {
        const uint32_t max_queue_bytes = (uint32_t)s_sim.rate_hz * sizeof(int16_t) * 2U;
        while (SDL_GetQueuedAudioSize(s_sim.dev) > max_queue_bytes) {
            SDL_Delay(10);
        }
        (void)SDL_QueueAudio(s_sim.dev, mono_samples, (Uint32)(frame_count * sizeof(int16_t)));
    }
    return (int)frame_count;
}

#endif /* ZONHAND_SIM */
