#include "sim_fw_profiles.h"
#include "sim_device_ui.h"
#include "sim_eink.h"
#include "epdiy.h"
#include "ui_font.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <dirent.h>

#define DISPLAY_WIDTH 1216
#define DISPLAY_HEIGHT 684
#define SCREEN_W 684
#define SCREEN_H 1216

// External from sim_display.c
extern void sim_display_set_framebuffer(uint8_t *fb);
extern void epd_draw_pixel(int x, int y, uint8_t color, uint8_t* framebuffer);
extern void epd_fill_rect(EpdRect rect, uint8_t color, uint8_t* framebuffer);
extern void epd_draw_rect(EpdRect rect, uint8_t color, uint8_t* framebuffer);
extern void epd_draw_line(int x0, int y0, int x1, int y1, uint8_t color, uint8_t* framebuffer);
extern void epd_clear(void);

// Forward declaration of render helper from sim_main.c
extern void sim_render_screen(void);

fw_profile_t sim_fw_profile_detect(const char *name, const char *path) {
    char combined[2048] = {0};
    if (name) snprintf(combined, sizeof(combined), "%s ", name);
    if (path) strncat(combined, path, sizeof(combined) - strlen(combined) - 1);

    for (int i = 0; combined[i]; i++) combined[i] = tolower(combined[i]);

    if (strstr(combined, "inkboot")) return FW_PROFILE_INKBOOT;
    if (strstr(combined, "ricky")) return FW_PROFILE_RICKY_OS;
    if (strstr(combined, "pixel") || strstr(combined, "crosspink")) return FW_PROFILE_CROSSPINK_PIXEL;
    if (strstr(combined, "crosslink")) return FW_PROFILE_CROSSLINK;
    if (strstr(combined, "kiiko")) return FW_PROFILE_KIIKO;
    if (strstr(combined, "pagerest")) return FW_PROFILE_PAGEREST;

    return FW_PROFILE_DPREADER;
}

const char* sim_fw_profile_name(fw_profile_t prof) {
    switch (prof) {
        case FW_PROFILE_INKBOOT: return "Inkboot Multi-OS Bootloader";
        case FW_PROFILE_RICKY_OS: return "Ricky OS v1.2.9 (CrossPoint)";
        case FW_PROFILE_CROSSPINK_PIXEL: return "Crosspink Pixel UI";
        case FW_PROFILE_CROSSLINK: return "Crosslink E-Reader";
        case FW_PROFILE_KIIKO: return "Kiiko Reader";
        case FW_PROFILE_PAGEREST: return "Pagerest Minimalist";
        case FW_PROFILE_DPREADER: default: return "dpReader 31";
    }
}

// Simple book list scanner from storage
static char s_books[16][128];
static int s_book_count = 0;

static void scan_books(void) {
    s_book_count = 0;
    const char *dirs[] = {"storage/sdcard/books", "storage/books", "../storage/sdcard/books", "../../storage/sdcard/books"};
    for (int d = 0; d < 4; d++) {
        DIR *dp = opendir(dirs[d]);
        if (!dp) continue;
        struct dirent *ep;
        while ((ep = readdir(dp)) != NULL && s_book_count < 16) {
            if (ep->d_name[0] == '.') continue;
            const char *ext = strrchr(ep->d_name, '.');
            if (ext && (strcmp(ext, ".epub") == 0 || strcmp(ext, ".txt") == 0 || strcmp(ext, ".md") == 0)) {
                snprintf(s_books[s_book_count++], sizeof(s_books[0]), "%s", ep->d_name);
            }
        }
        closedir(dp);
        if (s_book_count > 0) break;
    }
    if (s_book_count == 0) {
        strcpy(s_books[s_book_count++], "Van Toc Chi Kiep.epub");
        strcpy(s_books[s_book_count++], "The Gioi Tu Chan.epub");
        strcpy(s_books[s_book_count++], "sample.epub");
    }
}

// ---------------------------------------------------------------------------
// 1. INKBOOT MULTI-OS BOOTLOADER RENDERER
// ---------------------------------------------------------------------------
static const char *kBootOsList[7] = {
    "1. CloudZao Metalio Plus (Chinh Hang Slash Grid)",
    "2. dpReader 31 v1.2.1-vn (Doc Sach Chuyen Sau)",
    "3. Ricky OS v1.2.9 (CrossPoint Minimalism)",
    "4. Crosslink E-Reader (Cloud Sync Edition)",
    "5. Crosspink Pixel Edition (Retro 8-Bit UI)",
    "6. Kiiko Reader (Pure Focus Reading)",
    "7. Pagerest E-Reader (Distraction-Free)"
};

static void render_inkboot(uint8_t *fb, int sel_idx) {
    memset(fb, 0xFF, (DISPLAY_WIDTH * DISPLAY_HEIGHT) / 2); // White background

    // Header border box
    epd_draw_rect((EpdRect){20, 24, SCREEN_W - 40, 110}, 0, fb);
    epd_draw_rect((EpdRect){23, 27, SCREEN_W - 46, 104}, 0, fb);

    ui_font_draw_title_px(fb, 45, 68, 28, "INKBOOT MULTI-OS BOOTLOADER", EPD_DRAW_ALIGN_LEFT);
    ui_font_draw_text_px(fb, 45, 108, 18, "Hardware: Metalio E-Ink 4.7 Plus [ESP32-S3 Flash 16MB]", EPD_DRAW_ALIGN_LEFT, 0, 255, true);

    // Instruction bar
    ui_font_draw_text_px(fb, 28, 165, 20, "SELECT OPERATING SYSTEM TO BOOT:", EPD_DRAW_ALIGN_LEFT, 0, 255, true);

    // List of OSes
    for (int i = 0; i < 7; i++) {
        int y = 200 + i * 115;
        bool is_sel = (i == sel_idx);

        if (is_sel) {
            epd_fill_rect((EpdRect){28, y, SCREEN_W - 56, 95}, 0, fb); // Black pill
            ui_font_draw_text_px(fb, 50, y + 42, 22, kBootOsList[i], EPD_DRAW_ALIGN_LEFT, 255, 0, false);
            ui_font_draw_text_px(fb, 50, y + 74, 16, ">>> Nhan ENTER hoac Phim Cam de Boot vao OS nay <<<", EPD_DRAW_ALIGN_LEFT, 255, 0, false);
        } else {
            epd_draw_rect((EpdRect){28, y, SCREEN_W - 56, 95}, 0, fb); // Hollow box
            ui_font_draw_text_px(fb, 50, y + 42, 22, kBootOsList[i], EPD_DRAW_ALIGN_LEFT, 0, 255, true);
            ui_font_draw_text_px(fb, 50, y + 74, 16, "Status: Ready in Flash Partition (ESP-IDF 0xAA50)", EPD_DRAW_ALIGN_LEFT, 120, 255, false);
        }
    }

    // Bottom guidance footer
    epd_draw_line(20, SCREEN_H - 90, SCREEN_W - 20, SCREEN_H - 90, 0, fb);
    ui_font_draw_text_px(fb, 30, SCREEN_H - 52, 18, "[Phim Mui Ten / VOL+/-] Di chuyen  *  [ENTER / Phim Cam] BOOT", EPD_DRAW_ALIGN_LEFT, 0, 255, true);
    ui_font_draw_text_px(fb, 30, SCREEN_H - 24, 16, "Inkboot Bootloader Engine v2.4.1 for Metalio Plus", EPD_DRAW_ALIGN_LEFT, 100, 255, false);
}

// ---------------------------------------------------------------------------
// 2. RICKY OS v1.2.9 RENDERER (3-Column CrossPoint minimalism)
// ---------------------------------------------------------------------------
static void render_ricky_os(uint8_t *fb, int sel_book, int page_reading) {
    memset(fb, 0xFF, (DISPLAY_WIDTH * DISPLAY_HEIGHT) / 2);

    if (page_reading > 0) {
        // Ricky OS Reading View
        epd_draw_line(20, 50, SCREEN_W - 20, 50, 0, fb);
        ui_font_draw_text_px(fb, 24, 38, 18, "RICKY READER - Van Toc Chi Kiep", EPD_DRAW_ALIGN_LEFT, 0, 255, true);
        ui_font_draw_text_px(fb, SCREEN_W - 24, 38, 18, "70% [==== ]", EPD_DRAW_ALIGN_RIGHT, 0, 255, true);

        ui_font_draw_title_px(fb, 30, 110, 26, "Chuong 1: Khoi Dau Nang Gio", EPD_DRAW_ALIGN_LEFT);

        const char *paras[] = {
            "An Duong thanh, mot buoi sang som troi lanh.",
            "To Vu dung o dau lang, nhin ve phia xa xa cua dai nguyen hoang vu.",
            "Trong the gioi van toc tranh ba nay, con nguoi chi la mot nhanh",
            "yeu ot giua muon van chung toc co xua hung manh.",
            "",
            "Ricky OS duoc thiet ke mang den trai nghiem doc tinh khiet,",
            "khong quang cao, khong phan tam, toc do lat trang 37-phase",
            "chuan muc E-Ink giup mat khong bi moi du doc nhieu gio.",
            "",
            "Hay nhan phim [PREV/NEXT] tren than may de chuyen trang,",
            "hoac nhan phim [HOME] o cam may de quay ve thu vien Ricky OS."
        };
        for (int p = 0; p < 11; p++) {
            if (paras[p][0] != '\0') {
                ui_font_draw_text_px(fb, 30, 175 + p * 42, 22, paras[p], EPD_DRAW_ALIGN_LEFT, 0, 255, true);
            }
        }

        // Bottom progress bar
        epd_draw_line(20, SCREEN_H - 60, SCREEN_W - 20, SCREEN_H - 60, 0, fb);
        char prog_buf[64];
        snprintf(prog_buf, sizeof(prog_buf), "Trang %d / 284   -   Tien do: 12.8%%   -   [H] Menu", page_reading);
        ui_font_draw_text_px(fb, SCREEN_W / 2, SCREEN_H - 26, 18, prog_buf, EPD_DRAW_ALIGN_CENTER, 0, 255, true);
        return;
    }

    // Top status bar
    epd_draw_line(0, 48, SCREEN_W, 48, 0, fb);
    ui_font_draw_text_px(fb, 20, 34, 18, "RICKY OS v1.2.9", EPD_DRAW_ALIGN_LEFT, 0, 255, true);
    ui_font_draw_text_px(fb, SCREEN_W / 2, 34, 18, "12:00", EPD_DRAW_ALIGN_CENTER, 0, 255, true);
    ui_font_draw_text_px(fb, SCREEN_W - 20, 34, 18, "70% [==== ]", EPD_DRAW_ALIGN_RIGHT, 0, 255, true);

    // Left sidebar divider (x = 180)
    epd_draw_line(180, 48, 180, SCREEN_H - 50, 0, fb);

    // Sidebar items
    ui_font_draw_text_px(fb, 20, 100, 20, "[01] BOOKS", EPD_DRAW_ALIGN_LEFT, 0, 255, true);
    epd_fill_rect((EpdRect){155, 85, 15, 20}, 0, fb); // active dot

    ui_font_draw_text_px(fb, 20, 160, 20, "[02] CLOUD", EPD_DRAW_ALIGN_LEFT, 120, 255, false);
    ui_font_draw_text_px(fb, 20, 220, 20, "[03] AUDIO", EPD_DRAW_ALIGN_LEFT, 120, 255, false);
    ui_font_draw_text_px(fb, 20, 280, 20, "[04] CONFIG", EPD_DRAW_ALIGN_LEFT, 120, 255, false);

    // Center divider between book list and metadata (x = 520)
    epd_draw_line(520, 48, 520, SCREEN_H - 50, 0, fb);

    // Center: Book shelf list
    ui_font_draw_title_px(fb, 200, 95, 24, "LIBRARY / SD-CARD", EPD_DRAW_ALIGN_LEFT);
    epd_draw_line(200, 115, 505, 115, 0, fb);

    for (int i = 0; i < s_book_count && i < 8; i++) {
        int y = 145 + i * 90;
        bool is_sel = (i == sel_book);
        if (is_sel) {
            epd_fill_rect((EpdRect){195, y - 24, 315, 75}, 0, fb);
            ui_font_draw_text_px(fb, 205, y + 8, 20, s_books[i], EPD_DRAW_ALIGN_LEFT, 255, 0, false);
            ui_font_draw_text_px(fb, 205, y + 36, 16, "Format: EPUB / TXT", EPD_DRAW_ALIGN_LEFT, 200, 0, false);
        } else {
            ui_font_draw_text_px(fb, 205, y + 8, 20, s_books[i], EPD_DRAW_ALIGN_LEFT, 0, 255, true);
            ui_font_draw_text_px(fb, 205, y + 36, 16, "Format: EPUB / TXT", EPD_DRAW_ALIGN_LEFT, 120, 255, false);
            epd_draw_line(195, y + 48, 510, y + 48, 200, fb);
        }
    }

    // Right column: Book details
    ui_font_draw_title_px(fb, 535, 95, 22, "METADATA", EPD_DRAW_ALIGN_LEFT);
    epd_draw_line(535, 115, SCREEN_W - 15, 115, 0, fb);

    if (sel_book >= 0 && sel_book < s_book_count) {
        ui_font_draw_text_px(fb, 535, 150, 16, "Title:", EPD_DRAW_ALIGN_LEFT, 100, 255, false);
        ui_font_draw_text_px(fb, 535, 175, 18, s_books[sel_book], EPD_DRAW_ALIGN_LEFT, 0, 255, true);

        ui_font_draw_text_px(fb, 535, 220, 16, "File Engine:", EPD_DRAW_ALIGN_LEFT, 100, 255, false);
        ui_font_draw_text_px(fb, 535, 245, 18, "Ricky EPUB v2", EPD_DRAW_ALIGN_LEFT, 0, 255, true);

        ui_font_draw_text_px(fb, 535, 290, 16, "Storage:", EPD_DRAW_ALIGN_LEFT, 100, 255, false);
        ui_font_draw_text_px(fb, 535, 315, 18, "SD / Flash", EPD_DRAW_ALIGN_LEFT, 0, 255, true);

        ui_font_draw_text_px(fb, 535, 360, 16, "Progress:", EPD_DRAW_ALIGN_LEFT, 100, 255, false);
        ui_font_draw_text_px(fb, 535, 385, 20, "35.5% (Ch 12)", EPD_DRAW_ALIGN_LEFT, 0, 255, true);

        epd_draw_rect((EpdRect){535, 410, 130, 12}, 0, fb);
        epd_fill_rect((EpdRect){537, 412, 45, 8}, 0, fb);
    }

    // Bottom footer
    epd_draw_line(0, SCREEN_H - 50, SCREEN_W, SCREEN_H - 50, 0, fb);
    ui_font_draw_text_px(fb, 24, SCREEN_H - 18, 18, "[ENTER / Cam] Mo sach   [Mui Ten] Duyet   [P] Standby", EPD_DRAW_ALIGN_LEFT, 0, 255, true);
}

// ---------------------------------------------------------------------------
// 3. CROSSPINK PIXEL RETRO RENDERER (8-Bit Monospace Edition)
// ---------------------------------------------------------------------------
static void render_crosspink_pixel(uint8_t *fb, int sel_book) {
    memset(fb, 0xFF, (DISPLAY_WIDTH * DISPLAY_HEIGHT) / 2);

    // Pixelated double border box
    for (int t = 0; t < 3; t++) {
        epd_draw_rect((EpdRect){12 + t*3, 12 + t*3, SCREEN_W - 24 - t*6, SCREEN_H - 24 - t*6}, 0, fb);
    }

    // Pixel banner
    epd_fill_rect((EpdRect){25, 25, SCREEN_W - 50, 70}, 0, fb);
    ui_font_draw_title_px(fb, 45, 68, 26, "CROSSPINK PIXEL UI [8-BIT]", EPD_DRAW_ALIGN_LEFT);
    ui_font_draw_text_px(fb, SCREEN_W - 45, 68, 20, "HP:100% MP:70%", EPD_DRAW_ALIGN_RIGHT, 255, 0, false);

    ui_font_draw_text_px(fb, 45, 140, 22, "> QUEST: SELECT ADVENTURE TOME (SD-CARD)", EPD_DRAW_ALIGN_LEFT, 0, 255, true);

    for (int i = 0; i < s_book_count && i < 7; i++) {
        int y = 175 + i * 110;
        bool is_sel = (i == sel_book);

        if (is_sel) {
            epd_fill_rect((EpdRect){40, y, SCREEN_W - 80, 85}, 0, fb);
            char buf[128];
            snprintf(buf, sizeof(buf), "[*] TOME %02d: %s", i + 1, s_books[i]);
            ui_font_draw_text_px(fb, 60, y + 38, 20, buf, EPD_DRAW_ALIGN_LEFT, 255, 0, false);
            ui_font_draw_text_px(fb, 60, y + 68, 16, ">>> [PRESS A TO READ / START ADVENTURE] <<<", EPD_DRAW_ALIGN_LEFT, 255, 0, false);
        } else {
            epd_draw_rect((EpdRect){40, y, SCREEN_W - 80, 85}, 0, fb);
            char buf[128];
            snprintf(buf, sizeof(buf), "[ ] TOME %02d: %s", i + 1, s_books[i]);
            ui_font_draw_text_px(fb, 60, y + 38, 20, buf, EPD_DRAW_ALIGN_LEFT, 0, 255, true);
            ui_font_draw_text_px(fb, 60, y + 68, 16, "LEVEL: MASTER READER  -  RETRO MONOSPACE", EPD_DRAW_ALIGN_LEFT, 120, 255, false);
        }
    }

    // Retro footer
    epd_fill_rect((EpdRect){25, SCREEN_H - 95, SCREEN_W - 50, 60}, 0, fb);
    ui_font_draw_text_px(fb, 45, SCREEN_H - 58, 20, "[A] READ   [B] BACK   [START] SLEEP   [SELECT] MENU", EPD_DRAW_ALIGN_LEFT, 255, 0, false);
}

// ---------------------------------------------------------------------------
// 4. CROSSLINK E-READER RENDERER (Cloud Sync Flat Cards)
// ---------------------------------------------------------------------------
static void render_crosslink(uint8_t *fb, int sel_book) {
    memset(fb, 0xFF, (DISPLAY_WIDTH * DISPLAY_HEIGHT) / 2);

    // Modern Header
    ui_font_draw_title_px(fb, 28, 48, 28, "Crosslink E-Reader", EPD_DRAW_ALIGN_LEFT);
    ui_font_draw_text_px(fb, SCREEN_W - 28, 48, 18, "WiFi: ON  *  Cloud: Synced", EPD_DRAW_ALIGN_RIGHT, 0, 255, true);
    epd_draw_line(24, 68, SCREEN_W - 24, 68, 0, fb);

    // Reading Habit Widget Card
    epd_draw_rect((EpdRect){24, 88, SCREEN_W - 48, 100}, 0, fb);
    ui_font_draw_text_px(fb, 45, 128, 20, "Weekly Reading: 14.5 Hours", EPD_DRAW_ALIGN_LEFT, 0, 255, true);
    ui_font_draw_text_px(fb, 45, 160, 16, "Cloud Auto-Sync: 3 Books Finished  *  Streak: 12 Days", EPD_DRAW_ALIGN_LEFT, 80, 255, false);

    // Book Cards
    ui_font_draw_title_px(fb, 28, 230, 22, "Synced Library (SD-Card)", EPD_DRAW_ALIGN_LEFT);

    for (int i = 0; i < s_book_count && i < 6; i++) {
        int y = 250 + i * 135;
        bool is_sel = (i == sel_book);

        if (is_sel) {
            epd_fill_rect((EpdRect){24, y, SCREEN_W - 48, 115}, 0, fb);
            ui_font_draw_text_px(fb, 50, y + 42, 22, s_books[i], EPD_DRAW_ALIGN_LEFT, 255, 0, false);
            ui_font_draw_text_px(fb, 50, y + 78, 16, "Progress: 48%  -  Cloud Backup: OK  -  Press ENTER to Read", EPD_DRAW_ALIGN_LEFT, 200, 0, false);
        } else {
            epd_draw_rect((EpdRect){24, y, SCREEN_W - 48, 115}, 0, fb);
            ui_font_draw_text_px(fb, 50, y + 42, 22, s_books[i], EPD_DRAW_ALIGN_LEFT, 0, 255, true);
            ui_font_draw_text_px(fb, 50, y + 78, 16, "Progress: 48%  -  Cloud Backup: OK", EPD_DRAW_ALIGN_LEFT, 100, 255, false);
        }
    }

    // Footer
    epd_draw_line(24, SCREEN_H - 60, SCREEN_W - 24, SCREEN_H - 60, 0, fb);
    ui_font_draw_text_px(fb, SCREEN_W / 2, SCREEN_H - 24, 18, "Crosslink Sync Engine  *  [H] Home  *  [P] Sleep", EPD_DRAW_ALIGN_CENTER, 0, 255, true);
}

// ---------------------------------------------------------------------------
// 5. KIIKO & PAGEREST MINIMALIST RENDERER
// ---------------------------------------------------------------------------
static void render_kiiko_pagerest(uint8_t *fb, int sel_book, bool is_kiiko, int page) {
    memset(fb, 0xFF, (DISPLAY_WIDTH * DISPLAY_HEIGHT) / 2);

    if (page > 0) {
        // Pure uninterrupted reading
        const char *paras[] = {
            "An Duong thanh luc troi rang sang.",
            "Gio lanh thoi qua ngo hem nho, To Vu ngoi ben ban go,",
            "lat tung trang giay co xua ghi chep bi truyen cua bo toc.",
            "",
            "Kiiko & Pagerest la triet ly doc sach khong xao nhang:",
            "Khong bieu tuong pin thua thai, khong dong ho nhac nho,",
            "chi co con chu va tam tri cua nguoi doc hoa quyen lam mot.",
            "",
            "Moi trang sach duoc can dong ty le vang tren mat kinh ED047TC1,",
            "khu quang va do tuong phan cao giup doc nhu tren giay in that.",
            "",
            "Su dung cac phim dieu huong o cằm va hong may de lat trang."
        };
        for (int p = 0; p < 12; p++) {
            if (paras[p][0] != '\0') {
                ui_font_draw_text_px(fb, 36, 90 + p * 48, 24, paras[p], EPD_DRAW_ALIGN_LEFT, 0, 255, true);
            }
        }

        // Ultra-thin 2px progress hairline at bottom
        epd_fill_rect((EpdRect){0, SCREEN_H - 4, (SCREEN_W * 35) / 100, 4}, 0, fb);
        return;
    }

    // Shelf view
    ui_font_draw_title_px(fb, 36, 70, 28, is_kiiko ? "Kiiko Reader" : "Pagerest Minimalist", EPD_DRAW_ALIGN_LEFT);
    epd_draw_line(36, 95, SCREEN_W - 36, 95, 0, fb);

    for (int i = 0; i < s_book_count && i < 7; i++) {
        int y = 140 + i * 95;
        bool is_sel = (i == sel_book);
        if (is_sel) {
            epd_fill_rect((EpdRect){30, y - 24, SCREEN_W - 60, 68}, 0, fb);
            ui_font_draw_text_px(fb, 45, y + 16, 22, s_books[i], EPD_DRAW_ALIGN_LEFT, 255, 0, false);
        } else {
            ui_font_draw_text_px(fb, 45, y + 16, 22, s_books[i], EPD_DRAW_ALIGN_LEFT, 0, 255, true);
            epd_draw_line(36, y + 36, SCREEN_W - 36, y + 36, 220, fb);
        }
    }

    ui_font_draw_text_px(fb, 36, SCREEN_H - 30, 18, "[ENTER] Read  *  [Arrows] Select  *  [P] Power", EPD_DRAW_ALIGN_LEFT, 100, 255, false);
}

// ---------------------------------------------------------------------------
// MAIN MULTI-FIRMWARE EVENT LOOP
// ---------------------------------------------------------------------------
void sim_fw_profile_run(fw_profile_t prof, uint8_t *fb, SDL_Renderer *renderer, SDL_Window *win, SDL_Texture *tex) {
    scan_books();

    int sel_idx = 0;
    int page_reading = 0;
    bool running = true;
    bool needs_redraw = true;

    printf("[Sim Profile] Running Firmware Simulation: %s\n", sim_fw_profile_name(prof));

    while (running) {
        if (needs_redraw) {
            switch (prof) {
                case FW_PROFILE_INKBOOT:
                    render_inkboot(fb, sel_idx);
                    break;
                case FW_PROFILE_RICKY_OS:
                    render_ricky_os(fb, sel_idx, page_reading);
                    break;
                case FW_PROFILE_CROSSPINK_PIXEL:
                    render_crosspink_pixel(fb, sel_idx);
                    break;
                case FW_PROFILE_CROSSLINK:
                    render_crosslink(fb, sel_idx);
                    break;
                case FW_PROFILE_KIIKO:
                    render_kiiko_pagerest(fb, sel_idx, true, page_reading);
                    break;
                case FW_PROFILE_PAGEREST:
                    render_kiiko_pagerest(fb, sel_idx, false, page_reading);
                    break;
                default:
                    render_inkboot(fb, sel_idx);
                    break;
            }
            needs_redraw = false;

            // Render to SDL texture and screen
            sim_render_screen();
        }

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                running = false;
                break;
            } else if (ev.type == SDL_KEYDOWN) {
                SDL_Keycode k = ev.key.keysym.sym;
                if (k == SDLK_ESCAPE || k == SDLK_q) {
                    if (page_reading > 0) {
                        page_reading = 0;
                        needs_redraw = true;
                    } else if (prof == FW_PROFILE_INKBOOT) {
                        running = false;
                    } else {
                        prof = FW_PROFILE_INKBOOT;
                        sel_idx = 0;
                        needs_redraw = true;
                    }
                } else if (k == SDLK_UP || k == SDLK_k || k == SDLK_w) {
                    if (sel_idx > 0) {
                        sel_idx--;
                        needs_redraw = true;
                    }
                } else if (k == SDLK_DOWN || k == SDLK_j || k == SDLK_s) {
                    int max_items = (prof == FW_PROFILE_INKBOOT) ? 6 : (s_book_count - 1);
                    if (sel_idx < max_items) {
                        sel_idx++;
                        needs_redraw = true;
                    }
                } else if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) {
                    if (prof == FW_PROFILE_INKBOOT) {
                        // Boot into selected OS!
                        if (sel_idx == 0) {
                            printf("[Inkboot] Booting into CloudZao Metalio Original...\n");
                            system("./sim/ebook-emulator/build-ebook/bin/ebook_sim &");
                            running = false;
                            break;
                        } else if (sel_idx == 1) {
                            printf("[Inkboot] Booting into dpReader 31...\n");
                            // Fall through to dpReader
                            running = false;
                            break;
                        } else if (sel_idx == 2) {
                            prof = FW_PROFILE_RICKY_OS;
                            sel_idx = 0;
                            needs_redraw = true;
                        } else if (sel_idx == 3) {
                            prof = FW_PROFILE_CROSSLINK;
                            sel_idx = 0;
                            needs_redraw = true;
                        } else if (sel_idx == 4) {
                            prof = FW_PROFILE_CROSSPINK_PIXEL;
                            sel_idx = 0;
                            needs_redraw = true;
                        } else if (sel_idx == 5) {
                            prof = FW_PROFILE_KIIKO;
                            sel_idx = 0;
                            needs_redraw = true;
                        } else if (sel_idx == 6) {
                            prof = FW_PROFILE_PAGEREST;
                            sel_idx = 0;
                            needs_redraw = true;
                        }
                    } else {
                        // Open reading page
                        page_reading = (page_reading == 0) ? 1 : 0;
                        needs_redraw = true;
                    }
                } else if (k == SDLK_LEFT || k == SDLK_PAGEDOWN || k == SDLK_RIGHT || k == SDLK_PAGEUP) {
                    if (page_reading > 0) {
                        if (k == SDLK_LEFT || k == SDLK_PAGEUP) {
                            if (page_reading > 1) page_reading--;
                        } else {
                            page_reading++;
                        }
                        needs_redraw = true;
                    }
                } else if (k == SDLK_h) {
                    prof = FW_PROFILE_INKBOOT;
                    sel_idx = 0;
                    page_reading = 0;
                    needs_redraw = true;
                }
            } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
                device_btn_id_t btn = sim_device_ui_hit_test(ev.button.x, ev.button.y);
                if (btn != DEVICE_BTN_NONE) {
                    sim_device_ui_set_pressed_button(btn);
                    if (btn == DEVICE_BTN_HOME) {
                        prof = FW_PROFILE_INKBOOT;
                        sel_idx = 0;
                        page_reading = 0;
                        needs_redraw = true;
                    } else if (btn == DEVICE_BTN_PREV) {
                        if (page_reading > 1) { page_reading--; needs_redraw = true; }
                        else if (sel_idx > 0) { sel_idx--; needs_redraw = true; }
                    } else if (btn == DEVICE_BTN_NEXT) {
                        if (page_reading > 0) { page_reading++; needs_redraw = true; }
                        else { sel_idx++; needs_redraw = true; }
                    } else if (btn == DEVICE_BTN_POWER) {
                        // Toggle sleep
                        needs_redraw = true;
                    }
                }
            } else if (ev.type == SDL_MOUSEBUTTONUP) {
                sim_device_ui_set_pressed_button(DEVICE_BTN_NONE);
            }
        }
        SDL_Delay(16);
    }
}
