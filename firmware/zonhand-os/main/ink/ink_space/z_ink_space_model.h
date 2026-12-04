/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define Z_INK_FEED_PAGE_LIMIT     8u
#define Z_INK_FEED_CACHE_MAX     48u
#define Z_INK_OUTBOX_MAX         32u
#define Z_INK_SAVED_MAX          64u
#define Z_INK_MAX_COMMENT_CHARS 280u
#define Z_INK_MAX_ALIAS_CHARS    24u
#define Z_INK_MAX_RESP_BYTES  65536u

#define Z_INK_FIXED_ALIAS_WARNING \
    "Tên này sẽ xuất hiện trên lời chia sẻ, nhưng người khác không thể dùng nó để tìm bạn. Nếu dùng cùng một biệt danh nhiều lần, họ vẫn có thể tự nhận ra các Tin sách trùng tên."

typedef enum {
    Z_ALIAS_DRIFTING = 0, /* Privacy default */
    Z_ALIAS_FIXED    = 1,
} z_alias_mode_t;

typedef enum {
    Z_BOOK_STATUS_READING  = 0,
    Z_BOOK_STATUS_FINISHED = 1,
} z_post_book_status_t;

typedef enum {
    Z_FEED_NEW      = 0,
    Z_FEED_LIKED    = 1,
    Z_FEED_RANDOM   = 2,
    Z_FEED_CATEGORY = 3,
} z_feed_mode_t;

typedef enum {
    Z_REACT_WANT_TO_READ = 0,
    Z_REACT_FINISHED     = 1,
    Z_REACT_THANKS_REC   = 2,
} z_post_reaction_t;

typedef enum {
    Z_OUTBOX_CREATE_POST = 1,
    Z_OUTBOX_LIKE        = 2,
    Z_OUTBOX_UNLIKE      = 3,
    Z_OUTBOX_REACT       = 4,
    Z_OUTBOX_REPORT      = 5,
    Z_OUTBOX_DELETE_POST = 6,
} z_outbox_type_t;

typedef enum {
    Z_OUTBOX_PENDING     = 0,
    Z_OUTBOX_SENT        = 1,
    Z_OUTBOX_REJECTED    = 2,
    Z_OUTBOX_DEAD_LETTER = 3,
} z_outbox_state_t;

typedef struct {
    char post_id[48];
    char book_ref[64];
    char title_snapshot[128];
    char author_snapshot[80];
    char cover_ref[64];
    char category[32];
    z_post_book_status_t status;
    char commentary[600]; /* Up to 280 Unicode chars UTF-8 */
    char display_name_snapshot[76]; /* Up to 24 Unicode chars UTF-8 */
    uint64_t created_at_s;
    int32_t like_count;
    int32_t want_count;
    int32_t finished_count;
    int32_t thanks_count;
    bool liked_by_me;
    bool is_own_local;
    uint32_t content_version;
} z_book_post_t;

typedef struct {
    uint32_t magic;
    uint16_t count;
    bool offline_snapshot;
    char next_cursor[64];
    z_book_post_t posts[Z_INK_FEED_CACHE_MAX];
    uint32_t crc32;
} z_feed_cache_t;

typedef struct {
    char local_id[32];
    z_outbox_type_t type;
    char idempotency_key[72];
    char target_id[64]; /* post_id */
    char book_title[128];
    char book_author[80];
    char isbn[32];
    char category[32];
    z_post_book_status_t status;
    char commentary[600];
    char display_name[76];
    uint8_t reaction;
    uint8_t attempts;
    uint64_t next_retry_ms;
    z_outbox_state_t state;
} z_outbox_entry_t;

typedef struct {
    uint32_t magic;
    uint16_t count;
    z_outbox_entry_t entries[Z_INK_OUTBOX_MAX];
    uint32_t crc32;
} z_outbox_queue_t;

typedef struct {
    char book_ref[64];
    char title[128];
    char author[80];
    uint64_t saved_at_s;
} z_saved_book_t;

typedef struct {
    uint32_t magic;
    uint16_t count;
    z_saved_book_t items[Z_INK_SAVED_MAX];
    uint32_t crc32;
} z_saved_books_t;

/* Validation & privacy helpers */
bool z_ink_validate_commentary(const char *utf8);
bool z_ink_validate_display_name(const char *utf8);
const char *z_ink_pick_drifting_alias(uint32_t seed);
void z_ink_canonical_book_ref(const char *isbn, const char *title, const char *author,
                              char *out_ref, size_t cap);

/* Bounded JSON feed parser: rejects >65536B or malformed payloads, caps <=8 per response page,
   strips any accidental owner/account/email/ip/location fields */
bool z_ink_parse_feed_json(const char *json, size_t len, z_book_post_t *out_posts,
                           size_t max_posts, size_t *out_count,
                           char *out_cursor, size_t cursor_cap);

#ifdef __cplusplus
}
#endif
