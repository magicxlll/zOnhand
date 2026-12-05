/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 *
 * External Content Pack (`.zpk`) Manager implementation.
 */

#include "zpack_manager.h"
#include "zpack_crypto.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM) && !defined(ZONHAND_HOST_TEST)
#include "esp_attr.h"
#include "esp_heap_caps.h"
#else
#ifndef EXT_RAM_BSS_ATTR
#define EXT_RAM_BSS_ATTR
#endif
#endif

static void *zpack_alloc_psram(size_t sz) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM) && !defined(ZONHAND_HOST_TEST)
    void *p = heap_caps_calloc(1, sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) return p;
#endif
    return calloc(1, sz);
}

#ifndef ZONHAND_HOST_TEST
#include "cJSON.h"
#include "read_pico_pmu.h"
#include "zhub_client.h"
#endif

#define ZPACK_INV_MAGIC UINT32_C(0x5A504931) /* 'ZPI1' */
#define ZPACK_INV_VER   1u

typedef struct {
    char pack_id[40];
    char item_id[44];
    uint32_t unlocked_epoch;
    uint8_t owned;
    uint8_t tombstoned;
    uint8_t reserved[2];
} zpack_inv_record_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t count;
    char equipped_pack_id[40];
    char equipped_item_id[44];
    zpack_inv_record_t records[ZPACK_INV_MAX];
    uint32_t crc32;
} zpack_inventory_t;

typedef struct {
    bool valid;
    uint64_t lru_stamp;
    char pack_id[40];
    uint16_t item_idx;
    uint8_t raw[ZPACK_RAW_2BPP_BYTES];
} zpack_lru_slot_t;

static EXT_RAM_BSS_ATTR zpack_mounted_t s_packs[ZPACK_MAX_PACKS];
static EXT_RAM_BSS_ATTR zpack_lru_slot_t s_lru[ZPACK_LRU_SLOTS];
static EXT_RAM_BSS_ATTR zpack_inventory_t s_inv;
static EXT_RAM_BSS_ATTR zpack_catalog_entry_t s_catalog[ZPACK_CATALOG_MAX];

static uint32_t s_pack_count = 0u;
static uint32_t s_catalog_count = 0u;
static uint32_t s_quarantined_count = 0u;
static uint32_t s_lru_hits = 0u;
static uint32_t s_lru_misses = 0u;
static uint64_t s_lru_tick = 1u;
static bool s_initialized = false;
static bool s_inv_loaded = false;
static bool s_reader_active = false;
static char s_last_error[128] = "";

#ifdef ZONHAND_HOST_TEST
static char s_test_root[256] = "/tmp/zonhand_zpack_test";
static int s_test_bat_pct = 85;
static bool s_test_bat_chg = false;
#endif

static uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t crc32_compute(const void *data, size_t len) {
    uint32_t crc = UINT32_C(0xFFFFFFFF);
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0u; i < len; ++i) {
        crc ^= p[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc & 1u) ? ((crc >> 1) ^ UINT32_C(0xEDB88320)) : (crc >> 1);
        }
    }
    return ~crc;
}

static void set_str_cap(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0u) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    snprintf(dst, cap, "%s", src);
}

static void copy_fixed_str(char *dst, size_t dst_cap, const uint8_t *src, size_t src_cap) {
    if (!dst || dst_cap == 0u) return;
    size_t n = 0u;
    while (n < src_cap && src[n] != '\0') ++n;
    if (n >= dst_cap) n = dst_cap - 1u;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static const char *sd_mount_root(void) {
#ifdef ZONHAND_HOST_TEST
    return s_test_root;
#else
    return "/sdcard";
#endif
}

bool zpack_sd_available(void) {
    struct stat st;
    const char *root = sd_mount_root();
    return (stat(root, &st) == 0 && S_ISDIR(st.st_mode));
}

static void mkdir_p(const char *path) {
    char tmp[288];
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

static void ensure_sd_dirs(void) {
    if (!zpack_sd_available()) return;
    char dir[320];
    const char *root = sd_mount_root();
    snprintf(dir, sizeof(dir), "%s/.zonhand/packs/staging", root);
    mkdir_p(dir);
    snprintf(dir, sizeof(dir), "%s/.zonhand/packs/quarantine", root);
    mkdir_p(dir);
    snprintf(dir, sizeof(dir), "%s/.zonhand/state", root);
    mkdir_p(dir);
}

static bool is_safe_ident(const char *s, size_t max_len) {
    if (!s || !s[0]) return false;
    size_t n = strlen(s);
    if (n < 2u || n >= max_len) return false;
    if (strstr(s, "..") != NULL) return false;
    for (size_t i = 0u; i < n; ++i) {
        char c = s[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

static bool is_forbidden_core_ns(const char *ns) {
    if (!ns || !ns[0]) return true;
    return strcmp(ns, "core") == 0 || strncmp(ns, "core.", 5) == 0 || strncmp(ns, "core_", 5) == 0;
}

static void seed_default_catalog(void) {
    static const struct {
        const char *pack_id;
        const char *filename;
        const char *ns;
        const char *title_vi;
        const char *summary_vi;
        uint8_t cat;
        uint16_t count;
        uint32_t bytes;
    } defs[6] = {
        { "books.genres.v1", "books.genres.v1.zpk", "books.genres", "Kệ Sách Thể Loại",
          "24 huy hiệu thể loại từ Văn học, Trinh thám đến Triết học.", ZPACK_CAT_GENRE, 24u, 24471u },
        { "rituals.core.v1", "rituals.core.v1.zpk", "rituals", "Nghi Thức Đọc",
          "16 huy hiệu thói quen đọc khuya, ban mai & đọc bền bỉ.", ZPACK_CAT_RITUAL, 16u, 16109u },
        { "arcana.orig.v1", "arcana.orig.v1.zpk", "arcana", "Kho Lưu Trữ Huyền Ảo",
          "16 bảo vật huyền ảo nguyên bản mang tinh thần văn chương.", ZPACK_CAT_ARCANA, 16u, 16960u },
        { "magic.kit.v1", "magic.kit.v1.zpk", "magic", "Bộ Vật Phẩm Ma Thuật",
          "12 vật phẩm khóa ma thuật, kẹp trang & đèn lồng sưu tập.", ZPACK_CAT_MAGIC, 12u, 12726u },
        { "landmarks.vn.v1", "landmarks.vn.v1.zpk", "landmarks.vn", "Địa Danh Việt Nam",
          "20 tem di sản kiến trúc và danh thắng Việt Nam thu nhỏ.", ZPACK_CAT_LANDMARK_VN, 20u, 19478u },
        { "landmarks.world.v1", "landmarks.world.v1.zpk", "landmarks.world", "Địa Danh Thế Giới",
          "20 tem kiến trúc kinh điển thế giới trên giấy mực.", ZPACK_CAT_LANDMARK_WORLD, 20u, 19589u },
    };

    if (s_catalog_count > 0u) return;
    s_catalog_count = 6u;
    for (uint32_t i = 0u; i < 6u; ++i) {
        zpack_catalog_entry_t *c = &s_catalog[i];
        memset(c, 0, sizeof(*c));
        snprintf(c->pack_id, sizeof(c->pack_id), "%s", defs[i].pack_id);
        snprintf(c->filename, sizeof(c->filename), "%s", defs[i].filename);
        snprintf(c->ns, sizeof(c->ns), "%s", defs[i].ns);
        snprintf(c->version, sizeof(c->version), "1.0.0");
        snprintf(c->title_vi, sizeof(c->title_vi), "%s", defs[i].title_vi);
        snprintf(c->summary_vi, sizeof(c->summary_vi), "%s", defs[i].summary_vi);
        snprintf(c->download_path, sizeof(c->download_path), "/api/eink/packs/%s", defs[i].filename);
        c->category = defs[i].cat;
        c->item_count = defs[i].count;
        c->bytes = defs[i].bytes;
    }
}

static bool write_atomic_file(const char *path, const void *data, size_t len) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%.500s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return false;
    size_t w = fwrite(data, 1, len, f);
    int ferr = ferror(f);
    fflush(f);
    fsync(fileno(f));
    if (fclose(f) != 0 || ferr != 0 || w != len) {
        unlink(tmp);
        return false;
    }
    if (rename(tmp, path) != 0) {
        unlink(tmp);
        return false;
    }
    return true;
}

static void inv_save(void) {
    if (!zpack_sd_available()) return;
    ensure_sd_dirs();
    s_inv.magic = ZPACK_INV_MAGIC;
    s_inv.version = ZPACK_INV_VER;
    s_inv.crc32 = crc32_compute(&s_inv, offsetof(zpack_inventory_t, crc32));
    char path[320];
    snprintf(path, sizeof(path), "%s/.zonhand/state/pack_inventory.bin", sd_mount_root());
    (void)write_atomic_file(path, &s_inv, sizeof(s_inv));
}

static void inv_load(void) {
    memset(&s_inv, 0, sizeof(s_inv));
    s_inv.magic = ZPACK_INV_MAGIC;
    s_inv.version = ZPACK_INV_VER;
    s_inv_loaded = true;
    if (!zpack_sd_available()) return;

    char path[320];
    snprintf(path, sizeof(path), "%s/.zonhand/state/pack_inventory.bin", sd_mount_root());
    FILE *f = fopen(path, "rb");
    if (!f) return;
    zpack_inventory_t *tmp = (zpack_inventory_t *)zpack_alloc_psram(sizeof(*tmp));
    if (!tmp) {
        fclose(f);
        return;
    }
    size_t got = fread(tmp, 1, sizeof(*tmp), f);
    fclose(f);
    if (got == sizeof(*tmp) && tmp->magic == ZPACK_INV_MAGIC && tmp->version == ZPACK_INV_VER &&
        tmp->count <= ZPACK_INV_MAX &&
        tmp->crc32 == crc32_compute(tmp, offsetof(zpack_inventory_t, crc32))) {
        s_inv = *tmp;
    }
    free(tmp);
}

static void lru_invalidate_pack(const char *pack_id) {
    for (uint32_t i = 0u; i < ZPACK_LRU_SLOTS; ++i) {
        if (s_lru[i].valid && (!pack_id || strcmp(s_lru[i].pack_id, pack_id) == 0)) {
            s_lru[i].valid = false;
        }
    }
}

static bool has_global_item_conflict(const char *item_id, const char *exclude_pack_id) {
    for (uint32_t p = 0u; p < s_pack_count; ++p) {
        if (!s_packs[p].mounted) continue;
        if (exclude_pack_id && strcmp(s_packs[p].pack_id, exclude_pack_id) == 0) continue;
        for (uint16_t k = 0u; k < s_packs[p].item_count; ++k) {
            if (strcmp(s_packs[p].items[k].id, item_id) == 0) return true;
        }
    }
    return false;
}

bool zpack_validate_file(const char *path, zpack_mounted_t *out_meta, char *err_out, size_t err_cap) {
    set_str_cap(err_out, err_cap, "");
    if (!path || !path[0]) {
        set_str_cap(err_out, err_cap, "Đường dẫn gói không hợp lệ");
        return false;
    }

    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
        set_str_cap(err_out, err_cap, "Không tìm thấy tệp gói");
        return false;
    }
    if (st.st_size < (off_t)ZPACK_HEADER_BYTES || st.st_size > (off_t)ZPACK_MAX_FILE_BYTES) {
        set_str_cap(err_out, err_cap, "Kích thước gói vượt giới hạn");
        return false;
    }
    uint32_t file_bytes = (uint32_t)st.st_size;

    FILE *f = fopen(path, "rb");
    if (!f) {
        set_str_cap(err_out, err_cap, "Không mở được tệp gói");
        return false;
    }

    uint8_t hdr[ZPACK_HEADER_BYTES];
    if (fread(hdr, 1, sizeof(hdr), f) != sizeof(hdr)) {
        fclose(f);
        set_str_cap(err_out, err_cap, "Lỗi đọc header gói");
        return false;
    }

    if (hdr[0] != ZPACK_MAGIC_0 || hdr[1] != ZPACK_MAGIC_1 ||
        hdr[2] != ZPACK_MAGIC_2 || hdr[3] != ZPACK_MAGIC_3) {
        fclose(f);
        set_str_cap(err_out, err_cap, "Sai định dạng ZPK1");
        return false;
    }

    uint16_t schema_ver = rd_le16(hdr + 4);
    uint16_t flags = rd_le16(hdr + 6);
    uint16_t item_count = rd_le16(hdr + 8);
    uint16_t sprite_dim = rd_le16(hdr + 10);
    uint32_t header_bytes = rd_le32(hdr + 12);
    uint32_t table_bytes = rd_le32(hdr + 16);
    uint32_t payload_bytes = rd_le32(hdr + 20);

    if (schema_ver != ZPACK_SCHEMA_VER || header_bytes != ZPACK_HEADER_BYTES ||
        sprite_dim != ZPACK_SPRITE_DIM || item_count == 0u || item_count > ZPACK_MAX_ITEMS_PER_PACK) {
        fclose(f);
        set_str_cap(err_out, err_cap, "Schema hoặc số lượng vật phẩm không hợp lệ");
        return false;
    }
    if ((flags & ZPACK_FLAG_IP_PASSED) == 0u || (flags & ZPACK_FLAG_RLE_2BPP) == 0u) {
        fclose(f);
        set_str_cap(err_out, err_cap, "Gói chưa đạt kiểm định IP hoặc chuẩn E-Ink 2bpp");
        return false;
    }
    if (table_bytes != (uint32_t)item_count * ZPACK_ITEM_REC_BYTES ||
        header_bytes + table_bytes > file_bytes ||
        file_bytes - (header_bytes + table_bytes) != payload_bytes) {
        fclose(f);
        set_str_cap(err_out, err_cap, "Gói bị cắt cụt hoặc sai độ dài");
        return false;
    }

    zpack_mounted_t *parsed = (zpack_mounted_t *)zpack_alloc_psram(sizeof(*parsed));
    uint8_t *io_buf = (uint8_t *)zpack_alloc_psram(2048u);
    if (!parsed || !io_buf) {
        free(io_buf);
        free(parsed);
        fclose(f);
        set_str_cap(err_out, err_cap, "Thiếu bộ nhớ tạm kiểm định gói");
        return false;
    }

    bool ok = false;
    parsed->mounted = true;
    parsed->flags = flags;
    parsed->item_count = item_count;
    parsed->header_bytes = header_bytes;
    parsed->table_bytes = table_bytes;
    parsed->payload_bytes = payload_bytes;
    parsed->file_bytes = file_bytes;
    copy_fixed_str(parsed->pack_id, sizeof(parsed->pack_id), hdr + 24, 40u);
    copy_fixed_str(parsed->ns, sizeof(parsed->ns), hdr + 64, 24u);
    copy_fixed_str(parsed->version, sizeof(parsed->version), hdr + 88, 16u);
    copy_fixed_str(parsed->title_vi, sizeof(parsed->title_vi), hdr + 104, 48u);
    copy_fixed_str(parsed->key_id, sizeof(parsed->key_id), hdr + 152, 24u);
    memcpy(parsed->sha256, hdr + 176, 32u);
    snprintf(parsed->filepath, sizeof(parsed->filepath), "%s", path);
    const char *base = strrchr(path, '/');
    snprintf(parsed->filename, sizeof(parsed->filename), "%s", base ? base + 1 : path);

    if (!is_safe_ident(parsed->pack_id, sizeof(parsed->pack_id)) ||
        !is_safe_ident(parsed->ns, sizeof(parsed->ns)) ||
        is_forbidden_core_ns(parsed->ns)) {
        set_str_cap(err_out, err_cap, "Namespace hoặc pack_id bị từ chối (cấm core.*)");
        goto cleanup;
    }

    /* Stream remaining bytes (item_table + payload) through SHA-256 and parse item table */
    zpack_sha256_ctx_t sha;
    zpack_sha256_init(&sha);
    zpack_sha256_update(&sha, hdr, 176u);

    uint8_t rec_buf[ZPACK_ITEM_REC_BYTES];
    for (uint16_t i = 0u; i < item_count; ++i) {
        if (fread(rec_buf, 1, sizeof(rec_buf), f) != sizeof(rec_buf)) {
            set_str_cap(err_out, err_cap, "Lỗi đọc bảng vật phẩm");
            goto cleanup;
        }
        zpack_sha256_update(&sha, rec_buf, sizeof(rec_buf));

        zpack_item_meta_t *it = &parsed->items[i];
        copy_fixed_str(it->id, sizeof(it->id), rec_buf, 44u);
        copy_fixed_str(it->name_vi, sizeof(it->name_vi), rec_buf + 44, 48u);
        copy_fixed_str(it->desc_vi, sizeof(it->desc_vi), rec_buf + 92, 96u);
        copy_fixed_str(it->unlock_rule, sizeof(it->unlock_rule), rec_buf + 188, 40u);
        it->rarity = rec_buf[228];
        it->category = rec_buf[229];
        it->param_code = rec_buf[230];
        it->format_bpp = rec_buf[231];
        it->rle_offset = rd_le32(rec_buf + 232);
        it->rle_len = rd_le32(rec_buf + 236);

        if (!is_safe_ident(it->id, sizeof(it->id)) || strncmp(it->id, "core_", 5) == 0) {
            set_str_cap(err_out, err_cap, "ID vật phẩm không hợp lệ");
            goto cleanup;
        }
        if (it->rarity > 4u || it->category > 5u || it->format_bpp != 2u ||
            it->rle_len == 0u || it->rle_len > ZPACK_MAX_RLE_BYTES ||
            it->rle_offset > payload_bytes || it->rle_len > payload_bytes - it->rle_offset) {
            set_str_cap(err_out, err_cap, "Thông số sprite RLE vượt giới hạn");
            goto cleanup;
        }
        for (uint16_t j = 0u; j < i; ++j) {
            if (strcmp(parsed->items[j].id, it->id) == 0) {
                set_str_cap(err_out, err_cap, "Trùng ID vật phẩm trong gói");
                goto cleanup;
            }
        }
        if (has_global_item_conflict(it->id, parsed->pack_id)) {
            set_str_cap(err_out, err_cap, "Trùng ID với gói khác đã cài");
            goto cleanup;
        }
    }

    uint32_t left = payload_bytes;
    while (left > 0u) {
        size_t chunk = left > 2048u ? 2048u : (size_t)left;
        if (fread(io_buf, 1, chunk, f) != chunk) {
            set_str_cap(err_out, err_cap, "Lỗi đọc dữ liệu ảnh RLE");
            goto cleanup;
        }
        zpack_sha256_update(&sha, io_buf, chunk);
        left -= (uint32_t)chunk;
    }
    fclose(f);
    f = NULL;

    uint8_t calc_sha[32];
    zpack_sha256_final(&sha, calc_sha);
    if (memcmp(calc_sha, parsed->sha256, 32u) != 0) {
        set_str_cap(err_out, err_cap, "Sai mã kiểm tra SHA-256 (tệp bị hỏng)");
        goto cleanup;
    }

    if ((flags & ZPACK_FLAG_SIGNED_ED25519) == 0u) {
        set_str_cap(err_out, err_cap, "Gói chưa được ký chữ ký số Ed25519");
        goto cleanup;
    }
    uint8_t sign_msg[12 + 32];
    memcpy(sign_msg, "ZPK1-SIGN-V1", 12u);
    memcpy(sign_msg + 12u, calc_sha, 32u);
    if (!zpack_ed25519_verify(hdr + 208, sign_msg, sizeof(sign_msg), zpack_crypto_trusted_pubkey())) {
        set_str_cap(err_out, err_cap, "Chữ ký số Ed25519 không hợp lệ");
        goto cleanup;
    }

    if (out_meta) *out_meta = *parsed;
    ok = true;

cleanup:
    if (f) fclose(f);
    free(io_buf);
    free(parsed);
    return ok;
}

static bool has_zpk_ext(const char *name) {
    if (!name || !name[0] || name[0] == '.') return false;
    size_t n = strlen(name);
    return n > 4u && strcmp(name + n - 4u, ".zpk") == 0;
}

static void sync_tombstones_for_mounted_pack(const zpack_mounted_t *pack) {
    bool changed = false;
    for (uint16_t i = 0u; i < pack->item_count; ++i) {
        for (uint16_t r = 0u; r < s_inv.count; ++r) {
            if (strcmp(s_inv.records[r].item_id, pack->items[i].id) == 0 && s_inv.records[r].owned) {
                if (s_inv.records[r].tombstoned != 0u) {
                    s_inv.records[r].tombstoned = 0u;
                    changed = true;
                }
            }
        }
    }
    if (changed) inv_save();
}

void zpack_rescan(void) {
    s_pack_count = 0u;
    memset(s_packs, 0, sizeof(s_packs));
    memset(s_lru, 0, sizeof(s_lru));
    s_quarantined_count = 0u;
    set_str_cap(s_last_error, sizeof(s_last_error), "");

    seed_default_catalog();
    if (!s_inv_loaded) inv_load();
    if (!zpack_sd_available()) return;

    ensure_sd_dirs();
    char packs_dir[200];
    snprintf(packs_dir, sizeof(packs_dir), "%s/.zonhand/packs", sd_mount_root());

    DIR *dir = opendir(packs_dir);
    if (!dir) return;

    zpack_mounted_t *cand = (zpack_mounted_t *)zpack_alloc_psram(sizeof(*cand));
    if (!cand) {
        closedir(dir);
        set_str_cap(s_last_error, sizeof(s_last_error), "Thiếu bộ nhớ tạm quét gói");
        return;
    }

    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        if (!has_zpk_ext(ent->d_name)) continue;

        /* Reject path traversal or oversized directory count */
        if (strstr(ent->d_name, "..") != NULL || strchr(ent->d_name, '/') != NULL) continue;

        char full_path[512];
        snprintf(full_path, sizeof(full_path), "%s/%.64s", packs_dir, ent->d_name);

        if (s_pack_count >= ZPACK_MAX_PACKS) {
            set_str_cap(s_last_error, sizeof(s_last_error), "Đã đạt giới hạn 8 gói trên thẻ");
            break;
        }

        memset(cand, 0, sizeof(*cand));
        char err[96];
        if (zpack_validate_file(full_path, cand, err, sizeof(err))) {
            s_packs[s_pack_count++] = *cand;
            sync_tombstones_for_mounted_pack(cand);
        } else {
            /* Quarantine invalid/corrupted `.zpk` cleanly */
            char q_path[512];
            snprintf(q_path, sizeof(q_path), "%s/quarantine/%.64s.bad", packs_dir, ent->d_name);
            (void)rename(full_path, q_path);
            ++s_quarantined_count;
            snprintf(s_last_error, sizeof(s_last_error), "%.40s: %.70s", ent->d_name, err);
        }
    }
    closedir(dir);
    free(cand);

    /* Ensure catalog list knows mounted order deterministically */
    s_initialized = true;
}

void zpack_manager_init(void) {
    if (!s_initialized) {
        zpack_rescan();
        s_initialized = true;
    }
}

uint32_t zpack_mounted_count(void) {
    zpack_manager_init();
    return s_pack_count;
}

const zpack_mounted_t *zpack_get_mounted(uint32_t idx) {
    zpack_manager_init();
    if (idx >= s_pack_count) return NULL;
    return &s_packs[idx];
}

const zpack_mounted_t *zpack_find_pack(const char *pack_id) {
    zpack_manager_init();
    if (!pack_id || !pack_id[0]) return NULL;
    for (uint32_t i = 0u; i < s_pack_count; ++i) {
        if (strcmp(s_packs[i].pack_id, pack_id) == 0) return &s_packs[i];
    }
    return NULL;
}

uint32_t zpack_mounted_total_bytes(void) {
    zpack_manager_init();
    uint32_t tot = 0u;
    for (uint32_t i = 0u; i < s_pack_count; ++i) tot += s_packs[i].file_bytes;
    return tot;
}

uint32_t zpack_quarantined_count(void) { return s_quarantined_count; }
const char *zpack_last_error(void) { return s_last_error; }

uint32_t zpack_catalog_count(void) {
    seed_default_catalog();
    return s_catalog_count;
}

const zpack_catalog_entry_t *zpack_catalog_entry(uint32_t idx) {
    seed_default_catalog();
    if (idx >= s_catalog_count) return NULL;
    return &s_catalog[idx];
}

zpack_install_status_t zpack_catalog_status(const char *pack_id) {
    zpack_manager_init();
    if (zpack_find_pack(pack_id) != NULL) return ZPACK_STATUS_INSTALLED;
    return ZPACK_STATUS_NOT_INSTALLED;
}

bool zpack_install_staged_file(const char *pack_id, const char *staged_path,
                               char *status_out, size_t status_cap) {
    set_str_cap(status_out, status_cap, "");
    if (!zpack_sd_available()) {
        set_str_cap(status_out, status_cap, "Chưa gắn thẻ nhớ microSD");
        return false;
    }
    if (!is_safe_ident(pack_id, 40u) || !staged_path || !staged_path[0]) {
        set_str_cap(status_out, status_cap, "Mã gói hoặc đường dẫn tạm không hợp lệ");
        return false;
    }

    ensure_sd_dirs();
    zpack_mounted_t *validated = (zpack_mounted_t *)zpack_alloc_psram(sizeof(*validated));
    if (!validated) {
        unlink(staged_path);
        set_str_cap(status_out, status_cap, "Thiếu bộ nhớ tạm kiểm định gói");
        return false;
    }
    char err[96];
    if (!zpack_validate_file(staged_path, validated, err, sizeof(err))) {
        free(validated);
        unlink(staged_path);
        snprintf(status_out, status_cap, "Kiểm định gói thất bại: %.80s", err);
        return false;
    }
    if (strcmp(validated->pack_id, pack_id) != 0) {
        free(validated);
        unlink(staged_path);
        set_str_cap(status_out, status_cap, "pack_id không khớp danh mục");
        return false;
    }

    char final_path[320];
    snprintf(final_path, sizeof(final_path), "%s/.zonhand/packs/%s.zpk", sd_mount_root(), pack_id);
    if (rename(staged_path, final_path) != 0) {
        free(validated);
        unlink(staged_path);
        set_str_cap(status_out, status_cap, "Không thể lưu gói lên thẻ nhớ");
        return false;
    }

    lru_invalidate_pack(pack_id);
    zpack_rescan();
    snprintf(status_out, status_cap, "Đã cài %.40s (%u huy hiệu · %.1f KiB)",
             validated->title_vi, (unsigned)validated->item_count,
             (double)validated->file_bytes / 1024.0);
    free(validated);
    return true;
}

bool zpack_uninstall(const char *pack_id, char *status_out, size_t status_cap) {
    set_str_cap(status_out, status_cap, "");
    if (!is_safe_ident(pack_id, 40u)) {
        set_str_cap(status_out, status_cap, "Mã gói không hợp lệ");
        return false;
    }
    if (!zpack_sd_available()) {
        set_str_cap(status_out, status_cap, "Không có thẻ nhớ");
        return false;
    }

    if (!s_inv_loaded) inv_load();
    for (uint16_t r = 0u; r < s_inv.count; ++r) {
        if (strcmp(s_inv.records[r].pack_id, pack_id) == 0 && s_inv.records[r].owned) {
            s_inv.records[r].tombstoned = 1u;
        }
    }
    if (strcmp(s_inv.equipped_pack_id, pack_id) == 0) {
        s_inv.equipped_pack_id[0] = '\0';
        s_inv.equipped_item_id[0] = '\0';
    }
    inv_save();

    char path[320];
    snprintf(path, sizeof(path), "%s/.zonhand/packs/%s.zpk", sd_mount_root(), pack_id);
    unlink(path);
    lru_invalidate_pack(pack_id);
    zpack_rescan();
    snprintf(status_out, status_cap, "Đã gỡ %.32s (giữ nguyên kỷ vật đã mở)", pack_id);
    return true;
}

void zpack_set_reader_active(bool active) { s_reader_active = active; }
bool zpack_is_reader_active(void) { return s_reader_active; }

bool zpack_can_use_network(char *reason_out, size_t reason_cap) {
    set_str_cap(reason_out, reason_cap, "");
    if (!zpack_sd_available()) {
        set_str_cap(reason_out, reason_cap, "Cần thẻ microSD để lưu gói tải về");
        return false;
    }
    if (s_reader_active) {
        set_str_cap(reason_out, reason_cap, "Tạm khóa tải gói khi đang đọc sách");
        return false;
    }
#ifdef ZONHAND_HOST_TEST
    if (s_test_bat_pct >= 0 && s_test_bat_pct < 10 && !s_test_bat_chg) {
        set_str_cap(reason_out, reason_cap, "Pin yếu dưới 10% — hãy sạc để tải gói");
        return false;
    }
#else
    const pmu_snapshot_t *pmu = read_pico_pmu_get();
    int pct = pmu_battery_percent(pmu);
    if (pct >= 0 && pct < 10 && !pmu_battery_charging(pmu)) {
        set_str_cap(reason_out, reason_cap, "Pin yếu dưới 10% — hãy sạc để tải gói");
        return false;
    }
#endif
    return true;
}

bool zpack_fetch_catalog(char *status_out, size_t status_cap) {
    seed_default_catalog();
    char reason[96];
    if (!zpack_can_use_network(reason, sizeof(reason))) {
        set_str_cap(status_out, status_cap, reason);
        return false;
    }
#ifdef ZONHAND_HOST_TEST
    set_str_cap(status_out, status_cap, "Danh mục cục bộ sẵn sàng");
    return true;
#else
    char url[512];
    const char *base = zhub_get_base_url();
    if (!base || !base[0]) {
        set_str_cap(status_out, status_cap, "Chưa cấu hình máy chủ Z-Hub");
        return false;
    }
    snprintf(url, sizeof(url), "%s/api/eink/packs/catalog", base);

    uint8_t *raw = NULL;
    size_t len = 0u;
    char err[96];
    if (zhub_fetch_bytes(url, &raw, &len, 32768u, err, sizeof(err)) != ESP_OK || !raw) {
        snprintf(status_out, status_cap, "Không kết nối được Z-Hub: %.64s", err);
        return false;
    }

    char *json_str = (char *)malloc(len + 1u);
    if (!json_str) {
        free(raw);
        set_str_cap(status_out, status_cap, "Thiếu bộ nhớ tạm");
        return false;
    }
    memcpy(json_str, raw, len);
    json_str[len] = '\0';
    free(raw);

    cJSON *root = cJSON_Parse(json_str);
    free(json_str);
    if (!root) {
        set_str_cap(status_out, status_cap, "Phản hồi danh mục không hợp lệ");
        return false;
    }
    cJSON *packs = cJSON_GetObjectItemCaseSensitive(root, "packs");
    if (!cJSON_IsArray(packs)) {
        cJSON_Delete(root);
        set_str_cap(status_out, status_cap, "Danh mục thiếu danh sách gói");
        return false;
    }

    uint32_t next_n = 0u;
    cJSON *item = NULL;
    cJSON_ArrayForEach(item, packs) {
        if (next_n >= ZPACK_CATALOG_MAX) break;
        cJSON *jid = cJSON_GetObjectItemCaseSensitive(item, "pack_id");
        cJSON *jfn = cJSON_GetObjectItemCaseSensitive(item, "filename");
        cJSON *jns = cJSON_GetObjectItemCaseSensitive(item, "namespace");
        cJSON *jver = cJSON_GetObjectItemCaseSensitive(item, "version");
        cJSON *jtitle = cJSON_GetObjectItemCaseSensitive(item, "title_vi");
        cJSON *jsum = cJSON_GetObjectItemCaseSensitive(item, "summary_vi");
        cJSON *jdl = cJSON_GetObjectItemCaseSensitive(item, "download_path");
        cJSON *jsha = cJSON_GetObjectItemCaseSensitive(item, "sha256");
        cJSON *jcat = cJSON_GetObjectItemCaseSensitive(item, "category");
        cJSON *jcnt = cJSON_GetObjectItemCaseSensitive(item, "item_count");
        cJSON *jbytes = cJSON_GetObjectItemCaseSensitive(item, "bytes");

        if (!cJSON_IsString(jid) || !cJSON_IsString(jfn) || !is_safe_ident(jid->valuestring, 40u)) continue;
        zpack_catalog_entry_t *c = &s_catalog[next_n++];
        memset(c, 0, sizeof(*c));
        snprintf(c->pack_id, sizeof(c->pack_id), "%s", jid->valuestring);
        snprintf(c->filename, sizeof(c->filename), "%s", jfn->valuestring);
        snprintf(c->ns, sizeof(c->ns), "%s", cJSON_IsString(jns) ? jns->valuestring : "");
        snprintf(c->version, sizeof(c->version), "%s", cJSON_IsString(jver) ? jver->valuestring : "1.0.0");
        snprintf(c->title_vi, sizeof(c->title_vi), "%s", cJSON_IsString(jtitle) ? jtitle->valuestring : jid->valuestring);
        snprintf(c->summary_vi, sizeof(c->summary_vi), "%s", cJSON_IsString(jsum) ? jsum->valuestring : "");
        snprintf(c->download_path, sizeof(c->download_path), "%s",
                 cJSON_IsString(jdl) ? jdl->valuestring : "");
        snprintf(c->sha256_hex, sizeof(c->sha256_hex), "%s",
                 cJSON_IsString(jsha) ? jsha->valuestring : "");
        c->category = cJSON_IsNumber(jcat) ? (uint8_t)jcat->valueint : 0u;
        c->item_count = cJSON_IsNumber(jcnt) ? (uint16_t)jcnt->valueint : 0u;
        c->bytes = cJSON_IsNumber(jbytes) ? (uint32_t)jbytes->valuedouble : 0u;
    }
    if (next_n > 0u) s_catalog_count = next_n;
    cJSON_Delete(root);
    snprintf(status_out, status_cap, "Đã đồng bộ %lu gói từ Z-Hub", (unsigned long)s_catalog_count);
    return true;
#endif
}

bool zpack_download_pack(const char *pack_id, char *status_out, size_t status_cap) {
    seed_default_catalog();
    char reason[96];
    if (!zpack_can_use_network(reason, sizeof(reason))) {
        set_str_cap(status_out, status_cap, reason);
        return false;
    }

    const zpack_catalog_entry_t *target = NULL;
    for (uint32_t i = 0u; i < s_catalog_count; ++i) {
        if (strcmp(s_catalog[i].pack_id, pack_id) == 0) {
            target = &s_catalog[i];
            break;
        }
    }
    if (!target) {
        set_str_cap(status_out, status_cap, "Không tìm thấy gói trong danh mục");
        return false;
    }

#ifdef ZONHAND_HOST_TEST
    set_str_cap(status_out, status_cap, "Không dùng HTTP thật trong host test");
    return false;
#else
    const char *base = zhub_get_base_url();
    if (!base || !base[0]) {
        set_str_cap(status_out, status_cap, "Chưa cấu hình URL Z-Hub");
        return false;
    }
    char url[512];
    if (target->download_path[0]) {
        snprintf(url, sizeof(url), "%s%s", base, target->download_path);
    } else {
        snprintf(url, sizeof(url), "%s/api/eink/packs/%s", base, target->filename);
    }

    uint8_t *raw = NULL;
    size_t len = 0u;
    char err[96];
    if (zhub_fetch_bytes(url, &raw, &len, ZPACK_MAX_FILE_BYTES, err, sizeof(err)) != ESP_OK || !raw) {
        snprintf(status_out, status_cap, "Tải gói thất bại: %.64s", err);
        return false;
    }

    ensure_sd_dirs();
    char staged_path[512];
    snprintf(staged_path, sizeof(staged_path), "%.128s/.zonhand/packs/staging/%.39s.tmp",
             sd_mount_root(), target->pack_id);
    FILE *f = fopen(staged_path, "wb");
    if (!f) {
        free(raw);
        set_str_cap(status_out, status_cap, "Không tạo được tệp tạm trên thẻ nhớ");
        return false;
    }
    size_t w = fwrite(raw, 1, len, f);
    int ferr = ferror(f);
    fflush(f);
    fsync(fileno(f));
    fclose(f);
    free(raw);

    if (ferr != 0 || w != len) {
        unlink(staged_path);
        set_str_cap(status_out, status_cap, "Lỗi ghi dữ liệu tạm xuống SD");
        return false;
    }

    return zpack_install_staged_file(target->pack_id, staged_path, status_out, status_cap);
#endif
}

bool zpack_is_item_owned(const char *item_id) {
    zpack_manager_init();
    if (!item_id || !item_id[0]) return false;
    for (uint16_t i = 0u; i < s_inv.count; ++i) {
        if (strcmp(s_inv.records[i].item_id, item_id) == 0 && s_inv.records[i].owned) {
            return true;
        }
    }
    return false;
}

bool zpack_unlock_item(const char *pack_id, const char *item_id, uint32_t epoch_sec) {
    zpack_manager_init();
    if (!item_id || !item_id[0] || !pack_id || !pack_id[0]) return false;

    for (uint16_t i = 0u; i < s_inv.count; ++i) {
        if (strcmp(s_inv.records[i].item_id, item_id) == 0) {
            bool newly_owned = !s_inv.records[i].owned;
            s_inv.records[i].owned = 1u;
            s_inv.records[i].tombstoned = (zpack_find_pack(pack_id) == NULL) ? 1u : 0u;
            if (newly_owned) s_inv.records[i].unlocked_epoch = epoch_sec;
            inv_save();
            return newly_owned;
        }
    }
    if (s_inv.count >= ZPACK_INV_MAX) return false;
    zpack_inv_record_t *rec = &s_inv.records[s_inv.count++];
    memset(rec, 0, sizeof(*rec));
    snprintf(rec->pack_id, sizeof(rec->pack_id), "%s", pack_id);
    snprintf(rec->item_id, sizeof(rec->item_id), "%s", item_id);
    rec->unlocked_epoch = epoch_sec;
    rec->owned = 1u;
    rec->tombstoned = (zpack_find_pack(pack_id) == NULL) ? 1u : 0u;
    inv_save();
    return true;
}

uint32_t zpack_pack_owned_count(const zpack_mounted_t *pack) {
    if (!pack || !pack->mounted) return 0u;
    uint32_t n = 0u;
    for (uint16_t i = 0u; i < pack->item_count; ++i) {
        if (zpack_is_item_owned(pack->items[i].id)) ++n;
    }
    return n;
}

uint32_t zpack_total_mounted_owned(void) {
    zpack_manager_init();
    uint32_t tot = 0u;
    for (uint32_t i = 0u; i < s_pack_count; ++i) {
        tot += zpack_pack_owned_count(&s_packs[i]);
    }
    return tot;
}

uint32_t zpack_total_mounted_items(void) {
    zpack_manager_init();
    uint32_t tot = 0u;
    for (uint32_t i = 0u; i < s_pack_count; ++i) {
        tot += s_packs[i].item_count;
    }
    return tot;
}

uint32_t zpack_total_inventory_owned_including_tombstones(void) {
    zpack_manager_init();
    uint32_t tot = 0u;
    for (uint16_t i = 0u; i < s_inv.count; ++i) {
        if (s_inv.records[i].owned) ++tot;
    }
    return tot;
}

bool zpack_equip_item(const char *pack_id, const char *item_id) {
    zpack_manager_init();
    if (!pack_id || !item_id || !zpack_is_item_owned(item_id)) return false;
    const zpack_mounted_t *p = zpack_find_pack(pack_id);
    if (!p) return false;
    for (uint16_t i = 0u; i < p->item_count; ++i) {
        if (strcmp(p->items[i].id, item_id) == 0) {
            snprintf(s_inv.equipped_pack_id, sizeof(s_inv.equipped_pack_id), "%s", pack_id);
            snprintf(s_inv.equipped_item_id, sizeof(s_inv.equipped_item_id), "%s", item_id);
            inv_save();
            return true;
        }
    }
    return false;
}

void zpack_clear_equip(void) {
    if (!s_inv_loaded) inv_load();
    if (s_inv.equipped_pack_id[0] || s_inv.equipped_item_id[0]) {
        s_inv.equipped_pack_id[0] = '\0';
        s_inv.equipped_item_id[0] = '\0';
        inv_save();
    }
}

bool zpack_has_equipped_item(char *pack_id_out, size_t p_cap, char *item_id_out, size_t i_cap) {
    zpack_manager_init();
    if (!s_inv.equipped_pack_id[0] || !s_inv.equipped_item_id[0]) return false;
    const zpack_mounted_t *p = zpack_find_pack(s_inv.equipped_pack_id);
    if (!p || !zpack_is_item_owned(s_inv.equipped_item_id)) return false;
    if (pack_id_out) snprintf(pack_id_out, p_cap, "%s", s_inv.equipped_pack_id);
    if (item_id_out) snprintf(item_id_out, i_cap, "%s", s_inv.equipped_item_id);
    return true;
}

bool zpack_is_item_equipped(const char *pack_id, const char *item_id) {
    zpack_manager_init();
    if (!pack_id || !item_id || !s_inv.equipped_pack_id[0]) return false;
    return strcmp(s_inv.equipped_pack_id, pack_id) == 0 &&
           strcmp(s_inv.equipped_item_id, item_id) == 0;
}

bool zpack_get_equipped_sprite(uint8_t out_raw_1024[ZPACK_RAW_2BPP_BYTES], bool *out_is_unique) {
    zpack_manager_init();
    if (!s_inv.equipped_pack_id[0] || !s_inv.equipped_item_id[0]) return false;
    for (uint32_t pi = 0u; pi < s_pack_count; ++pi) {
        if (strcmp(s_packs[pi].pack_id, s_inv.equipped_pack_id) != 0) continue;
        for (uint16_t ii = 0u; ii < s_packs[pi].item_count; ++ii) {
            if (strcmp(s_packs[pi].items[ii].id, s_inv.equipped_item_id) != 0) continue;
            if (out_is_unique) *out_is_unique = (s_packs[pi].items[ii].rarity == 4u);
            return zpack_get_sprite_2bpp(pi, ii, out_raw_1024);
        }
    }
    return false;
}

static void decode_packbits_rle(const uint8_t *src, uint32_t src_len, uint8_t out[ZPACK_RAW_2BPP_BYTES]) {
    memset(out, 0xFF, ZPACK_RAW_2BPP_BYTES);
    uint32_t in_i = 0u, out_i = 0u;
    while (in_i < src_len && out_i < ZPACK_RAW_2BPP_BYTES) {
        uint8_t ctrl = src[in_i++];
        if (ctrl & 0x80u) {
            uint32_t run = (uint32_t)(ctrl & 0x7Fu) + 3u;
            if (in_i >= src_len) break;
            uint8_t v = src[in_i++];
            for (uint32_t k = 0u; k < run && out_i < ZPACK_RAW_2BPP_BYTES; ++k) {
                out[out_i++] = v;
            }
        } else {
            uint32_t lit = (uint32_t)ctrl + 1u;
            for (uint32_t k = 0u; k < lit && in_i < src_len && out_i < ZPACK_RAW_2BPP_BYTES; ++k) {
                out[out_i++] = src[in_i++];
            }
        }
    }
}

bool zpack_get_sprite_2bpp(uint32_t mounted_idx, uint16_t item_idx,
                           uint8_t out_raw_1024[ZPACK_RAW_2BPP_BYTES]) {
    zpack_manager_init();
    if (!out_raw_1024 || mounted_idx >= s_pack_count) return false;
    const zpack_mounted_t *p = &s_packs[mounted_idx];
    if (!p->mounted || item_idx >= p->item_count) return false;

    for (uint32_t i = 0u; i < ZPACK_LRU_SLOTS; ++i) {
        if (s_lru[i].valid && s_lru[i].item_idx == item_idx &&
            strcmp(s_lru[i].pack_id, p->pack_id) == 0) {
            s_lru[i].lru_stamp = ++s_lru_tick;
            memcpy(out_raw_1024, s_lru[i].raw, ZPACK_RAW_2BPP_BYTES);
            ++s_lru_hits;
            return true;
        }
    }

    const zpack_item_meta_t *it = &p->items[item_idx];
    uint8_t *rle = (uint8_t *)zpack_alloc_psram(it->rle_len);
    if (!rle) return false;
    FILE *f = fopen(p->filepath, "rb");
    if (!f) {
        free(rle);
        return false;
    }
    long off = (long)(p->header_bytes + p->table_bytes + it->rle_offset);
    bool ok = (fseek(f, off, SEEK_SET) == 0) && (fread(rle, 1, it->rle_len, f) == it->rle_len);
    fclose(f);
    if (!ok) {
        free(rle);
        return false;
    }

    /* Select empty or oldest LRU slot */
    uint32_t evict = 0u;
    uint64_t oldest = UINT64_MAX;
    for (uint32_t i = 0u; i < ZPACK_LRU_SLOTS; ++i) {
        if (!s_lru[i].valid) {
            evict = i;
            break;
        }
        if (s_lru[i].lru_stamp < oldest) {
            oldest = s_lru[i].lru_stamp;
            evict = i;
        }
    }

    decode_packbits_rle(rle, it->rle_len, s_lru[evict].raw);
    free(rle);
    s_lru[evict].valid = true;
    s_lru[evict].lru_stamp = ++s_lru_tick;
    snprintf(s_lru[evict].pack_id, sizeof(s_lru[evict].pack_id), "%s", p->pack_id);
    s_lru[evict].item_idx = item_idx;
    memcpy(out_raw_1024, s_lru[evict].raw, ZPACK_RAW_2BPP_BYTES);
    ++s_lru_misses;
    return true;
}

uint32_t zpack_lru_hits(void) { return s_lru_hits; }
uint32_t zpack_lru_misses(void) { return s_lru_misses; }

#ifdef ZONHAND_HOST_TEST
void zpack_set_root_dir_for_test(const char *root_dir) {
    if (root_dir && root_dir[0]) {
        snprintf(s_test_root, sizeof(s_test_root), "%s", root_dir);
    }
    s_initialized = false;
    s_inv_loaded = false;
}

void zpack_set_battery_for_test(int pct, bool charging) {
    s_test_bat_pct = pct;
    s_test_bat_chg = charging;
}

void zpack_reset_for_test(void) {
    s_pack_count = 0u;
    s_catalog_count = 0u;
    s_quarantined_count = 0u;
    s_lru_hits = 0u;
    s_lru_misses = 0u;
    s_lru_tick = 1u;
    s_initialized = false;
    s_inv_loaded = false;
    s_reader_active = false;
    s_test_bat_pct = 85;
    s_test_bat_chg = false;
    s_last_error[0] = '\0';
    memset(s_packs, 0, sizeof(s_packs));
    memset(s_lru, 0, sizeof(s_lru));
    memset(&s_inv, 0, sizeof(s_inv));
}
#endif
