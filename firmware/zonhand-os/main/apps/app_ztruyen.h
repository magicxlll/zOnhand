/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 *
 * Z-Truyen Online / Google Drive Client for zOnhand OS:
 * - 3 top filter pills: Truyện Chữ | Truyện Tranh | Google Drive
 * - Mode badge: Z-Hub (Độc lập) <-> LAN Z-Truyen (C)
 * - Source switcher, keyboard search, book grid, detail & chapter list,
 *   in-app novel reader (VOL+/VOL-, TTS, AI assistant), SD download,
 *   and direct launch into 16-gray `app_comic`.
 */

#pragma once

#include "app.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const app_desc_t app_ztruyen;

/// Optional callback hook wired by Wave 3 audio/TTS integration so pressing
/// [TTS] inside Z-Truyen's chapter reader speaks the current chapter/page.
typedef void (*app_ztruyen_tts_fn_t)(const char *title, const char *text);
void app_ztruyen_set_tts_handler(app_ztruyen_tts_fn_t fn);

/// Request opening Z-Truyen directly on a specific tab (0=Novel, 1=Comic, 2=GDrive).
void app_ztruyen_open_tab(int tab);

#ifdef __cplusplus
}
#endif
