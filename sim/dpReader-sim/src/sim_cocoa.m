#include "sim_cocoa.h"
#include <SDL_syswm.h>
#import <Cocoa/Cocoa.h>

void sim_cocoa_lock_aspect_ratio(SDL_Window *window, int aspect_w, int aspect_h) {
    if (!window) return;
    SDL_SysWMinfo wmInfo;
    SDL_VERSION(&wmInfo.version);
    if (SDL_GetWindowWMInfo(window, &wmInfo)) {
        NSWindow *nswin = wmInfo.info.cocoa.window;
        if (nswin) {
            NSSize ratio = NSMakeSize((CGFloat)aspect_w, (CGFloat)aspect_h);
            [nswin setContentAspectRatio:ratio];
            [nswin setAspectRatio:ratio];
            printf("[Sim Cocoa] Native window aspect ratio locked to %d:%d (71mm x 122mm)\n",
                   aspect_w, aspect_h);
        }
    }
}
