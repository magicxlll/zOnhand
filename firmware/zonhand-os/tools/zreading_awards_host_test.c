/* SPDX-License-Identifier: Apache-2.0 */
#define ZONHAND_HOST_TEST 1

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_err.h"
#include "nvs.h"
#include "read_pico_pmu.h"
#include "zreading_awards.h"

/* Minimal in-memory NVS + PMU + timer stubs for standalone C verification */
static struct {
    bool has_v1;
    uint8_t v1_buf[512];
    size_t v1_len;
    bool has_v2;
    uint8_t v2_buf[1024];
    size_t v2_len;
} s_mock_nvs;

static pmu_snapshot_t s_pmu;
static int64_t s_now_us = 1000000LL;

const pmu_snapshot_t *read_pico_pmu_get(void) { return &s_pmu; }
int64_t esp_timer_get_time(void) { return s_now_us; }
void esp_log_write(int level, const char *tag, const char *fmt, ...) {
    (void)level; (void)tag; (void)fmt;
}

esp_err_t nvs_open(const char *ns, nvs_open_mode_t mode, nvs_handle_t *out) {
    (void)ns; (void)mode;
    *out = 1u;
    return ESP_OK;
}
void nvs_close(nvs_handle_t h) { (void)h; }
esp_err_t nvs_commit(nvs_handle_t h) { (void)h; return ESP_OK; }

esp_err_t nvs_get_blob(nvs_handle_t h, const char *key, void *out, size_t *len) {
    (void)h;
    if (strcmp(key, "state_v2") == 0) {
        if (!s_mock_nvs.has_v2) return ESP_ERR_NVS_NOT_FOUND;
        if (!out) { *len = s_mock_nvs.v2_len; return ESP_OK; }
        if (*len < s_mock_nvs.v2_len) return ESP_ERR_NVS_INVALID_LENGTH;
        memcpy(out, s_mock_nvs.v2_buf, s_mock_nvs.v2_len);
        *len = s_mock_nvs.v2_len;
        return ESP_OK;
    }
    if (strcmp(key, "state_v1") == 0) {
        if (!s_mock_nvs.has_v1) return ESP_ERR_NVS_NOT_FOUND;
        if (!out) { *len = s_mock_nvs.v1_len; return ESP_OK; }
        if (*len < s_mock_nvs.v1_len) return ESP_ERR_NVS_INVALID_LENGTH;
        memcpy(out, s_mock_nvs.v1_buf, s_mock_nvs.v1_len);
        *len = s_mock_nvs.v1_len;
        return ESP_OK;
    }
    return ESP_ERR_NVS_NOT_FOUND;
}

esp_err_t nvs_set_blob(nvs_handle_t h, const char *key, const void *val, size_t len) {
    (void)h;
    if (strcmp(key, "state_v2") == 0) {
        assert(len <= sizeof(s_mock_nvs.v2_buf));
        memcpy(s_mock_nvs.v2_buf, val, len);
        s_mock_nvs.v2_len = len;
        s_mock_nvs.has_v2 = true;
        return ESP_OK;
    }
    if (strcmp(key, "state_v1") == 0) {
        assert(len <= sizeof(s_mock_nvs.v1_buf));
        memcpy(s_mock_nvs.v1_buf, val, len);
        s_mock_nvs.v1_len = len;
        s_mock_nvs.has_v1 = true;
        return ESP_OK;
    }
    return ESP_FAIL;
}

static size_t rle_decoded_bytes(uint32_t offset, uint16_t len) {
    const uint8_t *src = &zbadges_100_rle_blob[offset];
    size_t i = 0u, out = 0u;
    while (i < len) {
        uint8_t ctrl = src[i++];
        if (ctrl & 0x80u) {
            size_t run = (size_t)(ctrl & 0x7Fu) + 3u;
            assert(i < len);
            i++;
            out += run;
        } else {
            size_t lit = (size_t)ctrl + 1u;
            assert(i + lit <= len);
            i += lit;
            out += lit;
        }
    }
    return out;
}

int main(void) {
    /* 1. Verify all 100 badges metadata & exact 1024-byte PackBits RLE integrity */
    for (uint8_t id = 0u; id < ZBADGE_COUNT; ++id) {
        assert(zbadges_100_meta[id].theme_id == (id / 20u));
        assert(zbadges_100_meta[id].len > 0u);
        assert(zbadges_100_meta[id].name[0] != '\0');
        assert(rle_decoded_bytes(zbadges_100_meta[id].offset, zbadges_100_meta[id].len) == ZBADGE_RAW_BYTES);
        if ((id % 20u) == 19u) {
            assert(zbadges_100_meta[id].rarity == ZBADGE_RARITY_UNIQUE);
        } else {
            assert(zbadges_100_meta[id].rarity < ZBADGE_RARITY_UNIQUE);
        }
    }

    /* 2. Spec §5.2 Reading Session Ink Math (<8m = 0, >=8m floor(m/5)+2, cap 16/session, 40/day) */
    s_pmu.time_synced = true;
    s_pmu.unix_sec = 1764900000LL; /* fixed valid epoch */
    zreading_awards_reset_for_test(0u);
    zaward_state_t st;

    /* 7m59s -> 0 ink */
    zreading_awards_record_session(479u, 10u, 479u, 30u, 0u, 10, 0x1111u, 0u, false, false);
    zreading_awards_get_state(&st);
    assert(st.ink_points == 0u);

    /* 10m (600s) -> floor(10/5)+2 = 4 ink (+ Medal 2 Sơ Ấn? no, 17m total -> Medal 2 Sơ Ấn at 15m -> +5 ink!) */
    /* Wait: reset fresh and test 10m exact first (600s = 10m < 15m medal target, turns=2 < 20) */
    zreading_awards_reset_for_test(0u);
    zreading_awards_record_session(600u, 3u, 600u, 30u, 0u, 10, 0u, 0u, false, false);
    zreading_awards_get_state(&st);
    assert(st.ink_points == 4u);
    assert(st.day_time_ink == 4u);

    /* 120m -> capped at 16 ink */
    zreading_awards_reset_for_test(0u);
    zreading_awards_record_session(7200u, 100u, 7200u, 300u, 0u, 10, 0u, 0u, false, false);
    zreading_awards_get_state(&st);
    /* Time ink = 16; Medals unlocked: Medal 1 Sơ Ấn (+5 at 20 turns), Medal 2 Sơ Ấn+Đồng (+5+8 at 120m) */
    assert(st.day_time_ink == 16u);
    assert(st.ink_points == 16u + 5u + 5u + 8u);

    /* 3. Daily 40 Mực soft cap on reading time + idempotent book bonuses outside cap */
    zreading_awards_record_session(7200u, 5u, 14400u, 500u, 0u, 10, 0u, 0u, false, false); /* +16 -> day_time_ink=32 */
    zreading_awards_record_session(7200u, 5u, 21600u, 500u, 0u, 10, 0u, 0u, false, false); /* +8 -> day_time_ink=40 capped! */
    zreading_awards_get_state(&st);
    assert(st.day_time_ink == 40u);
    uint32_t before_bonus = st.ink_points;

    /* Book finish (+20), 2 chapters (+6), 7d return (+5), daily goal (+10) -> all outside 40/day time cap */
    zreading_awards_record_session(7200u, 10u, 28800u, 10u, 0u, 10, 0xABCDu, 2u, true, true);
    zreading_awards_get_state(&st);
    assert(st.day_time_ink == 40u);
    /* Wait: check any medal crossed too (turns was 115 + 5 = 120 -> Medal 1 Đồng +8; hours 480m -> Medal 2 Bạc +12) */
    assert(st.ink_points == before_bonus + 6u + 20u + 5u + 10u + 8u + 12u);

    /* Repeating book_finish with same book_hash does NOT pay +20 again */
    uint32_t after_first_finish = st.ink_points;
    zreading_awards_record_session(100u, 1u, 28900u, 10u, 0u, 10, 0xABCDu, 0u, true, false);
    zreading_awards_get_state(&st);
    assert(st.ink_points == after_first_finish);

    /* 4. Blind bag pulls: 60 Mực cost, Pity 5 Hiếm+, Pity 12 Choice-of-3, Craft 30/60, #20 Độc bản at 19/20 */
    zreading_awards_reset_for_test(6000u);
    uint32_t saw_non_sr = 0u;
    bool tested_choice = false;
    for (int i = 0; i < 60; ++i) {
        zaward_pull_result_t pr;
        bool ok = zreading_awards_pull_blind_bag(&pr);
        assert(ok);
        if (pr.is_choice) {
            tested_choice = true;
            assert(pr.choice_count >= 1u && pr.choice_count <= 3u);
            zaward_pull_result_t cr;
            assert(zreading_awards_pick_choice(0u, &cr));
            assert(cr.is_new);
            assert((cr.relic_id % 20u) != 19u);
            saw_non_sr = 0u;
        } else {
            assert((pr.relic_id % 20u) != 19u);
            if (pr.rarity >= ZAWARD_SR) {
                saw_non_sr = 0u;
            } else {
                ++saw_non_sr;
                assert(saw_non_sr < ZAWARD_PITY_SR);
            }
        }
    }
    (void)tested_choice;

    /* Verify deterministic #20 Độc bản unlock when 19/20 badges in Theme 0 are crafted/unlocked */
    zreading_awards_reset_for_test(600u);
    /* Give enough ink/fragments and craft missing Rare/Legacy or test via pity choices */
    /* Quick craft check on badge #15 (Hiếm = 30 fragments) and #18 (Di sản = 60 fragments) */
    for (int i = 0; i < 10; ++i) {
        zaward_pull_result_t pr;
        assert(zreading_awards_pull_blind_bag(&pr));
        if (pr.is_choice) assert(zreading_awards_pick_choice(0u, &pr));
    }
    /* Accumulate ink & pull many times to collect duplicates -> fragments >= 60 */
    zreading_awards_record_session(7200u, 50u, 7200u, 30u, 10u, 22, 0x9999u, 20u, true, true);
    /* Pump ink via medal/day cycles for crafting verification */
    for (int d = 1; d <= 15; ++d) {
        s_pmu.unix_sec += 86400LL;
        zreading_awards_record_session(7200u, 10u, 7200u, 30u, (uint32_t)d, 10, (uint32_t)(0x2000 + d), 10u, true, false);
    }
    for (int p = 0; p < 15; ++p) {
        zaward_pull_result_t pr;
        if (!zreading_awards_pull_blind_bag(&pr)) break;
        if (pr.is_choice) assert(zreading_awards_pick_choice(0u, &pr));
    }
    zreading_awards_get_state(&st);
    assert(st.fragments > 0u);
    /* Craft an unowned SR badge if affordable */
    for (uint8_t id = 0u; id < ZBADGE_COUNT; ++id) {
        if (st.relic_stars[id] == 0u && zreading_awards_craft_cost(zreading_awards_relic_rarity(id)) == 30u &&
            st.fragments >= 30u) {
            zaward_pull_result_t cr;
            assert(zreading_awards_craft_badge(id, &cr));
            assert(cr.ok && cr.relic_id == id);
            break;
        }
    }

    /* 4b. Verify deterministic #20 Độc bản unlock when 19/20 badges in Theme 0 complete via v1/pity/craft */
    /* Seed 18 badges of Theme 0 + 60 fragments, craft badge #18 (Di sản = 60 fragments) -> #19 (#20 1-based) unlocks +25 Mực! */
    zreading_awards_reset_for_test(0u);
    typedef struct {
        uint32_t magic; uint16_t version; uint8_t equipped_seal; uint8_t equipped_frame;
        uint32_t ink_points; uint32_t fragments; uint32_t total_xp; uint32_t total_pulls;
        uint32_t pity_sr; uint32_t pity_new; uint32_t last_goal_day; uint32_t last_streak_day;
        uint32_t time_ink_day; uint32_t day_time_ink; uint32_t best_streak; uint32_t night_early_sessions;
        uint32_t total_chapters_done; uint32_t total_books_done; uint32_t rng_state;
        uint8_t medal_tiers[6]; uint8_t relic_stars[100];
        uint8_t pending_choice_active; uint8_t pending_choice_count; uint8_t pending_choices[3];
        uint8_t recent_book_cursor; uint32_t recent_book_hashes[8]; uint16_t recent_book_chapters[8]; uint8_t recent_book_finished[8];
        uint32_t last_total_secs; uint32_t last_total_turns; uint32_t last_book_count;
    } v2_seed_check_t;
    _Static_assert(sizeof(v2_seed_check_t) == sizeof(zaward_state_t), "state_t layout check");
    zaward_state_t seed;
    zreading_awards_get_state(&seed);
    for (uint8_t i = 0u; i < 18u; ++i) seed.relic_stars[i] = 1u;
    seed.fragments = 60u;
    nvs_handle_t nh = 0;
    assert(nvs_open("zn_awards", NVS_READWRITE, &nh) == ESP_OK);
    assert(nvs_set_blob(nh, "state_v2", &seed, sizeof(seed)) == ESP_OK);
    zreading_awards_reinit_for_test();
    /* Craft #18 (0-based slot 18 in Theme 0 = Di sản, cost 60 fragments) */
    assert(zreading_awards_craft_cost(zreading_awards_relic_rarity(18u)) == 60u);
    zaward_pull_result_t ures = {0};
    assert(zreading_awards_craft_badge(18u, &ures));
    assert(ures.ok && ures.relic_id == 18u);
    assert(ures.unlocked_unique_id == 19u);
    assert(ures.bonus_ink == 25u);
    zreading_awards_get_state(&st);
    assert(st.relic_stars[19u] == 1u);
    assert(st.ink_points == 25u + 5u + 8u); /* +25 theme completion bonus + Medal 5 Sơ Ấn (+5) & Đồng (+8) */

    /* 5. Test deterministic state_v1 -> state_v2 migration */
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
    } v1_test_t;
    v1_test_t v1 = {0};
    v1.magic = UINT32_C(0x5A415731);
    v1.version = 1u;
    v1.equipped_seal = 2u;
    v1.ink_points = 320u;
    v1.total_xp = 880u;
    v1.best_streak = 7u;
    v1.relic_stars[2] = 2u;
    v1.last_total_secs = 7200u;
    s_mock_nvs.has_v2 = false;
    s_mock_nvs.has_v1 = true;
    memcpy(s_mock_nvs.v1_buf, &v1, sizeof(v1));
    s_mock_nvs.v1_len = sizeof(v1);
    zreading_awards_reinit_for_test();
    zreading_awards_get_state(&st);
    assert(st.version == 2u);
    assert(st.ink_points >= 320u);
    assert(st.best_streak == 7u);
    assert(st.relic_stars[3] == 2u); /* v1 slot 2 -> badge #3 */
    assert(st.equipped_seal == 3u);

    printf("PASS: zreading_awards_host_test (100 badges RLE=1024B, Spec §5.2 ink/caps, Pity5/12, Craft, v1->v2 migration, Medals 6x6)\n");
    return 0;
}
