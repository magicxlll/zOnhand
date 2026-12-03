#include "metalio_hw.h"
#include "read_pico_pmu.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __APPLE__
#include <AudioToolbox/AudioToolbox.h>
#endif

static int s_injected_vol = 0;
static int s_injected_ai = METALIO_AI_NONE;
static bool s_injected_power = false;
static bool s_injected_power_long = false;

#define METALIO_FRONTLIGHT_RANGE 240
static unsigned s_brightness_pos = 120; // 50%
static unsigned s_warmth_pos = 120;     // 50%
static unsigned s_last_on_pos = 120;
static bool s_light_enabled = false;
static unsigned s_brightness = 0; // default frontlight off until toggled
static unsigned s_saved_brightness = 50;
static unsigned s_warmth = 50;
static bool s_haptic_enabled = true;

void sim_hw_inject_volume(int delta) {
    s_injected_vol = delta;
}

void sim_hw_inject_ai(int event) {
    s_injected_ai = event;
}

void sim_hw_inject_power(void) {
    s_injected_power = true;
}

void sim_hw_inject_power_long(void) {
    s_injected_power_long = true;
}

esp_err_t metalio_hw_init(void) { return ESP_OK; }

int metalio_take_volume(void) {
    int v = s_injected_vol;
    s_injected_vol = 0;
    return v;
}

void metalio_volume_clear(void) {
    s_injected_vol = 0;
}

void metalio_volume_sample(uint16_t inputs, int64_t now_ms) {
    (void)inputs; (void)now_ms;
}

int metalio_take_ai(void) {
    int a = s_injected_ai;
    s_injected_ai = METALIO_AI_NONE;
    return a;
}

void metalio_ai_sample(bool down, int64_t now_ms) {
    (void)down; (void)now_ms;
}

void metalio_ai_clear(void) {
    s_injected_ai = METALIO_AI_NONE;
}

bool metalio_confirm_power_key(void) {
    bool p = s_injected_power || s_injected_power_long;
    s_injected_power = false;
    return p;
}

read_pico_pmu_key_action_t read_pico_pmu_take_key_action(void) {
    if (s_injected_power_long) {
        s_injected_power_long = false;
        return READ_PICO_PMU_KEY_LONG;
    }
    if (s_injected_power) {
        s_injected_power = false;
        return READ_PICO_PMU_KEY_SHORT;
    }
    return READ_PICO_PMU_KEY_NONE;
}

bool read_pico_pmu_take_key_short(void) {
    return read_pico_pmu_take_key_action() == READ_PICO_PMU_KEY_SHORT;
}

bool metalio_boot_power_key(void) { return false; }
bool metalio_key_down(void) { return false; }

esp_err_t metalio_io_read(uint16_t *inputs) {
    if (inputs) *inputs = 0xFFFF;
    return ESP_OK;
}

esp_err_t metalio_io_set(unsigned pin, bool high) {
    (void)pin; (void)high;
    return ESP_OK;
}

esp_err_t metalio_haptic_click(void) {
    if (s_haptic_enabled) {
#ifdef __APPLE__
        AudioServicesPlaySystemSound(1104);
#endif
    }
    return ESP_OK;
}
void metalio_haptic_set_enabled(bool enabled) { s_haptic_enabled = enabled; }
bool metalio_haptic_enabled(void) { return s_haptic_enabled; }
void metalio_haptic_stop(void) {}
void metalio_haptic_resume(void) {}

void metalio_frontlight_preview_position(unsigned brightness, unsigned warmth) {
    if (brightness > METALIO_FRONTLIGHT_RANGE) brightness = METALIO_FRONTLIGHT_RANGE;
    if (warmth > METALIO_FRONTLIGHT_RANGE) warmth = METALIO_FRONTLIGHT_RANGE;
    s_brightness_pos = brightness;
    s_warmth_pos = warmth;
    s_brightness = (brightness * 100 + METALIO_FRONTLIGHT_RANGE / 2) / METALIO_FRONTLIGHT_RANGE;
    s_warmth = (warmth * 100 + METALIO_FRONTLIGHT_RANGE / 2) / METALIO_FRONTLIGHT_RANGE;
    if (brightness > 0) {
        s_last_on_pos = brightness;
        s_saved_brightness = s_brightness;
    }
}

void metalio_frontlight_adjust_position(bool warmth, unsigned position) {
    if (position > METALIO_FRONTLIGHT_RANGE) position = METALIO_FRONTLIGHT_RANGE;
    if (!warmth && position > 0) s_light_enabled = true;
    metalio_frontlight_preview_position(warmth ? s_brightness_pos : position,
                                        warmth ? position : s_warmth_pos);
}

void metalio_frontlight(unsigned brightness, unsigned warmth) {
    if (brightness > 100) brightness = 100;
    if (warmth > 100) warmth = 100;
    s_brightness = brightness;
    s_warmth = warmth;
    s_brightness_pos = (brightness * METALIO_FRONTLIGHT_RANGE + 50) / 100;
    s_warmth_pos = (warmth * METALIO_FRONTLIGHT_RANGE + 50) / 100;
    if (brightness > 0) {
        s_light_enabled = true;
        s_last_on_pos = s_brightness_pos;
        s_saved_brightness = brightness;
    }
}

unsigned metalio_brightness(void) { return s_brightness; }
unsigned metalio_warmth(void) { return s_warmth; }
bool metalio_frontlight_enabled(void) { return s_light_enabled && s_brightness > 0; }
unsigned metalio_frontlight_position(bool warmth) { return warmth ? s_warmth_pos : s_brightness_pos; }
void metalio_frontlight_restore(void) {}

void metalio_frontlight_preview(unsigned brightness, unsigned warmth) {
    if (brightness > 100) brightness = 100;
    if (warmth > 100) warmth = 100;
    metalio_frontlight_preview_position((brightness * METALIO_FRONTLIGHT_RANGE + 50) / 100,
                                        (warmth * METALIO_FRONTLIGHT_RANGE + 50) / 100);
}

void metalio_frontlight_save(unsigned brightness, unsigned warmth) {
    metalio_frontlight_preview(brightness, warmth);
}

void metalio_frontlight_toggle(void) {
    s_light_enabled = !s_light_enabled;
    if (s_light_enabled) {
        if (s_brightness_pos == 0) {
            s_brightness_pos = s_last_on_pos > 0 ? s_last_on_pos : 120;
            s_brightness = (s_brightness_pos * 100 + METALIO_FRONTLIGHT_RANGE / 2) / METALIO_FRONTLIGHT_RANGE;
        }
    }
}

void metalio_frontlight_commit(void) {}

esp_err_t metalio_tps_on(int vcom_mv) { (void)vcom_mv; return ESP_OK; }
esp_err_t metalio_tps_prepare(void) { return ESP_OK; }
void metalio_tps_cancel_prepare(void) {}
void metalio_tps_off(void) {}
bool metalio_tps_ready(void) { return true; }
int metalio_tps_vcom_mv(void) { return 1700; }

void metalio_clear_download_request(void) {}
esp_err_t metalio_usb_route_serial(bool serial) { (void)serial; return ESP_OK; }
void metalio_usb_serial_startup(void) {}
void metalio_usb_serial_reconnect(void) {}
bool metalio_usb_blocks_sleep(void) { return false; }
bool metalio_download_connected(void) { return false; }

esp_err_t metalio_sleep_sdk_init(void) { return ESP_OK; }
void metalio_hold_for_deep_sleep(void) {}
esp_err_t metalio_hold_for_light_sleep(void) { return ESP_OK; }
esp_err_t metalio_prepare_light_sleep_pins(void) { return ESP_OK; }
void metalio_release_light_sleep_pins(void) {}
esp_err_t metalio_sleep_cut_rails(uint16_t *saved) { (void)saved; return ESP_OK; }
esp_err_t metalio_sleep_restore_rails(uint16_t saved) { (void)saved; return ESP_OK; }
void metalio_sd_release_hold(void) {}
esp_err_t metalio_sd_single_line_idle(void) { return ESP_OK; }
