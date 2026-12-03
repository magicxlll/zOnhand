/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include "app.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const app_desc_t app_tts_player;

/** Request opening the TTS player with an optional book title and text payload. */
void app_tts_player_set_source(const char *title, const char *text, bool auto_start);

#ifdef __cplusplus
}
#endif
