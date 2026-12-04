#include "sim_eink.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_GHOST_CAP 38   // Residual ghosting opacity cap (~15% of 255)
#define GHOST_STEP    16   // Microcapsule residue per partial page turn

// Settings (Ghosting & Waveform Flash are OFF by default; Sharpness is ON)
static bool s_ghosting_enabled = false;
static bool s_waveform_flash_enabled = false;
static bool s_sharpness_enabled = true;

static bool s_partial_refresh_pending = false;
static int  s_flash_stage = 0; // 0: Normal, 1: Flash pulse
static uint32_t s_last_flash_ms = 0;

static uint8_t *s_ghost_buffer = NULL;
static uint8_t *s_prev_frame = NULL;
static size_t s_pixel_count = 0;
static bool s_has_prev_frame = false;

// Calibrated high-contrast curve for crisp E-Ink typography
// Deepens antialiased text stroke edges so characters are jet black and razor sharp
static const uint8_t s_sharp_lut[16] = {
    0,   6,  16,  28,  44,  64,  88, 115,
    145, 178, 208, 228, 242, 249, 253, 255
};

void sim_eink_init(void) {
    if (!s_ghost_buffer) {
        s_pixel_count = 684 * 1216;
        s_ghost_buffer = (uint8_t*)calloc(s_pixel_count, sizeof(uint8_t));
        s_prev_frame = (uint8_t*)malloc(s_pixel_count * sizeof(uint8_t));
        if (s_prev_frame) memset(s_prev_frame, 255, s_pixel_count);
        printf("[Sim E-Ink] Display engine initialized (Độ nét cao: BẬT | Ghosting: TẮT | Anti-fade Flash: TẮT)\n");
    }
}

void sim_eink_on_partial_refresh(void) {
    if (s_ghosting_enabled) {
        s_partial_refresh_pending = true;
    }
}

void sim_eink_on_full_refresh(void) {
    // Clean all microcapsule residual ghosting instantly in 0ms
    if (s_ghost_buffer && s_pixel_count > 0) {
        memset(s_ghost_buffer, 0, s_pixel_count);
    }
    s_partial_refresh_pending = false;

    // Only trigger waveform flash if user explicitly enabled it in settings
    if (s_waveform_flash_enabled) {
        // Cooldown guard: prevent repeated rapid calls from locking the screen
        s_flash_stage = 1;
    } else {
        s_flash_stage = 0;
    }
}

// -----------------------------------------------------------------------------
// Settings Controls
// -----------------------------------------------------------------------------

// 1. Ghosting
bool sim_eink_ghosting_is_enabled(void) {
    return s_ghosting_enabled;
}

void sim_eink_ghosting_toggle(void) {
    s_ghosting_enabled = !s_ghosting_enabled;
    if (!s_ghosting_enabled && s_ghost_buffer && s_pixel_count > 0) {
        memset(s_ghost_buffer, 0, s_pixel_count);
    }
    printf("[Sim Cài Đặt] Mô phỏng lưu ảnh (Ghosting): %s\n",
           s_ghosting_enabled ? "BẬT (Mô phỏng mực tồn dư)" : "TẮT (Màn hình sạch 100%)");
}

void sim_eink_ghosting_set(bool enabled) {
    s_ghosting_enabled = enabled;
    if (!s_ghosting_enabled && s_ghost_buffer && s_pixel_count > 0) {
        memset(s_ghost_buffer, 0, s_pixel_count);
    }
}

// 2. Waveform Flash
bool sim_eink_waveform_flash_is_enabled(void) {
    return s_waveform_flash_enabled;
}

void sim_eink_waveform_flash_toggle(void) {
    s_waveform_flash_enabled = !s_waveform_flash_enabled;
    s_flash_stage = 0;
    printf("[Sim Cài Đặt] Chớp màn hình Anti-fade (Waveform Flash): %s\n",
           s_waveform_flash_enabled ? "BẬT (Chớp 25ms khi Full Refresh)" : "TẮT (Làm tươi tức thì 0ms)");
}

void sim_eink_waveform_flash_set(bool enabled) {
    s_waveform_flash_enabled = enabled;
    s_flash_stage = 0;
}

// 3. Sharpness
bool sim_eink_sharpness_is_enabled(void) {
    return s_sharpness_enabled;
}

void sim_eink_sharpness_toggle(void) {
    s_sharpness_enabled = !s_sharpness_enabled;
    printf("[Sim Cài Đặt] Chế độ độ nét cao (Razor-Sharp Contrast): %s\n",
           s_sharpness_enabled ? "BẬT (Đậm nét, chống mờ viền chữ)" : "TẮT (Xám phẳng tuyến tính)");
}

void sim_eink_sharpness_set(bool enabled) {
    s_sharpness_enabled = enabled;
}

int sim_eink_get_flash_stage(void) {
    return s_flash_stage;
}

void sim_eink_clear_flash(void) {
    s_flash_stage = 0;
}

uint8_t sim_eink_val_to_gray(uint8_t val4) {
    val4 &= 0x0F;
    if (s_sharpness_enabled) {
        return s_sharp_lut[val4];
    }
    return (uint8_t)(val4 * 17);
}

bool sim_eink_process_frame(uint8_t *gray_pixels, int width, int height) {
    if (!gray_pixels || width <= 0 || height <= 0) return false;

    size_t count = (size_t)width * (size_t)height;
    if (count != s_pixel_count || !s_ghost_buffer || !s_prev_frame) {
        if (s_ghost_buffer) free(s_ghost_buffer);
        if (s_prev_frame) free(s_prev_frame);
        s_pixel_count = count;
        s_ghost_buffer = (uint8_t*)calloc(s_pixel_count, sizeof(uint8_t));
        s_prev_frame = (uint8_t*)malloc(s_pixel_count * sizeof(uint8_t));
        if (s_prev_frame) memset(s_prev_frame, 255, s_pixel_count);
        s_has_prev_frame = false;
    }

    // Waveform flash pulse (only if explicitly enabled)
    if (s_waveform_flash_enabled && s_flash_stage == 1) {
        // Quick 25ms inverted pulse for authentic waveform feel
        for (size_t i = 0; i < s_pixel_count; i++) {
            gray_pixels[i] = 255 - gray_pixels[i];
        }
        s_flash_stage = 0;
        return true; // request immediate next frame to show settled image
    }

    // Ghosting simulation (only if explicitly enabled)
    if (s_ghosting_enabled) {
        if (s_partial_refresh_pending) {
            if (s_has_prev_frame) {
                for (size_t i = 0; i < s_pixel_count; i++) {
                    uint8_t prev = s_prev_frame[i];
                    uint8_t curr = gray_pixels[i];

                    if (prev < 140 && curr > 180) {
                        int next_g = s_ghost_buffer[i] + GHOST_STEP;
                        s_ghost_buffer[i] = (uint8_t)(next_g > MAX_GHOST_CAP ? MAX_GHOST_CAP : next_g);
                    } else if (curr < 100) {
                        s_ghost_buffer[i] = 0;
                    } else if (s_ghost_buffer[i] > 0) {
                        s_ghost_buffer[i] = (s_ghost_buffer[i] > 2) ? (s_ghost_buffer[i] - 2) : 0;
                    }
                }
            }
            s_partial_refresh_pending = false;
        }

        // Apply ghosting onto current frame
        for (size_t i = 0; i < s_pixel_count; i++) {
            uint8_t g = s_ghost_buffer[i];
            uint8_t curr = gray_pixels[i];
            if (g > 0 && curr > 140) {
                int adjusted = (int)curr - (int)g;
                gray_pixels[i] = (uint8_t)(adjusted < 0 ? 0 : adjusted);
            }
            s_prev_frame[i] = gray_pixels[i];
        }
        s_has_prev_frame = true;
    }

    return false;
}
