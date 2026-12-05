/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "zink_space_model.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool online_ok;
    bool skipped_reader_active;
    bool skipped_low_battery;
    bool using_cached_offline;
    uint16_t outbox_sent;
    uint16_t outbox_pending;
    uint16_t outbox_dead_letter;
    char status_msg[96];
} zink_sync_status_t;

void zink_space_api_set_base_url(const char *url);
const char *zink_space_api_base_url(void);

/* Initialize installation secret (non-public), load persistent cache, outbox, and saved books */
void zink_space_api_init(void);

/* Read local caches (memory-safe, instant, works 100% offline) */
const zink_feed_cache_t *zink_space_feed_cache(void);
const zink_outbox_queue_t *zink_space_outbox(void);
const zink_saved_books_t *zink_space_saved_books(void);
bool zink_space_is_book_saved(const char *book_ref);

/* Local-only save / unsave (never notifies post owner) */
bool zink_space_toggle_save_book(const char *book_ref, const char *title, const char *author);

/* Enqueue idempotent mutations (work 100% offline & online; zero network in Reader!) */
bool zink_space_enqueue_book_post(const char *title, const char *author, const char *isbn,
                                  const char *category, zink_post_book_status_t status,
                                  const char *commentary, const char *display_name,
                                  const char *idem_key_opt);

bool zink_space_enqueue_quote_post(const char *title, const char *author, const char *isbn,
                                   const char *category, zink_post_book_status_t status,
                                   const char *quote_text, const char *commentary,
                                   const char *display_name, const char *idem_key_opt);

bool zink_space_enqueue_like(const char *post_id, bool like);
bool zink_space_enqueue_reaction(const char *post_id, zink_post_reaction_t reaction);
bool zink_space_enqueue_report(const char *post_id, const char *reason);
bool zink_space_enqueue_delete(const char *post_id);

/* Check whether device Wi-Fi/TCP stack is initialized & ready for HTTP traffic */
bool zink_space_network_ready(void);

/* Sync outbox & optionally fetch feed page (REFUSES if Reader foreground or low battery!) */
zink_sync_status_t zink_space_sync_and_fetch(zink_feed_mode_t mode, const char *category_opt,
                                             const char *cursor, const char *book_ref_filter,
                                             bool fetch_feed);

/* Filter cached posts for a specific canonical book_ref */
size_t zink_space_book_posts(const char *book_ref, zink_book_post_t *out, size_t max_out);

/* Resolve effective display name according to user's privacy mode (drifting vs fixed) */
void zink_space_resolve_display_name(char *out, size_t cap, uint32_t seed);

#ifdef ZONHAND_HOST_TEST
void zink_space_test_set_guards(bool reader_active, int battery_pct, bool charging);
void zink_space_test_set_storage_dir(const char *dir);
#endif

#ifdef __cplusplus
}
#endif
