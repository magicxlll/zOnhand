/* SPDX-License-Identifier: Apache-2.0 */
#include "z_achievement.h"
#include "z_store.h"

#include <stdio.h>

typedef struct {
    const char *name;
    uint32_t targets[6];
} z_badge_def_t;

static const z_badge_def_t k_badges[Z_STORE_BADGE_COUNT] = {
    { "Thời gian đọc (phút)", { 10, 60, 300, 1200, 3600, 10000 } },
    { "Phiên đọc trọn vẹn",   { 1, 5, 15, 40, 100, 250 } },
    { "Chương sách đã qua",   { 3, 15, 50, 150, 400, 1000 } },
    { "Cuốn sách khép trang", { 1, 3, 8, 20, 50, 100 } },
    { "Nhịp đọc đều đặn",     { 1, 3, 7, 14, 30, 60 } },
    { "Tàng thư sưu tầm",     { 3, 10, 25, 50, 75, 100 } },
};

const char *z_achievement_tier_name(uint8_t tier) {
    static const char *const k_names[7] = {
        "Chưa mở", "Mầm", "Đồng", "Bạc", "Vàng", "Bạch kim", "Di sản"
    };
    return tier <= 6 ? k_names[tier] : k_names[0];
}

const char *z_achievement_badge_name(uint8_t badge_id) {
    return badge_id < Z_STORE_BADGE_COUNT ? k_badges[badge_id].name : "Dấu ấn";
}

uint32_t z_achievement_badge_target(uint8_t badge_id, uint8_t tier) {
    if (badge_id >= Z_STORE_BADGE_COUNT || tier < 1 || tier > 6) return 0u;
    return k_badges[badge_id].targets[tier - 1u];
}

uint32_t z_achievement_badge_value(uint8_t badge_id) {
    const z_store_state_t *st = z_store_state();
    switch (badge_id) {
        case 0: return st->total_active_mins;
        case 1: return st->total_sessions;
        case 2: return st->total_chapters;
        case 3: return st->total_books_finished;
        case 4: return st->current_streak;
        case 5: {
            uint32_t owned = 0;
            for (uint16_t i = 0; i < Z_PACK_ITEM_COUNT; ++i) {
                if (st->item_qty[i] > 0) owned++;
            }
            return owned;
        }
        default: return 0u;
    }
}

int32_t z_achievement_tier_reward(uint8_t tier) {
    static const int32_t k_ink[7] = { 0, 5, 10, 15, 25, 35, 40 };
    return tier <= 6 ? k_ink[tier] : 0;
}

uint8_t z_achievement_evaluate_and_award(uint64_t wall_ms, uint64_t mono_ms) {
    uint8_t unlocked = 0;
    for (uint8_t b = 0; b < Z_STORE_BADGE_COUNT; ++b) {
        uint32_t val = z_achievement_badge_value(b);
        uint8_t cur_tier = z_store_state()->badge_tiers[b];
        for (uint8_t t = (uint8_t)(cur_tier + 1u); t <= 6u; ++t) {
            if (val < z_achievement_badge_target(b, t)) break;
            char idem[Z_STORE_MAX_IDEM_KEY];
            snprintf(idem, sizeof(idem), "ach:%u:tier:%u", (unsigned)b, (unsigned)t);
            z_store_event_t evt;
            z_store_begin_event(&evt, Z_EVT_ACHIEVEMENT, "achievement", idem, wall_ms, mono_ms);
            evt.arg_a = (int32_t)b;
            evt.arg_b = (int32_t)t;
            evt.arg_c = z_achievement_tier_reward(t);
            if (z_store_commit_event(&evt)) unlocked++;
        }
    }
    return unlocked;
}
