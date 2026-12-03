/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 *
 * BYOK AI Reading Assistant (Gemini 2.5 Flash / Groq Llama-3.3-70B).
 * Allows 1-tap Translate, Explain, Summarize, or Free-form Q&A on an excerpt.
 */

#pragma once

#include <stdbool.h>
#include "app.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const app_desc_t app_ai_assistant;

/// Preload a page/paragraph excerpt before switching to `app_ai_assistant`.
bool app_ai_open_with_context(const char *excerpt);

#ifdef __cplusplus
}
#endif
