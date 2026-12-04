/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 6 badge tiers (Spec §8): 0=Locked, 1=Mầm, 2=Đồng, 3=Bạc, 4=Vàng, 5=Bạch kim, 6=Di sản */
const char *z_achievement_tier_name(uint8_t tier);
const char *z_achievement_badge_name(uint8_t badge_id);
uint32_t z_achievement_badge_target(uint8_t badge_id, uint8_t tier);
uint32_t z_achievement_badge_value(uint8_t badge_id);
int32_t z_achievement_tier_reward(uint8_t tier);

/* Evaluate all data-driven badges & award idempotently via zStore; returns newly unlocked tier count */
uint8_t z_achievement_evaluate_and_award(uint64_t wall_ms, uint64_t mono_ms);

#ifdef __cplusplus
}
#endif
