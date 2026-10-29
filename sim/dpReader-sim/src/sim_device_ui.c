#include "sim_device_ui.h"
#include <SDL_ttf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

// Chassis coordinates
#define CHASSIS_X       40
#define CHASSIS_Y       30
#define CHASSIS_W       760
#define CHASSIS_H       1380
#define CHASSIS_RADIUS  32

// E-Ink display rectangle
#define SCREEN_RECT_X   MARGIN_LEFT
#define SCREEN_RECT_Y   MARGIN_TOP
#define SCREEN_RECT_W   SCREEN_W
#define SCREEN_RECT_H   SCREEN_H

// Button positions matching real Metalio 4.7" Plus hardware (Screenshot reference)
// (01) Power Button (Right edge upper)
#define BTN_PWR_X       798
#define BTN_PWR_Y       204
#define BTN_PWR_W       18
#define BTN_PWR_H       76

// (02) Volume Rocker Button (Right edge middle)
#define BTN_VOL_X       798
#define BTN_VOL_Y       394
#define BTN_VOL_W       18
#define BTN_VOL_H       190
#define BTN_VOL_SPLIT_Y 489

// (03) Back Button (Right edge lower)
#define BTN_BACK_X      798
#define BTN_BACK_Y      684
#define BTN_BACK_W      18
#define BTN_BACK_H      76

// (04) Home Capacitive Sensor (Bottom chin left - amber circle)
#define BTN_HOME_CX     122
#define BTN_HOME_CY     1348
#define BTN_HOME_R      24

// (05) Prev Page Capacitive Sensor (Bottom chin right - left capsule)
#define BTN_PREV_X      458
#define BTN_PREV_Y      1328
#define BTN_PREV_W      108
#define BTN_PREV_H      42

// (06) Next Page Capacitive Sensor (Bottom chin right - right capsule)
#define BTN_NEXT_X      586
#define BTN_NEXT_Y      1328
#define BTN_NEXT_W      108
#define BTN_NEXT_H      42

// Flash feedback timer (timestamp in ms until which button highlights)
static uint32_t s_flash_pwr  = 0;
static uint32_t s_flash_volu = 0;
static uint32_t s_flash_vold = 0;
static uint32_t s_flash_back = 0;
static uint32_t s_flash_home = 0;
static uint32_t s_flash_prev = 0;
static uint32_t s_flash_next = 0;

static bool s_show_labels = true;

// Fonts
static TTF_Font *s_font_badge = NULL;
static TTF_Font *s_font_sub   = NULL;
static TTF_Font *s_font_hint  = NULL;

// -----------------------------------------------------------------------------
// Graphic Primitives
// -----------------------------------------------------------------------------

static void set_color(SDL_Renderer *r, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha) {
    SDL_SetRenderDrawBlendMode(r, alpha < 255 ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, red, green, blue, alpha);
}

static void fill_circle(SDL_Renderer *r, int cx, int cy, int radius) {
    for (int dy = -radius; dy <= radius; dy++) {
        int dx = (int)sqrt(radius * radius - dy * dy);
        SDL_RenderDrawLine(r, cx - dx, cy + dy, cx + dx, cy + dy);
    }
}

static void draw_circle_outline(SDL_Renderer *r, int cx, int cy, int radius) {
    int x = radius;
    int y = 0;
    int err = 0;
    while (x >= y) {
        SDL_RenderDrawPoint(r, cx + x, cy + y);
        SDL_RenderDrawPoint(r, cx + y, cy + x);
        SDL_RenderDrawPoint(r, cx - y, cy + x);
        SDL_RenderDrawPoint(r, cx - x, cy + y);
        SDL_RenderDrawPoint(r, cx - x, cy - y);
        SDL_RenderDrawPoint(r, cx - y, cy - x);
        SDL_RenderDrawPoint(r, cx + y, cy - x);
        SDL_RenderDrawPoint(r, cx + x, cy - y);
        if (err <= 0) {
            y += 1;
            err += 2 * y + 1;
        }
        if (err > 0) {
            x -= 1;
            err -= 2 * x + 1;
        }
    }
}

static void fill_rounded_rect(SDL_Renderer *r, int x, int y, int w, int h, int rad) {
    if (rad <= 0) {
        SDL_Rect rect = { x, y, w, h };
        SDL_RenderFillRect(r, &rect);
        return;
    }
    if (rad * 2 > w) rad = w / 2;
    if (rad * 2 > h) rad = h / 2;

    // Center vertical and horizontal blocks
    SDL_Rect mid_h = { x, y + rad, w, h - 2 * rad };
    SDL_Rect mid_v = { x + rad, y, w - 2 * rad, h };
    SDL_RenderFillRect(r, &mid_h);
    SDL_RenderFillRect(r, &mid_v);

    // 4 Corner discs
    fill_circle(r, x + rad, y + rad, rad);
    fill_circle(r, x + w - rad - 1, y + rad, rad);
    fill_circle(r, x + rad, y + h - rad - 1, rad);
    fill_circle(r, x + w - rad - 1, y + h - rad - 1, rad);
}

static void draw_rounded_rect_outline(SDL_Renderer *r, int x, int y, int w, int h, int rad) {
    if (rad <= 0) {
        SDL_Rect rect = { x, y, w, h };
        SDL_RenderDrawRect(r, &rect);
        return;
    }
    // Lines between corners
    SDL_RenderDrawLine(r, x + rad, y, x + w - rad - 1, y);
    SDL_RenderDrawLine(r, x + rad, y + h - 1, x + w - rad - 1, y + h - 1);
    SDL_RenderDrawLine(r, x, y + rad, x, y + h - rad - 1);
    SDL_RenderDrawLine(r, x + w - 1, y + rad, x + w - 1, y + h - rad - 1);

    // Corner arcs
    int cx[4] = { x + rad, x + w - rad - 1, x + rad, x + w - rad - 1 };
    int cy[4] = { y + rad, y + rad, y + h - rad - 1, y + h - rad - 1 };

    for (int i = 0; i <= rad; i++) {
        int d = (int)sqrt(rad * rad - i * i);
        // Top-left
        SDL_RenderDrawPoint(r, cx[0] - d, cy[0] - i);
        // Top-right
        SDL_RenderDrawPoint(r, cx[1] + d, cy[1] - i);
        // Bottom-left
        SDL_RenderDrawPoint(r, cx[2] - d, cy[2] + i);
        // Bottom-right
        SDL_RenderDrawPoint(r, cx[3] + d, cy[3] + i);
    }
}

static void fill_triangle(SDL_Renderer *r, int x1, int y1, int x2, int y2, int x3, int y3) {
    int min_y = y1 < y2 ? (y1 < y3 ? y1 : y3) : (y2 < y3 ? y2 : y3);
    int max_y = y1 > y2 ? (y1 > y3 ? y1 : y3) : (y2 > y3 ? y2 : y3);

    for (int y = min_y; y <= max_y; y++) {
        int x_start = 10000, x_end = -10000;
        int pts[3][2] = { {x1, y1}, {x2, y2}, {x3, y3} };
        for (int i = 0; i < 3; i++) {
            int j = (i + 1) % 3;
            int py1 = pts[i][1], py2 = pts[j][1];
            int px1 = pts[i][0], px2 = pts[j][0];
            if ((py1 <= y && y <= py2) || (py2 <= y && y <= py1)) {
                if (py1 != py2) {
                    int x = px1 + (y - py1) * (px2 - px1) / (py2 - py1);
                    if (x < x_start) x_start = x;
                    if (x > x_end) x_end = x;
                }
            }
        }
        if (x_start <= x_end) {
            SDL_RenderDrawLine(r, x_start, y, x_end, y);
        }
    }
}

// -----------------------------------------------------------------------------
// Text Rendering with SDL_ttf
// -----------------------------------------------------------------------------

static void draw_text(SDL_Renderer *r, TTF_Font *font, const char *text, int x, int y, SDL_Color color, bool center_x, bool center_y) {
    if (!font || !text || !text[0]) return;
    SDL_Surface *surf = TTF_RenderUTF8_Blended(font, text, color);
    if (!surf) return;
    SDL_Texture *tex = SDL_CreateTextureFromSurface(r, surf);
    if (tex) {
        int rx = center_x ? (x - surf->w / 2) : x;
        int ry = center_y ? (y - surf->h / 2) : y;
        SDL_Rect dst = { rx, ry, surf->w, surf->h };
        SDL_RenderCopy(r, tex, NULL, &dst);
        SDL_DestroyTexture(tex);
    }
    SDL_FreeSurface(surf);
}

// -----------------------------------------------------------------------------
// Initialization & Teardown
// -----------------------------------------------------------------------------

void sim_device_ui_init(SDL_Renderer *renderer) {
    (void)renderer;
    if (TTF_WasInit() == 0) {
        TTF_Init();
    }
    const char *font_candidates[] = {
        "/System/Library/Fonts/SFCompact.ttf",
        "/System/Library/Fonts/Helvetica.ttc",
        "vendor/dpReader31/main/assets/builtin.ttf",
        NULL
    };
    for (int i = 0; font_candidates[i]; i++) {
        if (!s_font_badge) s_font_badge = TTF_OpenFont(font_candidates[i], 18);
        if (!s_font_sub)   s_font_sub   = TTF_OpenFont(font_candidates[i], 14);
        if (!s_font_hint)  s_font_hint  = TTF_OpenFont(font_candidates[i], 12);
        if (s_font_badge) break;
    }
    if (s_font_badge) {
        printf("[Sim UI] Loaded system typography: font size 18/14/12 pt\n");
    }
}

void sim_device_ui_destroy(void) {
    if (s_font_badge) { TTF_CloseFont(s_font_badge); s_font_badge = NULL; }
    if (s_font_sub)   { TTF_CloseFont(s_font_sub);   s_font_sub = NULL; }
    if (s_font_hint)  { TTF_CloseFont(s_font_hint);  s_font_hint = NULL; }
}

void sim_device_ui_toggle_labels(void) {
    s_show_labels = !s_show_labels;
    printf("[Sim UI] Callout badges %s\n", s_show_labels ? "ON" : "OFF");
}

bool sim_device_ui_get_labels_visible(void) {
    return s_show_labels;
}

void sim_device_ui_flash_button(device_btn_id_t btn) {
    uint32_t expire = SDL_GetTicks() + 180;
    switch (btn) {
        case DEVICE_BTN_POWER:    s_flash_pwr  = expire; break;
        case DEVICE_BTN_VOL_UP:   s_flash_volu = expire; break;
        case DEVICE_BTN_VOL_DOWN: s_flash_vold = expire; break;
        case DEVICE_BTN_BACK:     s_flash_back = expire; break;
        case DEVICE_BTN_HOME:     s_flash_home = expire; break;
        case DEVICE_BTN_PREV:     s_flash_prev = expire; break;
        case DEVICE_BTN_NEXT:     s_flash_next = expire; break;
        default: break;
    }
}

// -----------------------------------------------------------------------------
// Hit Testing & Coordinate Transformations
// -----------------------------------------------------------------------------

bool sim_device_ui_screen_coords(int mouse_x, int mouse_y, uint16_t *screen_x, uint16_t *screen_y) {
    if (mouse_x >= SCREEN_RECT_X && mouse_x < SCREEN_RECT_X + SCREEN_RECT_W &&
        mouse_y >= SCREEN_RECT_Y && mouse_y < SCREEN_RECT_Y + SCREEN_RECT_H) {
        if (screen_x) *screen_x = (uint16_t)(mouse_x - SCREEN_RECT_X);
        if (screen_y) *screen_y = (uint16_t)(mouse_y - SCREEN_RECT_Y);
        return true;
    }
    return false;
}

device_btn_id_t sim_device_ui_hit_test(int mouse_x, int mouse_y) {
    // (01) Power Button
    if (mouse_x >= BTN_PWR_X - 16 && mouse_x <= BTN_PWR_X + BTN_PWR_W + 50 &&
        mouse_y >= BTN_PWR_Y - 10 && mouse_y <= BTN_PWR_Y + BTN_PWR_H + 10) {
        return DEVICE_BTN_POWER;
    }
    // (02) Volume Rocker Button
    if (mouse_x >= BTN_VOL_X - 16 && mouse_x <= BTN_VOL_X + BTN_VOL_W + 50 &&
        mouse_y >= BTN_VOL_Y - 10 && mouse_y <= BTN_VOL_Y + BTN_VOL_H + 10) {
        if (mouse_y < BTN_VOL_SPLIT_Y) {
            return DEVICE_BTN_VOL_UP;
        } else {
            return DEVICE_BTN_VOL_DOWN;
        }
    }
    // (03) Back Button
    if (mouse_x >= BTN_BACK_X - 16 && mouse_x <= BTN_BACK_X + BTN_BACK_W + 50 &&
        mouse_y >= BTN_BACK_Y - 10 && mouse_y <= BTN_BACK_Y + BTN_BACK_H + 10) {
        return DEVICE_BTN_BACK;
    }
    // (04) Home Button (amber circle)
    int dx = mouse_x - BTN_HOME_CX;
    int dy = mouse_y - BTN_HOME_CY;
    if (dx * dx + dy * dy <= 40 * 40) {
        return DEVICE_BTN_HOME;
    }
    // (05) Prev Page Button (capsule)
    if (mouse_x >= BTN_PREV_X - 10 && mouse_x <= BTN_PREV_X + BTN_PREV_W + 10 &&
        mouse_y >= BTN_PREV_Y - 10 && mouse_y <= BTN_PREV_Y + BTN_PREV_H + 10) {
        return DEVICE_BTN_PREV;
    }
    // (06) Next Page Button (capsule)
    if (mouse_x >= BTN_NEXT_X - 10 && mouse_x <= BTN_NEXT_X + BTN_NEXT_W + 10 &&
        mouse_y >= BTN_NEXT_Y - 10 && mouse_y <= BTN_NEXT_Y + BTN_NEXT_H + 10) {
        return DEVICE_BTN_NEXT;
    }
    return DEVICE_BTN_NONE;
}

// -----------------------------------------------------------------------------
// Drawing Metalio Device Realism (Hallmark Aesthetic)
// -----------------------------------------------------------------------------

static void render_drop_shadow(SDL_Renderer *r) {
    for (int i = 12; i >= 1; i--) {
        int alpha = 3 + (13 - i) * 3;
        set_color(r, 0, 0, 0, alpha);
        fill_rounded_rect(r, CHASSIS_X - i, CHASSIS_Y - i + 6, CHASSIS_W + i * 2, CHASSIS_H + i * 2, CHASSIS_RADIUS + i);
    }
}

static void render_chassis(SDL_Renderer *r) {
    // Studio desktop background
    set_color(r, 20, 23, 28, 255);
    SDL_Rect full_bg = { 0, 0, CANVAS_W, CANVAS_H };
    SDL_RenderFillRect(r, &full_bg);

    // Drop shadow
    render_drop_shadow(r);

    // Main Anodized Aluminum Body
    for (int y = CHASSIS_Y; y < CHASSIS_Y + CHASSIS_H; y += 40) {
        float factor = (float)(y - CHASSIS_Y) / (float)CHASSIS_H;
        uint8_t c = (uint8_t)(236 - factor * 14); // 236 -> 222
        set_color(r, c, c + 1, c + 4, 255);
        int h = (y + 40 > CHASSIS_Y + CHASSIS_H) ? (CHASSIS_Y + CHASSIS_H - y) : 40;
        SDL_Rect slice = { CHASSIS_X, y, CHASSIS_W, h };
        SDL_RenderFillRect(r, &slice);
    }

    // Outer Precision CNC Chamfer Highlights
    set_color(r, 160, 165, 175, 255);
    draw_rounded_rect_outline(r, CHASSIS_X, CHASSIS_Y, CHASSIS_W, CHASSIS_H, CHASSIS_RADIUS);

    // Top-left bevel highlight
    set_color(r, 255, 255, 255, 180);
    SDL_RenderDrawLine(r, CHASSIS_X + CHASSIS_RADIUS, CHASSIS_Y + 1, CHASSIS_X + CHASSIS_W - CHASSIS_RADIUS, CHASSIS_Y + 1);
    SDL_RenderDrawLine(r, CHASSIS_X + 1, CHASSIS_Y + CHASSIS_RADIUS, CHASSIS_X + 1, CHASSIS_Y + CHASSIS_H - CHASSIS_RADIUS);

    // Bottom-right shadow bevel
    set_color(r, 170, 175, 185, 255);
    SDL_RenderDrawLine(r, CHASSIS_X + CHASSIS_RADIUS, CHASSIS_Y + CHASSIS_H - 2, CHASSIS_X + CHASSIS_W - CHASSIS_RADIUS, CHASSIS_Y + CHASSIS_H - 2);
    SDL_RenderDrawLine(r, CHASSIS_X + CHASSIS_W - 2, CHASSIS_Y + CHASSIS_RADIUS, CHASSIS_X + CHASSIS_W - 2, CHASSIS_Y + CHASSIS_H - CHASSIS_RADIUS);

    // Screen Inset Framing (Recessed glass bezel)
    set_color(r, 130, 136, 148, 255);
    SDL_Rect inner_bezel = { SCREEN_RECT_X - 2, SCREEN_RECT_Y - 2, SCREEN_RECT_W + 4, SCREEN_RECT_H + 4 };
    SDL_RenderDrawRect(r, &inner_bezel);

    set_color(r, 100, 105, 115, 255);
    SDL_RenderDrawLine(r, SCREEN_RECT_X - 1, SCREEN_RECT_Y - 1, SCREEN_RECT_X + SCREEN_RECT_W, SCREEN_RECT_Y - 1);
    SDL_RenderDrawLine(r, SCREEN_RECT_X - 1, SCREEN_RECT_Y - 1, SCREEN_RECT_X - 1, SCREEN_RECT_Y + SCREEN_RECT_H);

    set_color(r, 245, 248, 252, 200);
    SDL_RenderDrawLine(r, SCREEN_RECT_X, SCREEN_RECT_Y + SCREEN_RECT_H + 1, SCREEN_RECT_X + SCREEN_RECT_W + 1, SCREEN_RECT_Y + SCREEN_RECT_H + 1);
    SDL_RenderDrawLine(r, SCREEN_RECT_X + SCREEN_RECT_W + 1, SCREEN_RECT_Y, SCREEN_RECT_X + SCREEN_RECT_W + 1, SCREEN_RECT_Y + SCREEN_RECT_H + 1);
}

static void render_right_buttons(SDL_Renderer *r) {
    uint32_t now = SDL_GetTicks();

    // (01) Power Button
    bool pwr_active = (now < s_flash_pwr);
    if (pwr_active) set_color(r, 255, 170, 70, 255);
    else set_color(r, 226, 120, 48, 255);
    fill_rounded_rect(r, BTN_PWR_X, BTN_PWR_Y, BTN_PWR_W, BTN_PWR_H, 6);

    set_color(r, 255, 200, 130, 255);
    SDL_RenderDrawLine(r, BTN_PWR_X + 2, BTN_PWR_Y + 2, BTN_PWR_X + BTN_PWR_W - 3, BTN_PWR_Y + 2);
    set_color(r, 160, 70, 20, 255);
    SDL_RenderDrawLine(r, BTN_PWR_X + 2, BTN_PWR_Y + BTN_PWR_H - 2, BTN_PWR_X + BTN_PWR_W - 3, BTN_PWR_Y + BTN_PWR_H - 2);

    // (02) Volume Rocker Button
    bool volu_active = (now < s_flash_volu);
    bool vold_active = (now < s_flash_vold);

    // Top half (Vol+ / Prev)
    if (volu_active) set_color(r, 255, 170, 70, 255);
    else set_color(r, 226, 120, 48, 255);
    fill_rounded_rect(r, BTN_VOL_X, BTN_VOL_Y, BTN_VOL_W, BTN_VOL_SPLIT_Y - BTN_VOL_Y, 6);

    // Bottom half (Vol- / Next)
    if (vold_active) set_color(r, 255, 170, 70, 255);
    else set_color(r, 226, 120, 48, 255);
    fill_rounded_rect(r, BTN_VOL_X, BTN_VOL_SPLIT_Y, BTN_VOL_W, (BTN_VOL_Y + BTN_VOL_H) - BTN_VOL_SPLIT_Y, 6);

    // Divider notch
    set_color(r, 140, 60, 15, 255);
    SDL_RenderDrawLine(r, BTN_VOL_X, BTN_VOL_SPLIT_Y, BTN_VOL_X + BTN_VOL_W - 1, BTN_VOL_SPLIT_Y);
    SDL_RenderDrawLine(r, BTN_VOL_X, BTN_VOL_SPLIT_Y + 1, BTN_VOL_X + BTN_VOL_W - 1, BTN_VOL_SPLIT_Y + 1);

    // Laser-etched '+' and '-'
    set_color(r, 180, 80, 25, 255);
    int up_mid_y = (BTN_VOL_Y + BTN_VOL_SPLIT_Y) / 2;
    int mid_x = BTN_VOL_X + BTN_VOL_W / 2;
    SDL_RenderDrawLine(r, mid_x - 3, up_mid_y, mid_x + 3, up_mid_y);
    SDL_RenderDrawLine(r, mid_x, up_mid_y - 3, mid_x, up_mid_y + 3);

    int dn_mid_y = (BTN_VOL_SPLIT_Y + BTN_VOL_Y + BTN_VOL_H) / 2;
    SDL_RenderDrawLine(r, mid_x - 3, dn_mid_y, mid_x + 3, dn_mid_y);

    // (03) Back Button
    bool back_active = (now < s_flash_back);
    if (back_active) set_color(r, 255, 170, 70, 255);
    else set_color(r, 226, 120, 48, 255);
    fill_rounded_rect(r, BTN_BACK_X, BTN_BACK_Y, BTN_BACK_W, BTN_BACK_H, 6);

    set_color(r, 255, 200, 130, 255);
    SDL_RenderDrawLine(r, BTN_BACK_X + 2, BTN_BACK_Y + 2, BTN_BACK_X + BTN_BACK_W - 3, BTN_BACK_Y + 2);
    set_color(r, 160, 70, 20, 255);
    SDL_RenderDrawLine(r, BTN_BACK_X + 2, BTN_BACK_Y + BTN_BACK_H - 2, BTN_BACK_X + BTN_BACK_W - 3, BTN_BACK_Y + BTN_BACK_H - 2);
}

static void render_bottom_controls(SDL_Renderer *r) {
    uint32_t now = SDL_GetTicks();

    // (04) Home Button: Circular Amber Touch Sensor (Bottom-Left)
    bool home_active = (now < s_flash_home);
    if (home_active) {
        for (int rad = BTN_HOME_R + 8; rad > BTN_HOME_R; rad--) {
            int alpha = (int)(180 * (1.0f - (float)(rad - BTN_HOME_R) / 8.0f));
            set_color(r, 255, 175, 60, alpha);
            fill_circle(r, BTN_HOME_CX, BTN_HOME_CY, rad);
        }
    }

    set_color(r, 215, 130, 40, 255);
    fill_circle(r, BTN_HOME_CX, BTN_HOME_CY, BTN_HOME_R);

    if (home_active) set_color(r, 255, 195, 80, 255);
    else set_color(r, 238, 150, 48, 255);
    fill_circle(r, BTN_HOME_CX, BTN_HOME_CY, BTN_HOME_R - 3);

    set_color(r, 255, 185, 90, 200);
    draw_circle_outline(r, BTN_HOME_CX, BTN_HOME_CY, BTN_HOME_R - 6);

    set_color(r, 255, 215, 130, 255);
    fill_circle(r, BTN_HOME_CX, BTN_HOME_CY, 4);

    // (05) Prev Page Button: Titanium Capsule (Left)
    bool prev_active = (now < s_flash_prev);
    if (prev_active) set_color(r, 235, 145, 50, 255);
    else set_color(r, 168, 174, 184, 255);
    fill_rounded_rect(r, BTN_PREV_X, BTN_PREV_Y, BTN_PREV_W, BTN_PREV_H, 20);

    set_color(r, 140, 146, 156, 255);
    draw_rounded_rect_outline(r, BTN_PREV_X, BTN_PREV_Y, BTN_PREV_W, BTN_PREV_H, 20);

    int p_mid_x = BTN_PREV_X + BTN_PREV_W / 2;
    int p_mid_y = BTN_PREV_Y + BTN_PREV_H / 2;
    if (prev_active) set_color(r, 255, 255, 255, 255);
    else set_color(r, 70, 75, 86, 255);
    fill_triangle(r, p_mid_x - 6, p_mid_y, p_mid_x + 4, p_mid_y - 7, p_mid_x + 4, p_mid_y + 7);

    // (06) Next Page Button: Titanium Capsule (Right)
    bool next_active = (now < s_flash_next);
    if (next_active) set_color(r, 235, 145, 50, 255);
    else set_color(r, 168, 174, 184, 255);
    fill_rounded_rect(r, BTN_NEXT_X, BTN_NEXT_Y, BTN_NEXT_W, BTN_NEXT_H, 20);

    set_color(r, 140, 146, 156, 255);
    draw_rounded_rect_outline(r, BTN_NEXT_X, BTN_NEXT_Y, BTN_NEXT_W, BTN_NEXT_H, 20);

    int n_mid_x = BTN_NEXT_X + BTN_NEXT_W / 2;
    int n_mid_y = BTN_NEXT_Y + BTN_NEXT_H / 2;
    if (next_active) set_color(r, 255, 255, 255, 255);
    else set_color(r, 70, 75, 86, 255);
    fill_triangle(r, n_mid_x + 6, n_mid_y, n_mid_x - 4, n_mid_y - 7, n_mid_x - 4, n_mid_y + 7);
}

static void render_callout_badge(SDL_Renderer *r, const char *number, int cx, int cy, const char *title, const char *shortcut, bool horizontal_layout) {
    // Coral red circular number badge matching photo
    SDL_Color red_coral = { 235, 75, 60, 255 };
    set_color(r, red_coral.r, red_coral.g, red_coral.b, 255);
    fill_circle(r, cx, cy, 14);

    // Number text inside badge
    SDL_Color white = { 255, 255, 255, 255 };
    draw_text(r, s_font_badge, number, cx, cy, white, true, true);

    // Text labels next to or below badge
    SDL_Color text_primary = { 225, 230, 240, 255 };
    SDL_Color text_sub     = { 150, 160, 175, 255 };

    if (horizontal_layout) {
        // Connector guide line
        set_color(r, 235, 75, 60, 180);
        SDL_RenderDrawLine(r, cx - 18, cy, cx - 32, cy);

        // Text placed to the right
        draw_text(r, s_font_sub, title, cx + 22, cy - 10, text_primary, false, false);
        draw_text(r, s_font_hint, shortcut, cx + 22, cy + 8, text_sub, false, false);
    } else {
        // Connector guide line
        set_color(r, 235, 75, 60, 180);
        SDL_RenderDrawLine(r, cx, cy - 18, cx, cy - 28);

        // Text placed centered underneath
        draw_text(r, s_font_sub, title, cx, cy + 20, text_primary, true, false);
        draw_text(r, s_font_hint, shortcut, cx, cy + 36, text_sub, true, false);
    }
}

static void render_callouts(SDL_Renderer *r) {
    if (!s_show_labels) return;

    // (01) Power (Right edge)
    render_callout_badge(r, "01", BTN_PWR_X + 54, BTN_PWR_Y + BTN_PWR_H / 2, "Nguồn", "[P / Esc]", true);

    // (02) Volume Rocker (Right edge)
    render_callout_badge(r, "02", BTN_VOL_X + 54, BTN_VOL_SPLIT_Y, "Lật trang", "[↑/↓ · K/J]", true);

    // (03) Back (Right edge)
    render_callout_badge(r, "03", BTN_BACK_X + 54, BTN_BACK_Y + BTN_BACK_H / 2, "Quay lại", "[B / Backspace]", true);

    // (04) Home (Bottom chin - below chassis)
    int badge_bottom_y = CHASSIS_Y + CHASSIS_H + 22;
    render_callout_badge(r, "04", BTN_HOME_CX, badge_bottom_y, "Trang chủ", "[H]", false);

    // (05) Prev (Bottom chin - below chassis)
    render_callout_badge(r, "05", BTN_PREV_X + BTN_PREV_W / 2, badge_bottom_y, "Lùi trang", "[◀ / []", false);

    // (06) Next (Bottom chin - below chassis)
    render_callout_badge(r, "06", BTN_NEXT_X + BTN_NEXT_W / 2, badge_bottom_y, "Tới trang", "[▶ / ]]", false);
}

static void render_status_bar(SDL_Renderer *r) {
    SDL_Color hint_color = { 130, 138, 150, 255 };
    const char *hint = "Metalio E-Ink 4.7 Plus (684×1216) | [T] Ẩn/Hiện nhãn | [A] Menu nhanh | [Q] Thoát";
    draw_text(r, s_font_hint, hint, CANVAS_W / 2, CANVAS_H - 18, hint_color, true, true);
}

void sim_device_ui_render(SDL_Renderer *renderer, SDL_Texture *screen_texture) {
    // 1. Draw aluminum chassis & background
    render_chassis(renderer);

    // 2. Draw actual E-Ink display surface
    if (screen_texture) {
        SDL_Rect dst_rect = { SCREEN_RECT_X, SCREEN_RECT_Y, SCREEN_RECT_W, SCREEN_RECT_H };
        SDL_RenderCopy(renderer, screen_texture, NULL, &dst_rect);
    }

    // 3. Draw tactile physical side buttons (01, 02, 03)
    render_right_buttons(renderer);

    // 4. Draw capacitive bottom chin controls (04, 05, 06)
    render_bottom_controls(renderer);

    // 5. Draw callout badges & guide labels
    render_callouts(renderer);

    // 6. Draw subtle status bar hint
    render_status_bar(renderer);
}
