/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 */

#include "zreading_awards.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"
#include "read_pico_pmu.h"

#define ZAWARD_MAGIC   UINT32_C(0x5A415731)
#define ZAWARD_VERSION 1u

static const char *const TAG = "zreading_awards";

typedef struct {
    const char *name;
    const char *desc;
    zaward_rarity_t rarity;
    zaward_relic_kind_t kind;
} relic_meta_t;

static const relic_meta_t s_relics[ZAWARD_RELIC_COUNT] = {
    { "Mầm Giấy Non",       "Khởi đầu hành trình đọc từng trang giấy mới.",     ZAWARD_N,   ZAWARD_KIND_SEAL },
    { "Chiếc Bút Mực",      "Ghi chú suy tư bên lề mỗi chương sách hay.",       ZAWARD_N,   ZAWARD_KIND_SEAL },
    { "Tách Trà Ấm",        "Hương trà dịu nhẹ đồng hành cùng buổi đọc sáng.",  ZAWARD_N,   ZAWARD_KIND_SEAL },
    { "Kính Lúp Cổ",        "Tìm tòi từng chi tiết ẩn giấu giữa các dòng chữ.", ZAWARD_N,   ZAWARD_KIND_SEAL },
    { "Cú Đêm Cổ Điển",     "Dành cho những trang sách sâu lắng lúc đêm khuya.", ZAWARD_R,   ZAWARD_KIND_SEAL },
    { "Hạc Giấy Thiền",     "Tâm tĩnh giữa thế giới phẳng 16 sắc độ E-Ink.",   ZAWARD_R,   ZAWARD_KIND_SEAL },
    { "La Bàn Gió Bắc",     "Dẫn lối qua muôn vàn thế giới tiểu thuyết.",       ZAWARD_R,   ZAWARD_KIND_SEAL },
    { "Hải Đăng Sương",     "Ánh sáng dẫn đường cho tâm hồn giữa biển tri thức.", ZAWARD_SR,  ZAWARD_KIND_SEAL },
    { "Bướm Đêm Tàng Thư",  "Biểu tượng hiếm của người giữ kho sách quý.",      ZAWARD_SR,  ZAWARD_KIND_SEAL },
    { "Nhật Thực Kim Ấn",   "Cực phẩm cổ ấn tôn vinh bậc đại sư đọc sách.",     ZAWARD_SSR, ZAWARD_KIND_SEAL },
    { "Khung Khắc Đồng",    "Đóng khung ảnh bìa Hero bằng nét kép ấn phẩm.",    ZAWARD_SR,  ZAWARD_KIND_FRAME },
    { "Khung Bảo Tàng",     "Bìa sách lồng khung triển lãm kèm ấn ký độc bản.", ZAWARD_SSR, ZAWARD_KIND_FRAME },
};

static const uint32_t s_medal_targets[ZAWARD_MEDAL_COUNT][4] = {
    { 1u,   7u,   21u,   60u   }, /* 0: Ngọn Lửa Bền Bỉ (streak days) */
    { 20u,  200u, 1000u, 5000u }, /* 1: Hải Lý Trang Sách (total turns) */
    { 15u,  300u, 1500u, 6000u }, /* 2: Đồng Hồ Trầm Tĩnh (total minutes) */
    { 3u,   10u,  25u,   60u   }, /* 3: Kho Tàng Sưu Tập (book count) */
    { 1u,   5u,   15u,   40u   }, /* 4: Kẻ Đọc Giờ Vàng (night/early sessions) */
    { 1u,   5u,   15u,   35u   }, /* 5: Bàn Tay Nhân Phẩm (blind bag pulls) */
};

static const char *const s_medal_names[ZAWARD_MEDAL_COUNT] = {
    "Ngọn Lửa Bền Bỉ",
    "Hải Lý Trang Sách",
    "Đồng Hồ Trầm Tĩnh",
    "Kho Tàng Sưu Tập",
    "Kẻ Đọc Giờ Vàng",
    "Bàn Tay Nhân Phẩm",
};

static const uint32_t s_tier_rewards[4] = { 40u, 80u, 150u, 300u };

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
    err = nvs_set_blob(h, "state_v1", &s_state, sizeof(s_state));
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

static void init_defaults(void) {
    memset(&s_state, 0, sizeof(s_state));
    s_state.magic = ZAWARD_MAGIC;
    s_state.version = ZAWARD_VERSION;
    s_state.equipped_seal = 0xFFu;
    s_state.equipped_frame = 0u;
    s_state.ink_points = 150u; /* Quà khởi hành để độc giả mở túi mù đầu tiên */
    s_state.total_xp = 150u;
    s_state.rng_state = (uint32_t)(esp_timer_get_time() ^ UINT64_C(0xA511E9B3)) | 1u;
}

static bool evaluate_all_medals(void) {
    bool changed = false;
    for (uint8_t m = 0; m < ZAWARD_MEDAL_COUNT; ++m) {
        uint32_t val = zreading_awards_medal_value(&s_state, m);
        while (s_state.medal_tiers[m] < 4u) {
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

void zreading_awards_init(void) {
    if (s_inited) return;
    s_inited = true;

    nvs_handle_t h;
    if (nvs_open("zn_awards", NVS_READONLY, &h) == ESP_OK) {
        zaward_state_t loaded = {0};
        size_t len = sizeof(loaded);
        esp_err_t err = nvs_get_blob(h, "state_v1", &loaded, &len);
        nvs_close(h);
        if (err == ESP_OK && len == sizeof(loaded) &&
            loaded.magic == ZAWARD_MAGIC && loaded.version == ZAWARD_VERSION) {
            s_state = loaded;
            if (s_state.equipped_seal >= 10u && s_state.equipped_seal != 0xFFu) {
                s_state.equipped_seal = 0xFFu;
            }
            if (s_state.equipped_frame > 2u) {
                s_state.equipped_frame = 0u;
            }
            if (s_state.rng_state == 0u) {
                s_state.rng_state = (uint32_t)(esp_timer_get_time() ^ UINT64_C(0xA511E9B3)) | 1u;
            }
            return;
        }
    }

    init_defaults();
    (void)save_state();
}

void zreading_awards_get_state(zaward_state_t *out) {
    zreading_awards_init();
    if (out) *out = s_state;
}

void zreading_awards_record_reading(uint32_t seconds, uint32_t turns,
                                    uint32_t today_secs, uint32_t goal_mins,
                                    uint32_t current_streak, int local_hour) {
    zreading_awards_init();
    if (!seconds && !turns) return;

    uint32_t gained = (seconds / 60u) * 2u + (turns / 5u);
    if (gained == 0u && (seconds >= 15u || turns >= 1u)) {
        gained = 1u;
    }

    s_state.last_total_secs += seconds;
    s_state.last_total_turns += turns;
    if (current_streak > s_state.best_streak) {
        s_state.best_streak = current_streak;
    }
    if (seconds >= 60u && (local_hour >= 21 || (local_hour >= 0 && local_hour < 7))) {
        ++s_state.night_early_sessions;
    }

    uint32_t today = current_epoch_day();
    if (today > 0u) {
        if (goal_mins > 0u && today_secs >= goal_mins * 60u && s_state.last_goal_day != today) {
            s_state.last_goal_day = today;
            gained += 50u;
        }
        if (current_streak > 0u && s_state.last_streak_day != today) {
            s_state.last_streak_day = today;
            uint32_t sb = current_streak * 25u;
            if (sb > 150u) sb = 150u;
            gained += sb;
        }
    }

    s_state.ink_points += gained;
    s_state.total_xp += gained;
    (void)evaluate_all_medals();
    (void)save_state();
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
        s_state.ink_points += 50u;
        s_state.total_xp += 50u;
        changed = true;
    }

    if (evaluate_all_medals()) changed = true;
    if (changed) (void)save_state();
}

bool zreading_awards_pull_blind_bag(zaward_pull_result_t *out) {
    zreading_awards_init();
    if (out) memset(out, 0, sizeof(*out));
    if (s_state.ink_points < ZAWARD_PULL_COST) {
        if (out) out->remaining_points = s_state.ink_points;
        return false;
    }

    s_state.ink_points -= ZAWARD_PULL_COST;
    ++s_state.total_pulls;
    ++s_state.pity_sr;
    ++s_state.pity_ssr;

    zaward_rarity_t rolled = ZAWARD_N;
    if (s_state.pity_ssr >= ZAWARD_PITY_SSR) {
        rolled = ZAWARD_SSR;
    } else if (s_state.pity_sr >= ZAWARD_PITY_SR) {
        rolled = ((next_u32() % 100u) < 20u) ? ZAWARD_SSR : ZAWARD_SR;
    } else {
        uint32_t roll = next_u32() % 100u;
        if (roll < 4u) rolled = ZAWARD_SSR;
        else if (roll < 17u) rolled = ZAWARD_SR;
        else if (roll < 45u) rolled = ZAWARD_R;
        else rolled = ZAWARD_N;
    }

    if (rolled == ZAWARD_SSR) {
        s_state.pity_ssr = 0u;
        s_state.pity_sr = 0u;
    } else if (rolled == ZAWARD_SR) {
        s_state.pity_sr = 0u;
    }

    uint8_t pool[ZAWARD_RELIC_COUNT];
    uint8_t pool_n = 0u;
    for (uint8_t i = 0; i < ZAWARD_RELIC_COUNT; ++i) {
        if (s_relics[i].rarity == rolled) pool[pool_n++] = i;
    }
    uint8_t picked = pool_n ? pool[next_u32() % pool_n] : 0u;

    bool is_new = (s_state.relic_stars[picked] == 0u);
    uint32_t refund = 0u;
    if (is_new) {
        s_state.relic_stars[picked] = 1u;
        if (s_relics[picked].kind == ZAWARD_KIND_SEAL && s_state.equipped_seal == 0xFFu) {
            s_state.equipped_seal = picked;
        }
    } else {
        if (s_state.relic_stars[picked] < 5u) ++s_state.relic_stars[picked];
        refund = ZAWARD_DUP_REFUND;
        s_state.ink_points += refund;
        s_state.total_xp += 15u;
    }

    (void)evaluate_all_medals();
    (void)save_state();

    if (out) {
        out->ok = true;
        out->relic_id = picked;
        out->rarity = s_relics[picked].rarity;
        out->is_new = is_new;
        out->new_stars = s_state.relic_stars[picked];
        out->refund_points = refund;
        out->remaining_points = s_state.ink_points;
    }
    return true;
}

bool zreading_awards_equip_relic(uint8_t relic_id) {
    zreading_awards_init();
    if (relic_id >= ZAWARD_RELIC_COUNT) return false;
    if (s_state.relic_stars[relic_id] == 0u) return false;

    if (s_relics[relic_id].kind == ZAWARD_KIND_SEAL) {
        s_state.equipped_seal = relic_id;
    } else {
        if (relic_id == 10u) s_state.equipped_frame = 1u;
        else if (relic_id == 11u) s_state.equipped_frame = 2u;
    }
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
    return (relic_id < ZAWARD_RELIC_COUNT) ? s_relics[relic_id].name : "Ấn Ký";
}

const char *zreading_awards_relic_desc(uint8_t relic_id) {
    return (relic_id < ZAWARD_RELIC_COUNT) ? s_relics[relic_id].desc : "";
}

zaward_rarity_t zreading_awards_relic_rarity(uint8_t relic_id) {
    return (relic_id < ZAWARD_RELIC_COUNT) ? s_relics[relic_id].rarity : ZAWARD_N;
}

zaward_relic_kind_t zreading_awards_relic_kind(uint8_t relic_id) {
    return (relic_id < ZAWARD_RELIC_COUNT) ? s_relics[relic_id].kind : ZAWARD_KIND_SEAL;
}

const char *zreading_awards_rarity_label(zaward_rarity_t rarity) {
    switch (rarity) {
        case ZAWARD_SSR: return "SSR · Cực Hiếm";
        case ZAWARD_SR:  return "SR · Tinh Tuyển";
        case ZAWARD_R:   return "R · Hiếm";
        default:         return "N · Thường";
    }
}

const char *zreading_awards_medal_name(uint8_t medal_id) {
    return (medal_id < ZAWARD_MEDAL_COUNT) ? s_medal_names[medal_id] : "Huy Chương";
}

const char *zreading_awards_medal_tier_name(uint8_t tier) {
    switch (tier) {
        case 1u: return "Đồng";
        case 2u: return "Bạc";
        case 3u: return "Vàng";
        case 4u: return "Bạch Kim";
        default: return "Chưa mở";
    }
}

uint32_t zreading_awards_medal_target(uint8_t medal_id, uint8_t next_tier) {
    if (medal_id >= ZAWARD_MEDAL_COUNT || next_tier < 1u || next_tier > 4u) return 1u;
    return s_medal_targets[medal_id][next_tier - 1u];
}

uint32_t zreading_awards_medal_value(const zaward_state_t *st, uint8_t medal_id) {
    if (!st) return 0u;
    switch (medal_id) {
        case 0u: return st->best_streak;
        case 1u: return st->last_total_turns;
        case 2u: return st->last_total_secs / 60u;
        case 3u: return st->last_book_count;
        case 4u: return st->night_early_sessions;
        case 5u: return st->total_pulls;
        default: return 0u;
    }
}

uint32_t zreading_awards_medal_reward(uint8_t tier) {
    return (tier >= 1u && tier <= 4u) ? s_tier_rewards[tier - 1u] : 0u;
}

uint32_t zreading_awards_total_medals_unlocked(const zaward_state_t *st) {
    if (!st) return 0u;
    uint32_t sum = 0u;
    for (uint8_t i = 0; i < ZAWARD_MEDAL_COUNT; ++i) {
        uint8_t t = st->medal_tiers[i];
        if (t > 4u) t = 4u;
        sum += t;
    }
    return sum;
}

uint32_t zreading_awards_total_relics_owned(const zaward_state_t *st) {
    if (!st) return 0u;
    uint32_t cnt = 0u;
    for (uint8_t i = 0; i < ZAWARD_RELIC_COUNT; ++i) {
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
    uint32_t best_pct = 0u;
    int best_id = -1;
    uint8_t best_tier = 1u;
    uint32_t best_cur = 0u, best_tgt = 1u;

    for (uint8_t m = 0; m < ZAWARD_MEDAL_COUNT; ++m) {
        uint8_t t = st->medal_tiers[m];
        if (t >= 4u) continue;
        uint8_t nt = (uint8_t)(t + 1u);
        uint32_t cur = zreading_awards_medal_value(st, m);
        uint32_t tgt = zreading_awards_medal_target(m, nt);
        uint32_t pct = tgt ? (cur * 1000u / tgt) : 0u;
        if (best_id < 0 || pct > best_pct) {
            best_id = m;
            best_tier = nt;
            best_cur = cur;
            best_tgt = tgt;
            best_pct = pct;
        }
    }

    if (best_id < 0) return false;
    if (out_medal_id) *out_medal_id = (uint8_t)best_id;
    if (out_next_tier) *out_next_tier = best_tier;
    if (out_cur) *out_cur = best_cur;
    if (out_target) *out_target = best_tgt;
    return true;
}
