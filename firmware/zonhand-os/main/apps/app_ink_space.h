/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include "app/app.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const app_desc_t app_ink_space;

/* Pre-select a local book when navigating from Home/Reader-exit to Compose */
void app_ink_space_open_compose_for(const char *title, const char *author);

#ifdef __cplusplus
}
#endif
