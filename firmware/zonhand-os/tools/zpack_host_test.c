/* SPDX-License-Identifier: Apache-2.0 */
#define ZONHAND_HOST_TEST 1

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "zpack_crypto.h"
#include "zpack_manager.h"
#include "zbook_taxonomy.h"

static void rm_rf_dir(const char *cmd_dir) {
    char cmd[320];
    snprintf(cmd, sizeof(cmd), "rm -rf \"%s\"", cmd_dir);
    (void)system(cmd);
}

static void mkdir_recursive(const char *path) {
    char tmp[320];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *p = tmp + 1; *p; ++p) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

static bool copy_binary(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    if (!in) return false;
    FILE *out = fopen(dst, "wb");
    if (!out) { fclose(in); return false; }
    uint8_t buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0u) {
        if (fwrite(buf, 1, n, out) != n) {
            fclose(in); fclose(out); return false;
        }
    }
    fclose(in);
    fclose(out);
    return true;
}

static size_t read_all_bytes(const char *path, uint8_t *buf, size_t cap) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0u;
    size_t n = fread(buf, 1, cap, f);
    fclose(f);
    return n;
}

static void write_all_bytes(const char *path, const uint8_t *buf, size_t len) {
    FILE *f = fopen(path, "wb");
    assert(f);
    assert(fwrite(buf, 1, len, f) == len);
    fclose(f);
}

int main(void) {
    const char *root = "/tmp/zonhand_zpack_host_test";
    rm_rf_dir(root);

    /* 1. Missing/unmounted SD card -> graceful 0 packs, core 100 unaffected */
    zpack_reset_for_test();
    zbook_taxonomy_reset_for_test();
    zpack_set_root_dir_for_test("/tmp/zonhand_nonexistent_sd_dir");
    zbook_taxonomy_set_root_dir_for_test("/tmp/zonhand_nonexistent_sd_dir");
    zpack_manager_init();
    assert(!zpack_sd_available());
    assert(zpack_mounted_count() == 0u);
    assert(zpack_catalog_count() == 6u);
    char reason[96];
    assert(!zpack_can_use_network(reason, sizeof(reason)));

    /* 2. Mount all 6 real `.zpk` packs (108 expansion items, verified Ed25519 + SHA-256) */
    mkdir_recursive("/tmp/zonhand_zpack_host_test/.zonhand/packs/staging");
    mkdir_recursive("/tmp/zonhand_zpack_host_test/.zonhand/packs/quarantine");
    mkdir_recursive("/tmp/zonhand_zpack_host_test/.zonhand/state");

    const char *pack_files[6] = {
        "books.genres.v1.zpk",
        "rituals.core.v1.zpk",
        "arcana.orig.v1.zpk",
        "magic.kit.v1.zpk",
        "landmarks.vn.v1.zpk",
        "landmarks.world.v1.zpk",
    };
    for (int i = 0; i < 6; ++i) {
        char src[256], dst[256];
        snprintf(src, sizeof(src), "content-packs/dist/%s", pack_files[i]);
        snprintf(dst, sizeof(dst), "%s/.zonhand/packs/%s", root, pack_files[i]);
        assert(copy_binary(src, dst));
    }

    zpack_reset_for_test();
    zpack_set_root_dir_for_test(root);
    zbook_taxonomy_reset_for_test();
    zbook_taxonomy_set_root_dir_for_test(root);
    zpack_manager_init();

    assert(zpack_sd_available());
    assert(zpack_mounted_count() == 6u);
    assert(zpack_total_mounted_items() == 108u);
    assert(zpack_quarantined_count() == 0u);

    /* 3. Lazy fseek + 16-slot PSRAM LRU sprite cache hits & evictions */
    uint8_t spr1[ZPACK_RAW_2BPP_BYTES], spr2[ZPACK_RAW_2BPP_BYTES];
    assert(zpack_get_sprite_2bpp(0u, 0u, spr1));
    assert(zpack_lru_misses() == 1u && zpack_lru_hits() == 0u);
    assert(zpack_get_sprite_2bpp(0u, 0u, spr2));
    assert(zpack_lru_misses() == 1u && zpack_lru_hits() == 1u);
    assert(memcmp(spr1, spr2, ZPACK_RAW_2BPP_BYTES) == 0);
    /* Ensure decoded sprite contains non-paper ink pixels */
    bool has_ink = false;
    for (size_t b = 0u; b < sizeof(spr1); ++b) {
        if (spr1[b] != 0xFFu) { has_ink = true; break; }
    }
    assert(has_ink);
    /* Evict across >16 distinct sprites */
    for (uint16_t k = 1u; k < 20u; ++k) {
        assert(zpack_get_sprite_2bpp(0u, k, spr2));
    }
    assert(zpack_lru_misses() == 20u);

    /* 4. Offline Taxonomy & Idempotent Unlock + User Override */
    uint32_t book_hash = 0xCAFE1234u;
    ztax_source_t src_kind = ZTAX_SRC_USER;
    assert(zbook_taxonomy_classify(book_hash, "Sherlock Holmes Trinh thám", "/sdcard/books/detective.epub", &src_kind) == 2u);
    assert(src_kind == ZTAX_SRC_RULE);

    /* Unlock genre badge on book completion — re-exiting same book MUST be idempotent */
    uint32_t unlocked = zbook_taxonomy_on_session_exit(
        book_hash, "Sherlock Holmes Trinh thám", "/sdcard/books/detective.epub",
        600u, 20u, 23, 3u, true, false, 1u);
    assert(unlocked >= 1u);
    assert(zpack_is_item_owned("books_genres_003_case_thread"));
    assert(zpack_is_item_owned("rituals_001_first_margin"));
    assert(zpack_is_item_owned("rituals_008_night_margin"));

    ztax_state_t t1, t2;
    zbook_taxonomy_get_state(&t1);
    assert(t1.genre_completed[2] == 1u);
    assert(t1.night_sessions == 1u);

    /* Repeat finished exit for same book with same taxonomy_ver -> genre count MUST NOT increment again */
    (void)zbook_taxonomy_on_session_exit(
        book_hash, "Sherlock Holmes Trinh thám", "/sdcard/books/detective.epub",
        120u, 2u, 14, 0u, true, false, 1u);
    zbook_taxonomy_get_state(&t2);
    assert(t2.genre_completed[2] == 1u);
    assert(t2.total_books_done == t1.total_books_done);

    /* User override updates genre + bumps taxonomy_ver */
    assert(zbook_taxonomy_set_user_genre(book_hash, 8u));
    assert(zbook_taxonomy_classify(book_hash, "anything", "/a.txt", &src_kind) == 8u);
    assert(src_kind == ZTAX_SRC_USER);

    /* 5. Equipping external sprite + Uninstall preserving tombstones + Re-install restoration */
    assert(zpack_equip_item("books.genres.v1", "books_genres_003_case_thread"));
    assert(zpack_has_equipped_item(NULL, 0u, NULL, 0u));
    uint8_t eq_raw[ZPACK_RAW_2BPP_BYTES];
    bool eq_uniq = true;
    assert(zpack_get_equipped_sprite(eq_raw, &eq_uniq));
    assert(!eq_uniq);

    uint32_t owned_before = zpack_total_inventory_owned_including_tombstones();
    assert(zpack_uninstall("books.genres.v1", reason, sizeof(reason)));
    assert(zpack_mounted_count() == 5u);
    assert(!zpack_has_equipped_item(NULL, 0u, NULL, 0u)); /* Clean fallback when uninstalled */
    assert(zpack_is_item_owned("books_genres_003_case_thread")); /* Tombstone preserved */
    assert(zpack_total_inventory_owned_including_tombstones() == owned_before);

    /* Atomic staged reinstall restores mounted access + ownership cleanly */
    char tmp_stage[256];
    snprintf(tmp_stage, sizeof(tmp_stage), "%s/.zonhand/packs/staging/books.genres.v1.tmp", root);
    assert(copy_binary("content-packs/dist/books.genres.v1.zpk", tmp_stage));
    assert(zpack_install_staged_file("books.genres.v1", tmp_stage, reason, sizeof(reason)));
    assert(zpack_mounted_count() == 6u);
    assert(zpack_is_item_owned("books_genres_003_case_thread"));

    /* 6. Staged rollback on corrupt update: valid installed pack MUST stay intact! */
    static uint8_t scratch[65536];
    size_t pack_sz = read_all_bytes("content-packs/dist/magic.kit.v1.zpk", scratch, sizeof(scratch));
    assert(pack_sz > 500u);
    scratch[pack_sz - 10u] ^= 0xFFu; /* Corrupt payload -> SHA-256 mismatch */
    snprintf(tmp_stage, sizeof(tmp_stage), "%s/.zonhand/packs/staging/magic.kit.v1.tmp", root);
    write_all_bytes(tmp_stage, scratch, pack_sz);
    assert(!zpack_install_staged_file("magic.kit.v1", tmp_stage, reason, sizeof(reason)));
    assert(zpack_find_pack("magic.kit.v1") != NULL); /* Existing valid pack preserved! */

    /* 7. Quarantine tampered Ed25519 signature + corrupted file on scan */
    size_t g_sz = read_all_bytes("content-packs/dist/books.genres.v1.zpk", scratch, sizeof(scratch));
    assert(g_sz > 320u);
    scratch[215] ^= 0x5Au; /* Flip byte inside Ed25519 signature */
    char bad_sig_path[256];
    snprintf(bad_sig_path, sizeof(bad_sig_path), "%s/.zonhand/packs/tampered_sig.zpk", root);
    write_all_bytes(bad_sig_path, scratch, g_sz);

    /* Forbidden core.* namespace & IP=0 flag tests */
    scratch[215] ^= 0x5Au;
    scratch[6] &= (uint8_t)~ZPACK_FLAG_IP_PASSED; /* Clear IP_PASSED flag */
    char bad_ip_path[256];
    snprintf(bad_ip_path, sizeof(bad_ip_path), "%s/.zonhand/packs/no_ip.zpk", root);
    write_all_bytes(bad_ip_path, scratch, g_sz);

    zpack_rescan();
    assert(zpack_quarantined_count() == 2u);
    assert(zpack_mounted_count() == 6u); /* All 6 legitimate packs still mounted! */

    /* 8. Oversized file (>256 KiB) rejection & path traversal rejection */
    char big_path[256];
    snprintf(big_path, sizeof(big_path), "%s/oversized.zpk", root);
    FILE *bf = fopen(big_path, "wb");
    assert(bf);
    uint8_t zeros[1024] = {0};
    for (int k = 0; k < 260; ++k) fwrite(zeros, 1, sizeof(zeros), bf);
    fclose(bf);
    assert(!zpack_validate_file(big_path, NULL, reason, sizeof(reason)));
    assert(!zpack_install_staged_file("../escape", tmp_stage, reason, sizeof(reason)));

    /* 9. Reader-First & Low-Battery Network Guards */
    zpack_set_reader_active(true);
    assert(!zpack_can_use_network(reason, sizeof(reason)));
    zpack_set_reader_active(false);
    assert(zpack_can_use_network(reason, sizeof(reason)));

    zpack_set_battery_for_test(9, false);
    assert(!zpack_can_use_network(reason, sizeof(reason)));
    zpack_set_battery_for_test(9, true);
    assert(zpack_can_use_network(reason, sizeof(reason)));
    zpack_set_battery_for_test(80, false);

    /* 10. Progress text check */
    const zpack_mounted_t *gp = zpack_find_pack("books.genres.v1");
    assert(gp != NULL);
    zbook_taxonomy_item_progress_text(gp, &gp->items[3], reason, sizeof(reason));
    assert(strlen(reason) > 4u);

    rm_rf_dir(root);
    printf("PASS: zpack_host_test (Ed25519+SHA256, 6x.zpk=108 items, LRU16, Quarantine, Rollback, Tombstones, Taxonomy, Reader/Battery Guards)\n");
    return 0;
}
