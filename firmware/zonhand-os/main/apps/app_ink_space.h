/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdint.h>
#include "app.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const app_desc_t app_ink_space;

/* Open Ink Space directly in Composer pre-filled with a book from Reader */
void app_ink_space_open_compose_book(const char *title, const char *author, uint8_t reading_pct);

/* Open Ink Space directly in Composer pre-filled with a highlighted/page quote from Reader */
void app_ink_space_open_compose_quote(const char *title, const char *author,
                                      const char *quote_utf8, uint8_t reading_pct);

#ifdef __cplusplus
}
#endif
