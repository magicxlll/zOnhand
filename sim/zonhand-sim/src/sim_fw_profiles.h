#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <SDL2/SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    FW_PROFILE_DPREADER = 0,
    FW_PROFILE_RICKY_OS,
    FW_PROFILE_CROSSLINK,
    FW_PROFILE_CROSSPINK_PIXEL,
    FW_PROFILE_INKBOOT,
    FW_PROFILE_KIIKO,
    FW_PROFILE_PAGEREST
} fw_profile_t;

fw_profile_t sim_fw_profile_detect(const char *name, const char *path);
const char* sim_fw_profile_name(fw_profile_t prof);
void sim_fw_profile_run(fw_profile_t prof, uint8_t *fb, SDL_Renderer *renderer, SDL_Window *win, SDL_Texture *tex);

#ifdef __cplusplus
}
#endif
