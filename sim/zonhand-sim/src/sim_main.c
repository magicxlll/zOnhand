#include <SDL.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <unistd.h>
#include "cst836u.h"
#include "metalio_hw.h"
#include "sim_vfs.h"
#include "epdiy.h"
#include "epd_highlevel.h"
#include "app_loop.h"
#include "app_registry.h"
#include "settings.h"
#include "ttf_font.h"
#include "app_font_context.h"
#include "boot_state.h"
#include "sim_device_ui.h"
#include "sim_cocoa.h"
#include "sim_eink.h"
#include "sim_fw_profiles.h"
#include "app_ztruyen.h"
#include "app_tts_player.h"
#include "app_ai_assistant.h"
#include "app_content_open.h"
#include "ota_update.h"
#include "zonhand_audio.h"
#include "ztts_engine.h"
#include "zink_space_api.h"
#include "zpack_manager.h"
#include "sim_web_bridge.h"
#include <sys/stat.h>

extern void sim_net_set_ui_sta(bool enable);
static int s_web_bridge_port = 0;

static void sim_on_ztruyen_tts(const char *title, const char *text) {
    app_tts_player_set_source(title, text, true);
}

// Forward declaration from firmware app_book.c
extern bool app_book_reader_body_visible(void);
extern void sim_hw_inject_power_long(void);

static SDL_Window *s_window = NULL;
static SDL_Renderer *s_renderer = NULL;
static SDL_Texture *s_screen_texture = NULL;
static uint32_t s_pixels[SCREEN_W * SCREEN_H];
static bool s_running = true;

// Continuous screen touch tracking (mouse hold)
static bool s_mouse_down_on_screen = false;

// Button tracking & hold (long press) support
static device_btn_id_t s_active_btn = DEVICE_BTN_NONE;
static uint32_t s_btn_down_ms = 0;
static bool s_btn_hold_triggered = false;
static uint32_t s_btn_last_repeat_ms = 0;

// Scheduled injected touch sequence
static bool s_inj_tap_active = false;
static uint16_t s_inj_x = 0;
static uint16_t s_inj_y = 0;
static int s_inj_ticks = 0;

static void schedule_injected_tap(uint16_t x, uint16_t y, int ticks) {
    s_inj_tap_active = true;
    s_inj_x = x;
    s_inj_y = y;
    s_inj_ticks = ticks > 0 ? ticks : 2;
    sim_touch_set(true, x, y);
}

// External display functions
void sim_display_set_framebuffer(uint8_t *fb);
uint8_t* sim_display_get_framebuffer(void);
bool sim_display_is_dirty(void);
void sim_display_clear_dirty(void);
void sim_display_mark_dirty(void);

static uint8_t s_raw_gray[SCREEN_W * SCREEN_H];

void sim_render_screen(void) {
    uint8_t *fb = sim_display_get_framebuffer();
    if (!fb) return;

    if (s_web_bridge_port > 0) {
        enum EpdRotation rot = epd_get_rotation();
        int w = epd_rotated_display_width();
        int h = epd_rotated_display_height();
        if (w <= 0 || h <= 0 || (size_t)w * (size_t)h > sizeof(s_raw_gray)) return;
        for (int y = 0; y < h; y++) {
            int row_idx = y * w;
            for (int x = 0; x < w; x++) {
                int px = x, py = y;
                switch (rot) {
                    case EPD_ROT_PORTRAIT:
                        px = 1216 - y - 1;
                        py = x;
                        break;
                    case EPD_ROT_INVERTED_PORTRAIT:
                        px = y;
                        py = 684 - x - 1;
                        break;
                    case EPD_ROT_LANDSCAPE:
                        px = x;
                        py = y;
                        break;
                    case EPD_ROT_INVERTED_LANDSCAPE:
                        px = 1216 - x - 1;
                        py = 684 - y - 1;
                        break;
                }
                if (px < 0) px = 0; else if (px >= 1216) px = 1215;
                if (py < 0) py = 0; else if (py >= 684) py = 683;
                int byte_idx = py * 608 + px / 2;
                uint8_t b = fb[byte_idx];
                uint8_t val = (px & 1) ? (b >> 4) : (b & 0x0F);
                s_raw_gray[row_idx + x] = sim_eink_val_to_gray(val);
            }
        }
        bool need_next_frame = sim_eink_process_frame(s_raw_gray, w, h);
        sim_web_bridge_push_frame(s_raw_gray, w, h);
        if (need_next_frame) {
            SDL_Delay(25);
            sim_display_mark_dirty();
        }
        return;
    }

    if (!s_screen_texture || !s_renderer) return;

    // Convert 4bpp rotated framebuffer to 8bpp grayscale respecting epd_get_rotation()
    enum EpdRotation rot = epd_get_rotation();
    for (int y = 0; y < SCREEN_H; y++) {
        int row_idx = y * SCREEN_W;
        for (int x = 0; x < SCREEN_W; x++) {
            int px = 0, py = 0;
            switch (rot) {
                case EPD_ROT_PORTRAIT:
                    px = 1216 - y - 1;
                    py = x;
                    break;
                case EPD_ROT_INVERTED_PORTRAIT:
                    px = y;
                    py = 684 - x - 1;
                    break;
                case EPD_ROT_LANDSCAPE:
                    px = y;
                    py = 684 - x - 1;
                    break;
                case EPD_ROT_INVERTED_LANDSCAPE:
                    px = 1216 - y - 1;
                    py = 684 - x - 1;
                    break;
            }
            if (px < 0) px = 0; else if (px >= 1216) px = 1215;
            if (py < 0) py = 0; else if (py >= 684) py = 683;
            int byte_idx = py * 608 + px / 2;
            uint8_t b = fb[byte_idx];
            uint8_t val = (px & 1) ? (b >> 4) : (b & 0x0F);
            s_raw_gray[row_idx + x] = sim_eink_val_to_gray(val); // Calibrated razor-sharp contrast
        }
    }

    // Process E-Ink microcapsule dynamics (Ghosting & Flash are OFF by default; instant 0ms refresh)
    bool need_next_frame = sim_eink_process_frame(s_raw_gray, SCREEN_W, SCREEN_H);

    // Convert to ARGB8888 for SDL
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
        uint8_t gray = s_raw_gray[i];
        s_pixels[i] = 0xFF000000 | (gray << 16) | (gray << 8) | gray;
    }

    SDL_UpdateTexture(s_screen_texture, NULL, s_pixels, SCREEN_W * sizeof(uint32_t));

    // Render realistic device body, physical buttons, capacitive buttons, badges, and E-Ink screen
    sim_device_ui_render(s_renderer, s_screen_texture);

    SDL_RenderPresent(s_renderer);

    if (need_next_frame) {
        SDL_Delay(25); // Ultra-fast 25ms waveform pulse if user specifically enables it
        sim_display_mark_dirty();
    }
}

static void sim_handle_file_drop(const char *filepath) {
    if (!filepath || !filepath[0]) return;

    // Check extension
    const char *ext = strrchr(filepath, '.');
    if (!ext) {
        printf("[Sim Drag&Drop] Bỏ qua file không có đuôi mở rộng: %s\n", filepath);
        return;
    }

    // Supported formats
    if (strcasecmp(ext, ".epub") != 0 && strcasecmp(ext, ".txt") != 0 &&
        strcasecmp(ext, ".pdf") != 0 && strcasecmp(ext, ".mobi") != 0 &&
        strcasecmp(ext, ".azw3") != 0 && strcasecmp(ext, ".fb2") != 0 &&
        strcasecmp(ext, ".md") != 0) {
        printf("[Sim Drag&Drop] Định dạng '%s' chưa được hỗ trợ (chấp nhận: epub, txt, pdf, mobi, azw3, fb2, md): %s\n", ext, filepath);
        return;
    }

    const char *basename = strrchr(filepath, '/');
    if (basename) basename++; else basename = filepath;

    char dest_sd[1024];
    char dest_alt[1024];
    snprintf(dest_sd, sizeof(dest_sd), "./storage/sdcard/books/%s", basename);
    snprintf(dest_alt, sizeof(dest_alt), "./storage/books/%s", basename);

    mkdir("./storage", 0755);
    mkdir("./storage/sdcard", 0755);
    mkdir("./storage/sdcard/books", 0755);
    mkdir("./storage/books", 0755);

    FILE *src = fopen(filepath, "rb");
    if (!src) {
        printf("[Sim Drag&Drop] Lỗi: Không thể đọc file nguồn '%s'\n", filepath);
        return;
    }

    FILE *dst = fopen(dest_sd, "wb");
    if (!dst) {
        printf("[Sim Drag&Drop] Lỗi: Không thể ghi vào '%s'\n", dest_sd);
        fclose(src);
        return;
    }

    char buf[65536];
    size_t n;
    size_t total_bytes = 0;
    while ((n = fread(buf, 1, sizeof(buf), src)) > 0) {
        fwrite(buf, 1, n, dst);
        total_bytes += n;
    }
    fclose(src);
    fclose(dst);

    // Mirror to storage/books as well
    FILE *src2 = fopen(dest_sd, "rb");
    if (src2) {
        FILE *dst2 = fopen(dest_alt, "wb");
        if (dst2) {
            while ((n = fread(buf, 1, sizeof(buf), src2)) > 0) {
                fwrite(buf, 1, n, dst2);
            }
            fclose(dst2);
        }
        fclose(src2);
    }

    printf("\n=======================================================\n");
    printf("[Sim Drag&Drop] 📚 ĐÃ NẠP SÁCH THÀNH CÔNG TỪ FINDER!\n");
    printf("  - Tên sách: %s\n", basename);
    printf("  - Dung lượng: %.2f MB (%zu bytes)\n", (double)total_bytes / (1024.0 * 1024.0), total_bytes);
    printf("  - Đích: /sdcard/books/%s\n", basename);
    printf("=======================================================\n\n");

    sim_device_ui_flash_button(DEVICE_BTN_NEXT);
    sim_display_mark_dirty();
}

static void trigger_home_action(void) {
    sim_device_ui_flash_button(DEVICE_BTN_HOME);
    if (app_book_reader_body_visible()) {
        printf("[Sim] Home triggered while reading -> Scheduling hold to return to Home\n");
        // In reading view, hold >= 800ms triggers firmware's on_key_long -> APP_READER_KEY_HOME -> Home
        schedule_injected_tap(100, 1600, 45);
    } else {
        printf("[Sim] Home triggered -> Returning to Home tab\n");
        schedule_injected_tap(100, 1600, 2);
    }
    sim_display_mark_dirty();
}

static void sim_poll_events(void) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) {
            printf("[Sim] Window closed by user, exiting.\n");
            s_running = false;
            exit(0);
        } else if (e.type == SDL_WINDOWEVENT) {
            if (e.window.event == SDL_WINDOWEVENT_RESIZED || e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                int w = e.window.data1;
                int h = e.window.data2;
                // Proportional aspect lock guard: 71:122
                int target_h = (w * 122 + 35) / 71;
                if (abs(h - target_h) > 2) {
                    SDL_SetWindowSize(s_window, w, target_h);
                }
            }
        } else if (e.type == SDL_MOUSEBUTTONDOWN) {
            if (e.button.button == SDL_BUTTON_LEFT) {
                uint16_t sx, sy;
                if (sim_device_ui_screen_coords(e.button.x, e.button.y, &sx, &sy)) {
                    s_mouse_down_on_screen = true;
                    sim_touch_set(true, sx, sy);
                } else {
                    device_btn_id_t btn = sim_device_ui_hit_test(e.button.x, e.button.y);
                    if (btn != DEVICE_BTN_NONE) {
                        s_active_btn = btn;
                        s_btn_down_ms = SDL_GetTicks();
                        s_btn_hold_triggered = false;
                        s_btn_last_repeat_ms = 0;
                        sim_device_ui_set_pressed_button(btn);
                        sim_display_mark_dirty();

                        if (btn == DEVICE_BTN_HOME) {
                            sim_touch_set(true, 100, 1600);
                        } else if (btn == DEVICE_BTN_PREV) {
                            sim_hw_inject_volume(-1);
                            sim_touch_set(true, 200, 1600);
                        } else if (btn == DEVICE_BTN_NEXT) {
                            sim_hw_inject_volume(1);
                            sim_touch_set(true, 300, 1600);
                        } else if (btn == DEVICE_BTN_VOL_UP) {
                            sim_hw_inject_volume(1);
                        } else if (btn == DEVICE_BTN_VOL_DOWN) {
                            sim_hw_inject_volume(-1);
                        }
                    }
                }
            }
        } else if (e.type == SDL_MOUSEMOTION) {
            if (s_mouse_down_on_screen) {
                uint16_t sx, sy;
                if (sim_device_ui_screen_coords(e.motion.x, e.motion.y, &sx, &sy)) {
                    sim_touch_set(true, sx, sy);
                }
            }
        } else if (e.type == SDL_MOUSEBUTTONUP) {
            if (e.button.button == SDL_BUTTON_LEFT) {
                if (s_mouse_down_on_screen) {
                    s_mouse_down_on_screen = false;
                    uint16_t sx, sy;
                    if (sim_device_ui_screen_coords(e.button.x, e.button.y, &sx, &sy)) {
                        sim_touch_set(false, sx, sy);
                    } else {
                        sim_touch_set(false, 0, 0);
                    }
                }

                if (s_active_btn != DEVICE_BTN_NONE) {
                    device_btn_id_t btn = s_active_btn;
                    bool was_held = s_btn_hold_triggered;
                    s_active_btn = DEVICE_BTN_NONE;
                    sim_device_ui_set_pressed_button(DEVICE_BTN_NONE);
                    sim_display_mark_dirty();

                    if (btn == DEVICE_BTN_HOME) {
                        sim_touch_set(false, 100, 1600);
                        if (!was_held) {
                            if (app_book_reader_body_visible()) {
                                printf("[Sim Button] (4) Phím Home (Amber): Thoát sách -> Về Trang chủ\n");
                                schedule_injected_tap(100, 1600, 45);
                            } else {
                                printf("[Sim Button] (4) Phím Home (Amber): Về Trang chủ\n");
                                schedule_injected_tap(100, 1600, 2);
                            }
                        }
                    } else if (btn == DEVICE_BTN_PREV) {
                        sim_touch_set(false, 200, 1600);
                        printf("[Sim Button] (5) Phím cảm ứng: CHUYỂN TRANG LUI\n");
                    } else if (btn == DEVICE_BTN_NEXT) {
                        sim_touch_set(false, 300, 1600);
                        printf("[Sim Button] (6) Phím cảm ứng: CHUYỂN TRANG TỚI\n");
                    } else if (btn == DEVICE_BTN_POWER) {
                        if (!was_held) {
                            printf("[Sim Button] (1) Phím Nguồn: Khóa/Mở màn hình (Short)\n");
                            sim_hw_inject_power();
                        }
                    } else if (btn == DEVICE_BTN_AI) {
                        if (!was_held) {
                            printf("[Sim Button] (3) Phím AI: Quick Menu / AI Q&A (Short)\n");
                            sim_hw_inject_ai(METALIO_AI_SHORT);
                        }
                    } else if (btn == DEVICE_BTN_VOL_UP) {
                        printf("[Sim Button] (2) Phím Tăng âm lượng / Lật tới (Vol+)\n");
                    } else if (btn == DEVICE_BTN_VOL_DOWN) {
                        printf("[Sim Button] (2) Phím Giảm âm lượng / Lật lui (Vol-)\n");
                    }
                }
            }
        } else if (e.type == SDL_KEYDOWN) {
            SDL_Keycode k = e.key.keysym.sym;
            if (k == SDLK_p) {
                sim_device_ui_flash_button(DEVICE_BTN_POWER);
                sim_hw_inject_power();
                sim_display_mark_dirty();
            } else if (k == SDLK_UP || k == SDLK_k || k == SDLK_PAGEUP) {
                sim_device_ui_flash_button(DEVICE_BTN_VOL_UP);
                sim_hw_inject_volume(1);
                sim_display_mark_dirty();
            } else if (k == SDLK_DOWN || k == SDLK_j || k == SDLK_PAGEDOWN) {
                sim_device_ui_flash_button(DEVICE_BTN_VOL_DOWN);
                sim_hw_inject_volume(-1);
                sim_display_mark_dirty();
            } else if (k == SDLK_a || k == SDLK_m) {
                sim_device_ui_flash_button(DEVICE_BTN_AI);
                sim_hw_inject_ai(METALIO_AI_SHORT);
                sim_display_mark_dirty();
            } else if (k == SDLK_ESCAPE || k == SDLK_b || k == SDLK_BACKSPACE) {
                printf("[Sim Key] Back / Thoát về Trang chủ\n");
                trigger_home_action();
            } else if (k == SDLK_h) {
                trigger_home_action();
            } else if (k == SDLK_LEFT || k == SDLK_LEFTBRACKET || k == SDLK_COMMA) {
                sim_device_ui_flash_button(DEVICE_BTN_PREV);
                sim_hw_inject_volume(-1);
                schedule_injected_tap(200, 1600, 2);
                sim_display_mark_dirty();
            } else if (k == SDLK_RIGHT || k == SDLK_RIGHTBRACKET || k == SDLK_PERIOD) {
                sim_device_ui_flash_button(DEVICE_BTN_NEXT);
                sim_hw_inject_volume(1);
                schedule_injected_tap(300, 1600, 2);
                sim_display_mark_dirty();
            } else if (k == SDLK_s) {
                sim_eink_sharpness_toggle();
                sim_display_mark_dirty();
            } else if (k == SDLK_f) {
                printf("[Sim Key] F pressed -> Toggle Frontlight (Bật/Tắt Đèn nền quang học)\n");
                metalio_frontlight_toggle();
                sim_display_mark_dirty();
            } else if (k == SDLK_g) {
                sim_eink_ghosting_toggle();
                sim_display_mark_dirty();
            } else if (k == SDLK_w) {
                sim_eink_waveform_flash_toggle();
                sim_display_mark_dirty();
            } else if (k == SDLK_r) {
                enum EpdRotation cur = epd_get_rotation();
                enum EpdRotation next = (cur == EPD_ROT_PORTRAIT) ? EPD_ROT_LANDSCAPE :
                                       (cur == EPD_ROT_LANDSCAPE) ? EPD_ROT_INVERTED_PORTRAIT :
                                       (cur == EPD_ROT_INVERTED_PORTRAIT) ? EPD_ROT_INVERTED_LANDSCAPE : EPD_ROT_PORTRAIT;
                epd_set_rotation(next);
                printf("[Sim Key] R pressed -> Xoay màn hình: %d (0: Landscape, 1: Portrait, 2: Inv-Landscape, 3: Inv-Portrait)\n", next);
                app_settings_set_book_vertical(!app_settings_book_vertical());
                sim_display_mark_dirty();
            } else if (k == SDLK_t) {
                sim_device_ui_toggle_labels();
                sim_display_mark_dirty();
            } else if (k == SDLK_q) {
                printf("[Sim Key] Q pressed -> exit\n");
                exit(0);
            }
        } else if (e.type == SDL_DROPFILE) {
            char *dropped_file = e.drop.file;
            if (dropped_file) {
                sim_handle_file_drop(dropped_file);
                SDL_free(dropped_file);
            }
        }
    }
}

static pthread_t s_main_thread_id;
static bool s_test_mode = false;
static int s_test_frame = 0;

static void sim_save_screen_bmp(const char *filename) {
    SDL_Surface *surf = SDL_CreateRGBSurfaceFrom(
        s_pixels, SCREEN_W, SCREEN_H, 32, SCREEN_W * sizeof(uint32_t),
        0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000
    );
    if (surf) {
        SDL_SaveBMP(surf, filename);
        SDL_FreeSurface(surf);
        printf("[Test] Saved screen screenshot to %s\n", filename);
    }
}

static void sim_save_full_device_bmp(const char *filename) {
    SDL_Texture *target = SDL_CreateTexture(
        s_renderer,
        SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_TARGET,
        CANVAS_W, CANVAS_H
    );
    if (!target) return;

    SDL_SetRenderTarget(s_renderer, target);
    sim_device_ui_render(s_renderer, s_screen_texture);

    uint32_t *pixels = (uint32_t*)malloc(CANVAS_W * CANVAS_H * sizeof(uint32_t));
    if (pixels) {
        if (SDL_RenderReadPixels(s_renderer, NULL, SDL_PIXELFORMAT_ARGB8888, pixels, CANVAS_W * sizeof(uint32_t)) == 0) {
            SDL_Surface *surf = SDL_CreateRGBSurfaceFrom(
                pixels, CANVAS_W, CANVAS_H, 32, CANVAS_W * sizeof(uint32_t),
                0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000
            );
            if (surf) {
                SDL_SaveBMP(surf, filename);
                SDL_FreeSurface(surf);
                printf("[Test] Saved FULL REALISTIC DEVICE screenshot to %s (%d x %d)\n", filename, CANVAS_W, CANVAS_H);
            }
        }
        free(pixels);
    }
    SDL_SetRenderTarget(s_renderer, NULL);
    SDL_DestroyTexture(target);
}

// Hook called by FreeRTOS on every loop tick!
void vTaskDelay(uint32_t ticks) {
    if (pthread_equal(pthread_self(), s_main_thread_id)) {
        if (s_web_bridge_port > 0) {
            sim_web_bridge_poll();
            if (sim_display_is_dirty() || sim_web_bridge_take_force_frame()) {
                sim_render_screen();
                sim_display_clear_dirty();
            }
            SDL_Delay(ticks > 0 ? ticks : 1);
            return;
        }
        sim_poll_events();

        // Process button holding behavior (long press & auto-repeat)
        if (s_active_btn != DEVICE_BTN_NONE) {
            uint32_t hold_duration = SDL_GetTicks() - s_btn_down_ms;
            if (s_active_btn == DEVICE_BTN_HOME) {
                sim_touch_set(true, 100, 1600);
                if (hold_duration >= 800 && !s_btn_hold_triggered) {
                    s_btn_hold_triggered = true;
                    printf("[Sim] Home button held >= 800ms -> Firmware hold action triggered!\n");
                }
            } else if (s_active_btn == DEVICE_BTN_PREV) {
                sim_touch_set(true, 200, 1600);
            } else if (s_active_btn == DEVICE_BTN_NEXT) {
                sim_touch_set(true, 300, 1600);
            } else if (s_active_btn == DEVICE_BTN_VOL_UP || s_active_btn == DEVICE_BTN_VOL_DOWN) {
                if (hold_duration > 400 && (hold_duration - s_btn_last_repeat_ms >= 220)) {
                    s_btn_last_repeat_ms = hold_duration;
                    sim_hw_inject_volume(s_active_btn == DEVICE_BTN_VOL_UP ? 1 : -1);
                    sim_display_mark_dirty();
                }
            } else if (s_active_btn == DEVICE_BTN_POWER) {
                if (hold_duration >= 1500 && !s_btn_hold_triggered) {
                    s_btn_hold_triggered = true;
                    printf("[Sim] Power button held >= 1.5s -> Power Menu (Long Press)!\n");
                    sim_hw_inject_power_long();
                    sim_display_mark_dirty();
                }
            } else if (s_active_btn == DEVICE_BTN_AI) {
                if (hold_duration >= 800 && !s_btn_hold_triggered) {
                    s_btn_hold_triggered = true;
                    printf("[Sim] AI button held >= 800ms -> AI Voice/Long Action!\n");
                    sim_hw_inject_ai(METALIO_AI_LONG);
                    sim_display_mark_dirty();
                }
            }
        }

        // Process scheduled injected tap sequence
        if (s_inj_tap_active) {
            if (s_inj_ticks > 0) {
                s_inj_ticks--;
                sim_touch_set(true, s_inj_x, s_inj_y);
            } else {
                sim_touch_set(false, s_inj_x, s_inj_y);
                s_inj_tap_active = false;
            }
        }

        // Automated E2E Regression Suite for zOnhand OS v2.3 (Wireframe Home + AI Chapter Recap + Bookshelf + Bibliophile Press)
        if (s_test_mode) {
            s_test_frame++;
            if (s_test_frame == 16) {
                mkdir("build", 0755);
                mkdir("build/qa", 0755);
                sim_save_screen_bmp("build/qa/01_home.bmp");
            } else if (s_test_frame == 20) {
                printf("[Test] 0. Testing Home tap-to-cycle quote strip...\n");
                schedule_injected_tap(440, 188, 2); /* Quote strip under compact Weekly Calendar */
            } else if (s_test_frame == 28) {
                printf("[Test] 1. Opening [Tóm tắt] Chapter-So-Far AI Recap...\n");
                schedule_injected_tap(102, 812, 2); /* [Tóm tắt] button under Hero Cover */
            } else if (s_test_frame == 42) {
                sim_save_screen_bmp("build/qa/13_recap.bmp");
                schedule_injected_tap(66, 108, 2); /* Back to Home */
            } else if (s_test_frame == 56) {
                printf("[Test] 1b. Opening Thư Phòng Tàng Thư via Right Crest...\n");
                schedule_injected_tap(554, 300, 2); /* Right Heraldic Crest */
            } else if (s_test_frame == 68) {
                sim_save_screen_bmp("build/qa/10_blind_bag.bmp");
            } else if (s_test_frame == 72) {
                printf("[Test] 1c. Pulling Phong Thư Khai Ấn (60 Mực)...\n");
                schedule_injected_tap(342, 625, 2); /* Khai Ấn button */
            } else if (s_test_frame == 80) {
                schedule_injected_tap(342, 500, 2); /* Complete reveal immediately */
            } else if (s_test_frame == 88) {
                sim_save_screen_bmp("build/qa/11_gacha_reveal.bmp");
            } else if (s_test_frame == 92) {
                schedule_injected_tap(190, 815, 2); /* Trang bị lên Trang chủ */
            } else if (s_test_frame == 100) {
                schedule_injected_tap(265, 178, 2); /* Tab 1: Dấu Ấn (6x6) */
            } else if (s_test_frame == 112) {
                sim_save_screen_bmp("build/qa/12_achievements.bmp");
                schedule_injected_tap(418, 178, 2); /* Tab 2: Tàng Thư (100 Huy Hiệu) */
            } else if (s_test_frame == 124) {
                sim_save_screen_bmp("build/qa/30_tang_thu_100.bmp");
                printf("[Test] 1d. Opening Kho Gói Mở Rộng & downloading pack from Z-Hub...\n");
                schedule_injected_tap(571, 178, 2); /* Tab 3: Kho Gói */
            } else if (s_test_frame == 136) {
                sim_save_screen_bmp("build/qa/32_pack_store.bmp");
                schedule_injected_tap(568, 356, 2); /* [Tải về] Pack 0: books.genres.v1 */
            } else if (s_test_frame == 156) {
                if (zpack_mounted_count() < 1u) {
                    fprintf(stderr, "[Test] FAIL: expected >=1 mounted .zpk pack after Z-Hub download\n");
                    exit(1);
                }
                schedule_injected_tap(486, 356, 2); /* [Xem] Pack 0 -> Tab 2 Mở rộng */
            } else if (s_test_frame == 168) {
                sim_save_screen_bmp("build/qa/33_ext_tang_thu.bmp");
                schedule_injected_tap(78, 1150, 2); /* Slot 0: Home */
            } else if (s_test_frame == 178) {
                printf("[Test] 2. Opening Nghe sách Player via Hero [Nghe sách] button...\n");
                app_tts_player_set_source(
                    "Dế Mèn Phiêu Lưu Ký",
                    "Xin chào, đây là trình đọc sách nói zOnhand OS trên Metalio Plus.",
                    false);
                schedule_injected_tap(380, 812, 2); /* [Nghe sách] under Hero Cover */
            } else if (s_test_frame == 186) {
                /* Verify PRESS -> RELEASE tap works on app_tts_player controls (Speed +) */
                schedule_injected_tap(293, 583, 2); /* HIT_SPD_PLUS */
            } else if (s_test_frame == 192) {
                if (zonhand_audio_get_speed() < 1.05f) {
                    fprintf(stderr, "[Test] FAIL: expected speed > 1.0x after HIT_SPD_PLUS tap (got %.2f)\n",
                            (double)zonhand_audio_get_speed());
                    exit(1);
                }
                zonhand_audio_set_speed(1.0f);
                schedule_injected_tap(607, 583, 2); /* HIT_VOL_PLUS (80 -> 90) */
            } else if (s_test_frame == 198) {
                if (zonhand_audio_get_volume() != 90) {
                    fprintf(stderr, "[Test] FAIL: expected vol=90 after HIT_VOL_PLUS tap (got %d)\n",
                            zonhand_audio_get_volume());
                    exit(1);
                }
                sim_hw_inject_volume(-1); /* Physical VOL- while idle on Nghe sách */
            } else if (s_test_frame == 202) {
                if (zonhand_audio_get_volume() != 80) {
                    fprintf(stderr, "[Test] FAIL: expected vol=80 after physical VOL- key (got %d)\n",
                            zonhand_audio_get_volume());
                    exit(1);
                }
                schedule_injected_tap(186, 757, 2); /* HIT_MODE_BASE + ZTTS_MODE_VTTS_OFFLINE */
            } else if (s_test_frame == 208) {
                if (ztts_get_mode() != ZTTS_MODE_VTTS_OFFLINE) {
                    fprintf(stderr, "[Test] FAIL: expected ZTTS_MODE_VTTS_OFFLINE after mode chip tap (got %d)\n",
                            (int)ztts_get_mode());
                    exit(1);
                }
                schedule_injected_tap(234, 1046, 2); /* HIT_VIENEU_DL */
            } else if (s_test_frame == 216) {
                ztts_voice_pack_status_t vp = {0};
                ztts_vieneu_get_status(&vp);
                if (!vp.ok || vp.installed_count < 1) {
                    fprintf(stderr, "[Test] FAIL: expected VieNeu SD installed after HIT_VIENEU_DL (ok=%d cnt=%d)\n",
                            vp.ok ? 1 : 0, vp.installed_count);
                    exit(1);
                }
                schedule_injected_tap(134, 695, 2); /* HIT_MODE_BASE + ZTTS_MODE_AUTO */
            } else if (s_test_frame == 220) {
                schedule_injected_tap(354, 856, 2); /* HIT_ROUTE_BT */
            } else if (s_test_frame == 226) {
                if (zonhand_audio_get_route() != ZONHAND_AUDIO_ROUTE_BT_HEADSET) {
                    fprintf(stderr, "[Test] FAIL: expected BT route after HIT_ROUTE_BT tap\n");
                    exit(1);
                }
                schedule_injected_tap(134, 856, 2); /* HIT_ROUTE_SPEAKER */
            } else if (s_test_frame == 236) {
                if (zonhand_audio_get_route() != ZONHAND_AUDIO_ROUTE_SPEAKER) {
                    fprintf(stderr, "[Test] FAIL: expected Speaker route after HIT_ROUTE_SPEAKER tap\n");
                    exit(1);
                }
                ztts_stop();
                (void)ztts_play_studio("/sdcard/books/sample_audiobook.mp3",
                                       "/sdcard/books/sample_audiobook.sync.json", NULL);
            } else if (s_test_frame == 252) {
                sim_save_screen_bmp("build/qa/04_tts_player.bmp");
                ztts_stop();
                unsetenv("ZONHAND_SIM_AUDIO_OUT");
                printf("[Test] 3. Navigating to Library & Z-Truyen via Ink Rail...\n");
                schedule_injected_tap(210, 1150, 2); /* Slot 1: Library */
            } else if (s_test_frame == 268) {
                sim_save_screen_bmp("build/qa/07_library.bmp");
                schedule_injected_tap(342, 1150, 2); /* Slot 2: Z-Truyen */
            } else if (s_test_frame == 316) {
                sim_save_screen_bmp("build/qa/02_ztruyen.bmp");
                schedule_injected_tap(606, 1150, 2); /* Slot 4: Settings Root (Hệ Thống) */
            } else if (s_test_frame == 332) {
                sim_save_screen_bmp("build/qa/09_settings_root.bmp");
                printf("[Test] 4. Opening AI Assistant via Control Deck Quick Tile...\n");
                app_ai_open_with_context(
                    "Đoạn trích mẫu từ Dế Mèn Phiêu Lưu Ký để kiểm thử trợ lý AI.");
                schedule_injected_tap(342, 220, 2); /* Control Deck Quick Tile 1: Trợ Lý AI */
            } else if (s_test_frame == 348) {
                /* Direct open from Quick Tile; wait for AI screen render */
            } else if (s_test_frame == 364) {
                sim_save_screen_bmp("build/qa/05_ai_assistant.bmp");
                schedule_injected_tap(606, 1150, 2); /* Slot 4: Hệ Thống */
            } else if (s_test_frame == 380) {
                printf("[Test] 5. Opening 01 Giấy & Ánh Sáng -> Độ đậm mực...\n");
                schedule_injected_tap(185, 378, 2); /* Bento Group 0: Giấy & Ánh Sáng */
            } else if (s_test_frame == 396) {
                schedule_injected_tap(342, 363, 2); /* Row 1: Độ đậm mực & Tương phản */
            } else if (s_test_frame == 412) {
                schedule_injected_tap(576, 945, 2); /* Zen Contrast +1 */
            } else if (s_test_frame == 428) {
                sim_save_screen_bmp("build/qa/06_settings_zen.bmp");
                printf("[Test] 6. Opening Kho Tệp via Tủ Sách -> Tile 0...\n");
                schedule_injected_tap(210, 1150, 2); /* Slot 1: Tủ Sách */
            } else if (s_test_frame == 444) {
                schedule_injected_tap(93, 216, 2); /* Tile 0: Kho Tệp */
            } else if (s_test_frame == 460) {
                sim_save_screen_bmp("build/qa/08_files.bmp");
                printf("[Test] 6b. Testing Không Gian Mực (Mực Giấy) via Dock Slot 3...\n");
                schedule_injected_tap(474, 1150, 2); /* Slot 3: Mực */
            } else if (s_test_frame == 492) {
                sim_save_screen_bmp("build/qa/21_ink_space_feed.bmp");
                schedule_injected_tap(435, 392, 2); /* Card 0 Detail (Cảm nhận) */
            } else if (s_test_frame == 508) {
                sim_save_screen_bmp("build/qa/22_ink_space_detail.bmp");
                schedule_injected_tap(68, 111, 2); /* Back to Feed */
            } else if (s_test_frame == 524) {
                schedule_injected_tap(576, 116, 2); /* Header: Chia sẻ */
            } else if (s_test_frame == 540) {
                sim_save_screen_bmp("build/qa/23_ink_space_compose.bmp");
                schedule_injected_tap(68, 111, 2); /* Back to Feed */
            } else if (s_test_frame == 556) {
                schedule_injected_tap(472, 116, 2); /* Header: Identity / Privacy */
            } else if (s_test_frame == 572) {
                sim_save_screen_bmp("build/qa/24_ink_space_identity.bmp");
                printf("[Test] 6c. Opening Reader -> Chia sẻ Sách & Trích dẫn hay vào Mực...\n");
                app_book_request_open_from_home("/sdcard/books/01_de_men_phieu_luu_ky.txt");
                schedule_injected_tap(210, 1150, 2); /* Slot 1 triggers open_requested_book */
            } else if (s_test_frame == 612) {
                schedule_injected_tap(100, 1600, 2); /* UI_KEY_2 -> READER_PANEL_TOOLS */
            } else if (s_test_frame == 628) {
                sim_save_screen_bmp("build/qa/25_reader_toolbar_ink.bmp");
                schedule_injected_tap(558, 1043, 2); /* Toolbar: Chia sẻ Mực */
            } else if (s_test_frame == 644) {
                sim_save_screen_bmp("build/qa/26_reader_share_book.bmp");
                schedule_injected_tap(495, 555, 2); /* Tab 1: Trích dẫn hay */
            } else if (s_test_frame == 660) {
                sim_save_screen_bmp("build/qa/27_reader_share_quote.bmp");
                schedule_injected_tap(500, 1056, 2); /* Enqueue quote post offline */
            } else if (s_test_frame == 676) {
                const zink_outbox_queue_t *ob = zink_space_outbox();
                if (!ob || ob->count == 0) {
                    fprintf(stderr, "[Test] FAIL: expected offline queued quote post in zink_space_outbox\n");
                    exit(1);
                }
                schedule_injected_tap(100, 1600, 2); /* Reopen READER_PANEL_TOOLS */
            } else if (s_test_frame == 692) {
                schedule_injected_tap(558, 1043, 2); /* Open READER_PANEL_SHARE_INK */
            } else if (s_test_frame == 708) {
                schedule_injected_tap(184, 1056, 2); /* Biên tập & Xem trước -> exits Reader into app_ink_space */
            } else if (s_test_frame == 724) {
                printf("[Test] 7. Switching to Theme #2 (Phím Nổi) via Settings -> 04 Diện Mạo & Kệ...\n");
                schedule_injected_tap(606, 1150, 2); /* Slot 4: Settings Root */
            } else if (s_test_frame == 740) {
                schedule_injected_tap(499, 568, 2); /* Bento Group 3 (04 Diện Mạo & Kệ) */
            } else if (s_test_frame == 756) {
                schedule_injected_tap(342, 281, 2); /* Row 0: Giao diện & Chủ đề */
            } else if (s_test_frame == 772) {
                sim_save_screen_bmp("build/qa/14_theme_picker.bmp");
                schedule_injected_tap(342, 790, 2); /* Tap Phím Nổi preview card */
            } else if (s_test_frame == 788) {
                if (app_settings_ui_theme() != APP_UI_THEME_TACTILE_DECK) {
                    fprintf(stderr, "[Test] FAIL: expected APP_UI_THEME_TACTILE_DECK after tapping Theme #2 card\n");
                    exit(1);
                }
                schedule_injected_tap(78, 1150, 2); /* Slot 0: Phím Nổi Home */
            } else if (s_test_frame == 806) {
                sim_save_screen_bmp("build/qa/15_tactile_home.bmp");
                schedule_injected_tap(606, 1150, 2); /* Slot 4: Phím Nổi Settings */
            } else if (s_test_frame == 822) {
                sim_save_screen_bmp("build/qa/16_tactile_settings.bmp");
                schedule_injected_tap(210, 1150, 2); /* Slot 1: Phím Nổi Library */
            } else if (s_test_frame == 838) {
                sim_save_screen_bmp("build/qa/17_tactile_library.bmp");
                schedule_injected_tap(93, 216, 2); /* Tile 0: Phím Nổi Kho Tệp */
            } else if (s_test_frame == 854) {
                sim_save_screen_bmp("build/qa/18_tactile_files.bmp");
                printf("[Test] 7b. Testing Không Gian Mực (Phím Nổi) & Outbox Flush...\n");
                schedule_injected_tap(474, 1150, 2); /* Slot 3: Phím Nổi Mực */
            } else if (s_test_frame == 886) {
                sim_save_screen_bmp("build/qa/28_tactile_ink_feed.bmp");
                schedule_injected_tap(435, 392, 2); /* Card 0 Detail */
            } else if (s_test_frame == 902) {
                sim_save_screen_bmp("build/qa/29_tactile_ink_detail.bmp");
                schedule_injected_tap(78, 1150, 2); /* Slot 0: Home -> tap Hero [TTS] keycap */
            } else if (s_test_frame == 918) {
                app_tts_player_set_source(
                    "Dế Mèn Phiêu Lưu Ký",
                    "Kiểm thử giao diện Phím Nổi trong Phòng Nghe TTS.",
                    false);
                schedule_injected_tap(556, 469, 2); /* Tactile Home [TTS] keycap at {482,444,148,50} */
            } else if (s_test_frame == 934) {
                sim_save_screen_bmp("build/qa/19_tactile_tts.bmp");
                ztts_stop();
                schedule_injected_tap(606, 1150, 2); /* Slot 4: Settings */
            } else if (s_test_frame == 960) {
                app_ai_open_with_context(
                    "Kiểm thử giao diện Phím Nổi cho Trợ Lý Đọc AI.");
                schedule_injected_tap(342, 220, 2); /* Quick Tile 1: Trợ Lý AI */
            } else if (s_test_frame == 984) {
                sim_save_screen_bmp("build/qa/20_tactile_ai.bmp");
                printf("[Test] 7c. Capturing Phím Nổi Tàng Thư + Kho Gói + Mở rộng...\n");
                schedule_injected_tap(78, 1150, 2); /* Slot 0: Phím Nổi Home */
            } else if (s_test_frame == 998) {
                schedule_injected_tap(546, 107, 2); /* Tactile Rank Pill -> Salon */
            } else if (s_test_frame == 1012) {
                schedule_injected_tap(418, 178, 2); /* Tab 2: Tàng Thư */
            } else if (s_test_frame == 1026) {
                schedule_injected_tap(455, 235, 2); /* Switch back to [Lõi 100] */
            } else if (s_test_frame == 1040) {
                sim_save_screen_bmp("build/qa/31_tactile_tang_thu.bmp");
                schedule_injected_tap(571, 178, 2); /* Tab 3: Kho Gói (Phím Nổi) */
            } else if (s_test_frame == 1054) {
                sim_save_screen_bmp("build/qa/34_tactile_pack_store.bmp");
                schedule_injected_tap(486, 356, 2); /* [Xem] installed Pack 0 (Phím Nổi) */
            } else if (s_test_frame == 1068) {
                sim_save_screen_bmp("build/qa/35_tactile_ext_tang_thu.bmp");
                printf("[Test] 8. Restoring Theme 0 (Mực Giấy) & testing Comic (.cbz)...\n");
                app_settings_set_ui_theme(APP_UI_THEME_INK_FOLIO);
                schedule_injected_tap(210, 1150, 2); /* Slot 1: Tủ Sách */
            } else if (s_test_frame == 1084) {
                schedule_injected_tap(93, 216, 2); /* Tile 0: Kho Tệp */
            } else if (s_test_frame == 1100) {
                schedule_injected_tap(342, 520, 2); /* Root Row 0: books */
            } else if (s_test_frame == 1116) {
                schedule_injected_tap(342, 258, 2); /* Row 0: 00_sample_comic.cbz */
            } else if (s_test_frame == 1144) {
                sim_save_screen_bmp("build/qa/03_comic_cbz.bmp");
                pico_ota_info_t ota_info = {0};
                esp_err_t ota_err = pico_ota_inspect("/sdcard/zOnhand_metalio47_firmware.bin", &ota_info);
                printf("[Test] 9. pico_ota_inspect -> err=%d ready=%d ver=%s msg=%s\n",
                       (int)ota_err, ota_info.ready ? 1 : 0, ota_info.candidate_version, ota_info.message);
                if (ota_err != ESP_OK || !ota_info.ready) {
                    fprintf(stderr, "[Test] FAIL: pico_ota_inspect failed on zOnhand_metalio47_firmware.bin\n");
                    exit(1);
                }
                printf("[Test] ALL zOnhand OS E2E CHECKS PASSED 100%%\n");
                exit(0);
            }
        }

        if (sim_display_is_dirty()) {
            sim_render_screen();
            sim_display_clear_dirty();
        }
        SDL_Delay(ticks > 0 ? ticks : 1);
    } else {
        usleep((ticks > 0 ? ticks : 1) * 1000);
    }
}

static char s_fw_name[256] = "zOnhand OS v0.0.13";
static char s_fw_path[1024] = "";

int main(int argc, char **argv) {
    s_main_thread_id = pthread_self();
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--test") == 0) {
            s_test_mode = true;
            printf("[Sim] Running in automated TEST mode\n");
        } else if (strcmp(argv[i], "--firmware") == 0 && i + 1 < argc) {
            snprintf(s_fw_path, sizeof(s_fw_path), "%s", argv[++i]);
        } else if ((strcmp(argv[i], "--title") == 0 || strcmp(argv[i], "--profile") == 0) && i + 1 < argc) {
            snprintf(s_fw_name, sizeof(s_fw_name), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--ghosting") == 0) {
            sim_eink_ghosting_set(true);
        } else if (strcmp(argv[i], "--no-ghosting") == 0) {
            sim_eink_ghosting_set(false);
        } else if (strcmp(argv[i], "--waveform") == 0) {
            sim_eink_waveform_flash_set(true);
        } else if (strcmp(argv[i], "--no-waveform") == 0) {
            sim_eink_waveform_flash_set(false);
        } else if (strcmp(argv[i], "--sharp") == 0) {
            sim_eink_sharpness_set(true);
        } else if (strcmp(argv[i], "--no-sharp") == 0) {
            sim_eink_sharpness_set(false);
        } else if (strcmp(argv[i], "--web-bridge") == 0 && i + 1 < argc) {
            s_web_bridge_port = atoi(argv[++i]);
        }
    }

    // Read environment settings if present
    if (getenv("ZONHAND_GHOSTING")) {
        sim_eink_ghosting_set(atoi(getenv("ZONHAND_GHOSTING")) != 0);
    }
    if (getenv("ZONHAND_WAVEFORM")) {
        sim_eink_waveform_flash_set(atoi(getenv("ZONHAND_WAVEFORM")) != 0);
    }
    if (getenv("ZONHAND_SHARPNESS")) {
        sim_eink_sharpness_set(atoi(getenv("ZONHAND_SHARPNESS")) != 0);
    }

    printf("====================================================================\n");
    printf("  zOnhand Metalio E-Ink 4.7 Plus Realistic Simulator\n");
    printf("  Resolution: 684 x 1216 | 4-bit Grayscale E-Ink | Hardware Body\n");
    printf("====================================================================\n");

    // Initialize VFS storage mapping
    char cwd[1024];
    if (getcwd(cwd, sizeof(cwd))) {
        char storage_path[1024];
        snprintf(storage_path, sizeof(storage_path), "%s/storage", cwd);
        sim_vfs_init(storage_path);
        printf("[Sim] Storage initialized at: %s\n", storage_path);
    } else {
        sim_vfs_init("./storage");
    }

    // Allocate real 4bpp framebuffer: 1216 * 684 / 2 = 415,872 bytes
    size_t fb_size = (1216 * 684) / 2;
    uint8_t *framebuffer = (uint8_t*)malloc(fb_size);
    if (!framebuffer) {
        fprintf(stderr, "Failed to allocate framebuffer (%zu bytes)\n", fb_size);
        return 1;
    }
    memset(framebuffer, 0xFF, fb_size); // all white

    if (s_web_bridge_port > 0) {
        setvbuf(stdout, NULL, _IOLBF, 0);
        setvbuf(stderr, NULL, _IOLBF, 0);
        sim_net_set_ui_sta(true);
        if (SDL_Init(SDL_INIT_TIMER) != 0) {
            fprintf(stderr, "SDL_Init(TIMER) failed: %s\n", SDL_GetError());
            free(framebuffer);
            return 1;
        }
        sim_display_set_framebuffer(framebuffer);
        sim_eink_init();
        if (!sim_web_bridge_init(s_web_bridge_port)) {
            free(framebuffer);
            SDL_Quit();
            return 1;
        }
        sim_render_screen();
        printf("[Sim] Initializing zOnhand OS settings (Web Bridge)...\n");
        app_settings_init();
        zink_space_api_init();
        pico_boot_init(false);
        app_ztruyen_set_tts_handler(sim_on_ztruyen_tts);
        ttf_font_open_builtin();
        app_font_activate_system();
        printf("[Sim] Launching zOnhand OS app loop (Web Bridge)...\n");
        EpdiyHighlevelState hl_web = {0};
        const app_desc_t *first_web = app_home_page();
        app_loop_config_t cfg_web = {
            .hl = &hl_web,
            .fb = framebuffer,
            .acc = NULL,
            .tp = (void*)1,
            .sensor_ready = false,
            .first_app = first_web,
        };
        app_loop_run(&cfg_web);
        sim_web_bridge_shutdown();
        free(framebuffer);
        SDL_Quit();
        return 0;
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        free(framebuffer);
        return 1;
    }
    SDL_EventState(SDL_DROPFILE, SDL_ENABLE);

    // High quality scaling hint for Retina & 4K/UWQHD monitors
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");

    char win_title[512];
    snprintf(win_title, sizeof(win_title), "zOnhand - Metalio E-Ink 4.7 Plus [%s] (71mm x 122mm)", s_fw_name);

    s_window = SDL_CreateWindow(
        win_title,
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        WIN_INIT_W, WIN_INIT_H,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI
    );
    if (!s_window) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        return 1;
    }

    // Lock macOS window aspect ratio strictly to 71:122 product proportions
    sim_cocoa_lock_aspect_ratio(s_window, 71, 122);

    s_renderer = SDL_CreateRenderer(
        s_window, -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
    );
    if (!s_renderer) {
        s_renderer = SDL_CreateRenderer(s_window, -1, 0);
    }
    if (!s_renderer) {
        fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        return 1;
    }

    // Set high-fidelity logical resolution matching the physical device proportions
    SDL_RenderSetLogicalSize(s_renderer, CANVAS_W, CANVAS_H);

    // Initialize device UI and typography
    sim_device_ui_init(s_renderer);

    s_screen_texture = SDL_CreateTexture(
        s_renderer,
        SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING,
        SCREEN_W, SCREEN_H
    );
    if (!s_screen_texture) {
        fprintf(stderr, "SDL_CreateTexture failed: %s\n", SDL_GetError());
        return 1;
    }

    sim_display_set_framebuffer(framebuffer);

    // Initialize E-Ink microcapsule physics & waveform state
    sim_eink_init();

    // Initial render
    sim_render_screen();

    // Check if a Custom Firmware Profile is requested (Ricky OS, Crosslink, Crosspink, Inkboot, Kiiko, Pagerest)
    fw_profile_t prof = sim_fw_profile_detect(s_fw_name, s_fw_path);
    if (prof != FW_PROFILE_ZONHAND) {
        printf("[Sim] Activating Custom Firmware Profile: %s\n", sim_fw_profile_name(prof));
        sim_fw_profile_run(prof, framebuffer, s_renderer, s_window, s_screen_texture);
        printf("[Sim] Custom Firmware Profile session ended.\n");
        sim_device_ui_destroy();
        free(framebuffer);
        SDL_DestroyTexture(s_screen_texture);
        SDL_DestroyRenderer(s_renderer);
        SDL_DestroyWindow(s_window);
        SDL_Quit();
        return 0;
    }

    // Initialize firmware subsystem
    printf("[Sim] Initializing zOnhand OS settings...\n");
    app_settings_init();
    zink_space_api_init();
    pico_boot_init(false);
    app_ztruyen_set_tts_handler(sim_on_ztruyen_tts);

    printf("[Sim] Activating built-in TTF fonts...\n");
    ttf_font_open_builtin();
    app_font_activate_system();

    printf("[Sim] Launching zOnhand OS app loop...\n");
    EpdiyHighlevelState hl = {0};

    const app_desc_t *first_app = app_home_page();
    printf("[Sim] First page: %s\n", first_app ? first_app->title : "none");

    app_loop_config_t cfg = {
        .hl = &hl,
        .fb = framebuffer,
        .acc = NULL,
        .tp = (void*)1, // non-null touch handle
        .sensor_ready = false,
        .first_app = first_app,
    };

    // Run firmware event loop!
    app_loop_run(&cfg);

    printf("[Sim] app_loop exited.\n");
    sim_device_ui_destroy();
    free(framebuffer);
    SDL_DestroyTexture(s_screen_texture);
    SDL_DestroyRenderer(s_renderer);
    SDL_DestroyWindow(s_window);
    SDL_Quit();
    return 0;
}
