/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 *
 * Hybrid Daily + Book-Aware AI Reading Epigraph Module:
 * - Instant non-blocking access for Home screen (<1ms)
 * - 48 curated Vietnamese & world literary reading quotes (offline fallback)
 * - Optional background BYOK Gemini/Groq generation cached to SD (/sdcard/.metalio_s31/daily_quote.txt)
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/// Initialize quote module state and restore any cached daily quote from SD.
void zquote_daily_init(void);

/// Read the active quote & attribution without blocking or touching SD/network.
void zquote_daily_get(char *quote_out, size_t q_cap,
                      char *author_out, size_t a_cap,
                      bool *is_ai, bool *is_loading);

/// Check SD cache for today's date & active book; trigger background AI generation if online & configured.
void zquote_daily_maybe_auto_refresh(const char *book_title, const char *book_author);

/// User tapped epigraph / refresh stamp: trigger fresh async AI quote if available, else cycle offline quote.
/// Returns true if state changed immediately or background fetch started.
bool zquote_daily_trigger_refresh(const char *book_title, const char *book_author);

/// Consume dirty flag raised when background AI quote completes (safe to poll from on_tick).
bool zquote_daily_take_dirty(void);

#ifdef __cplusplus
}
#endif
