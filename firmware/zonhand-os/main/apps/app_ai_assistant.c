/*
 * SPDX-FileCopyrightText: 2026 zOnhand
 * SPDX-License-Identifier: Apache-2.0
 */

#include "app_ai_assistant.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_registry.h"
#include "display.h"
#include "e0470_epaper_waveform.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "ui_gesture.h"
#include "ui_keyboard.h"
#include "ui_kit.h"
#include "ui_menu.h"
#include "ui_nav.h"
#include "ui_text_input.h"
#include "../net/zai_client.h"
#include "../ui/ui_zen_theme.h"

#if defined(ESP_PLATFORM) && !defined(ZONHAND_SIM)
#include "esp_attr.h"
#endif
#ifndef EXT_RAM_BSS_ATTR
#define EXT_RAM_BSS_ATTR
#endif

#define AI_EXCERPT_MAX   4096
#define AI_REPLY_MAX     16384
#define AI_MAX_LINES     512
#define AI_LINES_PER_PG  11
#define AI_TEXT_W        (UI_LOCK_WIDTH - 96)
#define AI_BODY_PX       28

static EXT_RAM_BSS_ATTR char s_ai_prompt[AI_EXCERPT_MAX + 320];

typedef enum {
    AI_VIEW_MAIN = 0,
    AI_VIEW_ASK_KB,
    AI_VIEW_KEY_KB,
} ai_view_t;

typedef struct {
    size_t start;
    size_t len;
} ai_line_t;

static ai_view_t s_view = AI_VIEW_MAIN;
static EXT_RAM_BSS_ATTR char s_excerpt[AI_EXCERPT_MAX];
static EXT_RAM_BSS_ATTR char s_reply[AI_REPLY_MAX];
static char s_status[128];
static ai_line_t *s_lines = NULL;
static int s_line_count = 0;
static int s_page = 0;

/* Keyboard editing state */
static char s_kb_buf[256];
static ui_text_edit_t s_kb_edit;
static EpdRect s_kb_dirty;
static bool s_kb_layout = false;
static bool s_kb_settle = false;

static EpdRect kb_field_rect(void) {
    return (EpdRect){ 36, 260, UI_LOCK_WIDTH - 72, 82 };
}

bool app_ai_open_with_context(const char *excerpt) {
    if (!excerpt) {
        s_excerpt[0] = '\0';
        return true;
    }
    snprintf(s_excerpt, sizeof(s_excerpt), "%s", excerpt);
    return true;
}

/* ---- UTF-8 Word-Wrap Paginator ---- */
static size_t utf8_char_bytes(unsigned char c) {
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;
}

static void paginate_reply(const char *text) {
    if (!s_lines) {
        s_lines = (ai_line_t *)heap_caps_malloc(AI_MAX_LINES * sizeof(ai_line_t),
                                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!s_lines) s_lines = (ai_line_t *)malloc(AI_MAX_LINES * sizeof(ai_line_t));
    }
    s_line_count = 0;
    s_page = 0;
    if (!s_lines || !text || !text[0]) return;

    const size_t total = strlen(text);
    size_t pos = 0;
    char probe[256];

    while (pos < total && s_line_count < AI_MAX_LINES) {
        if (text[pos] == '\n') {
            s_lines[s_line_count++] = (ai_line_t){ .start = pos, .len = 0 };
            ++pos;
            continue;
        }
        size_t line_start = pos;
        size_t last_space = 0;
        size_t cur = pos;
        bool hit_nl = false;

        while (cur < total) {
            if (text[cur] == '\n') {
                hit_nl = true;
                break;
            }
            size_t cb = utf8_char_bytes((unsigned char)text[cur]);
            if (cur + cb > total) cb = total - cur;
            size_t cand_len = (cur + cb) - line_start;
            if (cand_len >= sizeof(probe) - 1) break;
            memcpy(probe, text + line_start, cand_len);
            probe[cand_len] = '\0';
            int w = ui_text_fixed_width_px(AI_BODY_PX, probe);
            if (w > AI_TEXT_W && cur > line_start) {
                break;
            }
            if (text[cur] == ' ' || text[cur] == '\t') {
                last_space = cur;
            }
            cur += cb;
        }

        size_t end = cur;
        if (!hit_nl && cur < total && last_space > line_start) {
            end = last_space;
        }
        s_lines[s_line_count++] = (ai_line_t){ .start = line_start, .len = end - line_start };
        pos = end;
        if (hit_nl && pos < total && text[pos] == '\n') {
            ++pos;
        } else {
            while (pos < total && (text[pos] == ' ' || text[pos] == '\t')) ++pos;
        }
    }
}

static void run_ai_prompt(const char *sys_prompt, const char *user_prompt) {
    char err_msg[128] = {0};
    zai_provider_t prov = zai_get_provider();
    if (!zai_has_api_key(prov)) {
        snprintf(s_status, sizeof(s_status), "Chưa có API key (%s) — nhấn [Key] để nhập",
                 zai_provider_name(prov));
        return;
    }
    s_status[0] = '\0';
    esp_err_t err = zai_ask(prov, sys_prompt, user_prompt,
                            s_reply, sizeof(s_reply), err_msg, sizeof(err_msg));
    if (err == ESP_OK) {
        paginate_reply(s_reply);
        snprintf(s_status, sizeof(s_status), "Đã nhận phản hồi từ %s", zai_provider_name(prov));
    } else {
        snprintf(s_status, sizeof(s_status), "%s", err_msg[0] ? err_msg : "Lỗi gọi AI");
    }
}

static void execute_preset(int preset_idx) {
    const char *sys = "Bạn là trợ lý đọc sách ngắn gọn, súc tích bằng tiếng Việt cho màn hình E-Ink.";
    const char *ctx_txt = s_excerpt[0] ? s_excerpt : "(Không có đoạn trích sách đi kèm)";

    if (preset_idx == 0) {
        snprintf(s_ai_prompt, sizeof(s_ai_prompt),
                 "Dịch đoạn văn sau sang Tiếng Việt tự nhiên, giữ nguyên văn phong:\n\n%s", ctx_txt);
    } else if (preset_idx == 1) {
        snprintf(s_ai_prompt, sizeof(s_ai_prompt),
                 "Giải thích ngắn gọn ý nghĩa, thuật ngữ và bối cảnh của đoạn sau:\n\n%s", ctx_txt);
    } else {
        snprintf(s_ai_prompt, sizeof(s_ai_prompt),
                 "Tóm tắt các ý chính của đoạn văn sau trong 3-5 gạch đầu dòng:\n\n%s", ctx_txt);
    }
    run_ai_prompt(sys, s_ai_prompt);
}

/* ---- Layout Geometry (AI Chat Bento) ---- */
static EpdRect provider_badge_rect(void) { return (EpdRect){ 406, 86, 146, 50 }; }
static EpdRect key_btn_rect(void)        { return (EpdRect){ 560, 86, 88, 50 }; }
static EpdRect action_btn_rect(int idx) {
    /* 2x2 pill grid below excerpt */
    int col = idx % 2;
    int row = idx / 2;
    int w = (UI_LOCK_WIDTH - 72 - 12) / 2;
    return (EpdRect){ 36 + col * (w + 12), 322 + row * 64, w, 54 };
}

/* ---- Rendering ---- */
static void ai_render(app_ctx_t *ctx, uint8_t *fb) {
    (void)ctx;
    ui_clear_page(fb);
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);

    if (s_view == AI_VIEW_ASK_KB || s_view == AI_VIEW_KEY_KB) {
        bool is_key = (s_view == AI_VIEW_KEY_KB);
        ui_text_vc(fb, 342, 107, 34, is_key ? "Nhập API Key" : "Hỏi Tự Do AI",
                   EPD_DRAW_ALIGN_CENTER, false);
        ui_zen_draw_pebble_badge(fb, (EpdRect){ 512, 84, 136, 48 }, "Gửi / Lưu", true);
        ui_zen_draw_hairline(fb, 36, 162, UI_LOCK_WIDTH - 72);

        const char *hint = is_key
            ? (zai_get_provider() == ZAI_PROVIDER_GROQ ? "Nhập Groq API Key (gsk_...):" : "Nhập Gemini API Key (AIza...):")
            : "Nhập câu hỏi về đoạn văn đang đọc:";
        ui_text(fb, 36, 206, 26, hint, EPD_DRAW_ALIGN_LEFT, false);
        ui_text_input_draw(fb, &s_kb_edit, kb_field_rect(), 30, is_key, NULL);
        ui_keyboard_draw(fb, UI_SYSTEM_KEYBOARD_TOP);
        ui_nav_draw(fb, -1);
        return;
    }

    /* Header */
    ui_draw_icon(fb, 128, 113, UI_ICON_SZ_MD, UI_ICON_TB_SPARKLES, UI_PRESS_INK);
    ui_text_fixed_vc(fb, 152, 113, UI_TYPE_TITLE - 4, "Trợ Lý AI", EPD_DRAW_ALIGN_LEFT, false);
    zai_provider_t prov = zai_get_provider();
    ui_press_draw_action_btn(fb, provider_badge_rect(),
                             prov == ZAI_PROVIDER_GROQ ? "GROQ" : "GEMINI", UI_PRESS_ICON_NONE, false);
    ui_press_draw_action_btn(fb, key_btn_rect(),
                             zai_has_api_key(prov) ? "Key✓" : "Key!",
                             UI_PRESS_ICON_NONE, !zai_has_api_key(prov));
    ui_press_draw_double_rule(fb, 36, 146, 612);

    /* Context Excerpt Folio */
    EpdRect ctx_box = { 36, 162, UI_LOCK_WIDTH - 72, 148 };
    ui_press_draw_folio_card(fb, ctx_box, UI_PRESS_WASH, UI_PRESS_BORDER);
    ui_text_fixed_ink_vc(fb, ctx_box.x + 18, ctx_box.y + 24, UI_TYPE_MICRO, "NGỮ CẢNH SÁCH",
                         EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    ui_press_draw_quote_glyph(fb, ctx_box.x + ctx_box.width - 42, ctx_box.y + 18, UI_PRESS_MUTED);
    if (s_excerpt[0]) {
        char preview[180];
        snprintf(preview, sizeof(preview), "%.179s", s_excerpt);
        for (size_t i = 0; preview[i]; ++i) {
            if (preview[i] == '\n' || preview[i] == '\r') preview[i] = ' ';
        }
        ui_text_box(fb, (EpdRect){ ctx_box.x + 18, ctx_box.y + 46, ctx_box.width - 36, 92 },
                    25, preview, EPD_DRAW_ALIGN_LEFT, false);
    } else {
        ui_text_fixed_ink_vc(fb, ctx_box.x + 18, ctx_box.y + 90, 24,
                             "Chưa có trích đoạn · Chọn [Hỏi tự do...]",
                             EPD_DRAW_ALIGN_LEFT, UI_PRESS_MUTED);
    }

    /* 4 Action Buttons */
    static const char *labels[4] = {
        "Dịch Tiếng Việt",
        "Giải thích",
        "Tóm tắt",
        "Hỏi tự do...",
    };
    for (int i = 0; i < 4; ++i) {
        ui_press_draw_action_btn(fb, action_btn_rect(i), labels[i], UI_PRESS_ICON_NONE, i == 3);
    }

    /* Reply Folio */
    EpdRect reply_box = { 36, 460, UI_LOCK_WIDTH - 72, 534 };
    ui_press_draw_folio_card(fb, reply_box, UI_PRESS_PAPER, UI_PRESS_BORDER);
    if (s_line_count > 0 && s_lines) {
        int pages = (s_line_count + AI_LINES_PER_PG - 1) / AI_LINES_PER_PG;
        if (s_page >= pages) s_page = pages - 1;
        if (s_page < 0) s_page = 0;
        int start_l = s_page * AI_LINES_PER_PG;
        char line_buf[256];
        for (int i = 0; i < AI_LINES_PER_PG; ++i) {
            int li = start_l + i;
            if (li >= s_line_count) break;
            size_t n = s_lines[li].len;
            if (n >= sizeof(line_buf)) n = sizeof(line_buf) - 1;
            memcpy(line_buf, s_reply + s_lines[li].start, n);
            line_buf[n] = '\0';
            if (line_buf[0]) {
                ui_text_fixed(fb, reply_box.x + 18, reply_box.y + 18 + i * 42,
                              AI_BODY_PX, line_buf, EPD_DRAW_ALIGN_LEFT, false);
            }
        }
        char pg_lbl[32];
        snprintf(pg_lbl, sizeof(pg_lbl), "Trang %d/%d", s_page + 1, pages);
        ui_pager_draw_at(fb, pg_lbl, s_page, pages, false, UI_PAGER_NONE, 1006);
    } else {
        ui_press_draw_diamond_mark(fb, 342, reply_box.y + 172, 9, UI_PRESS_CHARCOAL);
        ui_text_fixed_vc(fb, 342, reply_box.y + 228, 28,
                         "Chọn tác vụ để hỏi AI (Gemini / Groq)",
                         EPD_DRAW_ALIGN_CENTER, false);
        if (s_status[0]) {
            ui_text_box(fb, (EpdRect){ reply_box.x + 20, reply_box.y + 272, reply_box.width - 40, 84 },
                        25, s_status, EPD_DRAW_ALIGN_CENTER, false);
        }
    }

    if (s_status[0] && s_line_count > 0) {
        ui_text_box(fb, (EpdRect){ 44, reply_box.y + reply_box.height - 42, reply_box.width - 16, 36 },
                    22, s_status, EPD_DRAW_ALIGN_LEFT, false);
    }

    ui_nav_draw(fb, -1);
}

static bool ai_present(app_ctx_t *ctx, app_redraw_t redraw) {
    if (redraw != APP_REDRAW_AREA) return false;
    if (s_view != AI_VIEW_ASK_KB && s_view != AI_VIEW_KEY_KB) return false;
    if (s_kb_settle) {
        guard_draw_result(ctx->hl, update_display_area_full_with(ctx->hl, &E0470_WAVEFORM, MODE_GL16, s_kb_dirty));
        s_kb_settle = false;
        return true;
    }
    guard_draw_result(ctx->hl, update_display_area_diff_with(
        ctx->hl,
        s_kb_layout ? &E0470_WAVEFORM : &E0470_FOLLOW_WAVEFORM,
        s_kb_layout ? MODE_GL16 : MODE_DU,
        s_kb_dirty));
    return true;
}

static app_redraw_t kb_paint(app_ctx_t *ctx, bool force_field) {
    ui_keyboard_update_t u = ui_keyboard_update(ctx->fb, UI_SYSTEM_KEYBOARD_TOP,
                                                kb_field_rect(), 29,
                                                s_view == AI_VIEW_KEY_KB, NULL, force_field);
    s_kb_dirty = u.area;
    s_kb_layout = u.layout;
    s_kb_settle = u.settle;
    return u.area.width ? APP_REDRAW_AREA : APP_REDRAW_NONE;
}

static app_redraw_t commit_keyboard(void) {
    bool is_key = (s_view == AI_VIEW_KEY_KB);
    ui_keyboard_end();
    s_view = AI_VIEW_MAIN;
    if (is_key) {
        zai_provider_t prov = zai_get_provider();
        if (zai_set_api_key(prov, s_kb_buf) == ESP_OK) {
            snprintf(s_status, sizeof(s_status), "Đã lưu %s API Key", zai_provider_name(prov));
        } else {
            snprintf(s_status, sizeof(s_status), "Lưu API Key thất bại");
        }
    } else if (s_kb_buf[0]) {
        if (s_excerpt[0]) {
            snprintf(s_ai_prompt, sizeof(s_ai_prompt),
                     "Ngữ cảnh đoạn sách:\n%s\n\nCâu hỏi của người đọc:\n%s",
                     s_excerpt, s_kb_buf);
        } else {
            snprintf(s_ai_prompt, sizeof(s_ai_prompt), "%s", s_kb_buf);
        }
        run_ai_prompt("Bạn là trợ lý đọc sách thông minh, trả lời ngắn gọn bằng Tiếng Việt.", s_ai_prompt);
    }
    return APP_REDRAW_PAGE;
}

static void start_kb(ai_view_t target_view) {
    s_view = target_view;
    s_kb_buf[0] = '\0';
    ui_text_edit_init(&s_kb_edit, s_kb_buf, sizeof(s_kb_buf));
    ui_keyboard_begin(&s_kb_edit, target_view == AI_VIEW_KEY_KB);
}

static void ai_on_enter(app_ctx_t *ctx) {
    (void)ctx;
    s_view = AI_VIEW_MAIN;
    s_status[0] = '\0';
    ui_keyboard_end();
}

static void ai_on_exit(app_ctx_t *ctx) {
    (void)ctx;
    ui_keyboard_end();
    s_view = AI_VIEW_MAIN;
}

static app_redraw_t ai_on_tick(app_ctx_t *ctx) {
    if (s_view != AI_VIEW_ASK_KB && s_view != AI_VIEW_KEY_KB) return APP_REDRAW_NONE;
    bool held = ctx->touch && ctx->touch->touched;
    if (ui_keyboard_hold_tick(held, ctx->touch ? ctx->touch->x : 0,
                              ctx->touch ? ctx->touch->y : 0, ctx->now_ms) == UI_KEYBOARD_CHANGED) {
        return kb_paint(ctx, true);
    }
    if (ui_keyboard_idle_tick(held, ctx->now_ms) == UI_KEYBOARD_CHANGED) {
        return kb_paint(ctx, false);
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t ai_on_key(app_ctx_t *ctx, int key) {
    if (s_view == AI_VIEW_ASK_KB || s_view == AI_VIEW_KEY_KB) {
        ui_keyboard_end();
        s_view = AI_VIEW_MAIN;
        return APP_REDRAW_PAGE;
    }
    int pages = (s_line_count + AI_LINES_PER_PG - 1) / AI_LINES_PER_PG;
    if (key == UI_KEY_1 && s_page > 0) { --s_page; return APP_REDRAW_PAGE; }
    if (key == UI_KEY_3 && s_page + 1 < pages) { ++s_page; return APP_REDRAW_PAGE; }
    if (key == UI_KEY_2) { ctx->request_app = app_home_page(); return APP_REDRAW_NONE; }
    ctx->request_return = true;
    return APP_REDRAW_NONE;
}

static app_redraw_t ai_on_key_long(app_ctx_t *ctx, int key) {
    if (key == UI_KEY_2) return APP_REDRAW_FULL;
    if (key == UI_KEY_3) { ctx->request_menu = true; return APP_REDRAW_NONE; }
    return APP_REDRAW_NONE;
}

static app_redraw_t ai_on_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (!ev) return APP_REDRAW_NONE;

    if (s_view == AI_VIEW_ASK_KB || s_view == AI_VIEW_KEY_KB) {
        if (ev->type == UI_GESTURE_PRESS) {
            return ui_keyboard_press(ev->x0, ev->y0, UI_SYSTEM_KEYBOARD_TOP, ctx->now_ms)
                   ? kb_paint(ctx, false) : APP_REDRAW_NONE;
        }
        bool fb_rel = (ev->type != UI_GESTURE_LONG_PRESS) && ui_keyboard_release();
        if (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R) {
            bool pg = ui_keyboard_page(ev->type == UI_GESTURE_SWIPE_L ? 1 : -1);
            return (pg || fb_rel) ? kb_paint(ctx, false) : APP_REDRAW_NONE;
        }
        if (ev->type != UI_GESTURE_TAP) return fb_rel ? kb_paint(ctx, false) : APP_REDRAW_NONE;

        if (ev->y0 < 160 && ev->x0 < 150) {
            ui_keyboard_end();
            s_view = AI_VIEW_MAIN;
            return APP_REDRAW_PAGE;
        }
        if (ev->y0 < 160 && ev->x0 > 500) {
            return commit_keyboard();
        }
        if (ui_text_input_tap(&s_kb_edit, kb_field_rect(), 29,
                              s_view == AI_VIEW_KEY_KB, NULL, ev->x0, ev->y0)) {
            return kb_paint(ctx, true);
        }
        ui_keyboard_result_t r = ui_keyboard_tap(ev->x0, ev->y0, UI_SYSTEM_KEYBOARD_TOP,
                                                 esp_timer_get_time() / 1000);
        if (r == UI_KEYBOARD_DONE) return commit_keyboard();
        return (r == UI_KEYBOARD_CHANGED) ? kb_paint(ctx, false) : APP_REDRAW_NONE;
    }

    int pages = (s_line_count + AI_LINES_PER_PG - 1) / AI_LINES_PER_PG;
    if (ev->type == UI_GESTURE_SWIPE_L && s_page + 1 < pages) { ++s_page; return APP_REDRAW_PAGE; }
    if (ev->type == UI_GESTURE_SWIPE_R && s_page > 0) { --s_page; return APP_REDRAW_PAGE; }
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;

    if (ev->y0 < 156 && ev->x0 < 130) {
        ctx->request_return = true;
        return APP_REDRAW_NONE;
    }
    int nav_tab = ui_nav_hit(ev->x0, ev->y0);
    if (nav_tab >= 0) {
        ui_nav_request(ctx, nav_tab);
        return APP_REDRAW_NONE;
    }
    if (ui_rect_hit(provider_badge_rect(), ev->x0, ev->y0)) {
        zai_provider_t next = (zai_get_provider() == ZAI_PROVIDER_GEMINI)
                              ? ZAI_PROVIDER_GROQ : ZAI_PROVIDER_GEMINI;
        zai_set_provider(next);
        snprintf(s_status, sizeof(s_status), "Đã chuyển sang %s", zai_provider_name(next));
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(key_btn_rect(), ev->x0, ev->y0)) {
        start_kb(AI_VIEW_KEY_KB);
        return APP_REDRAW_PAGE;
    }
    for (int i = 0; i < 4; ++i) {
        if (ui_rect_hit(action_btn_rect(i), ev->x0, ev->y0)) {
            if (i == 3) {
                start_kb(AI_VIEW_ASK_KB);
            } else {
                execute_preset(i);
            }
            return APP_REDRAW_PAGE;
        }
    }
    int pact = ui_pager_hit_at(ev->x0, ev->y0, 1006);
    if (pact != UI_PAGER_NONE && pages > 0) {
        int np = ui_pager_target(pact, s_page, pages);
        if (np != s_page) { s_page = np; return APP_REDRAW_PAGE; }
    }
    return APP_REDRAW_NONE;
}

static bool ai_edge_back(app_ctx_t *ctx) {
    (void)ctx;
    return s_view == AI_VIEW_MAIN;
}

static bool ai_back_swipe_area(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    (void)ctx;
    return (s_view == AI_VIEW_ASK_KB || s_view == AI_VIEW_KEY_KB) &&
           ev && ev->y0 >= UI_SYSTEM_KEYBOARD_TOP;
}

const app_desc_t app_ai_assistant = {
    .title = "Trợ Lý AI",
    .detail = "Dịch, giải thích, tóm tắt (BYOK Gemini / Groq)",
    .enter_full = false,
    .binary_ui = false,
    .persistent_navigation = true,
    .owns_keys = true,
    .edge_back_enabled = ai_edge_back,
    .back_swipe_area = ai_back_swipe_area,
    .on_enter = ai_on_enter,
    .on_exit = ai_on_exit,
    .on_tick = ai_on_tick,
    .render = ai_render,
    .present = ai_present,
    .on_gesture = ai_on_gesture,
    .on_key = ai_on_key,
    .on_key_long = ai_on_key_long,
};
