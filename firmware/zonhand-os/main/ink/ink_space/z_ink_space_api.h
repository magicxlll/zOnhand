/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "z_ink_space_model.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool online_ok;
    bool skipped_reader_active;
    bool using_cached_offline;
    uint16_t outbox_sent;
    uint16_t outbox_pending;
    uint16_t outbox_dead_letter;
    char status_msg[96];
} z_ink_sync_status_t;

void z_ink_space_api_set_base_url(const char *url);
const char *z_ink_space_api_base_url(void);

/* Initialize installation secret (non-public), load persistent cache, outbox, and saved books */
void z_ink_space_api_init(void);

/* Read local caches (memory-safe, instant, works 100% offline) */
const z_feed_cache_t *z_ink_space_feed_cache(void);
const z_outbox_queue_t *z_ink_space_outbox(void);
const z_saved_books_t *z_ink_space_saved_books(void);
bool z_ink_space_is_book_saved(const char *book_ref);

/* Local-only save / unsave (never notifies post owner) */
bool z_ink_space_toggle_save_book(const char *book_ref, const char *title, const char *author);

/* Enqueue idempotent mutations (work offline & online) */
bool z_ink_space_enqueue_post(const char *title, const char *author, const char *isbn,
                              const char *category, z_post_book_status_t status,
                              const char *commentary, const char *display_name,
                              const char *idem_key_opt);
bool z_ink_space_enqueue_like(const char *post_id, bool like);
bool z_ink_space_enqueue_reaction(const char *post_id, z_post_reaction_t reaction);
bool z_ink_space_enqueue_report(const char *post_id, const char *reason);
bool z_ink_space_enqueue_delete(const char *post_id);

/* Sync outbox & optionally fetch feed page (REFUSES if Reader foreground or low battery!) */
z_ink_sync_status_t z_ink_space_sync_and_fetch(z_feed_mode_t mode, const char *cursor,
                                               const char *book_ref_filter, bool fetch_feed);

/* Fetch posts for a specific canonical book_id */
size_t z_ink_space_book_posts(const char *book_ref, z_book_post_t *out, size_t max_out);

#ifdef __cplusplus
}
#endif
