/* SPDX-License-Identifier: Apache-2.0 */
/*
 * TTS & Bluetooth Audio Player Page (16-gray Editorial Zen E-Ink UI)
 */
#include "app_tts_player.h"

#include "bh1098g_bt.h"
#include "display.h"
#include "e0470_epaper_waveform.h"
#include "ui_gesture.h"
#include "ui_kit.h"
#include "ui_menu.h"
#include "ui_nav.h"
#include "ui_zen_theme.h"
#include "zonhand_audio.h"
#include "ztts_engine.h"

#include <stdio.h>
#include <string.h>

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
#include "esp_attr.h"
#endif
#ifndef EXT_RAM_BSS_ATTR
#define EXT_RAM_BSS_ATTR
#endif

static EXT_RAM_BSS_ATTR char s_tts_custom_text[8192];

#define TTS_UI_MARGIN       36
#define TTS_UI_CONTENT_W    (UI_LOCK_WIDTH - 2 * TTS_UI_MARGIN) /* 612 */
#define TTS_MAX_BT_ROWS     2

enum {
    HIT_NONE = -1,
    HIT_BACK = 0,
    HIT_PREV,
    HIT_PLAY_PAUSE,
    HIT_STOP,
    HIT_NEXT,
    HIT_SPD_MINUS,
    HIT_SPD_PLUS,
    HIT_VOL_MINUS,
    HIT_VOL_PLUS,
    HIT_VOL_BAR,
    HIT_MODE_BASE = 20,      /* 20..24 = ZTTS_MODE_* */
    HIT_ROUTE_SPEAKER = 30,
    HIT_ROUTE_BT,
    HIT_BT_SCAN,
    HIT_TEST_CHIME,
    HIT_VIENEU_DL,
    HIT_VOICE_CYCLE,
    HIT_BT_DEV_BASE = 40,    /* 40..41 */
};

static const char *const s_sample_title = "Nghe thử sách nói zOnhand";
static const char *const s_sample_text =
    "Xin chào, đây là trình Nghe sách ba tầng của zOnhand OS trên máy đọc sách Metalio. "
    "Hệ thống hỗ trợ giọng đọc trực tuyến, Gemini, giọng ngoại tuyến VieNeu SD và sách nói Studio.";

static struct {
    bool active_page;
    bool pending_autostart;
    bool dirty_caption;
    bool dirty_bt;
    int pressed_id;
    int64_t last_poll_ms;

    char custom_title[128];

    ztts_state_t last_tts_state;
    int last_sent_idx;
    char last_book[128];
    bool cover_drawn;
    char last_caption[256];
    char last_status[128];
    bh1098g_conn_state_t last_bt_conn;
    int last_bt_count;
    char last_bt_status[96];
    bool last_dl_active;
    bool last_dl_done;
    int last_dl_pct;
    int last_dl_count;
    char last_dl_status[128];
    EpdRect area;
} s_ui = {
    .pressed_id = HIT_NONE,
};

void app_tts_player_set_source(const char *title, const char *text, bool auto_start) {
    snprintf(s_ui.custom_title, sizeof(s_ui.custom_title), "%s",
             (title && title[0]) ? title : s_sample_title);
    snprintf(s_tts_custom_text, sizeof(s_tts_custom_text), "%s",
             (text && text[0]) ? text : s_sample_text);
    s_ui.pending_autostart = auto_start;
}

static void on_ztts_event(ztts_state_t state, int sentence_idx, const char *caption, void *user) {
    (void)state;
    (void)sentence_idx;
    (void)caption;
    (void)user;
    s_ui.dirty_caption = true;
}

/* ---- Shared Layout Geometry (Listen Bento) ---- */

static EpdRect rect_union(EpdRect a, EpdRect b) {
    if (a.width <= 0 || a.height <= 0) return b;
    if (b.width <= 0 || b.height <= 0) return a;
    int x0 = a.x < b.x ? a.x : b.x;
    int y0 = a.y < b.y ? a.y : b.y;
    int x1 = (a.x + a.width) > (b.x + b.width) ? (a.x + a.width) : (b.x + b.width);
    int y1 = (a.y + a.height) > (b.y + b.height) ? (a.y + a.height) : (b.y + b.height);
    return (EpdRect){ x0, y0, x1 - x0, y1 - y0 };
}

static EpdRect caption_card_rect(void) {
    return (EpdRect){ TTS_UI_MARGIN, 158, TTS_UI_CONTENT_W, 248 };
}

static EpdRect caption_card_region(void) {
    return (EpdRect){ TTS_UI_MARGIN - 2, 156, TTS_UI_CONTENT_W + 6, 254 };
}

static EpdRect transport_rect(int idx) {
    int gap = 10;
    int w = (TTS_UI_CONTENT_W - 3 * gap) / 4;
    return (EpdRect){ TTS_UI_MARGIN + idx * (w + gap), 418, w, 66 };
}

static EpdRect speed_card_rect(void) {
    return (EpdRect){ TTS_UI_MARGIN, 496, 298, 126 };
}

static EpdRect vol_card_rect(void) {
    return (EpdRect){ TTS_UI_MARGIN + 314, 496, 298, 126 };
}

static EpdRect speed_btn_rect(bool plus) {
    EpdRect sc = speed_card_rect();
    return plus ? (EpdRect){ sc.x + sc.width - 66, sc.y + 62, 50, 50 }
                : (EpdRect){ sc.x + 16, sc.y + 62, 50, 50 };
}

static EpdRect vol_btn_rect(bool plus) {
    EpdRect vc = vol_card_rect();
    return plus ? (EpdRect){ vc.x + vc.width - 66, vc.y + 62, 50, 50 }
                : (EpdRect){ vc.x + 16, vc.y + 62, 50, 50 };
}

static EpdRect vol_bar_rect(void) {
    EpdRect vc = vol_card_rect();
    return (EpdRect){ vc.x + 16, vc.y + 42, vc.width - 32, 8 };
}

static EpdRect voice_pill_rect(void) {
    return (EpdRect){ TTS_UI_MARGIN + 250, 626, 362, 36 };
}

static EpdRect mode_chip_rect(int mode_idx) {
    if (mode_idx < 3) {
        int gap = 10;
        int w = (TTS_UI_CONTENT_W - 2 * gap) / 3;
        return (EpdRect){ TTS_UI_MARGIN + mode_idx * (w + gap), 668, w, 54 };
    }
    int gap = 12;
    int w = (TTS_UI_CONTENT_W - gap) / 2;
    return (EpdRect){ TTS_UI_MARGIN + (mode_idx - 3) * (w + gap), 730, w, 54 };
}

static EpdRect route_rect(int col) {
    if (col == 0) return (EpdRect){ TTS_UI_MARGIN, 828, 196, 56 };
    if (col == 1) return (EpdRect){ TTS_UI_MARGIN + 206, 828, 224, 56 };
    return (EpdRect){ TTS_UI_MARGIN + 440, 828, 172, 56 };
}

static EpdRect vieneu_dl_rect(void) {
    return (EpdRect){ TTS_UI_MARGIN, 1018, 396, 56 };
}

static EpdRect test_chime_rect(void) {
    return (EpdRect){ TTS_UI_MARGIN + 410, 1018, 202, 56 };
}

static EpdRect bt_dev_rect(int row) {
    return (EpdRect){ TTS_UI_MARGIN, 894 + row * 62, TTS_UI_CONTENT_W, 54 };
}

static EpdRect transport_region(void) {
    return (EpdRect){ TTS_UI_MARGIN - 2, 416, TTS_UI_CONTENT_W + 6, 72 };
}

static EpdRect speed_region(void) {
    return (EpdRect){ TTS_UI_MARGIN - 2, 494, 304, 132 };
}

static EpdRect vol_region(void) {
    return (EpdRect){ TTS_UI_MARGIN + 312, 494, 304, 132 };
}

static EpdRect tier_region(void) {
    return (EpdRect){ TTS_UI_MARGIN - 2, 624, TTS_UI_CONTENT_W + 6, 166 };
}

static EpdRect route_info_region(void) {
    return (EpdRect){ TTS_UI_MARGIN - 2, 792, TTS_UI_CONTENT_W + 6, 222 };
}

static EpdRect bottom_actions_region(void) {
    return (EpdRect){ TTS_UI_MARGIN - 2, 1016, TTS_UI_CONTENT_W + 6, 62 };
}

/* ---- UTF-8 Safe Fixed-Size Clipped & Wrapped Painting ---- */

static void draw_fixed_clipped_vc(uint8_t *fb, int x, int cy, int max_w, int px,
                                  const char *text, enum EpdFontFlags align, uint8_t gray) {
    if (!fb || !text || !text[0] || max_w <= 0) return;
    char buf[256];
    snprintf(buf, sizeof(buf), "%s", text);
    if (ui_text_fixed_width_px(px, buf) > max_w) {
        size_t len = strlen(buf);
        while (len > 0) {
            --len;
            while (len > 0 && ((unsigned char)buf[len] & 0xC0) == 0x80) --len;
            buf[len] = '\0';
            if (len + 4 <= sizeof(buf)) {
                char probe[256];
                snprintf(probe, sizeof(probe), "%s...", buf);
                if (ui_text_fixed_width_px(px, probe) <= max_w) {
                    snprintf(buf, sizeof(buf), "%s", probe);
                    break;
                }
            }
        }
    }
    ui_text_fixed_ink_vc(fb, x, cy, px, buf, align, gray);
}

static void draw_wrapped_caption(uint8_t *fb, EpdRect box, const char *text) {
    if (!text || !text[0]) return;
    const int px = UI_TYPE_CAPTION;
    const int line_h = 40;
    const int max_lines = 3;
    const char *p = text;

    for (int line = 0; line < max_lines && *p; ++line) {
        while (*p == ' ') ++p;
        if (!*p) break;

        char line_buf[160];
        size_t best_len = 0;
        size_t i = 0;
        while (p[i] && p[i] != '\n' && i + 1 < sizeof(line_buf)) {
            /* Advance word-by-word so text width is measured once per word, not per glyph */
            size_t next = i;
            while (p[next] == ' ') ++next;
            while (p[next] && p[next] != ' ' && p[next] != '\n') ++next;
            if (next == i) break;
            if (next >= sizeof(line_buf)) {
                next = sizeof(line_buf) - 1;
                while (next > i && ((unsigned char)p[next] & 0xC0u) == 0x80u) --next;
                if (next == i) break;
            }
            memcpy(line_buf, p, next);
            line_buf[next] = '\0';
            if (ui_text_fixed_width_px(px, line_buf) <= box.width) {
                best_len = next;
                i = next;
                continue;
            }
            if (best_len == 0) {
                /* Single long token exceeds box width: fall back to codepoint probing */
                size_t j = i;
                while (j < next) {
                    size_t cp_len = 1;
                    unsigned char lead = (unsigned char)p[j];
                    if ((lead & 0xE0u) == 0xC0u) cp_len = 2;
                    else if ((lead & 0xF0u) == 0xE0u) cp_len = 3;
                    else if ((lead & 0xF8u) == 0xF0u) cp_len = 4;
                    if (j + cp_len > next) cp_len = next - j;
                    memcpy(line_buf, p, j + cp_len);
                    line_buf[j + cp_len] = '\0';
                    if (ui_text_fixed_width_px(px, line_buf) > box.width) break;
                    j += cp_len;
                    best_len = j;
                }
                if (best_len == 0) best_len = next;
            }
            break;
        }
        if (best_len == 0) best_len = i;
        if (best_len >= sizeof(line_buf)) best_len = sizeof(line_buf) - 1;
        memcpy(line_buf, p, best_len);
        line_buf[best_len] = '\0';

        if (line == max_lines - 1 && p[best_len] != '\0' && best_len > 4) {
            size_t cut = best_len - 3;
            while (cut > 0 && ((unsigned char)line_buf[cut] & 0xC0) == 0x80) --cut;
            strcpy(line_buf + cut, "...");
        }
        ui_text_fixed(fb, box.x, box.y + line * line_h, px, line_buf, EPD_DRAW_ALIGN_LEFT, false);
        p += best_len;
        if (*p == '\n') ++p;
    }
}

static void draw_button_box(uint8_t *fb, EpdRect r, const char *label, bool active, bool pressed) {
    if (ui_theme_is_tactile()) {
        ui_tactile_draw_keycap_btn(fb, r, label, UI_PRESS_ICON_NONE, active, pressed);
    } else {
        ui_press_draw_action_btn(fb, r, label, UI_PRESS_ICON_NONE, active || pressed);
    }
}

static void format_voice_label(ztts_mode_t mode, const ztts_voice_pack_status_t *vp,
                               char *out, size_t cap) {
    if (mode == ZTTS_MODE_VTTS_OFFLINE) {
        if (vp && vp->active_model[0]) {
            if (strstr(vp->active_model, "nuen-m")) {
                snprintf(out, cap, "Giọng: VieNeu M ›");
            } else if (strstr(vp->active_model, "nuen-s")) {
                snprintf(out, cap, "Giọng: VieNeu S ›");
            } else if (strstr(vp->active_model, "nu10-m")) {
                snprintf(out, cap, "Giọng: VieNeu 1.0 ›");
            } else {
                snprintf(out, cap, "Giọng: %.36s ›", vp->active_model);
            }
        } else {
            snprintf(out, cap, "Giọng: VieNeu SD ›");
        }
        return;
    }
    const char *voice = ztts_get_voice();
    if (voice && strstr(voice, "NamMinh")) {
        snprintf(out, cap, "Giọng: Nam Minh ›");
    } else if (voice && strncmp(voice, "en", 2) == 0) {
        snprintf(out, cap, "Giọng: Tiếng Anh ›");
    } else {
        snprintf(out, cap, "Giọng: Hoài My ›");
    }
}

static void paint_caption_card(uint8_t *fb, bool draw_cover, bool clear_bg) {
    EpdRect card = caption_card_rect();
    char book[128] = {0};
    char line[256] = {0};
    char status[128] = {0};
    int pct = 0;
    bool has_caption = ztts_get_current_caption(book, sizeof(book), line, sizeof(line), &pct);
    ztts_get_status_text(status, sizeof(status));
    if (!book[0]) {
        snprintf(book, sizeof(book), "%s", s_ui.custom_title[0] ? s_ui.custom_title : s_sample_title);
    }
    if (!has_caption || !line[0]) {
        snprintf(line, sizeof(line), "%.*s", (int)(sizeof(line) - 1),
                 s_tts_custom_text[0] ? s_tts_custom_text : "Nhấn Phát để bắt đầu đọc to văn bản.");
    }

    if (!s_ui.cover_drawn || strcmp(book, s_ui.last_book) != 0) {
        draw_cover = true;
    }

    if (draw_cover) {
        if (clear_bg) ui_fill_rect_fast(caption_card_region(), UI_GRAY_WHITE, fb);
        ui_press_draw_folio_card(fb, card, UI_PRESS_WASH, UI_PRESS_BORDER);
        EpdRect mini_cov = { card.x + 14, card.y + 14, 92, 134 };
        ui_press_draw_book_cover(fb, mini_cov, book, "Sách", ui_press_hash_str(book));
        snprintf(s_ui.last_book, sizeof(s_ui.last_book), "%s", book);
        s_ui.cover_drawn = true;
    } else if (clear_bg) {
        /* Erase only text + track + status inside the folio card, leaving mini_cov intact */
        ui_fill_rect_fast((EpdRect){ card.x + 114, card.y + 6, card.width - 120, 170 }, UI_PRESS_WASH, fb);
        ui_fill_rect_fast((EpdRect){ card.x + 10, card.y + 182, card.width - 20, card.height - 186 }, UI_PRESS_WASH, fb);
    }

    char prog_str[48];
    int s_idx = ztts_get_sentence_index();
    int s_cnt = ztts_get_sentence_count();
    if (s_cnt > 0 && ztts_is_active()) {
        snprintf(prog_str, sizeof(prog_str), "Câu %d/%d · %d%%", s_idx + 1, s_cnt, pct);
    } else {
        snprintf(prog_str, sizeof(prog_str), "%s", ztts_mode_name(ztts_get_mode()));
    }

    int tx = card.x + 120;
    int tw = card.width - 134;
    int pw = ui_text_fixed_width_px(UI_TYPE_MICRO, prog_str);
    int title_max_w = tw - pw - 14;
    if (title_max_w < 80) title_max_w = 80;
    draw_fixed_clipped_vc(fb, tx, card.y + 30, title_max_w, UI_TYPE_CAPTION, book, EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
    ui_text_fixed_ink_vc(fb, card.x + card.width - 14, card.y + 30, UI_TYPE_MICRO, prog_str,
                         EPD_DRAW_ALIGN_RIGHT, UI_PRESS_MUTED);
    ui_zen_draw_hairline(fb, tx, card.y + 54, tw);
    draw_wrapped_caption(fb, (EpdRect){ tx, card.y + 62, tw, 120 }, line);

    if (ui_theme_is_tactile()) {
        ui_tactile_draw_progress_gauge(fb, (EpdRect){ card.x + 18, card.y + 188, card.width - 36, 12 }, (unsigned)pct);
    } else {
        EpdRect track = { card.x + 18, card.y + 190, card.width - 36, 8 };
        ui_fill_round_rect(fb, track, 4, UI_PRESS_RULE_LIGHT);
        if (pct > 0) {
            int fw = (track.width * pct) / 100;
            if (fw < 8) fw = 8;
            ui_fill_round_rect(fb, (EpdRect){ track.x, track.y, fw, track.height }, 4, UI_PRESS_CHARCOAL);
        }
    }
    draw_fixed_clipped_vc(fb, card.x + 18, card.y + 224, card.width - 36, UI_TYPE_MICRO,
                          status, EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
}

static void paint_transport_row(uint8_t *fb, bool clear_bg) {
    if (clear_bg) ui_fill_rect_fast(transport_region(), UI_GRAY_WHITE, fb);
    const char *play_lbl = ztts_is_playing() ? "Tạm dừng" : (ztts_is_paused() ? "Tiếp tục" : "Phát");
    draw_button_box(fb, transport_rect(0), "Trước", false, s_ui.pressed_id == HIT_PREV);
    draw_button_box(fb, transport_rect(1), play_lbl, ztts_is_active(), s_ui.pressed_id == HIT_PLAY_PAUSE);
    draw_button_box(fb, transport_rect(2), "Dừng", false, s_ui.pressed_id == HIT_STOP);
    draw_button_box(fb, transport_rect(3), "Sau", false, s_ui.pressed_id == HIT_NEXT);
}

static void paint_speed_card(uint8_t *fb, bool clear_bg) {
    if (clear_bg) ui_fill_rect_fast(speed_region(), UI_GRAY_WHITE, fb);
    EpdRect sc = speed_card_rect();
    ui_press_draw_folio_card(fb, sc, UI_PRESS_WASH, UI_PRESS_BORDER);
    draw_fixed_clipped_vc(fb, sc.x + 16, sc.y + 24, sc.width - 32, UI_TYPE_MICRO,
                          "Tốc độ đọc", EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    char spd_txt[24];
    snprintf(spd_txt, sizeof(spd_txt), "%.1fx", (double)zonhand_audio_get_speed());
    ui_text_fixed_vc(fb, sc.x + sc.width / 2, sc.y + 87, UI_TYPE_SUBHEAD, spd_txt, EPD_DRAW_ALIGN_CENTER, false);
    EpdRect sm = speed_btn_rect(false), sp = speed_btn_rect(true);
    ui_press_draw_btn(fb, sm, "-", UI_PRESS_ICON_NONE, s_ui.pressed_id == HIT_SPD_MINUS);
    ui_press_draw_btn(fb, sp, "+", UI_PRESS_ICON_NONE, s_ui.pressed_id == HIT_SPD_PLUS);
}

static void paint_vol_card(uint8_t *fb, bool clear_bg) {
    if (clear_bg) ui_fill_rect_fast(vol_region(), UI_GRAY_WHITE, fb);
    EpdRect vc = vol_card_rect();
    ui_press_draw_folio_card(fb, vc, UI_PRESS_WASH, UI_PRESS_BORDER);
    int vol = zonhand_audio_get_volume();
    char vol_txt[16];
    snprintf(vol_txt, sizeof(vol_txt), "%d%%", vol);
    ui_text_fixed_ink_vc(fb, vc.x + 16, vc.y + 22, UI_TYPE_MICRO, "Âm lượng", EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    ui_text_fixed_vc(fb, vc.x + vc.width - 16, vc.y + 22, UI_TYPE_MICRO, vol_txt, EPD_DRAW_ALIGN_RIGHT, false);
    EpdRect vbar = vol_bar_rect();
    ui_fill_round_rect(fb, vbar, 4, UI_PRESS_RULE_LIGHT);
    if (vol > 0) {
        int vw = (vbar.width * vol) / 100;
        if (vw > 0) ui_fill_round_rect(fb, (EpdRect){ vbar.x, vbar.y, vw, vbar.height }, 4, UI_PRESS_CHARCOAL);
    }
    EpdRect vm = vol_btn_rect(false), vp = vol_btn_rect(true);
    ui_press_draw_btn(fb, vm, "-", UI_PRESS_ICON_NONE, s_ui.pressed_id == HIT_VOL_MINUS);
    ui_press_draw_btn(fb, vp, "+", UI_PRESS_ICON_NONE, s_ui.pressed_id == HIT_VOL_PLUS);
    ui_text_fixed_vc(fb, vc.x + vc.width / 2, vc.y + 87, UI_TYPE_BODY, vol_txt, EPD_DRAW_ALIGN_CENTER, false);
}

static void paint_tier_section(uint8_t *fb, const ztts_voice_pack_status_t *vp_opt, bool clear_bg) {
    ztts_voice_pack_status_t vp_local = {0};
    if (!vp_opt) {
        ztts_vieneu_get_status(&vp_local);
        vp_opt = &vp_local;
    }
    if (clear_bg) ui_fill_rect_fast(tier_region(), UI_GRAY_WHITE, fb);
    ztts_mode_t cur_mode = ztts_get_mode();
    ui_text_fixed_ink_vc(fb, TTS_UI_MARGIN, 644, UI_TYPE_MICRO, "Nguồn giọng đọc",
                         EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    EpdRect vpr = voice_pill_rect();
    char voice_lbl[64];
    format_voice_label(cur_mode, vp_opt, voice_lbl, sizeof(voice_lbl));
    draw_fixed_clipped_vc(fb, vpr.x + vpr.width, 644, vpr.width, UI_TYPE_MICRO,
                          voice_lbl, EPD_DRAW_ALIGN_RIGHT, UI_PRESS_INK);
    for (int m = 0; m < ZTTS_MODE_COUNT; ++m) {
        EpdRect mr = mode_chip_rect(m);
        bool on = (cur_mode == (ztts_mode_t)m);
        ui_press_draw_btn(fb, mr, ztts_mode_name((ztts_mode_t)m), UI_PRESS_ICON_NONE, on);
    }
}

static void paint_route_and_info(uint8_t *fb, const ztts_voice_pack_status_t *vp_opt,
                                 const bh1098g_status_t *bt_opt, bool clear_bg) {
    ztts_voice_pack_status_t vp_local = {0};
    bh1098g_status_t bt_local = {0};
    if (!vp_opt) {
        ztts_vieneu_get_status(&vp_local);
        vp_opt = &vp_local;
    }
    if (!bt_opt) {
        bh1098g_get_status(&bt_local);
        bt_opt = &bt_local;
    }
    if (clear_bg) ui_fill_rect_fast(route_info_region(), UI_GRAY_WHITE, fb);

    draw_fixed_clipped_vc(fb, TTS_UI_MARGIN, 806, TTS_UI_CONTENT_W, UI_TYPE_MICRO,
                          "Đầu ra âm thanh (BH1098G)", EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    zonhand_audio_route_t route = zonhand_audio_get_route();
    draw_button_box(fb, route_rect(0), "Loa máy", route == ZONHAND_AUDIO_ROUTE_SPEAKER,
                    s_ui.pressed_id == HIT_ROUTE_SPEAKER);
    draw_button_box(fb, route_rect(1), "Tai nghe BT", route == ZONHAND_AUDIO_ROUTE_BT_HEADSET,
                    s_ui.pressed_id == HIT_ROUTE_BT);
    draw_button_box(fb, route_rect(2), "Quét BT", false, s_ui.pressed_id == HIT_BT_SCAN);

    bh1098g_device_t devs[TTS_MAX_BT_ROWS];
    int ndev = bh1098g_get_devices(devs, TTS_MAX_BT_ROWS);
    if (ndev > 0 && route == ZONHAND_AUDIO_ROUTE_BT_HEADSET) {
        for (int i = 0; i < ndev; ++i) {
            EpdRect dr = bt_dev_rect(i);
            bool connected = (bt_opt->conn_state == BH1098G_CONN_CONNECTED &&
                              strcmp(bt_opt->connected_addr, devs[i].addr) == 0);
            char lbl[96];
            snprintf(lbl, sizeof(lbl), "%s%s", devs[i].name, connected ? " (Đã nối)" : "");
            draw_button_box(fb, dr, lbl, connected, s_ui.pressed_id == (HIT_BT_DEV_BASE + i));
        }
    } else {
        EpdRect info_box = { TTS_UI_MARGIN, 894, TTS_UI_CONTENT_W, 114 };
        ui_press_draw_folio_card(fb, info_box, UI_PRESS_WASH, UI_PRESS_BORDER);
        const char *bt_msg = bt_opt->status_text[0] ? bt_opt->status_text
                                                   : "Loa sẵn sàng · Bấm Thử loa hoặc Quét BT";
        draw_fixed_clipped_vc(fb, info_box.x + 16, 926, info_box.width - 32, UI_TYPE_MICRO,
                              bt_msg, EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
        const char *dl_info = vp_opt->status[0] ? vp_opt->status
                                                : "VieNeu SD: Bấm Tải VieNeu để cài ngoại tuyến";
        draw_fixed_clipped_vc(fb, info_box.x + 16, 974, info_box.width - 32, UI_TYPE_MICRO,
                              dl_info, EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    }
}

static void paint_bottom_actions(uint8_t *fb, const ztts_voice_pack_status_t *vp_opt, bool clear_bg) {
    ztts_voice_pack_status_t vp_local = {0};
    if (!vp_opt) {
        ztts_vieneu_get_status(&vp_local);
        vp_opt = &vp_local;
    }
    if (clear_bg) ui_fill_rect_fast(bottom_actions_region(), UI_GRAY_WHITE, fb);

    char dl_btn_lbl[48];
    if (vp_opt->active) {
        snprintf(dl_btn_lbl, sizeof(dl_btn_lbl), "Đang tải %d%%...", vp_opt->pct);
    } else if (vp_opt->installed_count > 0) {
        snprintf(dl_btn_lbl, sizeof(dl_btn_lbl), "VieNeu SD ✓");
    } else {
        snprintf(dl_btn_lbl, sizeof(dl_btn_lbl), "Tải VieNeu");
    }
    draw_button_box(fb, vieneu_dl_rect(), dl_btn_lbl,
                    vp_opt->installed_count > 0 && !vp_opt->active,
                    s_ui.pressed_id == HIT_VIENEU_DL);
    draw_button_box(fb, test_chime_rect(), "Thử loa", false, s_ui.pressed_id == HIT_TEST_CHIME);
}

static void render(app_ctx_t *ctx, uint8_t *fb) {
    (void)ctx;
    ui_clear_page(fb);
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_draw_icon(fb, 128, 113, UI_ICON_SZ_MD, UI_ICON_PH_HEADPHONES_DUOTONE, UI_PRESS_INK);
    draw_fixed_clipped_vc(fb, 162, 113, 330, UI_TYPE_TITLE - 2, "Nghe sách", EPD_DRAW_ALIGN_LEFT, UI_PRESS_INK);
    ui_text_fixed_ink_vc(fb, 648, 113, UI_TYPE_MICRO, "SÁCH NÓI", EPD_DRAW_ALIGN_RIGHT, UI_PRESS_MUTED);
    ui_press_draw_double_rule(fb, 36, 146, 612);

    s_ui.cover_drawn = false;
    ztts_voice_pack_status_t vp_st = {0};
    ztts_vieneu_get_status(&vp_st);
    bh1098g_status_t bt = {0};
    bh1098g_get_status(&bt);

    paint_caption_card(fb, true, false);
    paint_transport_row(fb, false);
    paint_speed_card(fb, false);
    paint_vol_card(fb, false);
    paint_tier_section(fb, &vp_st, false);
    paint_route_and_info(fb, &vp_st, &bt, false);
    paint_bottom_actions(fb, &vp_st, false);

    ui_nav_draw(fb, -1);
}

static int hit_test(uint16_t x, uint16_t y) {
    if (y < 160 && x < 120) return HIT_BACK;
    if (ui_rect_hit(transport_rect(0), x, y)) return HIT_PREV;
    if (ui_rect_hit(transport_rect(1), x, y)) return HIT_PLAY_PAUSE;
    if (ui_rect_hit(transport_rect(2), x, y)) return HIT_STOP;
    if (ui_rect_hit(transport_rect(3), x, y)) return HIT_NEXT;
    if (ui_rect_hit(speed_btn_rect(false), x, y)) return HIT_SPD_MINUS;
    if (ui_rect_hit(speed_btn_rect(true), x, y)) return HIT_SPD_PLUS;
    if (ui_rect_hit(vol_btn_rect(false), x, y)) return HIT_VOL_MINUS;
    if (ui_rect_hit(vol_btn_rect(true), x, y)) return HIT_VOL_PLUS;
    if (ui_rect_hit(vol_bar_rect(), x, y)) return HIT_VOL_BAR;
    if (ui_rect_hit(voice_pill_rect(), x, y)) return HIT_VOICE_CYCLE;
    for (int m = 0; m < ZTTS_MODE_COUNT; ++m) {
        if (ui_rect_hit(mode_chip_rect(m), x, y)) return HIT_MODE_BASE + m;
    }
    if (ui_rect_hit(route_rect(0), x, y)) return HIT_ROUTE_SPEAKER;
    if (ui_rect_hit(route_rect(1), x, y)) return HIT_ROUTE_BT;
    if (ui_rect_hit(route_rect(2), x, y)) return HIT_BT_SCAN;
    if (ui_rect_hit(vieneu_dl_rect(), x, y)) return HIT_VIENEU_DL;
    if (ui_rect_hit(test_chime_rect(), x, y)) return HIT_TEST_CHIME;
    if (zonhand_audio_get_route() == ZONHAND_AUDIO_ROUTE_BT_HEADSET) {
        bh1098g_device_t devs[TTS_MAX_BT_ROWS];
        int ndev = bh1098g_get_devices(devs, TTS_MAX_BT_ROWS);
        for (int i = 0; i < ndev; ++i) {
            if (ui_rect_hit(bt_dev_rect(i), x, y)) return HIT_BT_DEV_BASE + i;
        }
    }
    return HIT_NONE;
}

static void start_default_playback(void) {
    const char *title = s_ui.custom_title[0] ? s_ui.custom_title : s_sample_title;
    const char *text = s_tts_custom_text[0] ? s_tts_custom_text : s_sample_text;
    (void)ztts_speak_text(title, text, on_ztts_event);
}

static app_redraw_t finish_area_redraw(app_ctx_t *ctx, EpdRect area) {
    if (!ctx || !ctx->fb || area.width <= 0 || area.height <= 0) {
        return APP_REDRAW_PAGE;
    }
    s_ui.area = area;
    return APP_REDRAW_AREA;
}

static void tts_on_enter(app_ctx_t *ctx) {
    (void)ctx;
    s_ui.active_page = true;
    s_ui.pressed_id = HIT_NONE;
    s_ui.dirty_caption = false;
    s_ui.dirty_bt = false;
    s_ui.cover_drawn = false;
    s_ui.last_book[0] = '\0';
    s_ui.last_poll_ms = 0;
    ztts_invalidate_offline_cache();
    if (s_ui.pending_autostart) {
        s_ui.pending_autostart = false;
        start_default_playback();
    }
}

static void tts_on_exit(app_ctx_t *ctx) {
    (void)ctx;
    s_ui.active_page = false;
    s_ui.pressed_id = HIT_NONE;
    bh1098g_cancel_pending();
    zonhand_audio_flush_prefs();
}

static app_redraw_t on_gesture(app_ctx_t *ctx, const ui_gesture_event_t *event) {
    if (event->type == UI_GESTURE_PRESS) {
        s_ui.pressed_id = hit_test(event->x0, event->y0);
        return APP_REDRAW_NONE;
    }

    if (event->type == UI_GESTURE_CANCEL) {
        s_ui.pressed_id = HIT_NONE;
        return APP_REDRAW_NONE;
    }

    if (event->type == UI_GESTURE_SWIPE_R) {
        s_ui.pressed_id = HIT_NONE;
        ctx->request_return = true;
        return APP_REDRAW_NONE;
    }

    if (event->type != UI_GESTURE_TAP) {
        return APP_REDRAW_NONE;
    }

    s_ui.pressed_id = HIT_NONE;

    int nav_tab = ui_nav_hit(event->x0, event->y0);
    if (nav_tab >= 0) {
        ui_nav_request(ctx, nav_tab);
        return APP_REDRAW_NONE;
    }

    int id = hit_test(event->x0, event->y0);
    if (id == HIT_BACK) {
        ctx->request_return = true;
        return APP_REDRAW_NONE;
    }
    if (id == HIT_PREV) {
        ztts_prev_sentence();
        if (ctx && ctx->fb) {
            paint_caption_card(ctx->fb, false, true);
            paint_transport_row(ctx->fb, true);
        }
        return finish_area_redraw(ctx, rect_union(caption_card_region(), transport_region()));
    }
    if (id == HIT_PLAY_PAUSE) {
        if (ztts_is_active()) {
            ztts_pause_resume();
        } else {
            start_default_playback();
        }
        if (ctx && ctx->fb) {
            paint_caption_card(ctx->fb, false, true);
            paint_transport_row(ctx->fb, true);
        }
        return finish_area_redraw(ctx, rect_union(caption_card_region(), transport_region()));
    }
    if (id == HIT_STOP) {
        ztts_stop();
        if (ctx && ctx->fb) {
            paint_caption_card(ctx->fb, false, true);
            paint_transport_row(ctx->fb, true);
        }
        return finish_area_redraw(ctx, rect_union(caption_card_region(), transport_region()));
    }
    if (id == HIT_NEXT) {
        ztts_next_sentence();
        if (ctx && ctx->fb) {
            paint_caption_card(ctx->fb, false, true);
            paint_transport_row(ctx->fb, true);
        }
        return finish_area_redraw(ctx, rect_union(caption_card_region(), transport_region()));
    }
    if (id == HIT_SPD_MINUS || id == HIT_SPD_PLUS) {
        float spd = zonhand_audio_get_speed() + (id == HIT_SPD_PLUS ? 0.10f : -0.10f);
        zonhand_audio_set_speed(spd);
        if (ctx && ctx->fb) {
            paint_speed_card(ctx->fb, true);
        }
        return finish_area_redraw(ctx, speed_region());
    }
    if (id == HIT_VOL_MINUS || id == HIT_VOL_PLUS) {
        int vol = zonhand_audio_get_volume() + (id == HIT_VOL_PLUS ? 10 : -10);
        zonhand_audio_set_volume(vol);
        if (ctx && ctx->fb) {
            paint_vol_card(ctx->fb, true);
        }
        return finish_area_redraw(ctx, vol_region());
    }
    if (id == HIT_VOL_BAR) {
        EpdRect vbar = vol_bar_rect();
        int pct = ((int)event->x0 - vbar.x) * 100 / vbar.width;
        zonhand_audio_set_volume(pct);
        if (ctx && ctx->fb) {
            paint_vol_card(ctx->fb, true);
        }
        return finish_area_redraw(ctx, vol_region());
    }
    if (id >= HIT_MODE_BASE && id < HIT_MODE_BASE + ZTTS_MODE_COUNT) {
        ztts_mode_t m = (ztts_mode_t)(id - HIT_MODE_BASE);
        if (m == ZTTS_MODE_VTTS_OFFLINE) ztts_invalidate_offline_cache();
        ztts_set_mode(m);
        if (ctx && ctx->fb) {
            paint_caption_card(ctx->fb, false, true);
            paint_tier_section(ctx->fb, NULL, true);
        }
        return finish_area_redraw(ctx, rect_union(caption_card_region(), tier_region()));
    }
    if (id == HIT_ROUTE_SPEAKER) {
        (void)zonhand_audio_set_route(ZONHAND_AUDIO_ROUTE_SPEAKER);
        if (ctx && ctx->fb) {
            paint_route_and_info(ctx->fb, NULL, NULL, true);
        }
        return finish_area_redraw(ctx, route_info_region());
    }
    if (id == HIT_ROUTE_BT) {
        (void)zonhand_audio_set_route(ZONHAND_AUDIO_ROUTE_BT_HEADSET);
        if (ctx && ctx->fb) {
            paint_route_and_info(ctx->fb, NULL, NULL, true);
        }
        return finish_area_redraw(ctx, route_info_region());
    }
    if (id == HIT_BT_SCAN) {
        (void)zonhand_audio_set_route(ZONHAND_AUDIO_ROUTE_BT_HEADSET);
        (void)bh1098g_scan_start_async();
        if (ctx && ctx->fb) {
            paint_route_and_info(ctx->fb, NULL, NULL, true);
        }
        return finish_area_redraw(ctx, route_info_region());
    }
    if (id == HIT_VIENEU_DL) {
        (void)ztts_vieneu_download_start();
        if (ctx && ctx->fb) {
            ztts_voice_pack_status_t vp_st = {0};
            ztts_vieneu_get_status(&vp_st);
            paint_route_and_info(ctx->fb, &vp_st, NULL, true);
            paint_bottom_actions(ctx->fb, &vp_st, true);
        }
        return finish_area_redraw(ctx, rect_union(route_info_region(), bottom_actions_region()));
    }
    if (id == HIT_TEST_CHIME) {
        (void)ztts_play_test_chime(on_ztts_event);
        if (ctx && ctx->fb) {
            paint_caption_card(ctx->fb, false, true);
            paint_transport_row(ctx->fb, true);
        }
        return finish_area_redraw(ctx, rect_union(caption_card_region(), transport_region()));
    }
    if (id == HIT_VOICE_CYCLE) {
        ztts_invalidate_offline_cache();
        if (ztts_get_mode() == ZTTS_MODE_VTTS_OFFLINE) {
            (void)ztts_cycle_offline_voice();
        } else {
            const char *cur = ztts_get_voice();
            const char *next_v = strstr(cur, "NamMinh") ? "en-US-AriaNeural"
                               : (strncmp(cur, "en", 2) == 0 ? "vi-VN-HoaiMyNeural"
                                                             : "vi-VN-NamMinhNeural");
            ztts_set_voice(next_v);
        }
        if (ctx && ctx->fb) {
            paint_tier_section(ctx->fb, NULL, true);
        }
        return finish_area_redraw(ctx, tier_region());
    }
    if (id >= HIT_BT_DEV_BASE && id < HIT_BT_DEV_BASE + TTS_MAX_BT_ROWS) {
        bh1098g_device_t devs[TTS_MAX_BT_ROWS];
        int ndev = bh1098g_get_devices(devs, TTS_MAX_BT_ROWS);
        int dev_idx = id - HIT_BT_DEV_BASE;
        if (dev_idx < ndev) {
            bh1098g_status_t bt = {0};
            bh1098g_get_status(&bt);
            if (bt.conn_state == BH1098G_CONN_CONNECTED &&
                strcmp(bt.connected_addr, devs[dev_idx].addr) == 0) {
                (void)bh1098g_disconnect();
            } else {
                (void)bh1098g_connect_async(devs[dev_idx].addr, devs[dev_idx].name);
            }
            if (ctx && ctx->fb) {
                paint_route_and_info(ctx->fb, NULL, NULL, true);
            }
            return finish_area_redraw(ctx, route_info_region());
        }
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t on_key(app_ctx_t *ctx, int key) {
    if (key == UI_KEY_2) {
        ui_nav_request(ctx, 0);
        return APP_REDRAW_NONE;
    }
    if (key == UI_KEY_1) {
        zonhand_audio_set_volume(zonhand_audio_get_volume() - 10);
        if (ctx && ctx->fb) {
            paint_vol_card(ctx->fb, true);
        }
        return finish_area_redraw(ctx, vol_region());
    }
    if (key == UI_KEY_3) {
        zonhand_audio_set_volume(zonhand_audio_get_volume() + 10);
        if (ctx && ctx->fb) {
            paint_vol_card(ctx->fb, true);
        }
        return finish_area_redraw(ctx, vol_region());
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t on_key_long(app_ctx_t *ctx, int key) {
    if (key == UI_KEY_2) return APP_REDRAW_FULL;
    if (key == UI_KEY_3) {
        ctx->request_menu = true;
        return APP_REDRAW_NONE;
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t on_tick(app_ctx_t *ctx) {
    zonhand_audio_poll_idle(ctx->now_ms);
    if (ctx->now_ms - s_ui.last_poll_ms < 400 && !s_ui.dirty_caption && !s_ui.dirty_bt) {
        return APP_REDRAW_NONE;
    }
    s_ui.last_poll_ms = ctx->now_ms;

    ztts_state_t st = ztts_get_state();
    int s_idx = ztts_get_sentence_index();
    char cap[256] = {0}, status[128] = {0};
    (void)ztts_get_current_caption(NULL, 0, cap, sizeof(cap), NULL);
    ztts_get_status_text(status, sizeof(status));

    bh1098g_status_t bt = {0};
    bh1098g_get_status(&bt);

    ztts_voice_pack_status_t vp = {0};
    ztts_vieneu_get_status(&vp);

    bool state_changed = (st != s_ui.last_tts_state);
    bool caption_changed = s_ui.dirty_caption ||
                           state_changed ||
                           s_idx != s_ui.last_sent_idx ||
                           strcmp(cap, s_ui.last_caption) != 0 ||
                           strcmp(status, s_ui.last_status) != 0;
    bool dl_count_changed = (vp.installed_count != s_ui.last_dl_count);
    bool bt_changed = s_ui.dirty_bt ||
                      bt.conn_state != s_ui.last_bt_conn ||
                      bt.device_count != s_ui.last_bt_count ||
                      strcmp(bt.status_text, s_ui.last_bt_status) != 0 ||
                      vp.active != s_ui.last_dl_active ||
                      vp.done != s_ui.last_dl_done ||
                      vp.pct != s_ui.last_dl_pct ||
                      dl_count_changed ||
                      strcmp(vp.status, s_ui.last_dl_status) != 0;

    s_ui.dirty_caption = false;
    s_ui.dirty_bt = false;
    s_ui.last_tts_state = st;
    s_ui.last_sent_idx = s_idx;
    snprintf(s_ui.last_caption, sizeof(s_ui.last_caption), "%s", cap);
    snprintf(s_ui.last_status, sizeof(s_ui.last_status), "%s", status);
    s_ui.last_bt_conn = bt.conn_state;
    s_ui.last_bt_count = bt.device_count;
    snprintf(s_ui.last_bt_status, sizeof(s_ui.last_bt_status), "%s", bt.status_text);
    s_ui.last_dl_active = vp.active;
    s_ui.last_dl_done = vp.done;
    s_ui.last_dl_pct = vp.pct;
    s_ui.last_dl_count = vp.installed_count;
    snprintf(s_ui.last_dl_status, sizeof(s_ui.last_dl_status), "%s", vp.status);

    if (!caption_changed && !bt_changed) {
        return APP_REDRAW_NONE;
    }
    if (!ctx || !ctx->fb) {
        return APP_REDRAW_PAGE;
    }

    EpdRect dirty = {0};
    if (caption_changed) {
        paint_caption_card(ctx->fb, false, true);
        dirty = rect_union(dirty, caption_card_region());
        if (state_changed) {
            paint_transport_row(ctx->fb, true);
            dirty = rect_union(dirty, transport_region());
        }
    }
    if (bt_changed) {
        if (dl_count_changed) {
            paint_tier_section(ctx->fb, &vp, true);
            dirty = rect_union(dirty, tier_region());
        }
        paint_route_and_info(ctx->fb, &vp, &bt, true);
        paint_bottom_actions(ctx->fb, &vp, true);
        dirty = rect_union(dirty, rect_union(route_info_region(), bottom_actions_region()));
    }
    return finish_area_redraw(ctx, dirty);
}

static EpdRect area_hint(app_ctx_t *ctx) {
    (void)ctx;
    return s_ui.area;
}

static bool edge_back_enabled(app_ctx_t *ctx) {
    (void)ctx;
    return false;
}

const app_desc_t app_tts_player = {
    .title = "Nghe sách & Âm thanh",
    .detail = "Giọng đọc 3 tầng, VieNeu SD & Tai nghe BT",
    .enter_full = true,
    .persistent_navigation = true,
    .owns_keys = true,
    .edge_back_enabled = edge_back_enabled,
    .on_enter = tts_on_enter,
    .on_exit = tts_on_exit,
    .render = render,
    .on_gesture = on_gesture,
    .on_key = on_key,
    .on_key_long = on_key_long,
    .on_tick = on_tick,
    .area_hint = area_hint,
};
