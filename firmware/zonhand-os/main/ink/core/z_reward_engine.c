/* SPDX-License-Identifier: Apache-2.0 */
#include "z_reward_engine.h"
#include "z_store.h"

#include <stdio.h>

int32_t z_reward_settle_reading_session(const char *session_id, uint32_t active_minutes,
                                        uint32_t epoch_day, uint64_t wall_ms, uint64_t mono_ms) {
    if (!session_id || !session_id[0] || active_minutes < 8u) return 0;

    char idem[Z_STORE_MAX_IDEM_KEY];
    snprintf(idem, sizeof(idem), "reading-session:%s", session_id);
    if (z_store_has_idempotency(idem)) return 0;

    const z_store_state_t *st = z_store_state();
    uint32_t time_ink = active_minutes / 5u;
    if (time_ink > Z_REWARD_SESSION_MAX_INK) time_ink = Z_REWARD_SESSION_MAX_INK;

    uint32_t day_used = (epoch_day > 0 && st->today_day == epoch_day) ? st->today_time_ink : 0u;
    uint32_t remaining_cap = (day_used < Z_REWARD_TIME_DAILY_SOFT_CAP)
        ? (Z_REWARD_TIME_DAILY_SOFT_CAP - day_used) : 0u;
    if (time_ink > remaining_cap) time_ink = remaining_cap;

    /* +2 Mực for reaching 8 active minutes (1/session, outside daily time soft cap or included cleanly) */
    uint32_t total_award = time_ink + 2u;

    z_store_event_t evt;
    z_store_begin_event(&evt, Z_EVT_READING_SESSION, "reader", idem, wall_ms, mono_ms);
    evt.arg_a = (int32_t)active_minutes;
    evt.arg_b = (int32_t)total_award;
    evt.arg_c = (int32_t)epoch_day;
    if (!z_store_commit_event(&evt)) return 0;
    return (int32_t)total_award;
}

int32_t z_reward_award_chapter(const char *chapter_key, uint64_t wall_ms, uint64_t mono_ms) {
    if (!chapter_key || !chapter_key[0]) return 0;
    char idem[Z_STORE_MAX_IDEM_KEY];
    snprintf(idem, sizeof(idem), "chapter:%s", chapter_key);
    z_store_event_t evt;
    z_store_begin_event(&evt, Z_EVT_CHAPTER_DONE, "reader", idem, wall_ms, mono_ms);
    evt.arg_a = 3;
    return z_store_commit_event(&evt) ? 3 : 0;
}

int32_t z_reward_award_book(const char *book_id, uint64_t wall_ms, uint64_t mono_ms) {
    if (!book_id || !book_id[0]) return 0;
    char idem[Z_STORE_MAX_IDEM_KEY];
    snprintf(idem, sizeof(idem), "book:%s", book_id);
    z_store_event_t evt;
    z_store_begin_event(&evt, Z_EVT_BOOK_DONE, "reader", idem, wall_ms, mono_ms);
    evt.arg_a = 20;
    return z_store_commit_event(&evt) ? 20 : 0;
}

int32_t z_reward_award_return_after_7d(const char *book_id, uint64_t wall_ms, uint64_t mono_ms) {
    if (!book_id || !book_id[0]) return 0;
    char idem[Z_STORE_MAX_IDEM_KEY];
    snprintf(idem, sizeof(idem), "return7d:%s", book_id);
    z_store_event_t evt;
    z_store_begin_event(&evt, Z_EVT_RETURN_BONUS, "reader", idem, wall_ms, mono_ms);
    evt.arg_a = 5;
    return z_store_commit_event(&evt) ? 5 : 0;
}

int32_t z_reward_award_theme(uint8_t theme_index, uint64_t wall_ms, uint64_t mono_ms) {
    if (theme_index >= Z_THEME_COUNT) return 0;
    const z_store_state_t *st = z_store_state();
    if (st->theme_visited_mask & (1u << theme_index)) return 0;
    char idem[Z_STORE_MAX_IDEM_KEY];
    snprintf(idem, sizeof(idem), "theme:%u", (unsigned)theme_index);
    z_store_event_t evt;
    z_store_begin_event(&evt, Z_EVT_THEME_BONUS, "home", idem, wall_ms, mono_ms);
    evt.arg_a = 5;
    evt.arg_b = (int32_t)theme_index;
    return z_store_commit_event(&evt) ? 5 : 0;
}

int32_t z_reward_award_collection(uint8_t theme_index, uint64_t wall_ms, uint64_t mono_ms) {
    if (theme_index >= Z_THEME_COUNT) return 0;
    const z_store_state_t *st = z_store_state();
    if (st->collection_done_mask & (1u << theme_index)) return 0;
    char idem[Z_STORE_MAX_IDEM_KEY];
    snprintf(idem, sizeof(idem), "collection:%u", (unsigned)theme_index);
    z_store_event_t evt;
    z_store_begin_event(&evt, Z_EVT_COLLECTION_DONE, "collection", idem, wall_ms, mono_ms);
    evt.arg_a = 25;
    evt.arg_b = (int32_t)theme_index;
    return z_store_commit_event(&evt) ? 25 : 0;
}

int32_t z_reward_mint_tickets_if_ready(uint64_t wall_ms, uint64_t mono_ms) {
    const z_store_state_t *st = z_store_state();
    if (st->ink < Z_REWARD_TICKET_COST) return 0;
    int32_t before = st->sealed_tickets;
    char idem[Z_STORE_MAX_IDEM_KEY];
    snprintf(idem, sizeof(idem), "mint:%u:%ld", (unsigned)st->event_seq, (long)st->ink);
    z_store_event_t evt;
    z_store_begin_event(&evt, Z_EVT_MINT_TICKET, "economy", idem, wall_ms, mono_ms);
    if (!z_store_commit_event(&evt)) return 0;
    return z_store_state()->sealed_tickets - before;
}
