#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Connect to Node web-bridge IPC server on 127.0.0.1:<port> and register audio callback. */
bool sim_web_bridge_init(int port);

/** Poll incoming commands from web clients (touch, hardware keys, Wi-Fi, frontlight, etc.). */
void sim_web_bridge_poll(void);

/** Compress and send an 8-bit grayscale E-Ink framebuffer + device metadata over IPC. */
void sim_web_bridge_push_frame(const uint8_t *gray, int width, int height);

/** Send JSON state snapshot over IPC if state changed (or when forced). */
void sim_web_bridge_push_state(bool force);

/** Return true once after an explicit refresh/file_added command requested a full frame push. */
bool sim_web_bridge_take_force_frame(void);

void sim_web_bridge_shutdown(void);

#ifdef __cplusplus
}
#endif
