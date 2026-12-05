/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 *
 * Persistent Ink Economy & 100-Badge Ex-Libris Collection:
 * - Spec §5.2 Ink Points (60 Mực = 1 Khai Ấn), Pity 5 (Hiếm+), Pity 12 (Choice of 3)
 * - 100 Collectible Badges (5 Themes x 20 Badges; #20 Độc bản unlocks at 19/20)
 * - Mảnh Huy Hiệu (Fragments) duplicate conversion & Hiếm (30) / Di sản (60) crafting
 * - 6 Reading Medal Branches x 6 Tiers (Sơ Ấn -> Kỳ Tích = 36 Dấu Ấn, +5..+40 Mực)
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "zbadges_100_pack.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ZAWARD_PULL_COST          60u
#define ZAWARD_CRAFT_RARE_COST    30u
#define ZAWARD_CRAFT_LEGACY_COST  60u
#define ZAWARD_PITY_SR            5u
#define ZAWARD_PITY_NEW           12u
#define ZAWARD_RELIC_COUNT        ZBADGE_COUNT
#define ZAWARD_THEME_COUNT        ZBADGE_THEME_COUNT
#define ZAWARD_PER_THEME          ZBADGE_PER_THEME
#define ZAWARD_MEDAL_COUNT        6u
#define ZAWARD_MEDAL_TIERS        6u

#define ZAWARD_SESSION_MIN_SECS   480u
#define ZAWARD_SESSION_CAP_INK    16u
#define ZAWARD_DAILY_TIME_CAP_INK 40u
#define ZAWARD_BONUS_CHAPTER      3u
#define ZAWARD_BONUS_BOOK         20u
#define ZAWARD_BONUS_RETURN_7D    5u
#define ZAWARD_BONUS_DAILY_GOAL   10u
#define ZAWARD_BONUS_THEME_DONE   25u

typedef enum {
    ZAWARD_N = 0,       /* Thường */
    ZAWARD_R = 1,       /* Tinh */
    ZAWARD_SR = 2,      /* Hiếm */
    ZAWARD_SSR = 3,     /* Di sản */
    ZAWARD_UNIQUE = 4,  /* Độc bản */
} zaward_rarity_t;

typedef enum {
    ZAWARD_KIND_SEAL = 0,
    ZAWARD_KIND_FRAME = 1,
} zaward_relic_kind_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint8_t equipped_seal;     /* 0..99 when equipped, 0xFF when none */
    uint8_t equipped_frame;    /* 0 = corner ticks, 1 = Hiếm frame, 2 = Di sản/Độc bản museum mat */
    uint32_t ink_points;       /* Điểm Mực spendable currency */
    uint32_t fragments;        /* Mảnh Huy Hiệu from duplicates */
    uint32_t total_xp;         /* Cumulative XP determining reader rank */
    uint32_t total_pulls;      /* Blind bags opened */
    uint32_t pity_sr;          /* Consecutive pulls without Hiếm+ */
    uint32_t pity_new;         /* Consecutive pulls without a new unowned badge */
    uint32_t last_goal_day;    /* Epoch day of last daily goal bonus */
    uint32_t last_streak_day;  /* Epoch day of last streak daily check */
    uint32_t time_ink_day;     /* Epoch day for daily 40-Mực reading-time cap */
    uint32_t day_time_ink;     /* Time-based ink earned on time_ink_day */
    uint32_t best_streak;      /* Best streak days ever reached */
    uint32_t night_early_sessions;
    uint32_t total_chapters_done;
    uint32_t total_books_done;
    uint32_t rng_state;
    uint8_t medal_tiers[ZAWARD_MEDAL_COUNT]; /* 0=locked, 1..6 tiers */
    uint8_t relic_stars[ZAWARD_RELIC_COUNT]; /* 0=unowned, 1..5 stars */
    uint8_t pending_choice_active;           /* 1 while Pity-12 1-of-3 choice is waiting */
    uint8_t pending_choice_count;            /* 1..3 */
    uint8_t pending_choices[3];              /* badge IDs 0..99 */
    uint8_t recent_book_cursor;
    uint32_t recent_book_hashes[8];
    uint16_t recent_book_chapters[8];
    uint8_t recent_book_finished[8];
    uint32_t last_total_secs;
    uint32_t last_total_turns;
    uint32_t last_book_count;
} zaward_state_t;

typedef struct {
    bool ok;
    bool is_choice;
    uint8_t choice_count;
    uint8_t choices[3];
    uint8_t relic_id;
    uint8_t unlocked_unique_id; /* 0..99 when #20 Độc bản just unlocked, else 0xFF */
    zaward_rarity_t rarity;
    bool is_new;
    uint8_t new_stars;
    uint32_t refund_points;     /* Fragments gained when duplicate */
    uint32_t bonus_ink;         /* +25 Mực when a 20/20 theme completes */
    uint32_t remaining_points;
    uint32_t remaining_fragments;
} zaward_pull_result_t;

void zreading_awards_init(void);
void zreading_awards_reset_for_test(uint32_t starter_ink);
void zreading_awards_reinit_for_test(void);
void zreading_awards_get_state(zaward_state_t *out);

void zreading_awards_record_session(uint32_t seconds, uint32_t turns,
                                    uint32_t today_secs, uint32_t goal_mins,
                                    uint32_t current_streak, int local_hour,
                                    uint32_t book_hash, uint32_t chapters_done,
                                    bool book_finished, bool returned_after_7d);

void zreading_awards_record_reading(uint32_t seconds, uint32_t turns,
                                    uint32_t today_secs, uint32_t goal_mins,
                                    uint32_t current_streak, int local_hour);

void zreading_awards_sync_metrics(uint32_t total_secs, uint32_t total_turns,
                                  uint32_t current_streak, uint32_t book_count,
                                  uint32_t today_secs, uint32_t goal_mins);

bool zreading_awards_pull_blind_bag(zaward_pull_result_t *out);
bool zreading_awards_pick_choice(uint8_t choice_idx, zaward_pull_result_t *out);
bool zreading_awards_craft_badge(uint8_t relic_id, zaward_pull_result_t *out);
bool zreading_awards_equip_relic(uint8_t relic_id);

uint32_t zreading_awards_level(uint32_t total_xp);
const char *zreading_awards_rank_title(uint32_t total_xp);
void zreading_awards_level_progress(uint32_t total_xp, uint32_t *cur_xp, uint32_t *need_xp);

const char *zreading_awards_relic_name(uint8_t relic_id);
const char *zreading_awards_relic_desc(uint8_t relic_id);
zaward_rarity_t zreading_awards_relic_rarity(uint8_t relic_id);
uint8_t zreading_awards_relic_theme(uint8_t relic_id);
const char *zreading_awards_theme_name(uint8_t theme_id);
zaward_relic_kind_t zreading_awards_relic_kind(uint8_t relic_id);
const char *zreading_awards_rarity_label(zaward_rarity_t rarity);
uint32_t zreading_awards_craft_cost(zaward_rarity_t rarity);
uint32_t zreading_awards_theme_owned_count(const zaward_state_t *st, uint8_t theme_id);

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
