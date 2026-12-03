#pragma once
#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>

#define SCREEN_W 684
#define SCREEN_H 1216

// Device canvas dimensions: exact 71:122 aspect ratio
// 852 / 1464 = 71 / 122 (scale x12)
#define CANVAS_W      852
#define CANVAS_H      1464

// E-Ink display placement inside canvas
#define MARGIN_LEFT   84
#define MARGIN_TOP    96

// High-DPI desktop window size: 71*10 x 122*10 = 710 x 1220 (Native clarity for E-Ink 684x1216)
#define WIN_INIT_W    710
#define WIN_INIT_H    1220

typedef enum {
    DEVICE_BTN_NONE = 0,
    DEVICE_BTN_POWER,       // (1) Phím cứng: Nguồn (Cạnh phải trên)
    DEVICE_BTN_VOL_UP,      // (2) Phím cứng: Tăng âm lượng / Lật trang tới (Cạnh phải giữa - nửa trên)
    DEVICE_BTN_VOL_DOWN,    // (2) Phím cứng: Giảm âm lượng / Lật trang lui (Cạnh phải giữa - nửa dưới)
    DEVICE_BTN_AI,          // (3) Phím cứng: AI Q&A / Quick Menu (Cạnh phải dưới)
    DEVICE_BTN_HOME,        // (4) Phím cảm ứng: Trang chủ / Home (Cằm dưới góc trái - nút tròn cam)
    DEVICE_BTN_PREV,        // (5) Phím cảm ứng: Chuyển trang lui (Cằm dưới góc phải - viên nhộng trái)
    DEVICE_BTN_NEXT,        // (6) Phím cảm ứng: Chuyển trang tới (Cằm dưới góc phải - viên nhộng phải)
} device_btn_id_t;

// Initialize fonts, textures and render buffers
void sim_device_ui_init(SDL_Renderer *renderer);
void sim_device_ui_destroy(void);

// Hit-testing mouse position to a button
device_btn_id_t sim_device_ui_hit_test(int mouse_x, int mouse_y);

// Translate window mouse coordinates to E-Ink display coordinates (0..683, 0..1215)
// Returns true if (mouse_x, mouse_y) is inside the E-Ink screen area
bool sim_device_ui_screen_coords(int mouse_x, int mouse_y, uint16_t *screen_x, uint16_t *screen_y);

// Real-time button pressed feedback: lights up while pressed, turns off when released
void sim_device_ui_set_pressed_button(device_btn_id_t btn);
device_btn_id_t sim_device_ui_get_pressed_button(void);

// Legacy momentary flash fallback
void sim_device_ui_flash_button(device_btn_id_t btn);

// Toggle or query callout label badges
void sim_device_ui_toggle_labels(void);
bool sim_device_ui_get_labels_visible(void);

// Render the realistic Metalio device chassis, chamfers, buttons, badges, and overlays
void sim_device_ui_render(SDL_Renderer *renderer, SDL_Texture *screen_texture);
