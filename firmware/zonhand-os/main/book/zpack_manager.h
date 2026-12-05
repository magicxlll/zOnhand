/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 *
 * External Content Pack (`.zpk`) Manager for microSD + Z-Hub Cloud download:
 * - Bounded manifest validation, SHA-256 + Ed25519 verification
 * - Atomic staged install + rollback, corrupt file quarantine
 * - Uninstall preserves earned tombstones in `/sdcard/.zonhand/state/pack_inventory.bin`
 * - 16-slot PSRAM LRU 2bpp sprite cache (`16 KiB` PSRAM) with lazy fseek loading
 * - Strict Reader-First guard: never runs I/O/network during active reading
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ZPACK_MAGIC_0            'Z'
#define ZPACK_MAGIC_1            'P'
#define ZPACK_MAGIC_2            'K'
#define ZPACK_MAGIC_3            '1'
#define ZPACK_SCHEMA_VER         1u
#define ZPACK_HEADER_BYTES       320u
#define ZPACK_ITEM_REC_BYTES     256u
#define ZPACK_MAX_PACKS          8u
#define ZPACK_MAX_ITEMS_PER_PACK 32u
#define ZPACK_MAX_FILE_BYTES     (256u * 1024u)
#define ZPACK_MAX_RLE_BYTES      2048u
#define ZPACK_SPRITE_DIM         64u
#define ZPACK_RAW_2BPP_BYTES     1024u
#define ZPACK_LRU_SLOTS          16u
#define ZPACK_CATALOG_MAX        8u
#define ZPACK_INV_MAX            160u

#define ZPACK_FLAG_IP_PASSED      (1u << 0)
#define ZPACK_FLAG_SIGNED_ED25519 (1u << 1)
#define ZPACK_FLAG_RLE_2BPP       (1u << 2)

typedef enum {
    ZPACK_CAT_GENRE          = 0,
    ZPACK_CAT_RITUAL         = 1,
    ZPACK_CAT_ARCANA         = 2,
    ZPACK_CAT_MAGIC          = 3,
    ZPACK_CAT_LANDMARK_VN    = 4,
    ZPACK_CAT_LANDMARK_WORLD = 5,
} zpack_category_t;

typedef enum {
    ZPACK_STATUS_NOT_INSTALLED = 0,
    ZPACK_STATUS_INSTALLED     = 1,
    ZPACK_STATUS_ERROR         = 2,
} zpack_install_status_t;

typedef struct {
    char id[44];
    char name_vi[48];
    char desc_vi[96];
    char unlock_rule[40];
    uint8_t rarity;
    uint8_t category;
    uint8_t param_code;
    uint8_t format_bpp;
    uint32_t rle_offset;
    uint32_t rle_len;
} zpack_item_meta_t;

typedef struct {
    bool mounted;
    char pack_id[40];
    char filename[48];
    char filepath[288];
    char ns[24];
    char version[16];
    char title_vi[48];
    char key_id[24];
    uint16_t flags;
    uint16_t item_count;
    uint32_t header_bytes;
    uint32_t table_bytes;
    uint32_t payload_bytes;
    uint32_t file_bytes;
    uint8_t sha256[32];
    zpack_item_meta_t items[ZPACK_MAX_ITEMS_PER_PACK];
} zpack_mounted_t;

typedef struct {
    char pack_id[40];
    char filename[48];
    char ns[24];
    char version[16];
    char title_vi[48];
    char summary_vi[96];
    char download_path[96];
    char sha256_hex[65];
    uint8_t category;
    uint16_t item_count;
    uint32_t bytes;
} zpack_catalog_entry_t;

typedef struct {
    bool valid;
    bool owned;
    bool equipped;
    uint32_t unlocked_epoch;
} zpack_item_ownership_t;

/** Initialize/rescan mounted packs from SD and restore persistent inventory. Safe when SD absent. */
void zpack_manager_init(void);
void zpack_rescan(void);

bool zpack_sd_available(void);
uint32_t zpack_mounted_count(void);
const zpack_mounted_t *zpack_get_mounted(uint32_t idx);
const zpack_mounted_t *zpack_find_pack(const char *pack_id);
uint32_t zpack_mounted_total_bytes(void);
uint32_t zpack_quarantined_count(void);
const char *zpack_last_error(void);

/** Catalog of downloadable packs (pre-seeded with the 6 official packs, refreshed via Z-Hub). */
uint32_t zpack_catalog_count(void);
const zpack_catalog_entry_t *zpack_catalog_entry(uint32_t idx);
zpack_install_status_t zpack_catalog_status(const char *pack_id);

/** Validate any `.zpk` file on disk (magic, schema, IP flag, bounds, core* guard, duplicates, SHA-256, Ed25519). */
bool zpack_validate_file(const char *path, zpack_mounted_t *out_meta, char *err_out, size_t err_cap);

/** Atomically install an already-downloaded/staged `.tmp` file into `packs/<pack_id>.zpk` (rolls back cleanly if invalid). */
bool zpack_install_staged_file(const char *pack_id, const char *staged_path,
                               char *status_out, size_t status_cap);

/** Uninstall `<pack_id>.zpk`, evict cache, keep earned item tombstones in SD `pack_inventory.bin`. */
bool zpack_uninstall(const char *pack_id, char *status_out, size_t status_cap);

/** Reader-First & low-battery guards for network pack operations. */
void zpack_set_reader_active(bool active);
bool zpack_is_reader_active(void);
bool zpack_can_use_network(char *reason_out, size_t reason_cap);

/** Cloud operations (blocked cleanly if Reader active or battery < 10% and not charging). */
bool zpack_fetch_catalog(char *status_out, size_t status_cap);
bool zpack_download_pack(const char *pack_id, char *status_out, size_t status_cap);

/** Ownership, unlock, equip & counts (stored in SD `pack_inventory.bin`, never NVS). */
bool zpack_is_item_owned(const char *item_id);
bool zpack_unlock_item(const char *pack_id, const char *item_id, uint32_t epoch_sec);
uint32_t zpack_pack_owned_count(const zpack_mounted_t *pack);
uint32_t zpack_total_mounted_owned(void);
uint32_t zpack_total_mounted_items(void);
uint32_t zpack_total_inventory_owned_including_tombstones(void);

bool zpack_equip_item(const char *pack_id, const char *item_id);
void zpack_clear_equip(void);
bool zpack_has_equipped_item(char *pack_id_out, size_t p_cap, char *item_id_out, size_t i_cap);
bool zpack_is_item_equipped(const char *pack_id, const char *item_id);
bool zpack_get_equipped_sprite(uint8_t out_raw_1024[ZPACK_RAW_2BPP_BYTES], bool *out_is_unique);

/** Lazy fseek + 16-slot PSRAM LRU decoded 2bpp sprite lookup (`64x64` packed 2bpp = 1024 bytes). */
bool zpack_get_sprite_2bpp(uint32_t mounted_idx, uint16_t item_idx,
                           uint8_t out_raw_1024[ZPACK_RAW_2BPP_BYTES]);

uint32_t zpack_lru_hits(void);
uint32_t zpack_lru_misses(void);

#ifdef ZONHAND_HOST_TEST
void zpack_set_root_dir_for_test(const char *root_dir);
void zpack_set_battery_for_test(int pct, bool charging);
void zpack_reset_for_test(void);
#endif

#ifdef __cplusplus
}
#endif
