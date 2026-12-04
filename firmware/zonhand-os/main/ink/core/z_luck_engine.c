/* SPDX-License-Identifier: Apache-2.0 */
#include "z_luck_engine.h"
#include "z_reward_engine.h"
#include "z_store.h"

#include <stdio.h>

static uint32_t xorshift32(uint32_t *state) {
    uint32_t x = *state ? *state : 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

int32_t z_luck_duplicate_fragments(z_rarity_t rarity) {
    switch (rarity) {
        case Z_RARITY_COMMON:   return 5;
        case Z_RARITY_FINE:     return 12;
        case Z_RARITY_RARE:     return 30;
        case Z_RARITY_HEIRLOOM: return 75;
        default:                return 0;
    }
}

int32_t z_luck_craft_cost(z_rarity_t rarity) {
    switch (rarity) {
        case Z_RARITY_COMMON:   return 20;
        case Z_RARITY_FINE:     return 45;
        case Z_RARITY_RARE:     return 100;
        case Z_RARITY_HEIRLOOM: return 220;
        default:                return 9999;
    }
}

uint8_t z_luck_theme_non_unique_owned(uint8_t theme_index) {
    if (theme_index >= Z_THEME_COUNT) return 0u;
    const z_store_state_t *st = z_store_state();
    uint8_t count = 0;
    for (uint16_t i = 0; i < Z_PACK_ITEM_COUNT; ++i) {
        const z_item_def_t *def = z_content_item(i);
        if (def && def->theme_index == theme_index &&
            def->rarity != Z_RARITY_UNIQUE && st->item_qty[i] > 0) {
            count++;
        }
    }
    return count;
}

bool z_luck_check_unique_unlock(uint8_t theme_index, uint16_t *out_unique_idx) {
    if (theme_index >= Z_THEME_COUNT) return false;
    if (z_luck_theme_non_unique_owned(theme_index) < 19u) return false;
    for (uint16_t i = 0; i < Z_PACK_ITEM_COUNT; ++i) {
        const z_item_def_t *def = z_content_item(i);
        if (def && def->theme_index == theme_index && def->rarity == Z_RARITY_UNIQUE) {
            if (out_unique_idx) *out_unique_idx = i;
            return true;
        }
    }
    return false;
}

static uint16_t pick_item_of_rarity(z_rarity_t rarity, uint32_t *rng) {
    uint16_t pool[Z_PACK_ITEM_COUNT];
    uint16_t n = 0;
    for (uint16_t i = 0; i < Z_PACK_ITEM_COUNT; ++i) {
        const z_item_def_t *def = z_content_item(i);
        if (def && def->rarity == rarity && def->rarity != Z_RARITY_UNIQUE) {
            pool[n++] = i;
        }
    }
    if (n == 0) return 0u;
    return pool[xorshift32(rng) % n];
}

static void populate_choice_candidates(z_store_state_t *st) {
    uint16_t missing[Z_PACK_ITEM_COUNT];
    uint16_t mn = 0;
    for (uint16_t i = 0; i < Z_PACK_ITEM_COUNT; ++i) {
        const z_item_def_t *def = z_content_item(i);
        if (def && def->rarity != Z_RARITY_UNIQUE && st->item_qty[i] == 0) {
            missing[mn++] = i;
        }
    }
    if (mn == 0) {
        st->choice_pending = false;
        return;
    }
    st->choice_pending = true;
    for (int k = 0; k < 3; ++k) {
        if (mn > 0) {
            uint16_t pick_pos = (uint16_t)(xorshift32(&st->rng_state) % mn);
            st->choice_candidates[k] = missing[pick_pos];
            missing[pick_pos] = missing[mn - 1];
            mn--;
        } else {
            st->choice_candidates[k] = st->choice_candidates[0];
        }
    }
}

static void settle_unique_and_collection(z_luck_roll_result_t *res, uint8_t theme_index,
                                         uint64_t wall_ms, uint64_t mono_ms) {
    uint16_t uniq_idx = 0;
    const z_store_state_t *st = z_store_state();
    if (z_luck_check_unique_unlock(theme_index, &uniq_idx) && st->item_qty[uniq_idx] == 0) {
        z_store_state_t *mst = z_store_mutable_state_for_commit();
        mst->item_qty[uniq_idx] = 1;
        (void)z_store_save_snapshot();
        (void)z_reward_award_collection(theme_index, wall_ms, mono_ms);
        if (res) {
            res->unique_unlocked = true;
            res->unique_item_index = uniq_idx;
        }
    }
}

z_luck_roll_result_t z_luck_open_sealed_ticket(const char *idempotency_key,
                                               uint64_t wall_ms, uint64_t mono_ms) {
    z_luck_roll_result_t res = {0};
    const z_store_state_t *st_ro = z_store_state();
    if (st_ro->sealed_tickets <= 0 || st_ro->choice_pending) return res;
    if (idempotency_key && idempotency_key[0] && z_store_has_idempotency(idempotency_key)) return res;

    uint32_t rng = st_ro->rng_state ^ (uint32_t)(mono_ms ^ (st_ro->total_pulls * 2654435761u));
    z_rarity_t rarity = Z_RARITY_COMMON;

    if (st_ro->pity_rare >= 5u) {
        /* 6th roll guaranteed Rare or Heirloom (no Unique ever in direct roll) */
        uint32_t p = xorshift32(&rng) % 100u;
        rarity = (p < 25u) ? Z_RARITY_HEIRLOOM : Z_RARITY_RARE;
    } else {
        uint32_t r = xorshift32(&rng) % 100u;
        if (r < 58u) rarity = Z_RARITY_COMMON;
        else if (r < 85u) rarity = Z_RARITY_FINE;
        else if (r < 96u) rarity = Z_RARITY_RARE;
        else rarity = Z_RARITY_HEIRLOOM;
    }

    uint16_t picked = pick_item_of_rarity(rarity, &rng);
    const z_item_def_t *def = z_content_item(picked);
    if (!def) return res;

    bool is_dup = (st_ro->item_qty[picked] > 0);
    int32_t frags = is_dup ? z_luck_duplicate_fragments(rarity) : 0;
    bool is_rare_plus = (rarity >= Z_RARITY_RARE);
    bool is_new = !is_dup;

    char idem[Z_STORE_MAX_IDEM_KEY];
    if (idempotency_key && idempotency_key[0]) {
        snprintf(idem, sizeof(idem), "%s", idempotency_key);
    } else {
        snprintf(idem, sizeof(idem), "pull:%u:%u", (unsigned)st_ro->total_pulls, (unsigned)st_ro->event_seq);
    }

    z_store_event_t evt;
    z_store_begin_event(&evt, Z_EVT_OPEN_PACK, "luck", idem, wall_ms, mono_ms);
    evt.arg_a = (int32_t)picked;
    evt.arg_b = frags;
    evt.arg_c = (is_rare_plus ? 1 : 0) | (is_new ? 2 : 0);
    if (!z_store_commit_event(&evt)) return res;

    z_store_state_t *mst = z_store_mutable_state_for_commit();
    mst->rng_state = rng;
    if (mst->pity_new >= 12u) {
        populate_choice_candidates(mst);
    }
    (void)z_store_save_snapshot();

    res.ok = true;
    res.item_index = picked;
    res.rarity = rarity;
    res.is_duplicate = is_dup;
    res.fragments_gained = frags;
    res.choice_pack_triggered = z_store_state()->choice_pending;
    if (res.choice_pack_triggered) {
        for (int k = 0; k < 3; ++k) res.choice_candidates[k] = z_store_state()->choice_candidates[k];
    }

    settle_unique_and_collection(&res, def->theme_index, wall_ms, mono_ms);
    return res;
}

bool z_luck_pick_choice_candidate(uint8_t choice_slot, const char *idempotency_key,
                                  uint64_t wall_ms, uint64_t mono_ms) {
    const z_store_state_t *st = z_store_state();
    if (!st->choice_pending || choice_slot >= 3u) return false;
    uint16_t picked = st->choice_candidates[choice_slot];
    const z_item_def_t *def = z_content_item(picked);
    if (!def || def->rarity == Z_RARITY_UNIQUE) return false;

    char idem[Z_STORE_MAX_IDEM_KEY];
    if (idempotency_key && idempotency_key[0]) snprintf(idem, sizeof(idem), "%s", idempotency_key);
    else snprintf(idem, sizeof(idem), "choice:%u:%u", (unsigned)st->event_seq, (unsigned)picked);

    z_store_event_t evt;
    z_store_begin_event(&evt, Z_EVT_CHOICE_PICK, "luck", idem, wall_ms, mono_ms);
    evt.arg_a = (int32_t)picked;
    if (!z_store_commit_event(&evt)) return false;

    settle_unique_and_collection(NULL, def->theme_index, wall_ms, mono_ms);
    return true;
}

bool z_luck_craft_item(uint16_t item_index, const char *idempotency_key,
                       uint64_t wall_ms, uint64_t mono_ms) {
    const z_item_def_t *def = z_content_item(item_index);
    const z_store_state_t *st = z_store_state();
    if (!def || def->rarity == Z_RARITY_UNIQUE) return false;
    int32_t cost = z_luck_craft_cost(def->rarity);
    if (st->fragments < cost) return false;

    char idem[Z_STORE_MAX_IDEM_KEY];
    if (idempotency_key && idempotency_key[0]) snprintf(idem, sizeof(idem), "%s", idempotency_key);
    else snprintf(idem, sizeof(idem), "craft:%u:%u", (unsigned)st->event_seq, (unsigned)item_index);

    z_store_event_t evt;
    z_store_begin_event(&evt, Z_EVT_CRAFT_FRAGMENT, "luck", idem, wall_ms, mono_ms);
    evt.arg_a = (int32_t)item_index;
    evt.arg_b = cost;
    if (!z_store_commit_event(&evt)) return false;

    settle_unique_and_collection(NULL, def->theme_index, wall_ms, mono_ms);
    return true;
}
