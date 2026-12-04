/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "z_content_pack.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool ok;
    uint16_t item_index;
    z_rarity_t rarity;
    bool is_duplicate;
    int32_t fragments_gained;
    bool choice_pack_triggered;
    uint16_t choice_candidates[3];
    bool unique_unlocked;
    uint16_t unique_item_index;
} z_luck_roll_result_t;

/* Deterministic fragment refund on duplicate by rarity */
int32_t z_luck_duplicate_fragments(z_rarity_t rarity);
int32_t z_luck_craft_cost(z_rarity_t rarity);

/* Count owned non-unique items in theme (0..19) & check deterministic Unique unlock (19/20) */
uint8_t z_luck_theme_non_unique_owned(uint8_t theme_index);
bool z_luck_check_unique_unlock(uint8_t theme_index, uint16_t *out_unique_idx);

/* Open 1 Phiếu niêm phong (spec §7.6: 58/27/11/4, pity 5 Rare+, pity 12 -> 1-of-3 Choice Pack) */
z_luck_roll_result_t z_luck_open_sealed_ticket(const char *idempotency_key,
                                               uint64_t wall_ms, uint64_t mono_ms);

/* Pick 1 of the 3 pending Choice Pack candidates (slot 0..2) */
bool z_luck_pick_choice_candidate(uint8_t choice_slot, const char *idempotency_key,
                                  uint64_t wall_ms, uint64_t mono_ms);

/* Craft a specific unowned non-unique item using fragments */
bool z_luck_craft_item(uint16_t item_index, const char *idempotency_key,
                       uint64_t wall_ms, uint64_t mono_ms);

#ifdef __cplusplus
}
#endif
