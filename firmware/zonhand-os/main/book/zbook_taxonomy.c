/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 *
 * Offline Book Taxonomy & Deterministic Expansion Pack Unlock Engine.
 */

#include "zbook_taxonomy.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM) && !defined(ZONHAND_HOST_TEST)
#include "esp_attr.h"
#include "esp_heap_caps.h"
#else
#ifndef EXT_RAM_BSS_ATTR
#define EXT_RAM_BSS_ATTR
#endif
#endif

static void *ztax_alloc_psram(size_t sz) {
#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM) && !defined(ZONHAND_HOST_TEST)
    void *p = heap_caps_calloc(1, sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) return p;
#endif
    return calloc(1, sz);
}

#define ZTAX_MAGIC UINT32_C(0x5A544158) /* 'ZTAX' */
#define ZTAX_VER   1u

static EXT_RAM_BSS_ATTR ztax_state_t s_tax;
static bool s_tax_loaded = false;
static uint32_t s_active_book_hash = 0u;
static char s_active_book_title[128] = "";
static char s_active_book_path[256] = "";

#ifdef ZONHAND_HOST_TEST
static char s_tax_test_root[256] = "/tmp/zonhand_zpack_test";
#endif

static const char *s_genre_names[ZTAX_GENRE_COUNT] = {
    "Văn học",            /* 0 */
    "Tiểu thuyết",        /* 1 */
    "Trinh thám",         /* 2 */
    "Tình cảm",           /* 3 */
    "Tiên hiệp",          /* 4 */
    "Thiếu nhi",          /* 5 */
    "Kỳ ảo",              /* 6 */
    "KH viễn tưởng",      /* 7 */
    "Lịch sử",            /* 8 */
    "Hồi ký",             /* 9 */
    "Thơ",                /* 10 */
    "Kịch",               /* 11 */
    "Tản văn",            /* 12 */
    "Khoa học",           /* 13 */
    "Du ký",              /* 14 */
    "Truyện ngắn",        /* 15 */
    "Sách minh họa",      /* 16 */
    "Sách nói",           /* 17 */
};

static uint32_t crc32_buf(const void *data, size_t len) {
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

static uint32_t fnv1a_str(const char *s) {
    uint32_t h = UINT32_C(2166136261);
    if (!s) return 0u;
    for (; *s; ++s) {
        h ^= (uint8_t)(*s);
        h *= UINT32_C(16777619);
    }
    return h ? h : 1u;
}

static const char *tax_root(void) {
#ifdef ZONHAND_HOST_TEST
    return s_tax_test_root;
#else
    return "/sdcard";
#endif
}

static bool tax_sd_ready(void) {
    struct stat st;
    return stat(tax_root(), &st) == 0 && S_ISDIR(st.st_mode);
}

static void tax_mkdir_p(const char *path) {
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

static void tax_save(void) {
    if (!tax_sd_ready()) return;
    char dir[240], path[288], tmp[320];
    snprintf(dir, sizeof(dir), "%s/.zonhand/state", tax_root());
    tax_mkdir_p(dir);
    snprintf(path, sizeof(path), "%s/book_taxonomy.bin", dir);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);

    s_tax.magic = ZTAX_MAGIC;
    s_tax.version = ZTAX_VER;
    s_tax.crc32 = crc32_buf(&s_tax, offsetof(ztax_state_t, crc32));

    FILE *f = fopen(tmp, "wb");
    if (!f) return;
    size_t w = fwrite(&s_tax, 1, sizeof(s_tax), f);
    int ferr = ferror(f);
    fflush(f);
    fsync(fileno(f));
    if (fclose(f) != 0 || ferr != 0 || w != sizeof(s_tax)) {
        unlink(tmp);
        return;
    }
    if (rename(tmp, path) != 0) unlink(tmp);
}

void zbook_taxonomy_init(void) {
    if (s_tax_loaded) return;
    memset(&s_tax, 0, sizeof(s_tax));
    s_tax.magic = ZTAX_MAGIC;
    s_tax.version = ZTAX_VER;
    s_tax.taxonomy_ver = 1u;
    s_tax_loaded = true;
    if (!tax_sd_ready()) return;

    char path[320];
    snprintf(path, sizeof(path), "%s/.zonhand/state/book_taxonomy.bin", tax_root());
    FILE *f = fopen(path, "rb");
    if (!f) return;
    ztax_state_t *tmp = (ztax_state_t *)ztax_alloc_psram(sizeof(*tmp));
    if (!tmp) {
        fclose(f);
        return;
    }
    size_t got = fread(tmp, 1, sizeof(*tmp), f);
    fclose(f);
    if (got == sizeof(*tmp) && tmp->magic == ZTAX_MAGIC && tmp->version == ZTAX_VER &&
        tmp->book_count <= ZTAX_MAX_BOOKS && tmp->evidence_count <= ZTAX_MAX_EVIDENCE &&
        tmp->crc32 == crc32_buf(tmp, offsetof(ztax_state_t, crc32))) {
        s_tax = *tmp;
    }
    free(tmp);
}

void zbook_taxonomy_get_state(ztax_state_t *out) {
    zbook_taxonomy_init();
    if (out) *out = s_tax;
}

static bool ci_contains(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; ++p) {
        size_t i = 0u;
        while (i < nl && p[i] != '\0' &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            ++i;
        }
        if (i == nl) return true;
    }
    return false;
}

static bool ci_ends_with(const char *s, const char *ext) {
    if (!s || !ext) return false;
    size_t sl = strlen(s), el = strlen(ext);
    if (sl < el) return false;
    return ci_contains(s + sl - el, ext);
}

static uint8_t classify_by_keywords(const char *title, const char *path, bool *out_trans) {
    if (out_trans) {
        *out_trans = ci_contains(title, "dịch") || ci_contains(path, "_dich") ||
                     ci_contains(title, "bản dịch") || ci_contains(title, "translat");
    }
    if (ci_ends_with(path, ".cbz") || ci_ends_with(path, ".cbr") ||
        ci_contains(title, "minh họa") || ci_contains(title, "comic") || ci_contains(title, "truyện tranh")) {
        return 16u;
    }
    if (ci_ends_with(path, ".mp3") || ci_contains(title, "audio") || ci_contains(title, "sách nói")) {
        return 17u;
    }
    if (ci_contains(title, "trinh thám") || ci_contains(path, "trinh_tham") ||
        ci_contains(title, "vụ án") || ci_contains(title, "sherlock") || ci_contains(title, "detective")) {
        return 2u;
    }
    if (ci_contains(title, "tiên hiệp") || ci_contains(title, "huyền huyễn") ||
        ci_contains(title, "kiếm hiệp") || ci_contains(path, "tien_hiep")) {
        return 4u;
    }
    if (ci_contains(title, "viễn tưởng") || ci_contains(title, "sci-fi") ||
        ci_contains(title, "vũ trụ") || ci_contains(path, "scifi")) {
        return 7u;
    }
    if (ci_contains(title, "kỳ ảo") || ci_contains(title, "fantasy") || ci_contains(path, "ky_ao")) {
        return 6u;
    }
    if (ci_contains(title, "tình cảm") || ci_contains(title, "ngôn tình") || ci_contains(title, "romance")) {
        return 3u;
    }
    if (ci_contains(title, "thiếu nhi") || ci_contains(title, "dế mèn") || ci_contains(path, "de_men")) {
        return 5u;
    }
    if (ci_contains(title, "lịch sử") || ci_contains(title, "sử") || ci_contains(title, "history")) {
        return 8u;
    }
    if (ci_contains(title, "hồi ký") || ci_contains(title, "tiểu sử") || ci_contains(title, "biography")) {
        return 9u;
    }
    if (ci_contains(title, "thơ") || ci_contains(title, "tập thơ") || ci_contains(title, "poetry")) {
        return 10u;
    }
    if (ci_contains(title, "kịch") || ci_contains(title, "vở kịch")) {
        return 11u;
    }
    if (ci_contains(title, "tản văn") || ci_contains(title, "tiểu luận") || ci_contains(title, "essay")) {
        return 12u;
    }
    if (ci_contains(title, "khoa học") || ci_contains(title, "vật lý") || ci_contains(title, "science")) {
        return 13u;
    }
    if (ci_contains(title, "du ký") || ci_contains(title, "hành trình") || ci_contains(title, "travel")) {
        return 14u;
    }
    if (ci_contains(title, "truyện ngắn") || ci_contains(title, "novella")) {
        return 15u;
    }
    if (ci_contains(title, "tiểu thuyết") || ci_contains(title, "novel")) {
        return 1u;
    }
    return 0u; /* Default: Văn học */
}

static ztax_book_rec_t *find_or_add_book(uint32_t book_hash, uint8_t default_genre, bool is_trans) {
    for (uint16_t i = 0u; i < s_tax.book_count; ++i) {
        if (s_tax.books[i].book_hash == book_hash) return &s_tax.books[i];
    }
    if (s_tax.book_count >= ZTAX_MAX_BOOKS) return NULL;
    ztax_book_rec_t *rec = &s_tax.books[s_tax.book_count++];
    memset(rec, 0, sizeof(*rec));
    rec->book_hash = book_hash;
    rec->genre_id = default_genre;
    rec->source = (uint8_t)ZTAX_SRC_RULE;
    rec->is_translation = is_trans ? 1u : 0u;
    rec->taxonomy_ver = s_tax.taxonomy_ver;
    return rec;
}

uint8_t zbook_taxonomy_classify(uint32_t book_hash, const char *title, const char *path,
                                ztax_source_t *out_source) {
    zbook_taxonomy_init();
    for (uint16_t i = 0u; i < s_tax.book_count; ++i) {
        if (s_tax.books[i].book_hash == book_hash) {
            if (out_source) *out_source = (ztax_source_t)s_tax.books[i].source;
            return s_tax.books[i].genre_id;
        }
    }
    bool is_trans = false;
    uint8_t g = classify_by_keywords(title ? title : "", path ? path : "", &is_trans);
    if (out_source) *out_source = ZTAX_SRC_RULE;
    return g;
}

bool zbook_taxonomy_set_user_genre(uint32_t book_hash, uint8_t genre_id) {
    zbook_taxonomy_init();
    if (!book_hash || genre_id >= ZTAX_GENRE_COUNT) return false;
    if (s_tax.taxonomy_ver < UINT16_MAX) ++s_tax.taxonomy_ver;
    ztax_book_rec_t *rec = find_or_add_book(book_hash, genre_id, false);
    if (!rec) return false;
    rec->genre_id = genre_id;
    rec->source = (uint8_t)ZTAX_SRC_USER;
    rec->taxonomy_ver = s_tax.taxonomy_ver;
    if (rec->completed_cnt > 0u) {
        s_tax.genre_completed[genre_id]++;
    }
    tax_save();
    return true;
}

const char *zbook_taxonomy_genre_name(uint8_t genre_id) {
    if (genre_id >= ZTAX_GENRE_COUNT) return "Văn học";
    return s_genre_names[genre_id];
}

static bool has_evidence(uint32_t book_hash, uint16_t tax_ver, uint32_t rule_hash) {
    for (uint16_t i = 0u; i < s_tax.evidence_count; ++i) {
        if (s_tax.evidence[i].book_hash == book_hash &&
            s_tax.evidence[i].taxonomy_ver == tax_ver &&
            s_tax.evidence[i].rule_hash == rule_hash) {
            return true;
        }
    }
    return false;
}

static void record_evidence(uint32_t book_hash, uint16_t tax_ver, uint32_t rule_hash) {
    if (has_evidence(book_hash, tax_ver, rule_hash)) return;
    if (s_tax.evidence_count < ZTAX_MAX_EVIDENCE) {
        ztax_evidence_t *ev = &s_tax.evidence[s_tax.evidence_count++];
        ev->book_hash = book_hash;
        ev->taxonomy_ver = tax_ver;
        ev->rule_hash = rule_hash;
    }
}

static uint32_t distinct_genres_completed_at_least(uint16_t min_books) {
    uint32_t c = 0u;
    for (uint32_t i = 0u; i < ZTAX_GENRE_COUNT; ++i) {
        if (s_tax.genre_completed[i] >= min_books) ++c;
    }
    return c;
}

static bool check_rule_satisfied(const zpack_mounted_t *pack, const zpack_item_meta_t *item,
                                 uint32_t *out_cur, uint32_t *out_target) {
    uint32_t cur = 0u, tgt = 1u;
    const char *r = item->unlock_rule;
    bool ok = false;

    if (item->category == ZPACK_CAT_GENRE) {
        if (strcmp(r, "genre.first_completed") == 0 && item->param_code < ZTAX_GENRE_COUNT) {
            cur = s_tax.genre_completed[item->param_code];
            tgt = 1u;
            ok = cur >= 1u;
        } else if (strcmp(r, "reading.reread") == 0) {
            cur = s_tax.rereads; tgt = 1u; ok = cur >= 1u;
        } else if (strcmp(r, "facet.translation") == 0) {
            cur = s_tax.translations_done; tgt = 1u; ok = cur >= 1u;
        } else if (strcmp(r, "cadence.slow_chapter") == 0) {
            cur = s_tax.slow_chapters; tgt = 1u; ok = cur >= 1u;
        } else if (strcmp(r, "genre.five") == 0) {
            uint32_t v = s_tax.genre_completed[0] > s_tax.genre_completed[1]
                         ? s_tax.genre_completed[0] : s_tax.genre_completed[1];
            cur = v; tgt = 5u; ok = cur >= 5u;
        } else if (strcmp(r, "genre.broad_reader") == 0) {
            cur = distinct_genres_completed_at_least(1u);
            tgt = 5u; ok = cur >= 5u;
        } else if (strcmp(r, "genre.seasoned_reader") == 0) {
            cur = distinct_genres_completed_at_least(3u);
            tgt = 3u; ok = cur >= 3u;
        }
    } else if (item->category == ZPACK_CAT_RITUAL) {
        if (strcmp(r, "ritual.first_session") == 0) {
            cur = s_tax.total_sessions; tgt = 1u; ok = cur >= 1u;
        } else if (strcmp(r, "ritual.five_days") == 0) {
            cur = s_tax.active_days; tgt = 5u; ok = cur >= 5u;
        } else if (strcmp(r, "ritual.seven_days") == 0) {
            cur = s_tax.active_days; tgt = 7u; ok = cur >= 7u;
        } else if (strcmp(r, "ritual.ten_chapters") == 0) {
            cur = s_tax.total_chapters_done; tgt = 10u; ok = cur >= 10u;
        } else if (strcmp(r, "ritual.three_books") == 0) {
            cur = s_tax.total_books_done; tgt = 3u; ok = cur >= 3u;
        } else if (strcmp(r, "ritual.return_7d") == 0) {
            cur = s_tax.returned_after_7d_cnt; tgt = 1u; ok = cur >= 1u;
        } else if (strcmp(r, "ritual.silent_hour") == 0) {
            cur = s_tax.silent_hours; tgt = 1u; ok = cur >= 1u;
        } else if (strcmp(r, "ritual.night_sessions") == 0) {
            cur = s_tax.night_sessions; tgt = 1u; ok = cur >= 1u;
        } else if (strcmp(r, "ritual.dawn_sessions") == 0) {
            cur = s_tax.dawn_sessions; tgt = 1u; ok = cur >= 1u;
        } else if (strcmp(r, "ritual.steady_cadence") == 0) {
            cur = s_tax.total_sessions; tgt = 10u; ok = cur >= 10u;
        } else if (strcmp(r, "ritual.ten_books") == 0) {
            cur = s_tax.total_books_done; tgt = 10u; ok = cur >= 10u;
        } else if (strcmp(r, "ritual.four_languages") == 0) {
            cur = s_tax.translations_done; tgt = 4u; ok = cur >= 4u;
        } else if (strcmp(r, "ritual.share_bookpost") == 0) {
            cur = s_tax.shared_ink_posts; tgt = 1u; ok = cur >= 1u;
        } else if (strcmp(r, "ritual.twentyfive_books") == 0) {
            cur = s_tax.total_books_done; tgt = 25u; ok = cur >= 25u;
        } else if (strcmp(r, "ritual.calendar_year") == 0) {
            cur = s_tax.active_days; tgt = 30u; ok = cur >= 30u;
        } else if (strcmp(r, "ritual.complete_collection") == 0) {
            uint32_t non_u = 0u;
            for (uint16_t k = 0u; k + 1u < pack->item_count; ++k) {
                if (zpack_is_item_owned(pack->items[k].id)) ++non_u;
            }
            cur = non_u; tgt = pack->item_count > 1u ? (uint32_t)(pack->item_count - 1u) : 15u;
            ok = cur >= tgt;
        }
    } else if (item->category == ZPACK_CAT_ARCANA) {
        if (strcmp(r, "arcana.three_fantasy") == 0) {
            cur = s_tax.genre_completed[6]; tgt = 3u; ok = cur >= 3u;
        } else if (strcmp(r, "arcana.three_genres") == 0) {
            cur = distinct_genres_completed_at_least(1u); tgt = 3u; ok = cur >= 3u;
        } else if (strcmp(r, "arcana.night_fantasy") == 0) {
            cur = (s_tax.night_sessions > 0u && s_tax.genre_completed[6] > 0u) ? 1u : 0u;
            tgt = 1u; ok = cur >= 1u;
        } else if (strcmp(r, "arcana.literary_poetry") == 0) {
            cur = (s_tax.genre_completed[0] > 0u ? 1u : 0u) + (s_tax.genre_completed[10] > 0u ? 1u : 0u);
            tgt = 2u; ok = cur >= 2u;
        } else if (strcmp(r, "arcana.sci_fantasy") == 0) {
            cur = (s_tax.genre_completed[13] > 0u ? 1u : 0u) + (s_tax.genre_completed[6] > 0u ? 1u : 0u);
            tgt = 2u; ok = cur >= 2u;
        } else if (strcmp(r, "arcana.five_collections") == 0) {
            cur = zpack_mounted_count(); tgt = 5u; ok = cur >= 5u;
        } else if (strcmp(r, "arcana.long_form") == 0) {
            cur = s_tax.long_form_done; tgt = 1u; ok = cur >= 1u;
        } else if (strcmp(r, "arcana.pop_science") == 0) {
            cur = s_tax.genre_completed[13]; tgt = 1u; ok = cur >= 1u;
        } else if (strcmp(r, "arcana.reread_literary") == 0) {
            cur = (s_tax.rereads > 0u && s_tax.genre_completed[0] > 0u) ? 1u : 0u;
            tgt = 1u; ok = cur >= 1u;
        } else if (strcmp(r, "arcana.five_genres") == 0) {
            cur = distinct_genres_completed_at_least(1u); tgt = 5u; ok = cur >= 5u;
        } else if (strcmp(r, "arcana.magic_lock_quest") == 0) {
            cur = zpack_total_mounted_owned(); tgt = 10u; ok = cur >= 10u;
        } else if (strcmp(r, "arcana.twelve_books") == 0) {
            cur = s_tax.total_books_done; tgt = 12u; ok = cur >= 12u;
        } else if (strcmp(r, "arcana.science_scifi") == 0) {
            cur = (s_tax.genre_completed[13] > 0u ? 1u : 0u) + (s_tax.genre_completed[7] > 0u ? 1u : 0u);
            tgt = 2u; ok = cur >= 2u;
        } else if (strcmp(r, "arcana.landmark_milestone") == 0) {
            uint32_t lm = 0u;
            const zpack_mounted_t *vn = zpack_find_pack("landmarks.vn.v1");
            const zpack_mounted_t *wd = zpack_find_pack("landmarks.world.v1");
            if (vn) lm += zpack_pack_owned_count(vn);
            if (wd) lm += zpack_pack_owned_count(wd);
            cur = lm; tgt = 5u; ok = cur >= 5u;
        } else if (strcmp(r, "arcana.arcana_subset") == 0) {
            uint32_t own = zpack_pack_owned_count(pack);
            cur = own; tgt = 8u; ok = cur >= 8u;
        } else if (strcmp(r, "arcana.master_collection") == 0) {
            uint32_t non_u = 0u;
            for (uint16_t k = 0u; k + 1u < pack->item_count; ++k) {
                if (zpack_is_item_owned(pack->items[k].id)) ++non_u;
            }
            cur = non_u; tgt = pack->item_count > 1u ? (uint32_t)(pack->item_count - 1u) : 15u;
            ok = cur >= tgt;
        }
    } else if (item->category == ZPACK_CAT_MAGIC) {
        uint32_t magic_own = zpack_pack_owned_count(pack);
        if (strcmp(r, "magic.first_unlock") == 0) {
            cur = s_tax.total_sessions; tgt = 1u; ok = cur >= 1u;
        } else if (strcmp(r, "pack.progress_gate") == 0) {
            cur = zpack_mounted_count(); tgt = 2u; ok = cur >= 2u;
        } else if (strcmp(r, "magic.three_unlocked") == 0) {
            cur = magic_own; tgt = 3u; ok = cur >= 3u;
        } else if (strcmp(r, "magic.five_unlocked") == 0) {
            cur = magic_own; tgt = 5u; ok = cur >= 5u;
        } else if (strcmp(r, "magic.collection_direction") == 0) {
            cur = distinct_genres_completed_at_least(1u); tgt = 2u; ok = cur >= 2u;
        } else if (strcmp(r, "magic.clip_unlocked") == 0) {
            cur = zpack_has_equipped_item(NULL, 0u, NULL, 0u) ? 1u : 0u; tgt = 1u; ok = cur >= 1u;
        } else if (strcmp(r, "magic.hint_key") == 0) {
            cur = s_tax.total_chapters_done; tgt = 5u; ok = cur >= 5u;
        } else if (strcmp(r, "magic.scene_accent") == 0) {
            cur = (s_tax.dawn_sessions > 0u ? 1u : 0u) +
                  (s_tax.afternoon_sessions > 0u ? 1u : 0u) +
                  (s_tax.night_sessions > 0u ? 1u : 0u);
            tgt = 3u; ok = cur >= 3u;
        } else if (strcmp(r, "magic.static_light") == 0) {
            cur = s_tax.night_sessions; tgt = 15u; ok = cur >= 15u;
        } else if (strcmp(r, "magic.reveal_milestone") == 0) {
            cur = s_tax.total_books_done; tgt = 4u; ok = cur >= 4u;
        } else if (strcmp(r, "magic.eleven_unlocked") == 0) {
            cur = magic_own; tgt = 11u; ok = cur >= 11u;
        } else if (strcmp(r, "magic.complete_collection") == 0) {
            uint32_t non_u = 0u;
            for (uint16_t k = 0u; k + 1u < pack->item_count; ++k) {
                if (zpack_is_item_owned(pack->items[k].id)) ++non_u;
            }
            cur = non_u; tgt = pack->item_count > 1u ? (uint32_t)(pack->item_count - 1u) : 11u;
            ok = cur >= tgt;
        }
    } else {
        /* Landmarks VN & World: deterministic quests 01..20 */
        uint32_t q = (uint32_t)item->param_code + 1u;
        if (q >= 20u) {
            uint32_t non_u = 0u;
            for (uint16_t k = 0u; k + 1u < pack->item_count; ++k) {
                if (zpack_is_item_owned(pack->items[k].id)) ++non_u;
            }
            cur = non_u; tgt = pack->item_count > 1u ? (uint32_t)(pack->item_count - 1u) : 19u;
            ok = cur >= tgt;
        } else if (item->category == ZPACK_CAT_LANDMARK_VN) {
            cur = s_tax.total_chapters_done;
            tgt = q * 2u;
            ok = cur >= tgt;
        } else {
            cur = s_tax.active_days + s_tax.total_books_done * 2u;
            tgt = q * 2u;
            ok = cur >= tgt;
        }
    }

    if (out_cur) *out_cur = cur;
    if (out_target) *out_target = tgt;
    return ok;
}

uint32_t zbook_taxonomy_evaluate_packs(void) {
    zbook_taxonomy_init();
    uint32_t newly = 0u;
    uint32_t npacks = zpack_mounted_count();
    uint32_t now_s = (uint32_t)time(NULL);

    /* Two passes so interdependent rules & #last Unique checks cascade cleanly */
    for (int pass = 0; pass < 2; ++pass) {
        for (uint32_t pi = 0u; pi < npacks; ++pi) {
            const zpack_mounted_t *p = zpack_get_mounted(pi);
            if (!p || !p->mounted) continue;
            for (uint16_t ii = 0u; ii < p->item_count; ++ii) {
                const zpack_item_meta_t *it = &p->items[ii];
                if (zpack_is_item_owned(it->id)) continue;
                if (check_rule_satisfied(p, it, NULL, NULL)) {
                    if (zpack_unlock_item(p->pack_id, it->id, now_s)) ++newly;
                }
            }
        }
    }
    return newly;
}

void zbook_taxonomy_set_active_book(uint32_t book_hash, const char *title, const char *path) {
    s_active_book_hash = book_hash;
    snprintf(s_active_book_title, sizeof(s_active_book_title), "%s", title ? title : "");
    snprintf(s_active_book_path, sizeof(s_active_book_path), "%s", path ? path : "");
}

uint32_t zbook_taxonomy_on_session_exit(uint32_t book_hash, const char *book_title,
                                        const char *book_path, uint32_t seconds,
                                        uint32_t turns, int local_hour,
                                        uint32_t chapters_done, bool book_finished,
                                        bool returned_after_7d, uint32_t current_streak) {
    zbook_taxonomy_init();
    (void)current_streak;
    if ((!book_title || !book_title[0]) && book_hash != 0u && book_hash == s_active_book_hash) {
        book_title = s_active_book_title;
        if (!book_path || !book_path[0]) book_path = s_active_book_path;
    }

    bool is_trans = false;
    uint8_t detected_genre = classify_by_keywords(book_title ? book_title : "",
                                                  book_path ? book_path : "", &is_trans);
    ztax_book_rec_t *brec = NULL;
    if (book_hash != 0u) {
        brec = find_or_add_book(book_hash, detected_genre, is_trans);
    }

    if (seconds >= 480u) {
        ++s_tax.total_sessions;
        uint32_t day = (uint32_t)(time(NULL) / 86400);
        if (day != 0u && s_tax.last_active_day != day) {
            s_tax.last_active_day = day;
            ++s_tax.active_days;
        }
        if (local_hour >= 0) {
            if (local_hour >= 22 || local_hour < 4) ++s_tax.night_sessions;
            else if (local_hour < 9) ++s_tax.dawn_sessions;
            else ++s_tax.afternoon_sessions;
        }
        if (seconds >= 2700u) ++s_tax.silent_hours;
    }

    if (chapters_done > 0u) {
        s_tax.total_chapters_done += chapters_done;
        if (seconds >= chapters_done * 180u && turns >= 4u) {
            ++s_tax.slow_chapters;
        }
    }
    if (returned_after_7d) ++s_tax.returned_after_7d_cnt;

    if (book_finished && book_hash != 0u && brec) {
        uint32_t comp_rule = fnv1a_str("book_completed");
        if (!has_evidence(book_hash, s_tax.taxonomy_ver, comp_rule)) {
            record_evidence(book_hash, s_tax.taxonomy_ver, comp_rule);
            uint8_t g = brec->genre_id < ZTAX_GENRE_COUNT ? brec->genre_id : 0u;
            ++s_tax.genre_completed[g];
            ++s_tax.total_books_done;
            if (brec->is_translation) ++s_tax.translations_done;
            if (chapters_done >= 20u || turns >= 150u) ++s_tax.long_form_done;
            ++brec->completed_cnt;
        } else {
            /* Deterministic reread signal when a finished book is completed in a later exit */
            uint32_t rr_rule = fnv1a_str("book_reread");
            if (seconds >= 480u && !has_evidence(book_hash, s_tax.taxonomy_ver, rr_rule)) {
                record_evidence(book_hash, s_tax.taxonomy_ver, rr_rule);
                ++s_tax.rereads;
            }
        }
    }

    tax_save();
    return zbook_taxonomy_evaluate_packs();
}

void zbook_taxonomy_note_ink_share(void) {
    zbook_taxonomy_init();
    ++s_tax.shared_ink_posts;
    tax_save();
    (void)zbook_taxonomy_evaluate_packs();
}

void zbook_taxonomy_item_progress_text(const zpack_mounted_t *pack,
                                       const zpack_item_meta_t *item,
                                       char *out, size_t cap) {
    if (!out || cap == 0u) return;
    if (!pack || !item) {
        out[0] = '\0';
        return;
    }
    if (zpack_is_item_owned(item->id)) {
        if (zpack_is_item_equipped(pack->pack_id, item->id)) {
            snprintf(out, cap, "Đang đeo làm dấu ấn");
        } else {
            snprintf(out, cap, "Đã mở · Chạm để đeo");
        }
        return;
    }

    uint32_t cur = 0u, tgt = 1u;
    (void)check_rule_satisfied(pack, item, &cur, &tgt);
    if (cur > tgt) cur = tgt;

    if (item->category == ZPACK_CAT_GENRE &&
        strcmp(item->unlock_rule, "genre.first_completed") == 0 &&
        item->param_code < ZTAX_GENRE_COUNT) {
        snprintf(out, cap, "Xong %s (%lu/%lu)",
                 zbook_taxonomy_genre_name(item->param_code),
                 (unsigned long)cur, (unsigned long)tgt);
    } else if (item->category == ZPACK_CAT_LANDMARK_VN) {
        snprintf(out, cap, "Hành trình %lu/%lu ch.", (unsigned long)cur, (unsigned long)tgt);
    } else if (item->category == ZPACK_CAT_LANDMARK_WORLD) {
        snprintf(out, cap, "Dấu chân %lu/%lu mốc", (unsigned long)cur, (unsigned long)tgt);
    } else if (item->rarity == 4u) {
        snprintf(out, cap, "Đủ %lu/%lu tự mở Độc bản", (unsigned long)cur, (unsigned long)tgt);
    } else {
        snprintf(out, cap, "Tiến độ: %lu / %lu", (unsigned long)cur, (unsigned long)tgt);
    }
}

#ifdef ZONHAND_HOST_TEST
void zbook_taxonomy_set_root_dir_for_test(const char *root_dir) {
    if (root_dir && root_dir[0]) {
        snprintf(s_tax_test_root, sizeof(s_tax_test_root), "%s", root_dir);
    }
    s_tax_loaded = false;
}

void zbook_taxonomy_reset_for_test(void) {
    s_tax_loaded = false;
    memset(&s_tax, 0, sizeof(s_tax));
    s_tax.magic = ZTAX_MAGIC;
    s_tax.version = ZTAX_VER;
    s_tax.taxonomy_ver = 1u;
}
#endif
