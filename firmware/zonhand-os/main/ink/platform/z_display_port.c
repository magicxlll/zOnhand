/* SPDX-License-Identifier: Apache-2.0 */
#include "z_display_port.h"

#include <string.h>

#ifndef ZONHAND_INK_HOST_TEST
#include "display.h"
#include "display_main_waveform.h"
#include "epd_highlevel.h"
#include "epdiy.h"
#endif

typedef struct {
    void *hl;
    uint8_t *fb;
    bool asleep;
} z_epdiy_ctx_t;

typedef struct {
    uint8_t *fb;
    size_t fb_bytes;
    bool asleep;
    z_mock_display_stats_t stats;
} z_mock_ctx_t;

static z_epdiy_ctx_t s_epdiy_ctx;
static z_mock_ctx_t s_mock_ctx;

void z_display_blit_1bpp_to_4bpp_port(uint8_t *dst_4bpp_fb, int dst_w, int dst_h,
                                       const uint8_t *src_1bpp, int src_w, int src_h,
                                       int src_stride, z_rect_t dirty, int rotation) {
    if (!dst_4bpp_fb || !src_1bpp || dst_w <= 0 || dst_h <= 0) return;
    z_rect_t cl = z_rect_clamp(dirty, src_w, src_h);
    if (cl.w <= 0 || cl.h <= 0) return;
    const int phys_w = 1216;
    const int phys_h = 684;
    const int phys_stride = phys_w / 2;

    for (int y = cl.y; y < cl.y + cl.h; ++y) {
        const uint8_t *srow = src_1bpp + y * src_stride;
        for (int x = cl.x; x < cl.x + cl.w; ++x) {
            uint8_t bit = (srow[x >> 3] >> (7 - (x & 7))) & 1u;
            uint8_t nib = bit ? 0x0Fu : 0x00u;
            int px = x, py = y;
            if (rotation == 1) { /* PORTRAIT */
                px = phys_w - y - 1;
                py = x;
            } else if (rotation == 3) { /* INVERTED_PORTRAIT */
                px = y;
                py = phys_h - x - 1;
            } else if (rotation == 2) { /* INVERTED_LANDSCAPE */
                px = phys_w - x - 1;
                py = phys_h - y - 1;
            }
            if ((unsigned)px >= (unsigned)phys_w || (unsigned)py >= (unsigned)phys_h) continue;
            uint8_t *out = dst_4bpp_fb + py * phys_stride + (px >> 1);
            if (px & 1) *out = (uint8_t)((*out & 0x0Fu) | (nib << 4));
            else *out = (uint8_t)((*out & 0xF0u) | nib);
        }
    }
}

static z_display_caps_t epdiy_caps(const z_display_port_t *port) {
    (void)port;
    z_display_profile_t p = z_target_display_profile();
    return (z_display_caps_t){
        .width_px = p.width_px,
        .height_px = p.height_px,
        .stride_bytes = 608u, /* physical 1216px / 2 nibbles */
        .native_format = Z_PIXEL_4BPP_EPDIY,
        .supports_partial = true,
        .supports_2bpp = p.supports_2bpp,
        .col_align_px = p.col_align_px,
    };
}

static z_port_status_t epdiy_begin(z_display_port_t *port, z_rect_t dirty, z_refresh_mode_t mode) {
    (void)dirty;
    (void)mode;
    if (!port || !port->ctx) return Z_PORT_ERR_INVALID;
    return Z_PORT_OK;
}

static z_port_status_t epdiy_submit(z_display_port_t *port, const z_display_frame_t *frame, z_refresh_mode_t mode) {
    if (!port || !port->ctx || !frame || !frame->pixels) return Z_PORT_ERR_INVALID;
#ifdef ZONHAND_INK_HOST_TEST
    (void)mode;
    return Z_PORT_OK;
#else
    z_epdiy_ctx_t *c = (z_epdiy_ctx_t *)port->ctx;
    EpdiyHighlevelState *hl = (EpdiyHighlevelState *)c->hl;
    uint8_t *target_fb = c->fb ? c->fb : (hl ? epd_hl_get_framebuffer(hl) : NULL);
    if (!target_fb) return Z_PORT_ERR_INVALID;

    if (frame->format == Z_PIXEL_1BPP_MONO) {
        z_display_blit_1bpp_to_4bpp_port(
            target_fb, 684, 1216, frame->pixels, (int)frame->width_px, (int)frame->height_px,
            (int)frame->stride_bytes, frame->dirty, (int)epd_get_rotation());
    } else if (frame->format == Z_PIXEL_4BPP_EPDIY && frame->pixels != target_fb) {
        size_t fb_sz = (size_t)epd_width() * (size_t)epd_height() / 2u;
        memcpy(target_fb, frame->pixels, fb_sz);
    }

    if (!hl) return Z_PORT_OK;
    EpdRect area = {frame->dirty.x, frame->dirty.y, frame->dirty.w, frame->dirty.h};
    if (area.width <= 0 || area.height <= 0) area = epd_full_screen();
    if (mode == Z_REFRESH_FULL_GC16) {
        update_display_full(hl);
    } else if (mode == Z_REFRESH_PARTIAL_DU) {
        update_display_area_diff_with(hl, display_main_bw_waveform(), MODE_DU, area);
    } else {
        update_display_area_with(hl, display_main_normal_waveform(), MODE_GL16, area);
    }
    return Z_PORT_OK;
#endif
}

static z_port_status_t epdiy_wait(z_display_port_t *port, uint32_t timeout_ms) {
    (void)port; (void)timeout_ms;
    return Z_PORT_OK;
}

static z_port_status_t epdiy_sleep(z_display_port_t *port) {
    if (!port || !port->ctx) return Z_PORT_ERR_INVALID;
    z_epdiy_ctx_t *c = (z_epdiy_ctx_t *)port->ctx;
    c->asleep = true;
#ifndef ZONHAND_INK_HOST_TEST
    epd_poweroff();
#endif
    return Z_PORT_OK;
}

static z_port_status_t epdiy_wake(z_display_port_t *port) {
    if (!port || !port->ctx) return Z_PORT_ERR_INVALID;
    z_epdiy_ctx_t *c = (z_epdiy_ctx_t *)port->ctx;
    c->asleep = false;
#ifndef ZONHAND_INK_HOST_TEST
    epd_poweron();
#endif
    return Z_PORT_OK;
}

void z_display_port_epdiy_init(z_display_port_t *port, void *epd_hl_state, uint8_t *epd_fb) {
    if (!port) return;
    memset(&s_epdiy_ctx, 0, sizeof(s_epdiy_ctx));
    s_epdiy_ctx.hl = epd_hl_state;
    s_epdiy_ctx.fb = epd_fb;
    port->ctx = &s_epdiy_ctx;
    port->capabilities = epdiy_caps;
    port->begin_frame = epdiy_begin;
    port->submit_frame = epdiy_submit;
    port->wait_ready = epdiy_wait;
    port->sleep_panel = epdiy_sleep;
    port->wake_panel = epdiy_wake;
}

static z_display_caps_t mock_caps(const z_display_port_t *port) {
    (void)port;
    z_display_profile_t p = z_target_display_profile();
    return (z_display_caps_t){
        .width_px = p.width_px,
        .height_px = p.height_px,
        .stride_bytes = (uint32_t)(p.width_px / 2),
        .native_format = Z_PIXEL_4BPP_EPDIY,
        .supports_partial = true,
        .supports_2bpp = false,
        .col_align_px = p.col_align_px,
    };
}

static z_port_status_t mock_begin(z_display_port_t *port, z_rect_t dirty, z_refresh_mode_t mode) {
    if (!port || !port->ctx) return Z_PORT_ERR_INVALID;
    z_mock_ctx_t *c = (z_mock_ctx_t *)port->ctx;
    c->stats.last_dirty = dirty;
    c->stats.last_mode = mode;
    return Z_PORT_OK;
}

static z_port_status_t mock_submit(z_display_port_t *port, const z_display_frame_t *frame, z_refresh_mode_t mode) {
    if (!port || !port->ctx || !frame || !frame->pixels) return Z_PORT_ERR_INVALID;
    z_mock_ctx_t *c = (z_mock_ctx_t *)port->ctx;
    if (frame->format == Z_PIXEL_1BPP_MONO && c->fb && c->fb_bytes >= (size_t)(684 * 1216 / 2)) {
        z_rect_t cl = z_rect_clamp(frame->dirty, 684, 1216);
        for (int y = cl.y; y < cl.y + cl.h; ++y) {
            const uint8_t *srow = frame->pixels + y * frame->stride_bytes;
            uint8_t *drow = c->fb + y * (684 / 2);
            for (int x = cl.x; x < cl.x + cl.w; ++x) {
                uint8_t bit = (srow[x >> 3] >> (7 - (x & 7))) & 1u;
                uint8_t nib = bit ? 0x0Fu : 0x00u;
                if (x & 1) drow[x >> 1] = (uint8_t)((drow[x >> 1] & 0x0Fu) | (nib << 4));
                else drow[x >> 1] = (uint8_t)((drow[x >> 1] & 0xF0u) | nib);
            }
        }
    } else if (frame->format == Z_PIXEL_4BPP_EPDIY && c->fb && frame->pixels != c->fb) {
        size_t copy_n = c->fb_bytes;
        if (frame->stride_bytes * frame->height_px < copy_n) {
            copy_n = frame->stride_bytes * frame->height_px;
        }
        memcpy(c->fb, frame->pixels, copy_n);
    }
    c->stats.total_frames_submitted++;
    c->stats.last_dirty = frame->dirty;
    c->stats.last_mode = mode;
    if (mode == Z_REFRESH_FULL_GC16) c->stats.full_refreshes++;
    else if (mode == Z_REFRESH_PARTIAL_DU) c->stats.partial_refreshes++;
    else c->stats.gray_refreshes++;
    return Z_PORT_OK;
}

static z_port_status_t mock_wait(z_display_port_t *port, uint32_t timeout_ms) {
    (void)port; (void)timeout_ms;
    return Z_PORT_OK;
}

static z_port_status_t mock_sleep(z_display_port_t *port) {
    if (!port || !port->ctx) return Z_PORT_ERR_INVALID;
    z_mock_ctx_t *c = (z_mock_ctx_t *)port->ctx;
    c->asleep = true;
    c->stats.sleep_calls++;
    return Z_PORT_OK;
}

static z_port_status_t mock_wake(z_display_port_t *port) {
    if (!port || !port->ctx) return Z_PORT_ERR_INVALID;
    z_mock_ctx_t *c = (z_mock_ctx_t *)port->ctx;
    c->asleep = false;
    c->stats.wake_calls++;
    return Z_PORT_OK;
}

void z_display_port_mock_init(z_display_port_t *port, uint8_t *mock_4bpp_fb, size_t fb_bytes) {
    if (!port) return;
    memset(&s_mock_ctx, 0, sizeof(s_mock_ctx));
    s_mock_ctx.fb = mock_4bpp_fb;
    s_mock_ctx.fb_bytes = fb_bytes;
    if (mock_4bpp_fb && fb_bytes > 0) memset(mock_4bpp_fb, 0xFF, fb_bytes);
    port->ctx = &s_mock_ctx;
    port->capabilities = mock_caps;
    port->begin_frame = mock_begin;
    port->submit_frame = mock_submit;
    port->wait_ready = mock_wait;
    port->sleep_panel = mock_sleep;
    port->wake_panel = mock_wake;
}

const z_mock_display_stats_t *z_display_port_mock_stats(const z_display_port_t *port) {
    if (!port || port->submit_frame != mock_submit) return NULL;
    return &((const z_mock_ctx_t *)port->ctx)->stats;
}

void z_display_port_mock_reset_stats(z_display_port_t *port) {
    if (!port || port->submit_frame != mock_submit) return;
    memset(&((z_mock_ctx_t *)port->ctx)->stats, 0, sizeof(z_mock_display_stats_t));
}
