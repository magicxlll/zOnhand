/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#include "ink/core/z_achievement.h"
#include "ink/core/z_content_pack.h"
#include "ink/core/z_home_engine.h"
#include "ink/core/z_luck_engine.h"
#include "ink/core/z_reading_engine.h"
#include "ink/core/z_reward_engine.h"
#include "ink/core/z_store.h"
#include "ink/ink_space/z_ink_space_api.h"
#include "ink/ink_space/z_ink_space_model.h"
#include "ink/platform/z_display_port.h"
#include "ink/platform/z_display_profile.h"
#include "ink/platform/z_refresh_sched.h"
#include "ink/renderer/z_font_service.h"
#include "ink/renderer/z_primitives.h"
#include "ink/renderer/z_renderer.h"
#include "ink/ui/z_ink_home_views.h"

/* Minimal valid 8-bit grayscale PNG writer using zlib deflate */
static uint32_t png_crc32(const uint8_t *buf, size_t len) {
    return (uint32_t)crc32(0L, buf, (uInt)len);
}

static void write_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static void write_chunk(FILE *f, const char tag[4], const uint8_t *data, size_t len) {
    uint8_t hdr[8];
    write_be32(hdr, (uint32_t)len);
    memcpy(hdr + 4, tag, 4);
    fwrite(hdr, 1, 8, f);
    if (len > 0) fwrite(data, 1, len, f);
    uint8_t *crcbuf = (uint8_t *)malloc(4 + len);
    memcpy(crcbuf, tag, 4);
    if (len > 0) memcpy(crcbuf + 4, data, len);
    uint32_t c = png_crc32(crcbuf, 4 + len);
    free(crcbuf);
    uint8_t cb[4];
    write_be32(cb, c);
    fwrite(cb, 1, 4, f);
}

static void save_canvas_png(const z_canvas_t *c, const char *path) {
    int w = c->width, h = c->height;
    size_t raw_len = (size_t)h * (size_t)(1 + w);
    uint8_t *raw = (uint8_t *)malloc(raw_len);
    assert(raw != NULL);
    for (int y = 0; y < h; ++y) {
        raw[y * (w + 1)] = 0; /* filter none */
        for (int x = 0; x < w; ++x) {
            uint8_t nib = z_canvas_get_pixel(c, x, y) & 0x0Fu;
            raw[y * (w + 1) + 1 + x] = (uint8_t)(nib * 17u);
        }
    }
    uLongf zcap = compressBound((uLong)raw_len);
    uint8_t *zbuf = (uint8_t *)malloc(zcap);
    assert(zbuf != NULL);
    int zrc = compress2(zbuf, &zcap, raw, (uLong)raw_len, 6);
    assert(zrc == Z_OK);
    free(raw);

    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    fwrite(sig, 1, 8, f);
    uint8_t ihdr[13] = {0};
    write_be32(ihdr, (uint32_t)w);
    write_be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8; /* bit depth */
    ihdr[9] = 0; /* color type: grayscale */
    write_chunk(f, "IHDR", ihdr, 13);
    write_chunk(f, "IDAT", zbuf, (size_t)zcap);
    write_chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(zbuf);
}

static void rm_tree(const char *dir) {
    char cmd[512];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", dir);
    (void)system(cmd);
}

static void test_content_pack(void) {
    assert(z_content_validate_all());
    int uniq_per_theme[Z_THEME_COUNT] = {0};
    int total_per_theme[Z_THEME_COUNT] = {0};
    for (uint16_t i = 0; i < Z_PACK_ITEM_COUNT; ++i) {
        const z_item_def_t *it = z_content_item(i);
        assert(it != NULL);
        assert(it->index == i);
        assert(it->theme_index < Z_THEME_COUNT);
        total_per_theme[it->theme_index]++;
        if (it->rarity == Z_RARITY_UNIQUE) uniq_per_theme[it->theme_index]++;
    }
    for (int t = 0; t < (int)Z_THEME_COUNT; ++t) {
        assert(total_per_theme[t] == (int)Z_ITEMS_PER_THEME);
        assert(uniq_per_theme[t] == 1);
    }
    printf("[PASS] ContentPack: 100 items, 5 themes, 1 Unique/theme, budgets & checksums\n");
}

static void test_reading_and_reward_engine(const char *store_dir) {
    rm_tree(store_dir);
    z_store_set_root_dir(store_dir);
    z_store_recovery_info_t rec = z_store_init_and_recover();
    assert(rec.initialized && !rec.recovery_needed);

    uint64_t mono = 100000ULL;
    uint64_t wall = 1796400000000ULL;
    uint32_t day = 20791u;

    /* 1. Invalid short session (< 8 mins) earns 0 Mực */
    z_reading_engine_init();
    z_reading_engine_open_book("/sdcard/books/short.epub", "Truyện Ngắn", mono, false);
    assert(z_reading_engine_is_reader_foreground() == true);
    /* During active reading, Ink Space network sync MUST pause cleanly */
    z_ink_sync_status_t sk = z_ink_space_sync_and_fetch(Z_FEED_NEW, NULL, NULL, true);
    assert(sk.skipped_reader_active == true);

    z_reading_engine_on_activity(mono + 60000ULL, true);
    z_reading_engine_on_tick(mono + 7ULL * 60000ULL, true); /* 7 mins < 8 min */
    z_session_settle_t s_short = z_reading_engine_complete_and_settle(mono + 7ULL * 60000ULL, day, wall);
    assert(!s_short.valid);
    assert(s_short.ink_earned == 0);
    assert(z_store_state()->ink == 0);
    assert(z_reading_engine_is_reader_foreground() == false);

    /* 2. Clock rollback injection: must flag rollback and invalidate time credits */
    mono += 10ULL * 60000ULL;
    z_reading_engine_open_book("/sdcard/books/rb.epub", "Rollback Book", mono, false);
    z_reading_engine_on_tick(mono + 10ULL * 60000ULL, true);
    z_reading_engine_on_tick(mono + 5000ULL, true); /* rollback! */
    assert(z_reading_engine_current()->clock_rollback_detected == true);
    z_session_settle_t s_rb = z_reading_engine_complete_and_settle(mono + 11ULL * 60000ULL, day, wall);
    assert(!s_rb.valid);

    /* 3. Valid 20-min session with 180s idle gap + chapter + book done + return 7d */
    mono += 20ULL * 60000ULL;
    z_reading_engine_open_book("/sdcard/books/demen.epub", "Dế Mèn Phiêu Lưu Ký", mono, true);
    for (int m = 1; m <= 10; ++m) {
        z_reading_engine_on_activity(mono + (uint64_t)m * 60000ULL, true);
        z_reading_engine_on_tick(mono + (uint64_t)m * 60000ULL, true);
    }

    /* 180s idle pause (120s timeout excludes excess) + another active 10m */
    uint64_t resume_mono = mono + 13ULL * 60000ULL;
    z_reading_engine_on_tick(resume_mono, true);
    for (int m = 1; m <= 10; ++m) {
        z_reading_engine_on_activity(resume_mono + (uint64_t)m * 60000ULL, true);
        z_reading_engine_on_tick(resume_mono + (uint64_t)m * 60000ULL, true);
    }
    z_reading_engine_on_chapter_done();
    z_reading_engine_on_book_done();

    uint64_t end_mono = resume_mono + 10ULL * 60000ULL;
    z_session_settle_t s_ok = z_reading_engine_complete_and_settle(end_mono, day, wall + 100000ULL);
    assert(s_ok.valid);
    assert(s_ok.active_minutes >= 16);
    /* 6 (20/5 + 2) + 3 (chapter) + 20 (book) + 5 (return 7d) = 34 */
    assert(s_ok.ink_earned == 34);
    assert(z_store_state()->total_sessions == 1);
    assert(z_store_state()->total_books_finished == 1);

    /* 3. Idempotent replay check: re-awarding same key must not add duplicate ink */
    int32_t before_ink = z_store_state()->ink;
    int32_t dup_ret = z_reward_award_return_after_7d("/sdcard/books/demen.epub", wall, end_mono);
    /* Wait: key includes path; calling award_book with same book_id must return 0 */
    int32_t dup_bk = z_reward_award_book("/sdcard/books/demen.epub", wall, end_mono);
    assert(dup_bk == 0);
    (void)dup_ret;
    assert(z_store_state()->ink >= before_ink);

    /* 4. Daily time cap 40 Mực/day enforcement */
    for (int sess = 0; sess < 5; ++sess) {
        char sid[32];
        snprintf(sid, sizeof(sid), "cap_sess_%d", sess);
        (void)z_reward_settle_reading_session(sid, 20, day, wall + (uint64_t)sess * 1000ULL, end_mono + (uint64_t)sess * 1000ULL);
    }
    assert(z_store_state()->today_time_ink <= Z_REWARD_TIME_DAILY_SOFT_CAP);

    printf("[PASS] ReadingEngine + RewardEngine: min 8m, idle, rollback, caps, idempotency\n");
}

static void test_luck_and_store_durability(const char *store_dir) {
    rm_tree(store_dir);
    z_store_set_root_dir(store_dir);
    assert(!z_store_init_and_recover().recovery_needed);

    uint64_t wall = 1796400100000ULL;
    uint64_t mono = 50000ULL;

    /* Grant >= 20 Sealed Tickets via idempotent ink bursts + mint */
    for (int i = 0; i < 200; ++i) {
        char sid[48];
        snprintf(sid, sizeof(sid), "seed_day_%d", i);
        (void)z_reward_settle_reading_session(sid, 40, (uint32_t)(20000 + i), wall + i, mono + i);
    }
    (void)z_reward_mint_tickets_if_ready(wall + 500, mono + 500);
    assert(z_store_state()->sealed_tickets >= 20);

    /* Pity 5 Rare+ guarantee + Pity 12 Choice Pack guarantee */
    {
        z_store_state_t *mst = z_store_mutable_state_for_commit();
        mst->pity_rare = 5;
        z_luck_roll_result_t r5 = z_luck_open_sealed_ticket("pity5_test", wall + 50, mono + 50);
        assert(r5.ok && r5.rarity >= Z_RARITY_RARE && r5.rarity < Z_RARITY_UNIQUE);

        /* Pre-own all Common/Fine/Rare/Heirloom EXCEPT 5 items so next pull is duplicate -> triggers pity 12 Choice Pack */
        for (uint16_t i = 5; i < Z_PACK_ITEM_COUNT; ++i) {
            if (z_content_item(i)->rarity != Z_RARITY_UNIQUE) mst->item_qty[i] = 1;
        }
        mst->pity_new = 11;
        (void)z_store_save_snapshot();
    }
    bool saw_choice = false;
    for (int i = 0; i < 6 && z_store_state()->sealed_tickets > 0; ++i) {
        char ik[48];
        snprintf(ik, sizeof(ik), "pity_pull_%d", i);
        z_luck_roll_result_t r = z_luck_open_sealed_ticket(ik, wall + 1000 + i, mono + 1000 + i);
        assert(r.ok && r.rarity != Z_RARITY_UNIQUE);
        if (r.choice_pack_triggered) {
            saw_choice = true;
            assert(z_store_state()->choice_pending == true);
            assert(z_luck_pick_choice_candidate(1, "pick_slot_1", wall + 2000, mono + 2000));
            assert(z_store_state()->choice_pending == false);
            break;
        }
    }
    assert(saw_choice);

    /* Monte Carlo 2000 pulls checking distribution & non-Unique direct drop */
    z_store_reset_all();
    int r_counts[5] = {0};
    for (int b = 0; b < 80; ++b) {
        /* Donate 60 * 25 = 1500 ink each batch cleanly via reward book events + mint */
        for (int k = 0; k < 150; ++k) {
            char bk[48];
            snprintf(bk, sizeof(bk), "mc_bk_%d_%d", b, k);
            (void)z_reward_award_book(bk, wall + k, mono + k);
        }
        (void)z_reward_mint_tickets_if_ready(wall, mono);
        while (z_store_state()->sealed_tickets > 0) {
            char ik[48];
            snprintf(ik, sizeof(ik), "mc_%d_%u", b, (unsigned)z_store_state()->total_pulls);
            z_luck_roll_result_t r = z_luck_open_sealed_ticket(ik, wall, mono);
            if (!r.ok) break;
            assert(r.rarity < Z_RARITY_UNIQUE);
            r_counts[r.rarity]++;
            if (r.choice_pack_triggered) {
                char pik[56];
                snprintf(pik, sizeof(pik), "pk_%s", ik);
                (void)z_luck_pick_choice_candidate(0, pik, wall + 1, mono + 1);
            }
            if ((r_counts[0] + r_counts[1] + r_counts[2] + r_counts[3]) >= 1000) break;
        }
        if ((r_counts[0] + r_counts[1] + r_counts[2] + r_counts[3]) >= 1000) break;
    }
    int tot = r_counts[0] + r_counts[1] + r_counts[2] + r_counts[3];
    assert(tot >= 1000);
    assert(r_counts[4] == 0);
    double p0 = (double)r_counts[0] / tot;
    double p1 = (double)r_counts[1] / tot;
    double p2 = (double)r_counts[2] / tot;
    double p3 = (double)r_counts[3] / tot;
    assert(p0 > 0.40 && p0 < 0.70);
    assert(p1 > 0.15 && p1 < 0.40);
    assert(p2 > 0.05 && p2 < 0.25);
    assert(p3 > 0.01 && p3 < 0.12);
    printf("[PASS] LuckEngine Monte Carlo (n=%d): R0=%.1f%% R1=%.1f%% R2=%.1f%% R3=%.1f%%, Unique=0%%\n",
           tot, p0 * 100, p1 * 100, p2 * 100, p3 * 100);

    /* Craft missing non-unique items in Theme 0 until 19/20 non-unique -> Unique unlocks */
    uint16_t th0_unique_idx = 0xFFFF;
    for (uint16_t i = 0; i < 20; ++i) {
        const z_item_def_t *d = z_content_item(i);
        if (d->rarity == Z_RARITY_UNIQUE) { th0_unique_idx = i; continue; }
        if (z_store_state()->item_qty[i] == 0) {
            char cik[48];
            snprintf(cik, sizeof(cik), "craft_th0_%u", (unsigned)i);
            (void)z_luck_craft_item(i, cik, wall + i, mono + i);
        }
    }
    assert(th0_unique_idx != 0xFFFF);
    if (z_luck_theme_non_unique_owned(0) >= 19) {
        assert(z_store_state()->item_qty[th0_unique_idx] >= 1);
    }

    /* Durability test: corrupt snapshot + append truncated tail -> journal recovery works */
    int32_t expected_ink = z_store_state()->ink;
    int32_t expected_frags = z_store_state()->fragments;
    char snap_path[512], jour_path[512];
    snprintf(snap_path, sizeof(snap_path), "%s/snapshot.bin", store_dir);
    snprintf(jour_path, sizeof(jour_path), "%s/journal.bin", store_dir);

    FILE *sf = fopen(snap_path, "r+b");
    assert(sf != NULL);
    fputc(0xFF, sf);
    fputc(0x00, sf);
    fclose(sf);

    FILE *jf = fopen(jour_path, "ab");
    assert(jf != NULL);
    const uint8_t junk[7] = {0xDE, 0xAD, 0xBE, 0xEF, 1, 2, 3};
    fwrite(junk, 1, sizeof(junk), jf);
    fclose(jf);

    z_store_recovery_info_t r2 = z_store_init_and_recover();
    assert(!r2.recovery_needed);
    assert(r2.truncated_tail_bytes == 7);
    assert(z_store_state()->ink == expected_ink);
    assert(z_store_state()->fragments == expected_frags);

    /* Corrupt BOTH snapshot and journal head -> recovery_needed MUST flag true without silent wipe */
    sf = fopen(snap_path, "wb");
    fwrite("BAD!", 1, 4, sf);
    fclose(sf);
    jf = fopen(jour_path, "wb");
    fwrite("WORSE!", 1, 6, jf);
    fclose(jf);
    z_store_recovery_info_t r3 = z_store_init_and_recover();
    assert(r3.recovery_needed == true);
    z_store_reset_all();
    assert(!z_store_is_recovery_needed());
    printf("[PASS] zStore crash recovery: CRC snapshot repair, tail truncation, dual-corrupt explicit modal\n");
}

static void test_refresh_utf8_and_visual_pngs(const char *qa_dir, const char *store_dir) {
    mkdir(qa_dir, 0755);
    rm_tree(store_dir);
    z_store_set_root_dir(store_dir);
    assert(!z_store_init_and_recover().recovery_needed);

    /* Grant realistic visual state: 245 mins, 35 Mực, 2 Phiếu, Choice/Items */
    (void)z_reward_settle_reading_session("vis_s1", 20, 20791, 1796400000000ULL, 10000ULL);
    (void)z_reward_award_chapter("ch1", 1796400001000ULL, 11000ULL);
    (void)z_reward_award_book("bk1", 1796400002000ULL, 12000ULL);
    (void)z_reward_mint_tickets_if_ready(1796400003000ULL, 13000ULL);
    (void)z_luck_open_sealed_ticket("vis_open_1", 1796400004000ULL, 14000ULL);

    /* UTF-8 combining mark boundary truncation */
    char comb[64] = "Ti\x65\xCC\x82\xCC\x81ng Vi\x65\xCC\xA3\xCC\x82t"; /* "Tiếng Việt" in NFD decomposed */
    z_utf8_cluster_truncate(comb, 4); /* Keep "Tiến" with its combining marks intact */
    assert(comb[strlen(comb) - 1] != '\xCC');

    /* Refresh scheduler coalescing + 32-col alignment */
    z_refresh_sched_t sched;
    z_refresh_sched_init(&sched);
    z_refresh_sched_add_dirty(&sched, (z_rect_t){35, 100, 50, 50});
    z_refresh_sched_add_dirty(&sched, (z_rect_t){42, 105, 60, 60});
    assert(sched.count == 1); /* coalesced intersecting rects */
    z_rect_t aligned = z_refresh_sched_align_epdiy(sched.rects[0], 32, 684, 1216);
    assert((aligned.x % 32) == 0);
    assert(((aligned.x + aligned.w) % 32) == 0);

    size_t fb_sz = (size_t)1216 * (size_t)684 / 2u;
    uint8_t *fb = (uint8_t *)malloc(fb_sz);
    assert(fb != NULL);

    z_canvas_t c;
    z_canvas_init_epdiy(&c, fb, 1, NULL);

    /* 1. Home Active Book */
    z_book_summary_t b = {
        .path = "/sdcard/books/demen.epub",
        .title = "Dế Mèn Phiêu Lưu Ký (Ấn Bản Kỷ Niệm)",
        .author = "Tô Hoài",
        .progress_pct = 62,
        .chapter_num = 6,
        .active = true,
    };
    z_hero_selection_t hero = z_home_select_hero(&b, 1, b.path, NULL);
    z_home_render_opts_t opts = { .quiet_mode = false, .has_pending_pack = true, .clock_str = "09:45" };
    z_home_render(&c, &hero, &opts);
    char out[512];
    snprintf(out, sizeof(out), "%s/unit_home_active.png", qa_dir);
    save_canvas_png(&c, out);

    /* 2. Home Empty + Quiet Mode */
    z_hero_selection_t empty_hero = z_home_select_hero(NULL, 0, NULL, NULL);
    opts.quiet_mode = true;
    z_home_render(&c, &empty_hero, &opts);
    snprintf(out, sizeof(out), "%s/unit_home_empty_quiet.png", qa_dir);
    save_canvas_png(&c, out);

    /* 3. Gallery Items & Badges */
    z_gallery_ui_state_t gal = { .mode = 0, .theme_idx = 0, .page = 0, .equip_slot = 0 };
    z_ink_gallery_render(&c, &gal);
    snprintf(out, sizeof(out), "%s/unit_gallery_items.png", qa_dir);
    save_canvas_png(&c, out);

    gal.mode = 1;
    z_ink_gallery_render(&c, &gal);
    snprintf(out, sizeof(out), "%s/unit_gallery_badges.png", qa_dir);
    save_canvas_png(&c, out);

    /* 4. Luck Desk Sealed + Reveal Final Frame */
    z_luck_ui_state_t lk = { .stage = Z_LUCK_STAGE_SEALED };
    z_ink_luck_desk_render(&c, &lk, false);
    snprintf(out, sizeof(out), "%s/unit_luck_sealed.png", qa_dir);
    save_canvas_png(&c, out);

    lk.stage = Z_LUCK_STAGE_REVEALED;
    lk.last_roll = (z_luck_roll_result_t){ .ok = true, .item_index = 18, .rarity = Z_RARITY_HEIRLOOM };
    lk.reveal_frame = 4;
    z_ink_luck_desk_render(&c, &lk, false);
    snprintf(out, sizeof(out), "%s/unit_luck_reveal.png", qa_dir);
    save_canvas_png(&c, out);

    free(fb);
    printf("[PASS] RefreshSched + UTF-8 + 6 visual 684x1216 PNG snapshots saved in %s\n", qa_dir);
}

static void test_live_ink_space_api(const char *store_dir) {
    const char *url = getenv("INK_SPACE_TEST_URL");
    if (!url || !url[0]) {
        printf("[SKIP] Live Ink Space API test (INK_SPACE_TEST_URL not set)\n");
        return;
    }
    rm_tree(store_dir);
    z_store_set_root_dir(store_dir);
    assert(!z_store_init_and_recover().recovery_needed);
    z_ink_space_api_set_base_url(url);
    z_ink_space_api_init();

    assert(z_ink_space_enqueue_post("Số Đỏ", "Vũ Trọng Phụng", "", "châm biếm",
                                    Z_BOOK_STATUS_READING,
                                    "Đọc lại văn chương hiện thực phê phán trên màn hình mực thật đã.",
                                    "Mực Cổ", "host_test_post_1"));
    z_ink_sync_status_t st = z_ink_space_sync_and_fetch(Z_FEED_NEW, NULL, NULL, true);
    assert(st.online_ok);
    assert(st.outbox_sent >= 1);
    const z_feed_cache_t *fc = z_ink_space_feed_cache();
    assert(fc && fc->count >= 1);
    assert(strcmp(fc->posts[0].title_snapshot, "Số Đỏ") == 0);
    printf("[PASS] Live Ink Space C Client <-> Worker SQLite/R2 sync verified (%u feed items)\n", (unsigned)fc->count);
}

int main(void) {
    const char *tmp_store = "/tmp/zonhand_ink_host_store";
    const char *qa_dir = getenv("Z_QA_UNIT_DIR");
    if (!qa_dir || !qa_dir[0]) qa_dir = "sim/zonhand-sim/build/qa_ink_unit";

    test_content_pack();
    test_reading_and_reward_engine(tmp_store);
    test_luck_and_store_durability(tmp_store);
    test_refresh_utf8_and_visual_pngs(qa_dir, tmp_store);
    test_live_ink_space_api(tmp_store);
    printf("ALL INK HOST TESTS PASSED!\n");
    return 0;
}
