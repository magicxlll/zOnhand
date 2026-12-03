/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 *
 * BYOK AI Text Assistant Client (Google Gemini 2.5 Flash & Groq Llama-3.3-70B).
 * Dual-transport HTTPS POST (esp_http_client + mbedTLS on S31, libcurl on Sim).
 * API keys are persisted in NVS ("zai" namespace) and never logged.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ZAI_API_KEY_MAX 160

typedef enum {
    ZAI_PROVIDER_GEMINI = 0,
    ZAI_PROVIDER_GROQ   = 1,
} zai_provider_t;

zai_provider_t zai_get_provider(void);
esp_err_t zai_set_provider(zai_provider_t provider);
const char *zai_provider_name(zai_provider_t provider);

esp_err_t zai_set_api_key(zai_provider_t provider, const char *api_key);
bool zai_has_api_key(zai_provider_t provider);
void zai_get_api_key_masked(zai_provider_t provider, char *out, size_t out_cap);

/// Send a bounded text prompt to the selected provider (`gemini-2.5-flash` or `llama-3.3-70b-versatile`).
/// `system_prompt` may be NULL. Returns ESP_OK on success with NUL-terminated UTF-8 in `out_reply`.
esp_err_t zai_ask(zai_provider_t provider, const char *system_prompt, const char *user_prompt,
                  char *out_reply, size_t out_cap, char *err_msg, size_t err_cap);

#ifdef __cplusplus
}
#endif
