/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t zonhand_audio_sink_open(int sample_rate_hz);
esp_err_t zonhand_audio_sink_probe_clock(void);
void zonhand_audio_sink_close(void);
int zonhand_audio_sink_write(const int16_t *mono_samples, size_t frame_count);
const char *zonhand_audio_sink_last_error(void);

#ifdef __cplusplus
}
#endif
