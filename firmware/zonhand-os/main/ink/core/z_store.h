/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "z_content_pack.h"

#ifdef __cplusplus
extern "C" {
#endif

#define Z_STORE_IDEMPOTENCY_HIST 128
#define Z_STORE_MAX_IDEM_KEY     64
#define Z_STORE_MAX_BOOK_ID      64
#define Z_STORE_BADGE_COUNT      6
#define Z_STORE_MEDAL_COUNT      6
#define Z_STORE_EQUIP_SLOTS      4

typedef enum {
    Z_EVT_READING_SESSION = 1,
    Z_EVT_CHAPTER_DONE    = 2,
    Z_EVT_BOOK_DONE       = 3,
    Z_EVT_RETURN_BONUS    = 4,
    Z_EVT_THEME_BONUS     = 5,
    Z_EVT_ACHIEVEMENT     = 6,
    Z_EVT_COLLECTION_DONE = 7,
    Z_EVT_MINT_TICKET     = 8,
    Z_EVT_OPEN_PACK       = 9,
    Z_EVT_CHOICE_PICK     = 10,
    Z_EVT_CRAFT_FRAGMENT  = 11,
    Z_EVT_EQUIP_ITEM      = 12,
    Z_EVT_SET_THEME       = 13,
    Z_EVT_PIN_BOOK        = 14,
} z_event_type_t;

typedef struct {
    char event_id[32];
    uint16_t event_type;
    uint16_t schema_version;
    uint64_t created_at_ms;
    uint64_t device_monotonic_ms;
    char source[16];
    char idempotency_key[Z_STORE_MAX_IDEM_KEY];
    int32_t arg_a;
    int32_t arg_b;
    int32_t arg_c;
    char text_a[Z_STORE_MAX_BOOK_ID];
    uint32_t crc32;
} z_store_event_t;

typedef struct {
    uint32_t magic;
    uint16_t schema_version;
    uint16_t flags;

    /* Economy */
    int32_t ink;                 /* Current Mực (>= 0) */
    int32_t sealed_tickets;      /* Phiếu niêm phong (>= 0) */
    int32_t fragments;           /* Mảnh đổi vật phẩm (>= 0) */
    uint32_t total_ink_earned;
    uint32_t today_day;
    uint32_t today_time_ink;     /* Subject to 40/day soft cap */
    uint32_t today_active_mins;

    /* Reading aggregates */
    uint32_t total_sessions;
    uint32_t total_active_mins;
    uint32_t total_chapters;
    uint32_t total_books_finished;
    uint32_t current_streak;
    uint32_t last_read_day;

    /* Luck / Pity */
    uint32_t total_pulls;
    uint32_t pity_rare;          /* 0..5 -> 6th guaranteed Rare+ */
    uint32_t pity_new;           /* 0..12 -> 13th triggers 1-of-3 Choice Pack */
    bool choice_pending;
    uint16_t choice_candidates[3];
    uint32_t rng_state;

    /* Home & Room */
    uint8_t active_theme;        /* 0..4 */
    uint8_t theme_visited_mask;  /* bitmask of visited themes for +5 first-visit bonus */
    uint8_t collection_done_mask;/* bitmask of themes where collection +25 was paid */
    uint16_t equipped_items[Z_THEME_COUNT][Z_STORE_EQUIP_SLOTS]; /* 0xFFFF = empty */
    char pinned_book_path[128];

    /* Inventory & Achievements */
    uint16_t item_qty[Z_PACK_ITEM_COUNT];
    uint8_t badge_tiers[Z_STORE_BADGE_COUNT]; /* 0=none, 1=Mầm .. 6=Di sản */
    uint8_t medal_flags;                      /* bitmask of one-time medals */

    /* Idempotency ring buffer */
    uint32_t idem_hashes[Z_STORE_IDEMPOTENCY_HIST];
    uint16_t idem_head;

    uint32_t event_seq;
    uint32_t crc32;
} z_store_state_t;

typedef struct {
    bool initialized;
    bool recovery_needed;   /* True ONLY when BOTH snapshot and journal were corrupt */
    bool snapshot_loaded;
    uint32_t replayed_events;
    uint32_t truncated_tail_bytes;
} z_store_recovery_info_t;

void z_store_set_root_dir(const char *dir);
const char *z_store_root_dir(void);

/* Boot sequence (spec §4.3): snapshot -> CRC -> replay journal -> skip processed idems -> truncate corrupt tail */
z_store_recovery_info_t z_store_init_and_recover(void);
const z_store_state_t *z_store_state(void);
z_store_state_t *z_store_mutable_state_for_commit(void);
bool z_store_is_recovery_needed(void);

/* CRC32 utility */
uint32_t z_store_crc32(const void *data, size_t len);

/* Check or record idempotency key; returns true if already processed */
bool z_store_has_idempotency(const char *key);

/* Apply + journal + snapshot atomically; returns false if duplicate idempotency_key (state unchanged) */
bool z_store_begin_event(z_store_event_t *evt, z_event_type_t type,
                         const char *source, const char *idem_key,
                         uint64_t created_at_ms, uint64_t monotonic_ms);
bool z_store_commit_event(const z_store_event_t *evt);
bool z_store_save_snapshot(void);

/* Reset ONLY when user explicitly triggers recovery reset */
void z_store_reset_all(void);

#ifdef __cplusplus
}
#endif
