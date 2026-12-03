#include "sim_device_ui.h"
#include "chassis_asset.h"
#include <SDL_image.h>
#include <SDL_ttf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

// E-Ink display rectangle inside canvas (exact 684 x 1216)
#define SCREEN_RECT_X   MARGIN_LEFT
#define SCREEN_RECT_Y   MARGIN_TOP
#define SCREEN_RECT_W   SCREEN_W
#define SCREEN_RECT_H   SCREEN_H

// Button positions matching real Metalio 4.7" Plus hardware unibody chassis
// (01) Power Button (Right edge upper: y=280..390)
#define BTN_PWR_X0      780
#define BTN_PWR_X1      845
#define BTN_PWR_Y0      270
#define BTN_PWR_Y1      405

// (02) Volume Rocker Button (Right edge middle: y=520..820)
#define BTN_VOL_X0      780
#define BTN_VOL_X1      845
#define BTN_VOL_Y0      510
#define BTN_VOL_Y1      830
#define BTN_VOL_SPLIT_Y 670

// (03) AI Button (Right edge lower: y=900..1000)
#define BTN_AI_X0       780
#define BTN_AI_X1       845
#define BTN_AI_Y0       890
#define BTN_AI_Y1       1015

// (04) Home Capacitive Sensor (Bottom chin left - amber circle: cx=146, cy=1378, r=26)
#define BTN_HOME_CX     146
#define BTN_HOME_CY     1378
#define BTN_HOME_R      26
#define BTN_HOME_HIT_R  42

// (05) Prev Page Capacitive Sensor (Bottom chin right - left capsule: 444..570, y=1358..1398)
#define BTN_PREV_X0     430
#define BTN_PREV_X1     580
#define BTN_PREV_Y0     1340
#define BTN_PREV_Y1     1416

// (06) Next Page Capacitive Sensor (Bottom chin right - right capsule: 600..726, y=1358..1398)
#define BTN_NEXT_X0     590
#define BTN_NEXT_X1     740
#define BTN_NEXT_Y0     1340
#define BTN_NEXT_Y1     1416

// Active button pressed state (real-time: lights up while held, turns off when released)
static device_btn_id_t s_active_pressed_btn = DEVICE_BTN_NONE;

// Flash feedback timer for momentary triggers (e.g. keyboard shortcuts)
static uint32_t s_flash_pwr  = 0;
static uint32_t s_flash_volu = 0;
static uint32_t s_flash_vold = 0;
static uint32_t s_flash_ai   = 0;
static uint32_t s_flash_home = 0;
static uint32_t s_flash_prev = 0;
static uint32_t s_flash_next = 0;

static bool s_show_labels = false;

// Chassis texture from render
static SDL_Texture *s_chassis_texture = NULL;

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

    SDL_Rect mid_h = { x, y + rad, w, h - 2 * rad };
    SDL_Rect mid_v = { x + rad, y, w - 2 * rad, h };
    SDL_RenderFillRect(r, &mid_h);
    SDL_RenderFillRect(r, &mid_v);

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
    SDL_RenderDrawLine(r, x + rad, y, x + w - rad - 1, y);
    SDL_RenderDrawLine(r, x + rad, y + h - 1, x + w - rad - 1, y + h - 1);
    SDL_RenderDrawLine(r, x, y + rad, x, y + h - rad - 1);
    SDL_RenderDrawLine(r, x + w - 1, y + rad, x + w - 1, y + h - rad - 1);

    int cx[4] = { x + rad, x + w - rad - 1, x + rad, x + w - rad - 1 };
    int cy[4] = { y + rad, y + rad, y + h - rad - 1, y + h - rad - 1 };
    int x_p = rad, y_p = 0, err = 0;
    while (x_p >= y_p) {
        SDL_RenderDrawPoint(r, cx[0] - x_p, cy[0] - y_p);
        SDL_RenderDrawPoint(r, cx[0] - y_p, cy[0] - x_p);
        SDL_RenderDrawPoint(r, cx[1] + x_p, cy[1] - y_p);
        SDL_RenderDrawPoint(r, cx[1] + y_p, cy[1] - x_p);
        SDL_RenderDrawPoint(r, cx[2] - x_p, cy[2] + y_p);
        SDL_RenderDrawPoint(r, cx[2] - y_p, cy[2] + x_p);
        SDL_RenderDrawPoint(r, cx[3] + x_p, cy[3] + y_p);
        SDL_RenderDrawPoint(r, cx[3] + y_p, cy[3] + x_p);
        if (err <= 0) {
            y_p += 1;
            err += 2 * y_p + 1;
        }
        if (err > 0) {
            x_p -= 1;
            err -= 2 * x_p + 1;
        }
    }
}

// -----------------------------------------------------------------------------
// Initialization & Cleanup
// -----------------------------------------------------------------------------

void sim_device_ui_init(SDL_Renderer *renderer) {
    if (TTF_WasInit() == 0) {
        TTF_Init();
    }

    const char *font_paths[] = {
        "/System/Library/Fonts/SFNSMono.ttf",
        "/System/Library/Fonts/SFCompactMono.ttf",
        "/System/Library/Fonts/Menlo.ttc",
        "/System/Library/Fonts/Helvetica.ttc",
        NULL
    };

    for (int i = 0; font_paths[i]; i++) {
        if (!s_font_badge) s_font_badge = TTF_OpenFont(font_paths[i], 18);
        if (!s_font_sub)   s_font_sub   = TTF_OpenFont(font_paths[i], 13);
        if (!s_font_hint)  s_font_hint  = TTF_OpenFont(font_paths[i], 12);
        if (s_font_badge && s_font_sub && s_font_hint) break;
    }

    // Load authentic product chassis render texture
    SDL_Surface *surf = IMG_Load("assets/metalio_chassis_render.png");
    if (!surf) {
        // Fallback to embedded PNG memory asset
        SDL_RWops *rw = SDL_RWFromConstMem(assets_metalio_chassis_render_png, assets_metalio_chassis_render_png_len);
        if (rw) {
            surf = IMG_Load_RW(rw, 1);
        }
    }

    if (surf) {
        s_chassis_texture = SDL_CreateTextureFromSurface(renderer, surf);
        if (s_chassis_texture) {
            SDL_SetTextureBlendMode(s_chassis_texture, SDL_BLENDMODE_BLEND);
            printf("[Sim UI] Loaded authentic product chassis render texture (%d x %d)\n", surf->w, surf->h);
        }
        SDL_FreeSurface(surf);
    } else {
        fprintf(stderr, "[Sim UI] Warning: Failed to load chassis texture: %s\n", IMG_GetError());
    }
}

void sim_device_ui_destroy(void) {
    if (s_chassis_texture) {
        SDL_DestroyTexture(s_chassis_texture);
        s_chassis_texture = NULL;
    }
    if (s_font_badge) { TTF_CloseFont(s_font_badge); s_font_badge = NULL; }
    if (s_font_sub)   { TTF_CloseFont(s_font_sub);   s_font_sub   = NULL; }
    if (s_font_hint)  { TTF_CloseFont(s_font_hint);  s_font_hint  = NULL; }
}

// -----------------------------------------------------------------------------
// Coordinate Translation & Hit Testing
// -----------------------------------------------------------------------------

bool sim_device_ui_screen_coords(int mouse_x, int mouse_y, uint16_t *screen_x, uint16_t *screen_y) {
    if (mouse_x >= SCREEN_RECT_X && mouse_x < SCREEN_RECT_X + SCREEN_RECT_W &&
        mouse_y >= SCREEN_RECT_Y && mouse_y < SCREEN_RECT_Y + SCREEN_RECT_H) {
        *screen_x = (uint16_t)(mouse_x - SCREEN_RECT_X);
        *screen_y = (uint16_t)(mouse_y - SCREEN_RECT_Y);
        return true;
    }
    return false;
}

device_btn_id_t sim_device_ui_hit_test(int mouse_x, int mouse_y) {
    // (1) Power Button: Right edge upper
    if (mouse_x >= BTN_PWR_X0 && mouse_x <= BTN_PWR_X1 &&
        mouse_y >= BTN_PWR_Y0 && mouse_y <= BTN_PWR_Y1) {
        return DEVICE_BTN_POWER;
    }

    // (2) Volume Rocker: Right edge middle
    if (mouse_x >= BTN_VOL_X0 && mouse_x <= BTN_VOL_X1 &&
        mouse_y >= BTN_VOL_Y0 && mouse_y <= BTN_VOL_Y1) {
        if (mouse_y <= BTN_VOL_SPLIT_Y) {
            return DEVICE_BTN_VOL_UP;
        } else {
            return DEVICE_BTN_VOL_DOWN;
        }
    }

    // (3) AI Button: Right edge lower
    if (mouse_x >= BTN_AI_X0 && mouse_x <= BTN_AI_X1 &&
        mouse_y >= BTN_AI_Y0 && mouse_y <= BTN_AI_Y1) {
        return DEVICE_BTN_AI;
    }

    // (4) Home Capacitive Button: Bottom chin left (Amber circle)
    int dx = mouse_x - BTN_HOME_CX;
    int dy = mouse_y - BTN_HOME_CY;
    if (dx * dx + dy * dy <= BTN_HOME_HIT_R * BTN_HOME_HIT_R) {
        return DEVICE_BTN_HOME;
    }

    // (5) Prev Page Capacitive Button: Bottom chin right (Left capsule)
    if (mouse_x >= BTN_PREV_X0 && mouse_x <= BTN_PREV_X1 &&
        mouse_y >= BTN_PREV_Y0 && mouse_y <= BTN_PREV_Y1) {
        return DEVICE_BTN_PREV;
    }

    // (6) Next Page Capacitive Button: Bottom chin right (Right capsule)
    if (mouse_x >= BTN_NEXT_X0 && mouse_x <= BTN_NEXT_X1 &&
        mouse_y >= BTN_NEXT_Y0 && mouse_y <= BTN_NEXT_Y1) {
        return DEVICE_BTN_NEXT;
    }

    return DEVICE_BTN_NONE;
}

void sim_device_ui_set_pressed_button(device_btn_id_t btn) {
    s_active_pressed_btn = btn;
}

device_btn_id_t sim_device_ui_get_pressed_button(void) {
    return s_active_pressed_btn;
}

void sim_device_ui_flash_button(device_btn_id_t btn) {
    uint32_t expire = SDL_GetTicks() + 150; // 150ms quick flash for key press
    switch (btn) {
        case DEVICE_BTN_POWER:    s_flash_pwr  = expire; break;
        case DEVICE_BTN_VOL_UP:   s_flash_volu = expire; break;
        case DEVICE_BTN_VOL_DOWN: s_flash_vold = expire; break;
        case DEVICE_BTN_AI:       s_flash_ai   = expire; break;
        case DEVICE_BTN_HOME:     s_flash_home = expire; break;
        case DEVICE_BTN_PREV:     s_flash_prev = expire; break;
        case DEVICE_BTN_NEXT:     s_flash_next = expire; break;
        default: break;
    }
}

void sim_device_ui_toggle_labels(void) {
    s_show_labels = !s_show_labels;
    printf("[Sim UI] Callout badges %s\n", s_show_labels ? "VISIBLE" : "HIDDEN");
}

bool sim_device_ui_get_labels_visible(void) {
    return s_show_labels;
}

// -----------------------------------------------------------------------------
// Callout Badges (Hallmark Design standard)
// -----------------------------------------------------------------------------

static void render_badge(SDL_Renderer *r, int x, int y, const char *num, const char *name, const char *shortcut) {
    if (!s_font_badge || !s_font_sub) return;

    int pill_w = 136;
    int pill_h = 42;
    int pill_x = x;
    int pill_y = y;

    // Dark glass pill background
    set_color(r, 22, 24, 28, 235);
    fill_rounded_rect(r, pill_x, pill_y, pill_w, pill_h, 8);

    // Amber border stroke
    set_color(r, 245, 158, 11, 220);
    draw_rounded_rect_outline(r, pill_x, pill_y, pill_w, pill_h, 8);

    // Number tag circle
    set_color(r, 245, 158, 11, 255);
    fill_circle(r, pill_x + 18, pill_y + 21, 12);

    // Render number in black
    SDL_Color black = { 10, 10, 12, 255 };
    SDL_Surface *surf_num = TTF_RenderUTF8_Blended(s_font_badge, num, black);
    if (surf_num) {
        SDL_Texture *tex_num = SDL_CreateTextureFromSurface(r, surf_num);
        if (tex_num) {
            SDL_Rect dst = { pill_x + 18 - surf_num->w / 2, pill_y + 21 - surf_num->h / 2, surf_num->w, surf_num->h };
            SDL_RenderCopy(r, tex_num, NULL, &dst);
            SDL_DestroyTexture(tex_num);
        }
        SDL_FreeSurface(surf_num);
    }

    // Render action title
    SDL_Color white = { 255, 255, 255, 255 };
    SDL_Surface *surf_name = TTF_RenderUTF8_Blended(s_font_badge, name, white);
    if (surf_name) {
        SDL_Texture *tex_name = SDL_CreateTextureFromSurface(r, surf_name);
        if (tex_name) {
            SDL_Rect dst = { pill_x + 36, pill_y + 5, surf_name->w, surf_name->h };
            SDL_RenderCopy(r, tex_name, NULL, &dst);
            SDL_DestroyTexture(tex_name);
        }
        SDL_FreeSurface(surf_name);
    }

    // Render shortcut key hint
    SDL_Color amber = { 245, 158, 11, 230 };
    SDL_Surface *surf_sc = TTF_RenderUTF8_Blended(s_font_sub, shortcut, amber);
    if (surf_sc) {
        SDL_Texture *tex_sc = SDL_CreateTextureFromSurface(r, surf_sc);
        if (tex_sc) {
            SDL_Rect dst = { pill_x + 36, pill_y + 23, surf_sc->w, surf_sc->h };
            SDL_RenderCopy(r, tex_sc, NULL, &dst);
            SDL_DestroyTexture(tex_sc);
        }
        SDL_FreeSurface(surf_sc);
    }
}

// Forward declaration for frontlight hardware with weak fallback
__attribute__((weak)) unsigned metalio_brightness(void) { return 0; }
__attribute__((weak)) unsigned metalio_warmth(void) { return 0; }
__attribute__((weak)) bool metalio_frontlight_enabled(void) { return false; }

// -----------------------------------------------------------------------------
// Master Render Function
// -----------------------------------------------------------------------------

void sim_device_ui_render(SDL_Renderer *renderer, SDL_Texture *screen_texture) {
    uint32_t now = SDL_GetTicks();

    // 1. Clear background with clean desktop dark studio tone (#222428)
    // Eliminates any white background around side buttons and highlights the 3D unibody metal chassis
    set_color(renderer, 34, 36, 40, 255);
    SDL_RenderClear(renderer);

    // 2. Render live E-Ink screen texture at (SCREEN_RECT_X, SCREEN_RECT_Y)
    if (screen_texture) {
        SDL_Rect screen_dst = { SCREEN_RECT_X, SCREEN_RECT_Y, SCREEN_RECT_W, SCREEN_RECT_H };
        SDL_RenderCopy(renderer, screen_texture, NULL, &screen_dst);

        // 2b. Realistic Dual-Channel Frontlight Illumination Simulation
        if (metalio_frontlight_enabled()) {
            unsigned br = metalio_brightness();
            unsigned wm = metalio_warmth();
            if (br > 0) {
                float intensity = (float)br / 100.0f;
                float warmth_ratio = (float)wm / 100.0f;

                // Candlelight amber glow (warm channel)
                int warm_alpha = (int)(intensity * warmth_ratio * 70.0f);
                if (warm_alpha > 0) {
                    set_color(renderer, 255, 210, 130, warm_alpha > 110 ? 110 : warm_alpha);
                    SDL_RenderFillRect(renderer, &screen_dst);
                }

                // Daylight cool white glow (cool channel)
                int cool_alpha = (int)(intensity * (1.0f - warmth_ratio) * 60.0f);
                if (cool_alpha > 0) {
                    set_color(renderer, 215, 235, 255, cool_alpha > 100 ? 100 : cool_alpha);
                    SDL_RenderFillRect(renderer, &screen_dst);
                }
            }
        }

        // Subtle 1px inner bezel recession shadow
        set_color(renderer, 40, 42, 45, 120);
        SDL_RenderDrawRect(renderer, &screen_dst);
    }

    // 3. Render the authentic product chassis render on top!
    if (s_chassis_texture) {
        SDL_Rect chassis_dst = { 0, 0, CANVAS_W, CANVAS_H };
        SDL_RenderCopy(renderer, s_chassis_texture, NULL, &chassis_dst);
    }

    // 4. Clean Tactile Illumination: Lights up brightly while pressed, extinguishes immediately when released
    // (1) Power button (y=280..390, x=790..812)
    if (s_active_pressed_btn == DEVICE_BTN_POWER || s_flash_pwr > now) {
        set_color(renderer, 255, 235, 170, 180);
        fill_rounded_rect(renderer, 792, 280, 18, 110, 8);
        set_color(renderer, 255, 255, 255, 240);
        draw_rounded_rect_outline(renderer, 792, 280, 18, 110, 8);
    }

    // (2) Vol+ rocker (y=520..668, x=790..812)
    if (s_active_pressed_btn == DEVICE_BTN_VOL_UP || s_flash_volu > now) {
        set_color(renderer, 255, 235, 170, 180);
        fill_rounded_rect(renderer, 792, 520, 18, 148, 8);
        set_color(renderer, 255, 255, 255, 240);
        draw_rounded_rect_outline(renderer, 792, 520, 18, 148, 8);
    }

    // (2) Vol- rocker (y=672..820, x=790..812)
    if (s_active_pressed_btn == DEVICE_BTN_VOL_DOWN || s_flash_vold > now) {
        set_color(renderer, 255, 235, 170, 180);
        fill_rounded_rect(renderer, 792, 672, 18, 148, 8);
        set_color(renderer, 255, 255, 255, 240);
        draw_rounded_rect_outline(renderer, 792, 672, 18, 148, 8);
    }

    // (3) AI button (y=900..1000, x=790..812)
    if (s_active_pressed_btn == DEVICE_BTN_AI || s_flash_ai > now) {
        set_color(renderer, 255, 235, 170, 180);
        fill_rounded_rect(renderer, 792, 900, 18, 100, 8);
        set_color(renderer, 255, 255, 255, 240);
        draw_rounded_rect_outline(renderer, 792, 900, 18, 100, 8);
    }

    // (4) Home Amber circle (cx=146, cy=1378, r=26)
    if (s_active_pressed_btn == DEVICE_BTN_HOME || s_flash_home > now) {
        set_color(renderer, 255, 220, 100, 180);
        fill_circle(renderer, BTN_HOME_CX, BTN_HOME_CY, BTN_HOME_R);
        set_color(renderer, 255, 255, 230, 240);
        fill_circle(renderer, BTN_HOME_CX, BTN_HOME_CY, BTN_HOME_R - 8);
        set_color(renderer, 255, 255, 255, 255);
        draw_circle_outline(renderer, BTN_HOME_CX, BTN_HOME_CY, BTN_HOME_R);
    }

    // (5) Prev Page Capsule (444..570, y=1358..1398)
    if (s_active_pressed_btn == DEVICE_BTN_PREV || s_flash_prev > now) {
        set_color(renderer, 235, 240, 250, 180);
        fill_rounded_rect(renderer, 444, 1358, 126, 40, 20);
        set_color(renderer, 255, 255, 255, 240);
        draw_rounded_rect_outline(renderer, 444, 1358, 126, 40, 20);
    }

    // (6) Next Page Capsule (600..726, y=1358..1398)
    if (s_active_pressed_btn == DEVICE_BTN_NEXT || s_flash_next > now) {
        set_color(renderer, 235, 240, 250, 180);
        fill_rounded_rect(renderer, 600, 1358, 126, 40, 20);
        set_color(renderer, 255, 255, 255, 240);
        draw_rounded_rect_outline(renderer, 600, 1358, 126, 40, 20);
    }

    // 5. Callout Badges Overlay (when toggled on via 'T')
    if (s_show_labels) {
        render_badge(renderer, 680, 310, "1", "POWER", "P / Hold: Off");
        render_badge(renderer, 680, 560, "2", "VOL +", "Up / Next");
        render_badge(renderer, 680, 720, "2", "VOL -", "Down / Prev");
        render_badge(renderer, 680, 930, "3", "AI Q&A", "A / Hold: Talk");

        render_badge(renderer, 80, 1310, "4", "HOME", "H / Esc / Tap");
        render_badge(renderer, 440, 1310, "5", "PREV", "[ / Left");
        render_badge(renderer, 600, 1310, "6", "NEXT", "] / Right");
    }

    // Bottom hint bar
    if (s_font_hint) {
        SDL_Color hint_col = { 150, 155, 165, 220 };
        const char *hint_str = "[S] Độ nét cao  |  [G] Mực E-Ink  |  [F] Đèn nền  |  [R] Đọc dọc  |  [T] Nhãn phím";
        SDL_Surface *surf_h = TTF_RenderUTF8_Blended(s_font_hint, hint_str, hint_col);
        if (surf_h) {
            SDL_Texture *tex_h = SDL_CreateTextureFromSurface(renderer, surf_h);
            if (tex_h) {
                SDL_Rect dst = { 36, CANVAS_H - 24, surf_h->w, surf_h->h };
                SDL_RenderCopy(renderer, tex_h, NULL, &dst);
                SDL_DestroyTexture(tex_h);
            }
            SDL_FreeSurface(surf_h);
        }
    }
}
