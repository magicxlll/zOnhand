#pragma once
#include <SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

// Lock the macOS window aspect ratio using native Cocoa APIs
void sim_cocoa_lock_aspect_ratio(SDL_Window *window, int aspect_w, int aspect_h);

#ifdef __cplusplus
}
#endif
