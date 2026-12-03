/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 *
 * 16-Gray Comic / CBZ Reader (684x1216) for zOnhand OS:
 * - Local .cbz archive streaming via zip_reader (natural-sorted JPG/PNG/BMP)
 * - Online comic strip chapters via zhub_client
 * - BT.601 luminance + Floyd-Steinberg 4bpp dither, Fit-Page / Fit-Width toggle,
 *   PSRAM next-page lookahead (>2 MB free), and periodic GC16 cleanup every 8 pages.
 */

#pragma once

#include <stdbool.h>
#include "app.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const app_desc_t app_comic;

/// Request opening a local .cbz comic archive on next enter into `app_comic`.
bool app_comic_open_cbz(const char *path);

/// Request opening an online comic chapter via Z-Hub / LAN Z-Truyen on next enter into `app_comic`.
bool app_comic_open_online(const char *title, const char *source, const char *chapter_url);

#ifdef __cplusplus
}
#endif
