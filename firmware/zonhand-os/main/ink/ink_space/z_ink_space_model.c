/* SPDX-License-Identifier: Apache-2.0 */
#include "z_ink_space_model.h"
#include "../core/z_store.h"
#include "../renderer/z_font_service.h"

#include "cJSON.h"
#include <ctype.h>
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

bool z_ink_validate_commentary(const char *utf8) {
    if (!utf8 || !utf8[0]) return false;
    size_t len = strlen(utf8);
    if (len == 0 || len >= 600) return false;
    size_t cps = z_utf8_codepoint_count(utf8, len);
    return cps >= 1u && cps <= Z_INK_MAX_COMMENT_CHARS;
}

bool z_ink_validate_display_name(const char *utf8) {
    if (!utf8 || !utf8[0]) return false;
    size_t len = strlen(utf8);
    if (len == 0 || len >= 76) return false;
    size_t cps = z_utf8_codepoint_count(utf8, len);
    return cps >= 1u && cps <= Z_INK_MAX_ALIAS_CHARS;
}

const char *z_ink_pick_drifting_alias(uint32_t seed) {
    size_t n = sizeof(k_drifting_aliases) / sizeof(k_drifting_aliases[0]);
    return k_drifting_aliases[seed % n];
}

void z_ink_canonical_book_ref(const char *isbn, const char *title, const char *author,
                              char *out_ref, size_t cap) {
    if (!out_ref || cap == 0) return;
    if (isbn && isbn[0]) {
        snprintf(out_ref, cap, "isbn_%s", isbn);
        return;
    }
    char norm[220];
    size_t j = 0;
    const char *src[2] = {title ? title : "", author ? author : ""};
    for (int s = 0; s < 2; ++s) {
        if (s == 1 && j < sizeof(norm) - 2) norm[j++] = '|';
        for (const unsigned char *p = (const unsigned char *)src[s]; *p && j < sizeof(norm) - 1; ++p) {
            unsigned char ch = *p;
            if (ch >= 'A' && ch <= 'Z') ch = (unsigned char)(ch - 'A' + 'a');
            if (ch == ' ' || ch == '\t' || ch == '\n') continue;
            norm[j++] = (char)ch;
        }
    }
    norm[j] = '\0';
    uint32_t h1 = z_store_crc32(norm, j);
    uint32_t h2 = z_store_crc32(src[0], strlen(src[0]));
    snprintf(out_ref, cap, "bk_%08x%08x", (unsigned)h1, (unsigned)h2);
}

static void copy_json_str(const cJSON *obj, const char *field, char *dst, size_t cap) {
    if (!dst || cap == 0) return;
    dst[0] = '\0';
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, field);
    if (cJSON_IsString(item) && item->valuestring) {
        snprintf(dst, cap, "%s", item->valuestring);
    }
}

bool z_ink_parse_feed_json(const char *json, size_t len, z_book_post_t *out_posts,
                           size_t max_posts, size_t *out_count,
                           char *out_cursor, size_t cursor_cap) {
    if (out_count) *out_count = 0;
    if (out_cursor && cursor_cap > 0) out_cursor[0] = '\0';
    if (!json || len == 0 || len > Z_INK_MAX_RESP_BYTES || !out_posts || max_posts == 0) {
        return false;
    }

    cJSON *root = cJSON_ParseWithLength(json, len);
    if (!root || !cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return false;
    }

    const cJSON *cursor = cJSON_GetObjectItemCaseSensitive(root, "next_cursor");
    if (cJSON_IsString(cursor) && cursor->valuestring && out_cursor && cursor_cap > 0) {
        snprintf(out_cursor, cursor_cap, "%s", cursor->valuestring);
    }

    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(root, "posts");
    if (!cJSON_IsArray(arr)) {
        cJSON_Delete(root);
        return false;
    }

    size_t cap = max_posts < Z_INK_FEED_PAGE_LIMIT ? max_posts : Z_INK_FEED_PAGE_LIMIT;
    size_t count = 0;
    const cJSON *el = NULL;
    cJSON_ArrayForEach(el, arr) {
        if (count >= cap) break;
        if (!cJSON_IsObject(el)) continue;

        /* Privacy: never read account_id, owner, email, ip, location, moderation_notes */
        z_book_post_t p;
        memset(&p, 0, sizeof(p));
        copy_json_str(el, "post_id", p.post_id, sizeof(p.post_id));
        copy_json_str(el, "book_ref", p.book_ref, sizeof(p.book_ref));
        copy_json_str(el, "title_snapshot", p.title_snapshot, sizeof(p.title_snapshot));
        copy_json_str(el, "author_snapshot", p.author_snapshot, sizeof(p.author_snapshot));
        copy_json_str(el, "cover_ref", p.cover_ref, sizeof(p.cover_ref));
        copy_json_str(el, "category", p.category, sizeof(p.category));
        copy_json_str(el, "commentary", p.commentary, sizeof(p.commentary));
        copy_json_str(el, "display_name_snapshot", p.display_name_snapshot, sizeof(p.display_name_snapshot));

        if (!p.post_id[0] || !p.title_snapshot[0] || !p.commentary[0]) continue;
        if (!z_ink_validate_commentary(p.commentary)) {
            z_utf8_cluster_truncate(p.commentary, Z_INK_MAX_COMMENT_CHARS);
        }
        if (!p.display_name_snapshot[0]) {
            snprintf(p.display_name_snapshot, sizeof(p.display_name_snapshot), "Một người đọc");
        } else if (!z_ink_validate_display_name(p.display_name_snapshot)) {
            z_utf8_cluster_truncate(p.display_name_snapshot, Z_INK_MAX_ALIAS_CHARS);
        }

        const cJSON *st = cJSON_GetObjectItemCaseSensitive(el, "status");
        p.status = (cJSON_IsString(st) && st->valuestring && strcmp(st->valuestring, "finished") == 0)
                   ? Z_BOOK_STATUS_FINISHED : Z_BOOK_STATUS_READING;

        const cJSON *ca = cJSON_GetObjectItemCaseSensitive(el, "created_at");
        if (cJSON_IsNumber(ca) && ca->valuedouble >= 0) p.created_at_s = (uint64_t)ca->valuedouble;

        const cJSON *lc = cJSON_GetObjectItemCaseSensitive(el, "like_count");
        if (cJSON_IsNumber(lc)) p.like_count = lc->valueint < 0 ? 0 : lc->valueint;

        const cJSON *lbm = cJSON_GetObjectItemCaseSensitive(el, "liked_by_me");
        if (cJSON_IsBool(lbm)) p.liked_by_me = cJSON_IsTrue(lbm);

        const cJSON *cv = cJSON_GetObjectItemCaseSensitive(el, "content_version");
        p.content_version = cJSON_IsNumber(cv) ? (uint32_t)cv->valueint : 1u;

        out_posts[count++] = p;
    }

    cJSON_Delete(root);
    if (out_count) *out_count = count;
    return true;
}
