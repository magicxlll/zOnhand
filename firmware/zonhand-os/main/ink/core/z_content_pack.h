/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define Z_THEME_COUNT      5u
#define Z_ITEMS_PER_THEME 20u
#define Z_PACK_ITEM_COUNT 100u

typedef enum {
    Z_RARITY_COMMON   = 0, /* Thường (R0, 2 frames) */
    Z_RARITY_FINE     = 1, /* Tinh (R1, 3 frames) */
    Z_RARITY_RARE     = 2, /* Hiếm (R2, 4 frames) */
    Z_RARITY_HEIRLOOM = 3, /* Di sản (R3, 5 frames) */
    Z_RARITY_UNIQUE   = 4, /* Độc bản (R4, 5 frames, never in direct roll) */
} z_rarity_t;

typedef enum {
    Z_SLOT_DESK_SURFACE = 0,
    Z_SLOT_DESK_SMALL,
    Z_SLOT_DESK_SURFACE_LARGE,
    Z_SLOT_BOOK_STACK,
    Z_SLOT_BOOK_STACK_LARGE,
    Z_SLOT_WALL_SMALL,
    Z_SLOT_WALL_LARGE,
    Z_SLOT_ROOM_FURNITURE,
    Z_SLOT_ROOM_FURNITURE_LARGE,
    Z_SLOT_ENTRY_CORNER,
    Z_SLOT_FLOOR_SMALL,
    Z_SLOT_FLOOR_LARGE,
    Z_SLOT_WINDOW_OVERLAY,
    Z_SLOT_WINDOW_SILL,
    Z_SLOT_SHELF_SMALL,
    Z_SLOT_BACKGROUND_OVERLAY,
    Z_SLOT_CEILING_OVERLAY,
    Z_SLOT_COUNT
} z_slot_type_t;

typedef struct {
    uint8_t index;
    const char *id;
    const char *name_vi;
    const char *desc_vi;
} z_theme_def_t;

typedef struct {
    uint16_t index;
    uint8_t theme_index;
    z_rarity_t rarity;
    uint8_t slot;
    uint16_t canvas_w;
    uint16_t canvas_h;
    uint8_t reveal_frames;
    uint16_t recipe_id;
    uint32_t checksum;
    const char *id;
    const char *name_vi;
    const char *lore_vi;
} z_item_def_t;

const z_theme_def_t *z_content_theme(uint8_t theme_index);
const z_item_def_t *z_content_item(uint16_t index);
const z_item_def_t *z_content_find_by_id(const char *id);
const char *z_content_rarity_name(z_rarity_t r);
const char *z_content_slot_name(uint8_t slot);

/* Validate asset budget, checksum, reveal profile & localization (spec §2.4 / §7.5) */
bool z_content_validate_item(const z_item_def_t *item);
bool z_content_validate_all(void);

#ifdef __cplusplus
}
#endif
