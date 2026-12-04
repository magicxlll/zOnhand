/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "z_display_profile.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    Z_PORT_OK = 0,
    Z_PORT_ERR_INVALID = -1,
    Z_PORT_ERR_TIMEOUT = -2,
    Z_PORT_ERR_UNSUPPORTED = -3,
} z_port_status_t;

typedef struct {
    int width_px;
    int height_px;
    uint32_t stride_bytes;
    z_pixel_format_t native_format;
    bool supports_partial;
    bool supports_2bpp;
    int col_align_px;
} z_display_caps_t;

typedef struct {
    uint8_t *pixels;
    uint32_t width_px;
    uint32_t height_px;
    uint32_t stride_bytes;
    z_pixel_format_t format;
    z_rect_t dirty;
} z_display_frame_t;

typedef struct {
    uint32_t full_refreshes;
    uint32_t partial_refreshes;
    uint32_t gray_refreshes;
    uint32_t total_frames_submitted;
    uint32_t sleep_calls;
    uint32_t wake_calls;
    z_rect_t last_dirty;
    z_refresh_mode_t last_mode;
} z_mock_display_stats_t;

typedef struct z_display_port_s z_display_port_t;

struct z_display_port_s {
    void *ctx;
    z_display_caps_t (*capabilities)(const z_display_port_t *port);
    z_port_status_t (*begin_frame)(z_display_port_t *port, z_rect_t dirty, z_refresh_mode_t mode);
    z_port_status_t (*submit_frame)(z_display_port_t *port, const z_display_frame_t *frame, z_refresh_mode_t mode);
    z_port_status_t (*wait_ready)(z_display_port_t *port, uint32_t timeout_ms);
    z_port_status_t (*sleep_panel)(z_display_port_t *port);
    z_port_status_t (*wake_panel)(z_display_port_t *port);
};

/* Bind EPDiy target/sim high-level framebuffer & display presenter */
void z_display_port_epdiy_init(z_display_port_t *port, void *epd_hl_state, uint8_t *epd_fb);

/* Initialize MockEpdiyDisplay for unit/visual host tests (uses caller buffer: 684*1216/2 bytes) */
void z_display_port_mock_init(z_display_port_t *port, uint8_t *mock_4bpp_fb, size_t fb_bytes);
const z_mock_display_stats_t *z_display_port_mock_stats(const z_display_port_t *port);
void z_display_port_mock_reset_stats(z_display_port_t *port);

/* Convert packed 1bpp MSB-first buffer (1=white,0=black) into 4bpp EPDiy rotated fb inside dirty rect */
void z_display_blit_1bpp_to_4bpp_port(uint8_t *dst_4bpp_fb, int dst_w, int dst_h,
                                       const uint8_t *src_1bpp, int src_w, int src_h,
                                       int src_stride, z_rect_t dirty, int rotation);

#ifdef __cplusplus
}
#endif
