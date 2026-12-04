/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define Z_READ_IDLE_TIMEOUT_MS   (120u * 1000u)
#define Z_READ_MIN_VALID_MINUTES 8u

typedef enum {
    Z_READ_STATE_IDLE = 0,
    Z_READ_STATE_BOOK_OPENED,
    Z_READ_STATE_SESSION_CANDIDATE,
    Z_READ_STATE_ACTIVE_READING,
    Z_READ_STATE_PAUSED_BY_INACTIVITY,
    Z_READ_STATE_COMPLETED,
    Z_READ_STATE_PERSISTED,
} z_read_state_t;

typedef struct {
    bool valid;
    bool book_completed;
    uint32_t active_minutes;
    uint32_t chapters_completed;
    uint32_t turns;
    int32_t ink_earned;
    int32_t tickets_minted;
    uint8_t badges_unlocked;
} z_session_settle_t;

typedef struct {
    z_read_state_t state;
    bool reader_foreground;
    bool display_awake;
    bool book_metadata_valid;
    char book_id[96];
    char session_id[40];
    uint64_t start_mono_ms;
    uint64_t last_mono_ms;
    uint64_t last_activity_mono_ms;
    uint64_t idle_accum_ms;
    uint32_t turns;
    uint32_t chapters_done;
    bool book_finished;
    bool return_after_7d;
    bool clock_rollback_detected;
} z_reading_session_t;

void z_reading_engine_init(void);
bool z_reading_engine_is_reader_foreground(void);

/* RAM-only lifecycle hooks (zero flash I/O, zero network, zero LuckEngine) */
void z_reading_engine_open_book(const char *book_id, const char *title, uint64_t mono_ms, bool return_after_7d);
void z_reading_engine_on_activity(uint64_t mono_ms, bool is_page_turn);
void z_reading_engine_on_tick(uint64_t mono_ms, bool display_awake);
void z_reading_engine_on_chapter_done(void);
void z_reading_engine_on_book_done(void);

/* Called ONLY when exiting Reader: settles session + Mực + Tickets + Achievements atomically via zStore */
z_session_settle_t z_reading_engine_complete_and_settle(uint64_t mono_ms, uint32_t epoch_day, uint64_t wall_ms);

const z_reading_session_t *z_reading_engine_current(void);
uint32_t z_reading_engine_active_minutes(const z_reading_session_t *s, uint64_t now_mono_ms);

#ifdef __cplusplus
}
#endif
