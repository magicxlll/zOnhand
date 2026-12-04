/* SPDX-License-Identifier: Apache-2.0 */
#include "z_reading_engine.h"
#include "z_reward_engine.h"
#include "z_achievement.h"
#include "z_store.h"

#include <stdio.h>
#include <string.h>

static z_reading_session_t s_sess;
static uint32_t s_sess_counter = 0;

void z_reading_engine_init(void) {
    memset(&s_sess, 0, sizeof(s_sess));
    s_sess.state = Z_READ_STATE_IDLE;
}

bool z_reading_engine_is_reader_foreground(void) {
    return s_sess.reader_foreground;
}

void z_reading_engine_open_book(const char *book_id, const char *title, uint64_t mono_ms, bool return_after_7d) {
    memset(&s_sess, 0, sizeof(s_sess));
    s_sess.reader_foreground = true;
    s_sess.display_awake = true;
    s_sess.book_metadata_valid = (book_id && book_id[0] && title && title[0]);
    if (book_id) snprintf(s_sess.book_id, sizeof(s_sess.book_id), "%s", book_id);
    s_sess_counter++;
    snprintf(s_sess.session_id, sizeof(s_sess.session_id), "s_%08x_%04x",
             (unsigned)(mono_ms & 0xFFFFFFFFu), (unsigned)s_sess_counter);
    s_sess.start_mono_ms = mono_ms;
    s_sess.last_mono_ms = mono_ms;
    s_sess.last_activity_mono_ms = mono_ms;
    s_sess.return_after_7d = return_after_7d;
    s_sess.state = s_sess.book_metadata_valid ? Z_READ_STATE_SESSION_CANDIDATE : Z_READ_STATE_BOOK_OPENED;
}

static void advance_monotonic(uint64_t mono_ms, bool display_awake) {
    if (mono_ms < s_sess.last_mono_ms) {
        /* Monotonic clock rollback guard: ignore backward jump, flag rollback */
        s_sess.clock_rollback_detected = true;
        return;
    }
    uint64_t delta = mono_ms - s_sess.last_mono_ms;
    if (!display_awake || s_sess.state == Z_READ_STATE_PAUSED_BY_INACTIVITY) {
        s_sess.idle_accum_ms += delta;
    } else if (mono_ms > s_sess.last_activity_mono_ms &&
               (mono_ms - s_sess.last_activity_mono_ms) > Z_READ_IDLE_TIMEOUT_MS) {
        uint64_t prev_gap = s_sess.last_mono_ms - s_sess.last_activity_mono_ms;
        if (prev_gap <= Z_READ_IDLE_TIMEOUT_MS) {
            /* Only idle time strictly after 120s gap counts as idle */
            uint64_t active_tail = Z_READ_IDLE_TIMEOUT_MS - prev_gap;
            if (delta > active_tail) s_sess.idle_accum_ms += (delta - active_tail);
        } else {
            s_sess.idle_accum_ms += delta;
        }
        s_sess.state = Z_READ_STATE_PAUSED_BY_INACTIVITY;
    }
    s_sess.last_mono_ms = mono_ms;
    s_sess.display_awake = display_awake;
}

void z_reading_engine_on_activity(uint64_t mono_ms, bool is_page_turn) {
    if (!s_sess.reader_foreground) return;
    advance_monotonic(mono_ms, true);
    if (mono_ms >= s_sess.last_mono_ms) {
        s_sess.last_activity_mono_ms = mono_ms;
    }
    if (is_page_turn) s_sess.turns++;
    if (s_sess.book_metadata_valid &&
        (s_sess.state == Z_READ_STATE_SESSION_CANDIDATE ||
         s_sess.state == Z_READ_STATE_PAUSED_BY_INACTIVITY)) {
        s_sess.state = Z_READ_STATE_ACTIVE_READING;
    }
}

void z_reading_engine_on_tick(uint64_t mono_ms, bool display_awake) {
    if (!s_sess.reader_foreground) return;
    advance_monotonic(mono_ms, display_awake);
}

void z_reading_engine_on_chapter_done(void) {
    if (!s_sess.reader_foreground) return;
    s_sess.chapters_done++;
}

void z_reading_engine_on_book_done(void) {
    if (!s_sess.reader_foreground) return;
    s_sess.book_finished = true;
}

uint32_t z_reading_engine_active_minutes(const z_reading_session_t *s, uint64_t now_mono_ms) {
    if (!s || s->clock_rollback_detected) return 0u;
    uint64_t end_ms = now_mono_ms >= s->last_mono_ms ? now_mono_ms : s->last_mono_ms;
    if (end_ms <= s->start_mono_ms) return 0u;
    uint64_t wall_ms = end_ms - s->start_mono_ms;
    uint64_t idle_ms = s->idle_accum_ms;
    if (idle_ms >= wall_ms) return 0u;
    return (uint32_t)((wall_ms - idle_ms) / 60000u);
}

z_session_settle_t z_reading_engine_complete_and_settle(uint64_t mono_ms, uint32_t epoch_day, uint64_t wall_ms) {
    z_session_settle_t out = {0};
    if (!s_sess.reader_foreground) return out;

    advance_monotonic(mono_ms, s_sess.display_awake);
    s_sess.reader_foreground = false;
    s_sess.state = Z_READ_STATE_COMPLETED;

    uint32_t active_mins = z_reading_engine_active_minutes(&s_sess, mono_ms);
    out.active_minutes = active_mins;
    out.turns = s_sess.turns;
    out.chapters_completed = s_sess.chapters_done;
    out.book_completed = s_sess.book_finished;
    out.valid = s_sess.book_metadata_valid && !s_sess.clock_rollback_detected &&
                (active_mins >= Z_READ_MIN_VALID_MINUTES);

    int32_t tickets_before = z_store_state()->sealed_tickets;
    if (out.valid) {
        out.ink_earned += z_reward_settle_reading_session(
            s_sess.session_id, active_mins, epoch_day, wall_ms, mono_ms);
    }
    for (uint32_t ch = 0; ch < s_sess.chapters_done && ch < 32u; ++ch) {
        char ch_key[80];
        snprintf(ch_key, sizeof(ch_key), "ch:%s:%u", s_sess.session_id, (unsigned)ch);
        out.ink_earned += z_reward_award_chapter(ch_key, wall_ms, mono_ms);
    }
    if (s_sess.book_finished && s_sess.book_id[0]) {
        out.ink_earned += z_reward_award_book(s_sess.book_id, wall_ms, mono_ms);
    }
    if (s_sess.return_after_7d && out.valid && s_sess.book_id[0]) {
        out.ink_earned += z_reward_award_return_after_7d(s_sess.book_id, wall_ms, mono_ms);
    }

    out.badges_unlocked = z_achievement_evaluate_and_award(wall_ms, mono_ms);
    (void)z_reward_mint_tickets_if_ready(wall_ms, mono_ms);
    int32_t tickets_after = z_store_state()->sealed_tickets;
    if (tickets_after > tickets_before) out.tickets_minted = tickets_after - tickets_before;

    s_sess.state = Z_READ_STATE_PERSISTED;
    return out;
}

const z_reading_session_t *z_reading_engine_current(void) {
    return &s_sess;
}
