#pragma once
#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>

#define SCREEN_W 684
#define SCREEN_H 1216

// Device positioning inside the canvas
#define MARGIN_LEFT   78
#define MARGIN_TOP    74
#define CANVAS_W      980
#define CANVAS_H      1510

// Initial desktop window size
#define WIN_INIT_W    490
#define WIN_INIT_H    755

typedef enum {
    DEVICE_BTN_NONE = 0,
    DEVICE_BTN_POWER,       // (1) Phím cứng: Nguồn
    DEVICE_BTN_VOL_UP,      // (2) Phím cứng: Tăng âm lượng / Lùi trang / Cuộn lên
    DEVICE_BTN_VOL_DOWN,    // (2) Phím cứng: Giảm âm lượng / Tới trang / Cuộn xuống
    DEVICE_BTN_BACK,        // (3) Phím cứng: Back / Quay lại
    DEVICE_BTN_HOME,        // (4) Phím cảm ứng: Trang chủ / Home
    DEVICE_BTN_PREV,        // (5) Phím cảm ứng: Chuyển trang lui (Prev)
    DEVICE_BTN_NEXT,        // (6) Phím cảm ứng: Chuyển trang tới (Next)
} device_btn_id_t;

// Initialize fonts and render buffers
void sim_device_ui_init(SDL_Renderer *renderer);
void sim_device_ui_destroy(void);

// Hit-testing mouse position to a button
device_btn_id_t sim_device_ui_hit_test(int mouse_x, int mouse_y);

// Translate window mouse coordinates to E-Ink display coordinates (0..683, 0..1215)
// Returns true if (mouse_x, mouse_y) is inside the E-Ink screen area
bool sim_device_ui_screen_coords(int mouse_x, int mouse_y, uint16_t *screen_x, uint16_t *screen_y);

// Trigger visual flash feedback for a button
void sim_device_ui_flash_button(device_btn_id_t btn);

// Toggle or query callout label badges
void sim_device_ui_toggle_labels(void);
bool sim_device_ui_get_labels_visible(void);

// Render the realistic Metalio device chassis, chamfers, buttons, badges, and overlays
void sim_device_ui_render(SDL_Renderer *renderer, SDL_Texture *screen_texture);
