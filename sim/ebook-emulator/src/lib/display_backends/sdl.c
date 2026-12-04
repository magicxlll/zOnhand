/**
 * @file sdl.c
 *
 * zOnhand Authentic Metalio 4.7 Plus Unibody Backend for CloudZao E-Book Firmware.
 * Integrates CNC aluminum chassis, hardware buttons, capacitive touch keys,
 * strict 71:122 macOS aspect lock, and drag-and-drop book loading.
 */

#include <unistd.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <SDL2/SDL.h>

#include "lvgl/lvgl.h"
#if LV_USE_SDL
#include "../simulator_util.h"
#include "../simulator_settings.h"
#include "../backends.h"
#include "../../sim_device_ui.h"
#include "../../sim_cocoa.h"

// Forward declarations of CloudZao reader commands
extern int book_reader_open_ebook_path(const char* path);
extern void book_reader_next_page(void);
extern void book_reader_prev_page(void);
extern void book_reader_vk_home(void);
extern void book_reader_show_home(void);
extern void book_reader_show_settings(void);
extern void book_reader_toggle_standby(void);
extern const char* book_reader_last_error(void);

extern simulator_settings_t settings;

static char *backend_name = "SDL";
static SDL_Window *s_window = NULL;
static SDL_Renderer *s_renderer = NULL;
static SDL_Texture *s_screen_texture = NULL;
static uint32_t s_framebuffer[SCREEN_W * SCREEN_H];

static bool s_mouse_pressed = false;
static int s_mouse_x = 0;
static int s_mouse_y = 0;
static device_btn_id_t s_active_btn = DEVICE_BTN_NONE;
static uint32_t s_btn_down_ms = 0;

static void mouse_read_cb(lv_indev_t * indev, lv_indev_data_t * data) {
    (void)indev;
    data->point.x = s_mouse_x;
    data->point.y = s_mouse_y;
    data->state = s_mouse_pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void flush_cb(lv_display_t * disp, const lv_area_t * area, uint8_t * px_map) {
    int32_t w = lv_area_get_width(area);
    int32_t h = lv_area_get_height(area);
    lv_color_format_t cf = lv_display_get_color_format(disp);
    uint32_t stride = lv_draw_buf_width_to_stride(w, cf);
    if (stride == 0) {
        stride = w * lv_color_format_get_size(cf);
    }

    for (int32_t y = 0; y < h; y++) {
        int dst_y = area->y1 + y;
        if (dst_y < 0 || dst_y >= SCREEN_H) continue;
        const uint8_t * src_line = px_map + y * stride;
        for (int32_t x = 0; x < w; x++) {
            int dst_x = area->x1 + x;
            if (dst_x < 0 || dst_x >= SCREEN_W) continue;

            uint32_t argb = 0xFFFFFFFF;
            if (cf == LV_COLOR_FORMAT_RGB565) {
                uint16_t c = ((const uint16_t *)src_line)[x];
                uint8_t r = ((c >> 11) & 0x1F) * 255 / 31;
                uint8_t g = ((c >> 5) & 0x3F) * 255 / 63;
                uint8_t b = (c & 0x1F) * 255 / 31;
                argb = (0xFF << 24) | (r << 16) | (g << 8) | b;
            } else if (cf == LV_COLOR_FORMAT_RGB888) {
                const uint8_t * p = src_line + x * 3;
                argb = (0xFF << 24) | (p[2] << 16) | (p[1] << 8) | p[0];
            } else if (cf == LV_COLOR_FORMAT_ARGB8888 || cf == LV_COLOR_FORMAT_XRGB8888) {
                argb = 0xFF000000 | (((const uint32_t *)src_line)[x] & 0x00FFFFFF);
            } else {
                uint16_t c = ((const uint16_t *)src_line)[x];
                uint8_t r = ((c >> 11) & 0x1F) * 255 / 31;
                uint8_t g = ((c >> 5) & 0x3F) * 255 / 63;
                uint8_t b = (c & 0x1F) * 255 / 31;
                argb = (0xFF << 24) | (r << 16) | (g << 8) | b;
            }
            s_framebuffer[dst_y * SCREEN_W + dst_x] = argb;
        }
    }

    if (lv_display_flush_is_last(disp)) {
        SDL_UpdateTexture(s_screen_texture, NULL, s_framebuffer, SCREEN_W * sizeof(uint32_t));
        sim_device_ui_render(s_renderer, s_screen_texture);
        SDL_RenderPresent(s_renderer);
    }

    lv_display_flush_ready(disp);
}

static void handle_book_drop(const char *filepath) {
    if (!filepath || !filepath[0]) return;
    const char *ext = strrchr(filepath, '.');
    if (!ext) return;

    if (strcasecmp(ext, ".epub") != 0 && strcasecmp(ext, ".txt") != 0 &&
        strcasecmp(ext, ".ebook") != 0) {
        printf("[CloudZao Drag&Drop] Đuôi file '%s' chưa được hỗ trợ: %s\n", ext, filepath);
        return;
    }

    printf("\n[CloudZao Drag&Drop] 📚 Đã nhận file sách: %s -> Khởi chạy mở trực tiếp...\n", filepath);
    sim_device_ui_flash_button(DEVICE_BTN_NEXT);
    if (!book_reader_open_ebook_path(filepath)) {
        fprintf(stderr, "Mở sách thất bại: %s\n", book_reader_last_error());
    }
}

static lv_display_t *init_sdl(void) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        die("SDL_Init failed: %s", SDL_GetError());
    }

    SDL_EventState(SDL_DROPFILE, SDL_ENABLE);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");

    s_window = SDL_CreateWindow(
        "zOnhand - Metalio E-Ink 4.7 Plus [CloudZao Firmware Gốc] (71mm x 122mm)",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        WIN_INIT_W, WIN_INIT_H,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI
    );
    if (!s_window) {
        die("SDL_CreateWindow failed: %s", SDL_GetError());
    }

    sim_cocoa_lock_aspect_ratio(s_window, 71, 122);

    s_renderer = SDL_CreateRenderer(s_window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!s_renderer) {
        s_renderer = SDL_CreateRenderer(s_window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!s_renderer) {
        die("SDL_CreateRenderer failed: %s", SDL_GetError());
    }

    sim_device_ui_init(s_renderer);
    SDL_RenderSetLogicalSize(s_renderer, CANVAS_W, CANVAS_H);

    s_screen_texture = SDL_CreateTexture(
        s_renderer,
        SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING,
        SCREEN_W, SCREEN_H
    );
    if (!s_screen_texture) {
        die("SDL_CreateTexture failed: %s", SDL_GetError());
    }

    // Default white e-ink screen
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
        s_framebuffer[i] = 0xFFF5F5F0;
    }

    // Create LVGL display (true 684 x 1216 e-paper resolution)
    lv_display_t *disp = lv_display_create(SCREEN_W, SCREEN_H);
    if (!disp) {
        die("lv_display_create failed");
    }

    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    static uint16_t buf1[SCREEN_W * 64];
    static uint16_t buf2[SCREEN_W * 64];
    lv_display_set_buffers(disp, buf1, buf2, sizeof(buf1), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp, flush_cb);

    // Create pointer indev
    lv_indev_t *mouse_indev = lv_indev_create();
    lv_indev_set_type(mouse_indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(mouse_indev, mouse_read_cb);

    return disp;
}

static void run_loop_sdl(void) {
    while (true) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) {
                exit(0);
            } else if (e.type == SDL_WINDOWEVENT) {
                if (e.window.event == SDL_WINDOWEVENT_RESIZED || e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                    int w = e.window.data1;
                    int h = e.window.data2;
                    int target_h = (w * 122 + 35) / 71;
                    if (abs(h - target_h) > 2) {
                        SDL_SetWindowSize(s_window, w, target_h);
                    }
                }
            } else if (e.type == SDL_MOUSEBUTTONDOWN) {
                if (e.button.button == SDL_BUTTON_LEFT) {
                    uint16_t sx, sy;
                    if (sim_device_ui_screen_coords(e.button.x, e.button.y, &sx, &sy)) {
                        s_mouse_x = sx;
                        s_mouse_y = sy;
                        s_mouse_pressed = true;
                    } else {
                        device_btn_id_t btn = sim_device_ui_hit_test(e.button.x, e.button.y);
                        if (btn != DEVICE_BTN_NONE) {
                            s_active_btn = btn;
                            s_btn_down_ms = SDL_GetTicks();
                            sim_device_ui_set_pressed_button(btn);
                        }
                    }
                }
            } else if (e.type == SDL_MOUSEMOTION) {
                if (s_mouse_pressed) {
                    uint16_t sx, sy;
                    if (sim_device_ui_screen_coords(e.motion.x, e.motion.y, &sx, &sy)) {
                        s_mouse_x = sx;
                        s_mouse_y = sy;
                    }
                }
            } else if (e.type == SDL_MOUSEBUTTONUP) {
                if (e.button.button == SDL_BUTTON_LEFT) {
                    if (s_mouse_pressed) {
                        s_mouse_pressed = false;
                    }
                    if (s_active_btn != DEVICE_BTN_NONE) {
                        device_btn_id_t btn = s_active_btn;
                        s_active_btn = DEVICE_BTN_NONE;
                        sim_device_ui_set_pressed_button(DEVICE_BTN_NONE);

                        if (btn == DEVICE_BTN_HOME) {
                            printf("[CloudZao Button] (4) Phím Home: Về Trang chủ\n");
                            book_reader_vk_home();
                        } else if (btn == DEVICE_BTN_PREV) {
                            printf("[CloudZao Button] (5) Phím PREV: Lật trang lui\n");
                            book_reader_prev_page();
                        } else if (btn == DEVICE_BTN_NEXT) {
                            printf("[CloudZao Button] (6) Phím NEXT: Lật trang tới\n");
                            book_reader_next_page();
                        } else if (btn == DEVICE_BTN_POWER) {
                            printf("[CloudZao Button] (1) Phím Nguồn: Standby Toggle\n");
                            book_reader_toggle_standby();
                        } else if (btn == DEVICE_BTN_VOL_UP) {
                            printf("[CloudZao Button] (2) Vol+ / Lật tới\n");
                            book_reader_next_page();
                        } else if (btn == DEVICE_BTN_VOL_DOWN) {
                            printf("[CloudZao Button] (2) Vol- / Lật lui\n");
                            book_reader_prev_page();
                        } else if (btn == DEVICE_BTN_AI) {
                            printf("[CloudZao Button] (3) Phím AI: Mở Cài đặt\n");
                            book_reader_show_settings();
                        }
                    }
                }
            } else if (e.type == SDL_KEYDOWN) {
                SDL_Keycode k = e.key.keysym.sym;
                if (k == SDLK_p) {
                    sim_device_ui_flash_button(DEVICE_BTN_POWER);
                    book_reader_toggle_standby();
                } else if (k == SDLK_UP || k == SDLK_k || k == SDLK_PAGEUP) {
                    sim_device_ui_flash_button(DEVICE_BTN_VOL_DOWN);
                    book_reader_prev_page();
                } else if (k == SDLK_DOWN || k == SDLK_j || k == SDLK_PAGEDOWN) {
                    sim_device_ui_flash_button(DEVICE_BTN_VOL_UP);
                    book_reader_next_page();
                } else if (k == SDLK_h || k == SDLK_b || k == SDLK_ESCAPE) {
                    sim_device_ui_flash_button(DEVICE_BTN_HOME);
                    book_reader_vk_home();
                } else if (k == SDLK_s || k == SDLK_m || k == SDLK_a) {
                    sim_device_ui_flash_button(DEVICE_BTN_AI);
                    book_reader_show_settings();
                } else if (k == SDLK_t) {
                    sim_device_ui_toggle_labels();
                } else if (k == SDLK_q) {
                    exit(0);
                }
            } else if (e.type == SDL_DROPFILE) {
                char *dropped_file = e.drop.file;
                if (dropped_file) {
                    handle_book_drop(dropped_file);
                    SDL_free(dropped_file);
                }
            }
        }

        static uint32_t s_last_tick = 0;
        uint32_t now_ticks = SDL_GetTicks();
        if (s_last_tick == 0) s_last_tick = now_ticks;
        uint32_t elapsed = now_ticks - s_last_tick;
        if (elapsed > 0) {
            lv_tick_inc(elapsed);
            s_last_tick = now_ticks;
        }

        uint32_t idle_time = lv_timer_handler();
        if (idle_time > 20) idle_time = 20;
        if (idle_time < 5) idle_time = 5;
        usleep(idle_time * 1000);
    }
}

int backend_init_sdl(backend_t *backend) {
    LV_ASSERT_NULL(backend);
    backend->handle->display = malloc(sizeof(display_backend_t));
    LV_ASSERT_NULL(backend->handle->display);
    backend->handle->display->init_display = init_sdl;
    backend->handle->display->run_loop = run_loop_sdl;
    backend->name = backend_name;
    backend->type = BACKEND_DISPLAY;
    return 0;
}

#endif /*LV_USE_SDL*/
