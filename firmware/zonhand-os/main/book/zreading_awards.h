/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 *
 * Persistent Reader Retention System:
 * - Ink Points (Điểm Mực) & Reader Level / Rank (Cấp độ & Danh hiệu Độc giả)
 * - 6 Reading Medal Branches x 4 Tiers (Đồng -> Bạc -> Vàng -> Bạch Kim)
 * - Blind-Bag Gacha ("Túi Mù Nhân Phẩm") with Pity System (SR 5 / SSR 10)
 * - 12 Collectible Ex-Libris Seals & Hero Cover Frames (equipable on Home & Lock Ticket)
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ZAWARD_PULL_COST     100u
#define ZAWARD_DUP_REFUND    35u
#define ZAWARD_PITY_SR       5u
#define ZAWARD_PITY_SSR      10u
#define ZAWARD_RELIC_COUNT   12u
#define ZAWARD_MEDAL_COUNT   6u

typedef enum {
    ZAWARD_N = 0,
    ZAWARD_R = 1,
    ZAWARD_SR = 2,
    ZAWARD_SSR = 3,
} zaward_rarity_t;

typedef enum {
    ZAWARD_KIND_SEAL = 0,
    ZAWARD_KIND_FRAME = 1,
} zaward_relic_kind_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint8_t equipped_seal;     /* 0..9 when equipped, 0xFF when none */
    uint8_t equipped_frame;    /* 0 = corner ticks, 1 = SR brass frame, 2 = SSR museum mat */
    uint32_t ink_points;       /* Điểm Mực spendable currency */
    uint32_t total_xp;         /* Cumulative XP determining reader rank */
    uint32_t total_pulls;      /* Blind bags opened */
    uint32_t pity_sr;          /* Consecutive pulls without SR+ */
    uint32_t pity_ssr;         /* Consecutive pulls without SSR */
    uint32_t last_goal_day;    /* Epoch day of last daily goal bonus */
    uint32_t last_streak_day;  /* Epoch day of last streak daily bonus */
    uint32_t best_streak;      /* Best streak days ever reached */
    uint32_t night_early_sessions; /* Sessions completed late night (>=21h) or early morning (<7h) */
    uint32_t rng_state;
    uint8_t medal_tiers[ZAWARD_MEDAL_COUNT]; /* 0=locked, 1=Đồng, 2=Bạc, 3=Vàng, 4=Bạch Kim */
    uint8_t relic_stars[ZAWARD_RELIC_COUNT]; /* 0=unowned, 1..5 stars */
    uint32_t last_total_secs;
    uint32_t last_total_turns;
    uint32_t last_book_count;
} zaward_state_t;

typedef struct {
    bool ok;
    uint8_t relic_id;
    zaward_rarity_t rarity;
    bool is_new;
    uint8_t new_stars;
    uint32_t refund_points;
    uint32_t remaining_points;
} zaward_pull_result_t;

void zreading_awards_init(void);
void zreading_awards_get_state(zaward_state_t *out);

void zreading_awards_record_reading(uint32_t seconds, uint32_t turns,
                                    uint32_t today_secs, uint32_t goal_mins,
                                    uint32_t current_streak, int local_hour);

void zreading_awards_sync_metrics(uint32_t total_secs, uint32_t total_turns,
                                  uint32_t current_streak, uint32_t book_count,
                                  uint32_t today_secs, uint32_t goal_mins);

bool zreading_awards_pull_blind_bag(zaward_pull_result_t *out);
bool zreading_awards_equip_relic(uint8_t relic_id);

uint32_t zreading_awards_level(uint32_t total_xp);
const char *zreading_awards_rank_title(uint32_t total_xp);
void zreading_awards_level_progress(uint32_t total_xp, uint32_t *cur_xp, uint32_t *need_xp);

const char *zreading_awards_relic_name(uint8_t relic_id);
const char *zreading_awards_relic_desc(uint8_t relic_id);
zaward_rarity_t zreading_awards_relic_rarity(uint8_t relic_id);
zaward_relic_kind_t zreading_awards_relic_kind(uint8_t relic_id);
const char *zreading_awards_rarity_label(zaward_rarity_t rarity);

const char *zreading_awards_medal_name(uint8_t medal_id);
const char *zreading_awards_medal_tier_name(uint8_t tier);
uint32_t zreading_awards_medal_target(uint8_t medal_id, uint8_t next_tier);
uint32_t zreading_awards_medal_value(const zaward_state_t *st, uint8_t medal_id);
uint32_t zreading_awards_medal_reward(uint8_t tier);

uint32_t zreading_awards_total_medals_unlocked(const zaward_state_t *st);
uint32_t zreading_awards_total_relics_owned(const zaward_state_t *st);
bool zreading_awards_find_next_milestone(const zaward_state_t *st,
                                         uint8_t *out_medal_id,
                                         uint8_t *out_next_tier,
                                         uint32_t *out_cur,
                                         uint32_t *out_target);

#ifdef __cplusplus
}
#endif
