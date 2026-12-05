/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 */

#include "zreading_awards.h"
#ifndef ZAWARD_HOST_TEST_NO_ZPACK
#include "zpack_manager.h"
#include "zbook_taxonomy.h"
#endif
#include "read_pico_pmu.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"

#define ZBADGES_100_PACK_IMPL
#include "zbadges_100_pack.h"

#define ZAWARD_V1_MAGIC   UINT32_C(0x5A415731)
#define ZAWARD_V1_VERSION 1u
#define ZAWARD_MAGIC      UINT32_C(0x5A415732)
#define ZAWARD_VERSION    2u

static const char *const TAG = "zreading_awards";

/* Exact v1 layout preserved for lossless NVS state_v1 -> state_v2 migration. */
typedef struct {
    uint32_t magic;
    uint16_t version;
    uint8_t equipped_seal;
    uint8_t equipped_frame;
    uint32_t ink_points;
    uint32_t total_xp;
    uint32_t total_pulls;
    uint32_t pity_sr;
    uint32_t pity_ssr;
    uint32_t last_goal_day;
    uint32_t last_streak_day;
    uint32_t best_streak;
    uint32_t night_early_sessions;
    uint32_t rng_state;
    uint8_t medal_tiers[6];
    uint8_t relic_stars[12];
    uint32_t last_total_secs;
    uint32_t last_total_turns;
    uint32_t last_book_count;
} zaward_state_v1_t;

static const uint32_t s_medal_targets[ZAWARD_MEDAL_COUNT][ZAWARD_MEDAL_TIERS] = {
    { 1u,   3u,    7u,    14u,   30u,   60u   }, /* 0: Ngọn Lửa Bền Bỉ (streak days) */
    { 20u,  120u,  400u,  1000u, 2500u, 6000u }, /* 1: Hải Lý Trang Sách (total turns) */
    { 15u,  120u,  480u,  1500u, 3600u, 7200u }, /* 2: Đồng Hồ Trầm Tĩnh (total minutes) */
    { 2u,   5u,    12u,   25u,   45u,   80u   }, /* 3: Kho Tàng Sưu Tập (books) */
    { 1u,   3u,    8u,    18u,   35u,   60u   }, /* 4: Kẻ Đọc Giờ Vàng (night/early sessions) */
    { 3u,   12u,   25u,   45u,   75u,   100u  }, /* 5: Người Giữ Tàng Thư (owned badges /100) */
};

static const char *const s_medal_names[ZAWARD_MEDAL_COUNT] = {
    "Ngọn Lửa Bền Bỉ",
    "Hải Lý Trang Sách",
    "Đồng Hồ Trầm Tĩnh",
    "Kho Tàng Sưu Tập",
    "Kẻ Đọc Giờ Vàng",
    "Người Giữ Tàng Thư",
};

static const uint32_t s_tier_rewards[ZAWARD_MEDAL_TIERS] = { 5u, 8u, 12u, 18u, 28u, 40u };

static zaward_state_t s_state;
static bool s_inited;

static uint32_t next_u32(void) {
    uint32_t x = s_state.rng_state;
    if (x == 0u) x = 0x6D2B79F5u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s_state.rng_state = x;
    return x;
}

static uint32_t current_epoch_day(void) {
    time_t now = time(NULL);
    if (now < 1704067200) {
        const pmu_snapshot_t *pmu = read_pico_pmu_get();
        if (pmu && pmu->time_synced && pmu->unix_sec >= 1704067200) {
            now = pmu->unix_sec;
        }
    }
    if (now < 1704067200) return 0u;
    return (uint32_t)((now + 7 * 3600) / 86400);
}

static esp_err_t save_state(void) {
    nvs_handle_t h;
    esp_err_t err = nvs_open("zn_awards", NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    s_state.magic = ZAWARD_MAGIC;
    s_state.version = ZAWARD_VERSION;
    err = nvs_set_blob(h, "state_v2", &s_state, sizeof(s_state));
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

static void init_defaults(uint32_t starter_ink) {
    memset(&s_state, 0, sizeof(s_state));
    s_state.magic = ZAWARD_MAGIC;
    s_state.version = ZAWARD_VERSION;
    s_state.equipped_seal = 0xFFu;
    s_state.equipped_frame = 0u;
    s_state.ink_points = starter_ink;
    s_state.total_xp = starter_ink;
    s_state.rng_state = (uint32_t)(esp_timer_get_time() ^ UINT64_C(0xA511E9B3)) | 1u;
}

static bool evaluate_all_medals(void) {
    bool changed = false;
    for (uint8_t m = 0; m < ZAWARD_MEDAL_COUNT; ++m) {
        uint32_t val = zreading_awards_medal_value(&s_state, m);
        while (s_state.medal_tiers[m] < ZAWARD_MEDAL_TIERS) {
            uint8_t cur_tier = s_state.medal_tiers[m];
            if (val < s_medal_targets[m][cur_tier]) break;
            s_state.medal_tiers[m] = (uint8_t)(cur_tier + 1u);
            uint32_t bonus = s_tier_rewards[cur_tier];
            s_state.ink_points += bonus;
            s_state.total_xp += bonus;
            changed = true;
            ESP_LOGI(TAG, "Medal unlocked: %s tier=%u bonus=+%lu",
                     s_medal_names[m], (unsigned)s_state.medal_tiers[m], (unsigned long)bonus);
        }
    }
    return changed;
}

static void check_theme_unique_unlocks(uint8_t *out_unique_id, uint32_t *out_bonus) {
    if (out_unique_id) *out_unique_id = 0xFFu;
    if (out_bonus) *out_bonus = 0u;
    for (uint8_t t = 0u; t < ZAWARD_THEME_COUNT; ++t) {
        uint8_t base = (uint8_t)(t * ZAWARD_PER_THEME);
        if (s_state.relic_stars[base + 19u] > 0u) continue;
        bool all19 = true;
        for (uint8_t j = 0u; j < 19u; ++j) {
            if (s_state.relic_stars[base + j] == 0u) {
                all19 = false;
                break;
            }
        }
        if (all19) {
            s_state.relic_stars[base + 19u] = 1u;
            s_state.ink_points += ZAWARD_BONUS_THEME_DONE;
            s_state.total_xp += ZAWARD_BONUS_THEME_DONE;
            if (out_unique_id && *out_unique_id == 0xFFu) {
                *out_unique_id = (uint8_t)(base + 19u);
            }
            if (out_bonus) *out_bonus += ZAWARD_BONUS_THEME_DONE;
            ESP_LOGI(TAG, "Theme %u completed! Unlocked Unique badge #%u (+%u Mực)",
                     (unsigned)t, (unsigned)(base + 19u), (unsigned)ZAWARD_BONUS_THEME_DONE);
        }
    }
}

static uint32_t dup_fragments_for_rarity(zaward_rarity_t r) {
    switch (r) {
        case ZAWARD_SSR: return 35u;
        case ZAWARD_SR:  return 22u;
        case ZAWARD_R:   return 12u;
        default:         return 6u;
    }
}

static uint8_t grant_badge_unlocked(uint8_t badge_id, zaward_pull_result_t *out, bool from_pull) {
    zaward_rarity_t rar = (zaward_rarity_t)zbadges_100_meta[badge_id].rarity;
    bool is_new = (s_state.relic_stars[badge_id] == 0u);
    uint32_t frag_gain = 0u;

    if (is_new) {
        s_state.relic_stars[badge_id] = 1u;
        if (from_pull) s_state.pity_new = 0u;
        if (s_state.equipped_seal == 0xFFu) {
            s_state.equipped_seal = badge_id;
        }
        if (rar >= ZAWARD_SSR && s_state.equipped_frame < 2u) {
            s_state.equipped_frame = 2u;
        } else if (rar == ZAWARD_SR && s_state.equipped_frame < 1u) {
            s_state.equipped_frame = 1u;
        }
    } else {
        if (from_pull) ++s_state.pity_new;
        if (s_state.relic_stars[badge_id] < 5u) ++s_state.relic_stars[badge_id];
        frag_gain = dup_fragments_for_rarity(rar);
        s_state.fragments += frag_gain;
    }

    uint8_t unique_id = 0xFFu;
    uint32_t theme_bonus = 0u;
    check_theme_unique_unlocks(&unique_id, &theme_bonus);
    (void)evaluate_all_medals();

    if (out) {
        out->ok = true;
        out->is_choice = false;
        out->relic_id = badge_id;
        out->unlocked_unique_id = unique_id;
        out->rarity = rar;
        out->is_new = is_new;
        out->new_stars = s_state.relic_stars[badge_id];
        out->refund_points = frag_gain;
        out->bonus_ink = theme_bonus;
        out->remaining_points = s_state.ink_points;
        out->remaining_fragments = s_state.fragments;
    }
    return badge_id;
}

static void migrate_from_v1(const zaward_state_v1_t *v1) {
    init_defaults(v1->ink_points);
    s_state.total_xp = v1->total_xp;
    s_state.total_pulls = v1->total_pulls;
    s_state.pity_sr = (v1->pity_sr < ZAWARD_PITY_SR) ? v1->pity_sr : (ZAWARD_PITY_SR - 1u);
    s_state.pity_new = (v1->pity_ssr < ZAWARD_PITY_NEW) ? v1->pity_ssr : (ZAWARD_PITY_NEW - 1u);
    s_state.last_goal_day = v1->last_goal_day;
    s_state.last_streak_day = v1->last_streak_day;
    s_state.best_streak = v1->best_streak;
    s_state.night_early_sessions = v1->night_early_sessions;
    s_state.rng_state = v1->rng_state ? v1->rng_state : s_state.rng_state;
    s_state.last_total_secs = v1->last_total_secs;
    s_state.last_total_turns = v1->last_total_turns;
    s_state.last_book_count = v1->last_book_count;
    s_state.equipped_frame = (v1->equipped_frame <= 2u) ? v1->equipped_frame : 0u;
    s_state.equipped_seal = (v1->equipped_seal < ZAWARD_RELIC_COUNT) ? v1->equipped_seal : 0xFFu;

    for (uint8_t m = 0u; m < ZAWARD_MEDAL_COUNT; ++m) {
        uint8_t t = v1->medal_tiers[m];
        if (t > ZAWARD_MEDAL_TIERS) t = ZAWARD_MEDAL_TIERS;
        s_state.medal_tiers[m] = t;
    }
    /* Map the legacy 12 slots cleanly into starter badges (avoiding #19 Độc bản). */
    static const uint8_t v1_map[12] = { 0u, 1u, 3u, 5u, 10u, 11u, 14u, 15u, 16u, 18u, 35u, 58u };
    for (uint8_t i = 0u; i < 12u; ++i) {
        if (v1->relic_stars[i] > 0u) {
            s_state.relic_stars[v1_map[i]] = v1->relic_stars[i];
        }
    }
    if (s_state.equipped_seal < 12u && s_state.relic_stars[v1_map[s_state.equipped_seal]] > 0u) {
        s_state.equipped_seal = v1_map[s_state.equipped_seal];
    } else {
        s_state.equipped_seal = 0xFFu;
    }
    (void)evaluate_all_medals();
}

void zreading_awards_init(void) {
    if (s_inited) return;
    s_inited = true;

    nvs_handle_t h;
    if (nvs_open("zn_awards", NVS_READONLY, &h) == ESP_OK) {
        zaward_state_t loaded = {0};
        size_t len = sizeof(loaded);
        esp_err_t err = nvs_get_blob(h, "state_v2", &loaded, &len);
        if (err == ESP_OK && len == sizeof(loaded) &&
            loaded.magic == ZAWARD_MAGIC && loaded.version == ZAWARD_VERSION) {
            nvs_close(h);
            s_state = loaded;
            if (s_state.equipped_seal >= ZAWARD_RELIC_COUNT && s_state.equipped_seal != 0xFFu) {
                s_state.equipped_seal = 0xFFu;
            }
            if (s_state.equipped_frame > 2u) {
                s_state.equipped_frame = 0u;
            }
            if (s_state.pending_choice_count > 3u) {
                s_state.pending_choice_active = 0u;
                s_state.pending_choice_count = 0u;
            }
            if (s_state.rng_state == 0u) {
                s_state.rng_state = (uint32_t)(esp_timer_get_time() ^ UINT64_C(0xA511E9B3)) | 1u;
            }
            return;
        }

        zaward_state_v1_t old_v1 = {0};
        size_t len_v1 = sizeof(old_v1);
        esp_err_t err_v1 = nvs_get_blob(h, "state_v1", &old_v1, &len_v1);
        nvs_close(h);
        if (err_v1 == ESP_OK && len_v1 == sizeof(old_v1) &&
            old_v1.magic == ZAWARD_V1_MAGIC && old_v1.version == ZAWARD_V1_VERSION) {
            migrate_from_v1(&old_v1);
            (void)save_state();
            ESP_LOGI(TAG, "Migrated NVS state_v1 -> state_v2 (ink=%lu)", (unsigned long)s_state.ink_points);
            return;
        }
    }

    init_defaults(150u);
    (void)save_state();
}

void zreading_awards_reset_for_test(uint32_t starter_ink) {
    s_inited = true;
    init_defaults(starter_ink);
    (void)save_state();
}

void zreading_awards_reinit_for_test(void) {
    s_inited = false;
    zreading_awards_init();
}

void zreading_awards_get_state(zaward_state_t *out) {
    zreading_awards_init();
    if (out) *out = s_state;
}

static int find_or_insert_book_slot(uint32_t book_hash) {
    for (int i = 0; i < 8; ++i) {
        if (s_state.recent_book_hashes[i] == book_hash) return i;
    }
    int slot = (int)(s_state.recent_book_cursor & 7u);
    s_state.recent_book_cursor = (uint8_t)((s_state.recent_book_cursor + 1u) & 7u);
    s_state.recent_book_hashes[slot] = book_hash;
    s_state.recent_book_chapters[slot] = 0u;
    s_state.recent_book_finished[slot] = 0u;
    return slot;
}

void zreading_awards_record_session(uint32_t seconds, uint32_t turns,
                                    uint32_t today_secs, uint32_t goal_mins,
                                    uint32_t current_streak, int local_hour,
                                    uint32_t book_hash, uint32_t chapters_done,
                                    bool book_finished, bool returned_after_7d) {
    zreading_awards_init();
    if (!seconds && !turns && !chapters_done && !book_finished && !returned_after_7d) return;

    s_state.last_total_secs += seconds;
    s_state.last_total_turns += turns;
    if (current_streak > s_state.best_streak) {
        s_state.best_streak = current_streak;
    }
    if (seconds >= ZAWARD_SESSION_MIN_SECS && turns >= 1u &&
        (local_hour >= 21 || (local_hour >= 0 && local_hour < 7))) {
        ++s_state.night_early_sessions;
    }

    uint32_t today = current_epoch_day();
    if (today > 0u && today != s_state.time_ink_day) {
        s_state.time_ink_day = today;
        s_state.day_time_ink = 0u;
    }

    uint32_t gained = 0u;

    /* Spec §5.2 Reading-time formula: valid >= 8 min -> floor(m/5)+2, cap 16/session, 40/day */
    if (seconds >= ZAWARD_SESSION_MIN_SECS && turns >= 1u) {
        uint32_t mins = seconds / 60u;
        uint32_t raw_time_ink = (mins / 5u) + 2u;
        if (raw_time_ink > ZAWARD_SESSION_CAP_INK) raw_time_ink = ZAWARD_SESSION_CAP_INK;
        uint32_t avail = (s_state.day_time_ink < ZAWARD_DAILY_TIME_CAP_INK)
                         ? (ZAWARD_DAILY_TIME_CAP_INK - s_state.day_time_ink)
                         : 0u;
        uint32_t awarded_time = (raw_time_ink < avail) ? raw_time_ink : avail;
        s_state.day_time_ink += awarded_time;
        gained += awarded_time;
    }

    /* Bonus ink (outside daily 40 reading-time soft cap), idempotent via book ring buffer */
    if (chapters_done > 0u || book_finished) {
        uint32_t capped_ch = (chapters_done > 20u) ? 20u : chapters_done;
        if (book_hash != 0u) {
            int slot = find_or_insert_book_slot(book_hash);
            if (capped_ch > 0u) {
                uint32_t avail_ch = (s_state.recent_book_chapters[slot] < 200u)
                                    ? (200u - s_state.recent_book_chapters[slot])
                                    : 0u;
                uint32_t add_ch = (capped_ch < avail_ch) ? capped_ch : avail_ch;
                s_state.recent_book_chapters[slot] = (uint16_t)(s_state.recent_book_chapters[slot] + add_ch);
                s_state.total_chapters_done += add_ch;
                gained += add_ch * ZAWARD_BONUS_CHAPTER;
            }
            if (book_finished && s_state.recent_book_finished[slot] == 0u) {
                s_state.recent_book_finished[slot] = 1u;
                ++s_state.total_books_done;
                gained += ZAWARD_BONUS_BOOK;
            }
        } else {
            if (capped_ch > 0u) {
                s_state.total_chapters_done += capped_ch;
                gained += capped_ch * ZAWARD_BONUS_CHAPTER;
            }
            if (book_finished) {
                ++s_state.total_books_done;
                gained += ZAWARD_BONUS_BOOK;
            }
        }
    }

    if (returned_after_7d) {
        gained += ZAWARD_BONUS_RETURN_7D;
    }

    if (today > 0u && goal_mins > 0u && today_secs >= goal_mins * 60u &&
        s_state.last_goal_day != today) {
        s_state.last_goal_day = today;
        gained += ZAWARD_BONUS_DAILY_GOAL;
    }

    s_state.ink_points += gained;
    s_state.total_xp += gained;
    (void)evaluate_all_medals();
    (void)save_state();
#ifndef ZAWARD_HOST_TEST_NO_ZPACK
    (void)zbook_taxonomy_on_session_exit(book_hash, NULL, NULL, seconds, turns,
                                         local_hour, chapters_done, book_finished,
                                         returned_after_7d, current_streak);
#endif
}

void zreading_awards_record_reading(uint32_t seconds, uint32_t turns,
                                    uint32_t today_secs, uint32_t goal_mins,
                                    uint32_t current_streak, int local_hour) {
    zreading_awards_record_session(seconds, turns, today_secs, goal_mins, current_streak,
                                   local_hour, 0u, 0u, false, false);
}

void zreading_awards_sync_metrics(uint32_t total_secs, uint32_t total_turns,
                                  uint32_t current_streak, uint32_t book_count,
                                  uint32_t today_secs, uint32_t goal_mins) {
    zreading_awards_init();
    bool changed = false;

    if (total_secs > s_state.last_total_secs) {
        s_state.last_total_secs = total_secs;
        changed = true;
    }
    if (total_turns > s_state.last_total_turns) {
        s_state.last_total_turns = total_turns;
        changed = true;
    }
    if (current_streak > s_state.best_streak) {
        s_state.best_streak = current_streak;
        changed = true;
    }
    if (book_count > s_state.last_book_count) {
        s_state.last_book_count = book_count;
        changed = true;
    }

    uint32_t today = current_epoch_day();
    if (today > 0u && goal_mins > 0u && today_secs >= goal_mins * 60u && s_state.last_goal_day != today) {
        s_state.last_goal_day = today;
        s_state.ink_points += ZAWARD_BONUS_DAILY_GOAL;
        s_state.total_xp += ZAWARD_BONUS_DAILY_GOAL;
        changed = true;
    }

    if (evaluate_all_medals()) changed = true;
    if (changed) (void)save_state();
}

bool zreading_awards_pull_blind_bag(zaward_pull_result_t *out) {
    zreading_awards_init();
    if (out) {
        memset(out, 0, sizeof(*out));
        out->unlocked_unique_id = 0xFFu;
    }

    if (s_state.pending_choice_active && s_state.pending_choice_count > 0u) {
        if (out) {
            out->ok = false;
            out->is_choice = true;
            out->choice_count = s_state.pending_choice_count;
            memcpy(out->choices, s_state.pending_choices, 3u);
            out->remaining_points = s_state.ink_points;
            out->remaining_fragments = s_state.fragments;
        }
        return false;
    }

    if (s_state.ink_points < ZAWARD_PULL_COST) {
        if (out) {
            out->remaining_points = s_state.ink_points;
            out->remaining_fragments = s_state.fragments;
        }
        return false;
    }

    s_state.ink_points -= ZAWARD_PULL_COST;
    s_state.total_pulls += 1u;
    s_state.total_xp += 10u;

    /* Spec §5.2 Pity 12: offer choice of up to 3 unowned non-Unique badges */
    if (s_state.pity_new + 1u >= ZAWARD_PITY_NEW) {
        uint8_t pool[ZAWARD_RELIC_COUNT];
        uint8_t pool_n = 0u;
        for (uint8_t i = 0u; i < ZAWARD_RELIC_COUNT; ++i) {
            if ((i % ZAWARD_PER_THEME) == 19u) continue; /* #20 Độc bản is never in pool */
            if (s_state.relic_stars[i] == 0u) pool[pool_n++] = i;
        }
        if (pool_n > 0u) {
            for (uint8_t i = pool_n; i > 1u; --i) {
                uint8_t j = (uint8_t)(next_u32() % i);
                uint8_t tmp = pool[i - 1u];
                pool[i - 1u] = pool[j];
                pool[j] = tmp;
            }
            uint8_t cnt = (pool_n < 3u) ? pool_n : 3u;
            s_state.pending_choice_active = 1u;
            s_state.pending_choice_count = cnt;
            memset(s_state.pending_choices, 0, sizeof(s_state.pending_choices));
            for (uint8_t i = 0u; i < cnt; ++i) s_state.pending_choices[i] = pool[i];
            s_state.pity_new = 0u;

            (void)evaluate_all_medals();
            (void)save_state();
            if (out) {
                out->ok = true;
                out->is_choice = true;
                out->choice_count = cnt;
                memcpy(out->choices, s_state.pending_choices, 3u);
                out->remaining_points = s_state.ink_points;
                out->remaining_fragments = s_state.fragments;
            }
            return true;
        }
    }

    /* Normal pull with Pity 5 Hiếm+ guarantee */
    uint32_t roll = next_u32() % 1000u;
    zaward_rarity_t target_r;
    if (s_state.pity_sr + 1u >= ZAWARD_PITY_SR) {
        target_r = ((roll % 100u) < 20u) ? ZAWARD_SSR : ZAWARD_SR;
    } else if (roll < 30u) {
        target_r = ZAWARD_SSR; /* 3% Di sản */
    } else if (roll < 150u) {
        target_r = ZAWARD_SR;  /* 12% Hiếm */
    } else if (roll < 400u) {
        target_r = ZAWARD_R;   /* 25% Tinh */
    } else {
        target_r = ZAWARD_N;   /* 60% Thường */
    }

    if (target_r >= ZAWARD_SR) s_state.pity_sr = 0u;
    else ++s_state.pity_sr;

    uint8_t candidates[ZAWARD_RELIC_COUNT];
    uint8_t cand_n = 0u;
    for (uint8_t i = 0u; i < ZAWARD_RELIC_COUNT; ++i) {
        if ((i % ZAWARD_PER_THEME) == 19u) continue;
        if ((zaward_rarity_t)zbadges_100_meta[i].rarity == target_r) {
            candidates[cand_n++] = i;
        }
    }
    uint8_t picked = (cand_n > 0u) ? candidates[next_u32() % cand_n] : 0u;

    (void)grant_badge_unlocked(picked, out, true);
    (void)save_state();
    return true;
}

bool zreading_awards_pick_choice(uint8_t choice_idx, zaward_pull_result_t *out) {
    zreading_awards_init();
    if (out) {
        memset(out, 0, sizeof(*out));
        out->unlocked_unique_id = 0xFFu;
    }
    if (!s_state.pending_choice_active || choice_idx >= s_state.pending_choice_count) {
        return false;
    }
    uint8_t picked = s_state.pending_choices[choice_idx];
    s_state.pending_choice_active = 0u;
    s_state.pending_choice_count = 0u;
    memset(s_state.pending_choices, 0, sizeof(s_state.pending_choices));

    if (picked >= ZAWARD_RELIC_COUNT || (picked % ZAWARD_PER_THEME) == 19u) return false;
    if ((zaward_rarity_t)zbadges_100_meta[picked].rarity >= ZAWARD_SR) {
        s_state.pity_sr = 0u;
    }
    (void)grant_badge_unlocked(picked, out, false);
    s_state.pity_new = 0u;
    (void)save_state();
    return true;
}

uint32_t zreading_awards_craft_cost(zaward_rarity_t rarity) {
    if (rarity == ZAWARD_SR) return ZAWARD_CRAFT_RARE_COST;
    if (rarity == ZAWARD_SSR) return ZAWARD_CRAFT_LEGACY_COST;
    return 0u;
}

bool zreading_awards_craft_badge(uint8_t relic_id, zaward_pull_result_t *out) {
    zreading_awards_init();
    if (out) {
        memset(out, 0, sizeof(*out));
        out->unlocked_unique_id = 0xFFu;
    }
    if (relic_id >= ZAWARD_RELIC_COUNT) return false;
    if (s_state.relic_stars[relic_id] > 0u) return false;

    zaward_rarity_t rar = (zaward_rarity_t)zbadges_100_meta[relic_id].rarity;
    uint32_t cost = zreading_awards_craft_cost(rar);
    if (cost == 0u || s_state.fragments < cost) {
        if (out) {
            out->remaining_points = s_state.ink_points;
            out->remaining_fragments = s_state.fragments;
        }
        return false;
    }

    s_state.fragments -= cost;
    (void)grant_badge_unlocked(relic_id, out, false);
    (void)save_state();
    return true;
}

bool zreading_awards_equip_relic(uint8_t relic_id) {
    zreading_awards_init();
    if (relic_id >= ZAWARD_RELIC_COUNT) return false;
    if (s_state.relic_stars[relic_id] == 0u) return false;

#ifndef ZAWARD_HOST_TEST_NO_ZPACK
    zpack_clear_equip();
#endif
    s_state.equipped_seal = relic_id;
    zaward_rarity_t rar = (zaward_rarity_t)zbadges_100_meta[relic_id].rarity;
    if (rar >= ZAWARD_SSR) s_state.equipped_frame = 2u;
    else if (rar == ZAWARD_SR && s_state.equipped_frame < 1u) s_state.equipped_frame = 1u;

    (void)save_state();
    return true;
}

uint32_t zreading_awards_level(uint32_t total_xp) {
    uint32_t lv = 1u + (total_xp / 200u);
    if (lv > 99u) lv = 99u;
    return lv;
}

const char *zreading_awards_rank_title(uint32_t total_xp) {
    uint32_t lv = zreading_awards_level(total_xp);
    if (lv >= 20u) return "Đại Sư Tàng Thư";
    if (lv >= 12u) return "Hiền Triết Tịnh Tâm";
    if (lv >= 7u)  return "Học Giả Thư Viện";
    if (lv >= 4u)  return "Người Giữ Sách";
    if (lv >= 2u)  return "Bạn Đọc Chăm Chỉ";
    return "Độc Giả Nhập Môn";
}

void zreading_awards_level_progress(uint32_t total_xp, uint32_t *cur_xp, uint32_t *need_xp) {
    if (cur_xp) *cur_xp = total_xp % 200u;
    if (need_xp) *need_xp = 200u;
}

const char *zreading_awards_relic_name(uint8_t relic_id) {
    return (relic_id < ZAWARD_RELIC_COUNT) ? zbadges_100_meta[relic_id].name : "Ấn Ký";
}

const char *zreading_awards_relic_desc(uint8_t relic_id) {
    static char bufs[2][96];
    static uint8_t idx = 0u;
    if (relic_id >= ZAWARD_RELIC_COUNT) return "";
    idx ^= 1u;
    const zbadge_meta_t *m = &zbadges_100_meta[relic_id];
    const char *tn = (m->theme_id < ZBADGE_THEME_COUNT) ? zbadges_100_theme_names[m->theme_id] : "Tàng Thư";
    snprintf(bufs[idx], sizeof(bufs[idx]), "%.40s · %.36s", tn, m->slot_vi);
    return bufs[idx];
}

zaward_rarity_t zreading_awards_relic_rarity(uint8_t relic_id) {
    return (relic_id < ZAWARD_RELIC_COUNT) ? (zaward_rarity_t)zbadges_100_meta[relic_id].rarity : ZAWARD_N;
}

uint8_t zreading_awards_relic_theme(uint8_t relic_id) {
    return (relic_id < ZAWARD_RELIC_COUNT) ? zbadges_100_meta[relic_id].theme_id : 0u;
}

const char *zreading_awards_theme_name(uint8_t theme_id) {
    return (theme_id < ZBADGE_THEME_COUNT) ? zbadges_100_theme_names[theme_id] : "Tàng Thư";
}

zaward_relic_kind_t zreading_awards_relic_kind(uint8_t relic_id) {
    (void)relic_id;
    return ZAWARD_KIND_SEAL;
}

const char *zreading_awards_rarity_label(zaward_rarity_t rarity) {
    uint8_t r = (uint8_t)rarity;
    return (r < 5u) ? zbadges_100_rarity_names[r] : zbadges_100_rarity_names[0];
}

uint32_t zreading_awards_theme_owned_count(const zaward_state_t *st, uint8_t theme_id) {
    if (!st || theme_id >= ZAWARD_THEME_COUNT) return 0u;
    uint32_t cnt = 0u;
    uint8_t base = (uint8_t)(theme_id * ZAWARD_PER_THEME);
    for (uint8_t j = 0u; j < ZAWARD_PER_THEME; ++j) {
        if (st->relic_stars[base + j] > 0u) ++cnt;
    }
    return cnt;
}

const char *zreading_awards_medal_name(uint8_t medal_id) {
    return (medal_id < ZAWARD_MEDAL_COUNT) ? s_medal_names[medal_id] : "Huy Chương";
}

const char *zreading_awards_medal_tier_name(uint8_t tier) {
    switch (tier) {
        case 1u: return "Sơ Ấn";
        case 2u: return "Đồng";
        case 3u: return "Bạc";
        case 4u: return "Vàng";
        case 5u: return "Bạch Kim";
        case 6u: return "Kỳ Tích";
        default: return "Chưa mở";
    }
}

uint32_t zreading_awards_medal_target(uint8_t medal_id, uint8_t next_tier) {
    if (medal_id >= ZAWARD_MEDAL_COUNT || next_tier < 1u || next_tier > ZAWARD_MEDAL_TIERS) return 1u;
    return s_medal_targets[medal_id][next_tier - 1u];
}

uint32_t zreading_awards_medal_value(const zaward_state_t *st, uint8_t medal_id) {
    if (!st) return 0u;
    switch (medal_id) {
        case 0u: return st->best_streak;
        case 1u: return st->last_total_turns;
        case 2u: return st->last_total_secs / 60u;
        case 3u: return (st->last_book_count > st->total_books_done) ? st->last_book_count : st->total_books_done;
        case 4u: return st->night_early_sessions;
        case 5u: return zreading_awards_total_relics_owned(st);
        default: return 0u;
    }
}

uint32_t zreading_awards_medal_reward(uint8_t tier) {
    return (tier >= 1u && tier <= ZAWARD_MEDAL_TIERS) ? s_tier_rewards[tier - 1u] : 0u;
}

uint32_t zreading_awards_total_medals_unlocked(const zaward_state_t *st) {
    if (!st) return 0u;
    uint32_t sum = 0u;
    for (uint8_t i = 0u; i < ZAWARD_MEDAL_COUNT; ++i) {
        uint8_t t = st->medal_tiers[i];
        if (t > ZAWARD_MEDAL_TIERS) t = ZAWARD_MEDAL_TIERS;
        sum += t;
    }
    return sum;
}

uint32_t zreading_awards_total_relics_owned(const zaward_state_t *st) {
    if (!st) return 0u;
    uint32_t cnt = 0u;
    for (uint8_t i = 0u; i < ZAWARD_RELIC_COUNT; ++i) {
        if (st->relic_stars[i] > 0u) ++cnt;
    }
    return cnt;
}

bool zreading_awards_find_next_milestone(const zaward_state_t *st,
                                         uint8_t *out_medal_id,
                                         uint8_t *out_next_tier,
                                         uint32_t *out_cur,
                                         uint32_t *out_target) {
    if (!st) return false;
    bool found = false;
    uint32_t best_pct = 0u;
    uint8_t best_m = 0u;
    uint8_t best_nt = 1u;
    uint32_t best_cur = 0u;
    uint32_t best_tgt = 1u;

    for (uint8_t m = 0u; m < ZAWARD_MEDAL_COUNT; ++m) {
        uint8_t tier = st->medal_tiers[m];
        if (tier >= ZAWARD_MEDAL_TIERS) continue;
        uint8_t nt = (uint8_t)(tier + 1u);
        uint32_t cur = zreading_awards_medal_value(st, m);
        uint32_t tgt = zreading_awards_medal_target(m, nt);
        uint32_t pct = (tgt > 0u) ? ((cur * 1000u) / tgt) : 0u;
        if (pct > 999u) pct = 999u;
        if (!found || pct > best_pct) {
            found = true;
            best_pct = pct;
            best_m = m;
            best_nt = nt;
            best_cur = cur;
            best_tgt = tgt;
        }
    }

    if (!found) return false;
    if (out_medal_id) *out_medal_id = best_m;
    if (out_next_tier) *out_next_tier = best_nt;
    if (out_cur) *out_cur = best_cur;
    if (out_target) *out_target = best_tgt;
    return true;
}
