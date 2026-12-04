/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 *
 * Chapter-So-Far AI Recap Engine:
 * Reads chapter content from byte 0 up to the reader's current offset (`byte_off`),
 * produces an immediate spoiler-free offline summary, and asynchronously refines
 * via BYOK Gemini / Groq (`zai_ask`) when WiFi + API key are available.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ZRECAP_BODY_MAX 4096

typedef struct {
    char book_title[128];
    char chapter_title[128];
    char body[ZRECAP_BODY_MAX];
    char status[96];
    uint16_t chapter_no;
    uint8_t pct;
    bool is_ai;
    bool is_loading;
} zrecap_view_t;

void zrecap_chapter_start(const char *book_path, const char *book_title,
                          uint16_t chapter_idx, uint32_t byte_off,
                          uint8_t pct, bool force_refresh);

bool zrecap_chapter_take_dirty(void);
void zrecap_chapter_get(zrecap_view_t *out);

#ifdef __cplusplus
}
#endif
