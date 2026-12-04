/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ZINK_FEED_PAGE_LIMIT     8u
#define ZINK_FEED_CACHE_MAX     48u
#define ZINK_OUTBOX_MAX         32u
#define ZINK_SAVED_MAX          64u
#define ZINK_MAX_COMMENT_CHARS 280u
#define ZINK_MAX_QUOTE_CHARS   280u
#define ZINK_MAX_ALIAS_CHARS    24u
#define ZINK_MAX_RESP_BYTES  65536u

#define ZINK_FIXED_ALIAS_WARNING \
    "Tên này sẽ xuất hiện trên lời chia sẻ, nhưng người khác không thể dùng nó để tìm bạn. Nếu dùng cùng một biệt danh nhiều lần, họ vẫn có thể tự nhận ra các Tin sách trùng tên."

typedef enum {
    ZINK_ALIAS_DRIFTING = 0, /* Privacy default */
    ZINK_ALIAS_FIXED    = 1,
} zink_alias_mode_t;

typedef enum {
    ZINK_BOOK_STATUS_READING  = 0,
    ZINK_BOOK_STATUS_FINISHED = 1,
} zink_post_book_status_t;

typedef enum {
    ZINK_POST_BOOK  = 0,
    ZINK_POST_QUOTE = 1,
} zink_post_kind_t;

typedef enum {
    ZINK_FEED_NEW      = 0,
    ZINK_FEED_LIKED    = 1,
    ZINK_FEED_RANDOM   = 2,
    ZINK_FEED_CATEGORY = 3,
    ZINK_FEED_QUOTE    = 4,
} zink_feed_mode_t;

typedef enum {
    ZINK_REACT_WANT_TO_READ = 0,
    ZINK_REACT_FINISHED     = 1,
    ZINK_REACT_THANKS_REC   = 2,
} zink_post_reaction_t;

typedef enum {
    ZINK_OUTBOX_CREATE_POST = 1,
    ZINK_OUTBOX_LIKE        = 2,
    ZINK_OUTBOX_UNLIKE      = 3,
    ZINK_OUTBOX_REACT       = 4,
    ZINK_OUTBOX_REPORT      = 5,
    ZINK_OUTBOX_DELETE_POST = 6,
} zink_outbox_type_t;

typedef enum {
    ZINK_OUTBOX_PENDING     = 0,
    ZINK_OUTBOX_SENT        = 1,
    ZINK_OUTBOX_REJECTED    = 2,
    ZINK_OUTBOX_DEAD_LETTER = 3,
} zink_outbox_state_t;

typedef struct {
    char post_id[48];
    char book_ref[64];
    char title_snapshot[128];
    char author_snapshot[80];
    char cover_ref[64];
    char category[32];
    zink_post_book_status_t status;
    zink_post_kind_t post_kind;
    char quote_text[600];            /* Up to 280 Unicode chars UTF-8 */
    char commentary[600];            /* Up to 280 Unicode chars UTF-8 */
    char display_name_snapshot[76];  /* Up to 24 Unicode chars UTF-8 */
    uint64_t created_at_s;
    int32_t like_count;
    int32_t want_count;
    int32_t finished_count;
    int32_t thanks_count;
    bool liked_by_me;
    bool is_mine;
    bool pending_local;
    uint16_t content_version;
} zink_book_post_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t count;
    uint64_t synced_at_s;
    char next_cursor[48];
    zink_book_post_t posts[ZINK_FEED_CACHE_MAX];
    uint32_t crc32;
} zink_feed_cache_t;

typedef struct {
    char local_id[36];
    zink_outbox_type_t type;
    char idempotency_key[64];
    char target_post_id[48];
    char title[128];
    char author[80];
    char isbn[32];
    char category[32];
    zink_post_book_status_t status;
    zink_post_kind_t post_kind;
    char quote_text[600];
    char commentary[600];
    char display_name[76];
    char reason[64];
    zink_post_reaction_t reaction;
    uint8_t attempts;
    uint64_t next_retry_at_s;
    zink_outbox_state_t state;
} zink_outbox_entry_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t count;
    zink_outbox_entry_t entries[ZINK_OUTBOX_MAX];
    uint32_t crc32;
} zink_outbox_queue_t;

typedef struct {
    char book_ref[64];
    char title[128];
    char author[80];
    uint64_t saved_at_s;
} zink_saved_book_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t count;
    zink_saved_book_t books[ZINK_SAVED_MAX];
    uint32_t crc32;
} zink_saved_books_t;

size_t zink_utf8_codepoint_count(const char *utf8, size_t max_bytes);
uint32_t zink_crc32(const void *data, size_t len);

bool zink_validate_commentary(const char *utf8, bool allow_empty);
bool zink_validate_quote(const char *utf8);
bool zink_validate_display_name(const char *utf8);

const char *zink_pick_drifting_alias(uint32_t seed);
void zink_canonical_book_ref(const char *isbn, const char *title, const char *author,
                             char *out_ref, size_t cap);

/* Bounded JSON parser (enforces payload <= 64 KiB & feed limit <= 8) */
bool zink_parse_feed_json(const char *json, size_t len, zink_book_post_t *out_posts,
                          size_t max_posts, size_t *out_count,
                          char *out_cursor, size_t cursor_cap);

#ifdef __cplusplus
}
#endif
