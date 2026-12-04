/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define Z_REWARD_TIME_DAILY_SOFT_CAP 40u
#define Z_REWARD_SESSION_MAX_INK     16u
#define Z_REWARD_TICKET_COST         60

/* Spec §5.2 atomic rewards (each idempotent via zStore) */
int32_t z_reward_settle_reading_session(const char *session_id, uint32_t active_minutes,
                                        uint32_t epoch_day, uint64_t wall_ms, uint64_t mono_ms);
int32_t z_reward_award_chapter(const char *chapter_key, uint64_t wall_ms, uint64_t mono_ms);
int32_t z_reward_award_book(const char *book_id, uint64_t wall_ms, uint64_t mono_ms);
int32_t z_reward_award_return_after_7d(const char *book_id, uint64_t wall_ms, uint64_t mono_ms);
int32_t z_reward_award_theme(uint8_t theme_index, uint64_t wall_ms, uint64_t mono_ms);
int32_t z_reward_award_collection(uint8_t theme_index, uint64_t wall_ms, uint64_t mono_ms);

/* Convert every 60 Mực -> 1 Phiếu niêm phong atomically */
int32_t z_reward_mint_tickets_if_ready(uint64_t wall_ms, uint64_t mono_ms);

#ifdef __cplusplus
}
#endif
