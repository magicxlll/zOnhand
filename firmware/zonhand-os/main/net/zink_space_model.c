/* SPDX-License-Identifier: Apache-2.0 */
#include "zink_space_model.h"

#include "cJSON.h"
#include <stdio.h>
#include <string.h>

static const char *const k_drifting_aliases[] = {
    "Một người đọc",
    "Người đọc đêm",
    "Bạn đọc ẩn danh",
    "Độc giả bên đèn",
    "Người giữ trang",
    "Khách tiệm sách cũ",
};

size_t zink_utf8_codepoint_count(const char *utf8, size_t max_bytes) {
    if (!utf8) return 0;
    size_t count = 0;
    size_t i = 0;
    while (i < max_bytes && utf8[i] != '\0') {
        unsigned char c = (unsigned char)utf8[i];
        size_t adv = 1;
        if ((c & 0x80u) == 0u) adv = 1;
        else if ((c & 0xE0u) == 0xC0u) adv = 2;
        else if ((c & 0xF0u) == 0xE0u) adv = 3;
        else if ((c & 0xF8u) == 0xF0u) adv = 4;
        if (i + adv > max_bytes) break;
        i += adv;
        ++count;
    }
    return count;
}

uint32_t zink_crc32(const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFu;
    if (!p) return 0u;
    for (size_t i = 0; i < len; ++i) {
        crc ^= p[i];
        for (int b = 0; b < 8; ++b) {
            uint32_t mask = (uint32_t)(-(int32_t)(crc & 1u));
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

bool zink_validate_commentary(const char *utf8, bool allow_empty) {
    if (!utf8 || !utf8[0]) return allow_empty;
    size_t len = strlen(utf8);
    if (len >= 600u) return false;
    size_t cps = zink_utf8_codepoint_count(utf8, len);
    return (allow_empty ? cps <= ZINK_MAX_COMMENT_CHARS : (cps >= 1u && cps <= ZINK_MAX_COMMENT_CHARS));
}

bool zink_validate_quote(const char *utf8) {
    if (!utf8 || !utf8[0]) return false;
    size_t len = strlen(utf8);
    if (len == 0 || len >= 600u) return false;
    size_t cps = zink_utf8_codepoint_count(utf8, len);
    return cps >= 1u && cps <= ZINK_MAX_QUOTE_CHARS;
}

bool zink_validate_display_name(const char *utf8) {
    if (!utf8 || !utf8[0]) return false;
    size_t len = strlen(utf8);
    if (len == 0 || len >= 76u) return false;
    size_t cps = zink_utf8_codepoint_count(utf8, len);
    return cps >= 1u && cps <= ZINK_MAX_ALIAS_CHARS;
}

const char *zink_pick_drifting_alias(uint32_t seed) {
    size_t n = sizeof(k_drifting_aliases) / sizeof(k_drifting_aliases[0]);
    return k_drifting_aliases[seed % n];
}

static size_t trim_copy(const char *src, char *dst, size_t cap) {
    if (!dst || cap == 0) return 0;
    if (!src) {
        dst[0] = '\0';
        return 0;
    }
    while (*src == ' ' || *src == '\t' || *src == '\n' || *src == '\r') ++src;
    size_t len = strlen(src);
    while (len > 0 && (src[len - 1] == ' ' || src[len - 1] == '\t' ||
                       src[len - 1] == '\n' || src[len - 1] == '\r')) {
        --len;
    }
    if (len >= cap) len = cap - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
    return len;
}

static uint32_t utf8_next_cp(const unsigned char **pp) {
    const unsigned char *p = *pp;
    uint32_t cp = *p;
    if (cp < 0x80u) {
        *pp = p + 1;
        if (cp >= 'A' && cp <= 'Z') cp = (uint32_t)(cp - 'A' + 'a');
        return cp;
    }
    if ((cp & 0xE0u) == 0xC0u && p[1]) {
        cp = ((uint32_t)(p[0] & 0x1Fu) << 6) | (uint32_t)(p[1] & 0x3Fu);
        *pp = p + 2;
        return cp;
    }
    if ((cp & 0xF0u) == 0xE0u && p[1] && p[2]) {
        cp = ((uint32_t)(p[0] & 0x0Fu) << 12) | ((uint32_t)(p[1] & 0x3Fu) << 6) | (uint32_t)(p[2] & 0x3Fu);
        *pp = p + 3;
        return cp;
    }
    if ((cp & 0xF8u) == 0xF0u && p[1] && p[2] && p[3]) {
        cp = ((uint32_t)(p[0] & 0x07u) << 18) | ((uint32_t)(p[1] & 0x3Fu) << 12) |
             ((uint32_t)(p[2] & 0x3Fu) << 6) | (uint32_t)(p[3] & 0x3Fu);
        *pp = p + 4;
        return cp;
    }
    *pp = p + 1;
    return cp;
}

void zink_canonical_book_ref(const char *isbn, const char *title, const char *author,
                             char *out_ref, size_t cap) {
    if (!out_ref || cap == 0) return;
    if (isbn && isbn[0]) {
        char clean[32] = {0};
        size_t j = 0;
        for (const char *p = isbn; *p && j + 1 < sizeof(clean); ++p) {
            char c = *p;
            if ((c >= '0' && c <= '9') || c == 'x' || c == 'X') {
                clean[j++] = (c == 'x') ? 'X' : c;
            }
        }
        if (j >= 10u) {
            snprintf(out_ref, cap, "isbn_%s", clean);
            return;
        }
    }

    char t_trim[128], a_trim[80];
    trim_copy(title, t_trim, sizeof(t_trim));
    trim_copy(author, a_trim, sizeof(a_trim));

    /* Exact match with server canonicalBookRef(): FNV-1a 32-bit over lowercase(title)|lowercase(author) */
    uint32_t h = 2166136261u;
    const unsigned char *pt = (const unsigned char *)t_trim;
    while (*pt) {
        uint32_t cp = utf8_next_cp(&pt);
        h ^= (cp & 0xFFu);
        h *= 16777619u;
    }
    h ^= (uint32_t)'|';
    h *= 16777619u;
    const unsigned char *pa = (const unsigned char *)a_trim;
    while (*pa) {
        uint32_t cp = utf8_next_cp(&pa);
        h ^= (cp & 0xFFu);
        h *= 16777619u;
    }
    snprintf(out_ref, cap, "bk_%08x", (unsigned)h);
}

static void copy_json_str(const cJSON *obj, const char *field, char *dst, size_t cap) {
    if (!dst || cap == 0) return;
    dst[0] = '\0';
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, field);
    if (cJSON_IsString(item) && item->valuestring) {
        snprintf(dst, cap, "%s", item->valuestring);
    }
}

bool zink_parse_feed_json(const char *json, size_t len, zink_book_post_t *out_posts,
                          size_t max_posts, size_t *out_count,
                          char *out_cursor, size_t cursor_cap) {
    if (out_count) *out_count = 0;
    if (out_cursor && cursor_cap > 0) out_cursor[0] = '\0';
    if (!json || len == 0 || len > ZINK_MAX_RESP_BYTES || !out_posts || max_posts == 0) {
        return false;
    }

    cJSON *root = cJSON_ParseWithLength(json, len);
    if (!root || !cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return false;
    }

    if (out_cursor && cursor_cap > 0) {
        copy_json_str(root, "next_cursor", out_cursor, cursor_cap);
    }

    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(root, "posts");
    if (!cJSON_IsArray(arr)) {
        cJSON_Delete(root);
        return false;
    }

    size_t cap = max_posts < ZINK_FEED_PAGE_LIMIT ? max_posts : ZINK_FEED_PAGE_LIMIT;
    size_t n = 0;
    const cJSON *item = NULL;
    cJSON_ArrayForEach(item, arr) {
        if (n >= cap) break;
        if (!cJSON_IsObject(item)) continue;

        zink_book_post_t *p = &out_posts[n];
        memset(p, 0, sizeof(*p));
        copy_json_str(item, "post_id", p->post_id, sizeof(p->post_id));
        copy_json_str(item, "book_ref", p->book_ref, sizeof(p->book_ref));
        copy_json_str(item, "title_snapshot", p->title_snapshot, sizeof(p->title_snapshot));
        if (!p->title_snapshot[0]) {
            copy_json_str(item, "title", p->title_snapshot, sizeof(p->title_snapshot));
        }
        copy_json_str(item, "author_snapshot", p->author_snapshot, sizeof(p->author_snapshot));
        copy_json_str(item, "cover_ref", p->cover_ref, sizeof(p->cover_ref));
        copy_json_str(item, "category", p->category, sizeof(p->category));
        copy_json_str(item, "quote_text", p->quote_text, sizeof(p->quote_text));
        copy_json_str(item, "commentary", p->commentary, sizeof(p->commentary));
        copy_json_str(item, "display_name_snapshot", p->display_name_snapshot, sizeof(p->display_name_snapshot));
        if (!p->display_name_snapshot[0]) {
            snprintf(p->display_name_snapshot, sizeof(p->display_name_snapshot), "Một người đọc");
        }

        char st[24] = {0};
        copy_json_str(item, "status", st, sizeof(st));
        p->status = (strcmp(st, "finished") == 0) ? ZINK_BOOK_STATUS_FINISHED : ZINK_BOOK_STATUS_READING;

        char pk[16] = {0};
        copy_json_str(item, "post_kind", pk, sizeof(pk));
        p->post_kind = (strcmp(pk, "quote") == 0 || p->quote_text[0] != '\0') ? ZINK_POST_QUOTE : ZINK_POST_BOOK;

        const cJSON *ts = cJSON_GetObjectItemCaseSensitive(item, "created_at");
        p->created_at_s = cJSON_IsNumber(ts) ? (uint64_t)ts->valuedouble : 0u;
        const cJSON *lc = cJSON_GetObjectItemCaseSensitive(item, "like_count");
        p->like_count = cJSON_IsNumber(lc) ? (int32_t)lc->valueint : 0;
        const cJSON *wc = cJSON_GetObjectItemCaseSensitive(item, "want_count");
        p->want_count = cJSON_IsNumber(wc) ? (int32_t)wc->valueint : 0;
        const cJSON *fc = cJSON_GetObjectItemCaseSensitive(item, "finished_count");
        p->finished_count = cJSON_IsNumber(fc) ? (int32_t)fc->valueint : 0;
        const cJSON *tc = cJSON_GetObjectItemCaseSensitive(item, "thanks_count");
        p->thanks_count = cJSON_IsNumber(tc) ? (int32_t)tc->valueint : 0;
        const cJSON *lm = cJSON_GetObjectItemCaseSensitive(item, "liked_by_me");
        p->liked_by_me = cJSON_IsTrue(lm);
        const cJSON *im = cJSON_GetObjectItemCaseSensitive(item, "is_mine");
        p->is_mine = cJSON_IsTrue(im);
        const cJSON *cv = cJSON_GetObjectItemCaseSensitive(item, "content_version");
        p->content_version = cJSON_IsNumber(cv) ? (uint16_t)cv->valueint : 1u;

        if (!p->post_id[0] || !p->title_snapshot[0]) continue;
        if (!p->book_ref[0]) {
            zink_canonical_book_ref(NULL, p->title_snapshot, p->author_snapshot,
                                    p->book_ref, sizeof(p->book_ref));
        }
        ++n;
    }

    cJSON_Delete(root);
    if (out_count) *out_count = n;
    return true;
}
