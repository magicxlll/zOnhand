#ifndef SIM_EINK_H
#define SIM_EINK_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// E-Ink physics lifecycle events
void sim_eink_init(void);
void sim_eink_on_partial_refresh(void);
void sim_eink_on_full_refresh(void);

// 1. Ghosting Simulation controls (Default: OFF per user request)
bool sim_eink_ghosting_is_enabled(void);
void sim_eink_ghosting_toggle(void);
void sim_eink_ghosting_set(bool enabled);

// 2. Waveform Anti-fade Flash controls (Default: OFF per user request)
bool sim_eink_waveform_flash_is_enabled(void);
void sim_eink_waveform_flash_toggle(void);
void sim_eink_waveform_flash_set(bool enabled);

// 3. Razor-Sharp High Contrast Font & Pixel Mode (Default: ON for maximum clarity)
bool sim_eink_sharpness_is_enabled(void);
void sim_eink_sharpness_toggle(void);
void sim_eink_sharpness_set(bool enabled);

// Waveform Flash animation status
int  sim_eink_get_flash_stage(void);
void sim_eink_clear_flash(void);

// Apply E-Ink pipeline: Contrast Sharpness, Ghosting, and Waveform Flash
// Modifies raw 4bpp pixel values or 8bpp gray_pixels in place (width x height)
// Returns true if an extra animation frame is needed
bool sim_eink_process_frame(uint8_t *gray_pixels, int width, int height);

// Convert a single 4bpp value (0..15) to 8bpp grayscale (0..255) using active sharpness profile
uint8_t sim_eink_val_to_gray(uint8_t val4);

#ifdef __cplusplus
}
#endif

#endif // SIM_EINK_H
