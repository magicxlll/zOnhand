/* SPDX-License-Identifier: Apache-2.0 */
#include "z_content_pack.h"
#include "z_content_pack_data.h"

#include <stdio.h>
#include <string.h>

static uint32_t crc32_buf(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

const z_theme_def_t *z_content_theme(uint8_t theme_index) {
    if (theme_index >= Z_THEME_COUNT) return NULL;
    return &Z_PACK_THEMES[theme_index];
}

const z_item_def_t *z_content_item(uint16_t index) {
    if (index >= Z_PACK_ITEM_COUNT) return NULL;
    return &Z_PACK_ITEMS[index];
}

const z_item_def_t *z_content_find_by_id(const char *id) {
    if (!id || !id[0]) return NULL;
    for (uint16_t i = 0; i < Z_PACK_ITEM_COUNT; ++i) {
        if (strcmp(Z_PACK_ITEMS[i].id, id) == 0) return &Z_PACK_ITEMS[i];
    }
    return NULL;
}

const char *z_content_rarity_name(z_rarity_t r) {
    switch (r) {
        case Z_RARITY_COMMON:   return "Thường";
        case Z_RARITY_FINE:     return "Tinh";
        case Z_RARITY_RARE:     return "Hiếm";
        case Z_RARITY_HEIRLOOM: return "Di sản";
        case Z_RARITY_UNIQUE:   return "Độc bản";
        default:                return "Không rõ";
    }
}

const char *z_content_slot_name(uint8_t slot) {
    static const char *const k_slots[Z_SLOT_COUNT] = {
        "desk_surface", "desk_small", "desk_surface_large",
        "book_stack", "book_stack_large", "wall_small", "wall_large",
        "room_furniture", "room_furniture_large", "entry_corner",
        "floor_small", "floor_large", "window_overlay", "window_sill",
        "shelf_small", "background_overlay", "ceiling_overlay"
    };
    if (slot >= Z_SLOT_COUNT) return "unknown";
    return k_slots[slot];
}

bool z_content_validate_item(const z_item_def_t *item) {
    if (!item || !item->id || !item->name_vi || !item->lore_vi) return false;
    if (!item->id[0] || !item->name_vi[0] || !item->lore_vi[0]) return false;
    if (item->index >= Z_PACK_ITEM_COUNT || item->theme_index >= Z_THEME_COUNT) return false;
    if (item->slot >= Z_SLOT_COUNT) return false;
    if (item->canvas_w == 0 || item->canvas_h == 0 || item->canvas_w > 180 || item->canvas_h > 140) return false;
    if (item->reveal_frames < 2 || item->reveal_frames > 5) return false;

    static const char *const k_rnames[] = {"common", "fine", "rare", "heirloom", "unique"};
    static const char *const k_rprofs[] = {"R0", "R1", "R2", "R3", "R4"};
    if (item->rarity > Z_RARITY_UNIQUE) return false;

    char sig[160];
    int n = snprintf(sig, sizeof(sig), "%u:%u:%s:%s:%s:%ux%u:%s",
                     (unsigned)item->index, (unsigned)item->theme_index,
                     item->id, k_rnames[item->rarity], z_content_slot_name(item->slot),
                     (unsigned)item->canvas_w, (unsigned)item->canvas_h,
                     k_rprofs[item->rarity]);
    if (n <= 0 || (size_t)n >= sizeof(sig)) return false;
    return crc32_buf((const uint8_t *)sig, (size_t)n) == item->checksum;
}

bool z_content_validate_all(void) {
    uint8_t per_theme_rarity[Z_THEME_COUNT][5];
    memset(per_theme_rarity, 0, sizeof(per_theme_rarity));
    for (uint16_t i = 0; i < Z_PACK_ITEM_COUNT; ++i) {
        if (!z_content_validate_item(&Z_PACK_ITEMS[i])) return false;
        per_theme_rarity[Z_PACK_ITEMS[i].theme_index][Z_PACK_ITEMS[i].rarity]++;
    }
    for (uint8_t t = 0; t < Z_THEME_COUNT; ++t) {
        if (per_theme_rarity[t][Z_RARITY_COMMON] != 10) return false;
        if (per_theme_rarity[t][Z_RARITY_FINE] != 5) return false;
        if (per_theme_rarity[t][Z_RARITY_RARE] != 3) return false;
        if (per_theme_rarity[t][Z_RARITY_HEIRLOOM] != 1) return false;
        if (per_theme_rarity[t][Z_RARITY_UNIQUE] != 1) return false;
    }
    return true;
}
