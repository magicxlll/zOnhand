/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 *
 * Offline Book Taxonomy, Idempotent Unlock Evidence & Expansion Pack Evaluator.
 * Stored atomically on SD (`/sdcard/.zonhand/state/book_taxonomy.bin`), never in 16 KiB NVS.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "zpack_manager.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ZTAX_GENRE_COUNT      18u
#define ZTAX_MAX_BOOKS        64u
#define ZTAX_MAX_EVIDENCE     128u

typedef enum {
    ZTAX_SRC_RULE     = 0,
    ZTAX_SRC_METADATA = 1,
    ZTAX_SRC_USER     = 2,
} ztax_source_t;

typedef struct {
    uint32_t book_hash;
    uint8_t genre_id;      /* 0..17 */
    uint8_t source;        /* ztax_source_t */
    uint8_t is_translation;
    uint8_t completed_cnt;
    uint16_t taxonomy_ver;
    uint16_t reserved;
} ztax_book_rec_t;

typedef struct {
    uint32_t book_hash;
    uint32_t rule_hash;
    uint16_t taxonomy_ver;
    uint16_t reserved;
} ztax_evidence_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t taxonomy_ver;
    uint16_t book_count;
    uint16_t evidence_count;
    uint32_t total_sessions;
    uint32_t active_days;
    uint32_t last_active_day;
    uint32_t night_sessions;     /* >= 22h or < 4h */
    uint32_t dawn_sessions;      /* 4h..8h */
    uint32_t afternoon_sessions; /* 9h..21h */
    uint32_t silent_hours;       /* single session >= 45 min */
    uint32_t slow_chapters;
    uint32_t rereads;
    uint32_t translations_done;
    uint32_t shared_ink_posts;
    uint32_t returned_after_7d_cnt;
    uint32_t long_form_done;
    uint32_t total_chapters_done;
    uint32_t total_books_done;
    uint16_t genre_completed[ZTAX_GENRE_COUNT];
    ztax_book_rec_t books[ZTAX_MAX_BOOKS];
    ztax_evidence_t evidence[ZTAX_MAX_EVIDENCE];
    uint32_t crc32;
} ztax_state_t;

void zbook_taxonomy_init(void);
void zbook_taxonomy_get_state(ztax_state_t *out);

/** Offline deterministic genre classifier (`0..17`), honoring manual user overrides. */
uint8_t zbook_taxonomy_classify(uint32_t book_hash, const char *title, const char *path,
                                ztax_source_t *out_source);

/** Explicit user genre correction; bumps taxonomy_ver so rules stay version-aware. */
bool zbook_taxonomy_set_user_genre(uint32_t book_hash, uint8_t genre_id);
const char *zbook_taxonomy_genre_name(uint8_t genre_id);

/** Cache active book title & path in RAM (zero SD I/O while reading) for session exit taxonomy. */
void zbook_taxonomy_set_active_book(uint32_t book_hash, const char *title, const char *path);

/** Called ONLY on reading session exit (never during page-turn). Evaluates mounted expansion packs. */
uint32_t zbook_taxonomy_on_session_exit(uint32_t book_hash, const char *book_title,
                                        const char *book_path, uint32_t seconds,
                                        uint32_t turns, int local_hour,
                                        uint32_t chapters_done, bool book_finished,
                                        bool returned_after_7d, uint32_t current_streak);

/** Notify when user shares to Ink Space or completes milestone sync. */
void zbook_taxonomy_note_ink_share(void);
uint32_t zbook_taxonomy_evaluate_packs(void);

/** Concise Vietnamese progress hint shown inside Thư Phòng Tàng Thư Mở Rộng. */
void zbook_taxonomy_item_progress_text(const zpack_mounted_t *pack,
                                       const zpack_item_meta_t *item,
                                       char *out, size_t cap);

#ifdef ZONHAND_HOST_TEST
void zbook_taxonomy_set_root_dir_for_test(const char *root_dir);
void zbook_taxonomy_reset_for_test(void);
#endif

#ifdef __cplusplus
}
#endif
