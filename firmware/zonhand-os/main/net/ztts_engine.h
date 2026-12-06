/* SPDX-License-Identifier: Apache-2.0 */
/*
 * 3-Tier + Plan C Studio TTS Engine for zOnhand OS
 * - Tier 1: Edge Neural MP3 via Z-Hub (POST /api/eink/tts -> minimp3 -> pcm_pipeline)
 * - Tier 2: BYOK Gemini TTS (HTTPS JSON -> base64 PCM/WAV -> pcm_pipeline)
 * - Tier 3: Offline vtts C99 neural synthesis (/sdcard/voices/<model>.vtts, Core 1 PSRAM task)
 * - Tier 4: Plan C Studio Audiobook (.mp3 + .sync.json synced captions)
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifdef ZONHAND_SIM
#define ZTTS_DEFAULT_HUB_URL "http://127.0.0.1:8787"
#else
#define ZTTS_DEFAULT_HUB_URL "https://hub.zit.io.vn"
#endif
#define ZTTS_DEFAULT_VOICE   "vi-VN-HoaiMyNeural"

typedef enum {
    ZTTS_MODE_AUTO = 0,
    ZTTS_MODE_EDGE_ONLINE = 1,
    ZTTS_MODE_GEMINI_TTS = 2,
    ZTTS_MODE_VTTS_OFFLINE = 3,
    ZTTS_MODE_STUDIO_SYNC = 4,
    ZTTS_MODE_COUNT
} ztts_mode_t;

typedef enum {
    ZTTS_STATE_IDLE = 0,
    ZTTS_STATE_LOADING,
    ZTTS_STATE_PLAYING,
    ZTTS_STATE_PAUSED,
    ZTTS_STATE_ERROR,
} ztts_state_t;

typedef void (*ztts_event_cb_t)(ztts_state_t state, int sentence_idx,
                                const char *caption, void *user);

/** Speak multi-sentence UTF-8 text using the active TTS tier (or Auto fallback). */
esp_err_t ztts_speak_text(const char *title, const char *text, ztts_event_cb_t callback);

/** Same as ztts_speak_text with an optional user context pointer for the callback. */
esp_err_t ztts_speak_text_ex(const char *title, const char *text,
                             ztts_event_cb_t callback, void *user);

/** Play a Plan C Studio audiobook chapter (.mp3 + optional .sync.json). */
esp_err_t ztts_play_studio(const char *mp3_path, const char *sync_json_path,
                           ztts_event_cb_t callback);

/** Play an offline 2-tone audio hardware test chime (Speaker / BT headset). */
esp_err_t ztts_play_test_chime(ztts_event_cb_t callback);

/** Stop playback and wait cleanly for any synthesis/streaming task to wind down. */
void ztts_stop(void);

/** Toggle pause / resume on active playback. */
void ztts_pause_resume(void);

/** Step to next or previous sentence / sync segment. */
void ztts_next_sentence(void);
void ztts_prev_sentence(void);

bool ztts_is_playing(void);
bool ztts_is_paused(void);
bool ztts_is_active(void);
ztts_state_t ztts_get_state(void);

/**
 * Retrieve current live caption state for Lock-Screen Live TTS Caption & Reader underline.
 * Returns true if there is an active or paused session with valid caption metadata.
 */
bool ztts_get_current_caption(char *book_out, size_t cap_b,
                              char *line_out, size_t cap_l,
                              int *progress_pct);

void ztts_get_status_text(char *out, size_t cap);
int ztts_get_sentence_index(void);
int ztts_get_sentence_count(void);

/* Configuration (persisted in NVS "zonhand_tts") */
void ztts_set_mode(ztts_mode_t mode);
ztts_mode_t ztts_get_mode(void);
const char *ztts_mode_name(ztts_mode_t mode);

void ztts_set_hub_url(const char *url);
const char *ztts_get_hub_url(void);

void ztts_set_voice(const char *voice);
const char *ztts_get_voice(void);

void ztts_set_gemini_key(const char *api_key);
bool ztts_has_gemini_key(void);

void ztts_set_offline_voice_path(const char *vtts_path);
const char *ztts_get_offline_voice_path(void);

typedef struct {
    bool active;
    bool done;
    bool ok;
    int pct;
    int installed_count;
    char active_model[64];
    char status[128];
} ztts_voice_pack_status_t;

esp_err_t ztts_vieneu_download_start(void);
void ztts_vieneu_get_status(ztts_voice_pack_status_t *out);
void ztts_invalidate_offline_cache(void);
int ztts_list_offline_voices(char out_names[][64], int max_items);
bool ztts_cycle_offline_voice(void);

#ifdef __cplusplus
}
#endif
