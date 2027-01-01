/* Linux, SDL 2 (1, 2, 2 Turbo and X): what lies under SDL's window, for slug_vk_linux.h. By itself, for Xlib's macros.
 */
#include <SDL.h>
#include <SDL_syswm.h>

int slug_wm(void *sdl, void **display, void **surface, unsigned long *window) { /* 0: not known, 1: Xlib, 2: Wayland, 3: Android */
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (!sdl || !SDL_GetWindowWMInfo((SDL_Window *)sdl, &info)) return 0;
#ifdef SDL_VIDEO_DRIVER_ANDROID
    if (info.subsystem == SDL_SYSWM_ANDROID) {
        *surface = info.info.android.window;
        return 3;
    }
#endif
#ifdef SDL_VIDEO_DRIVER_X11
    if (info.subsystem == SDL_SYSWM_X11) {
        *display = info.info.x11.display;
        *window = info.info.x11.window;
        return 1;
    }
#endif
#ifdef SDL_VIDEO_DRIVER_WAYLAND
    if (info.subsystem == SDL_SYSWM_WAYLAND) {
        *display = info.info.wl.display;
        *surface = info.info.wl.surface;
        return 2;
    }
#endif
    return 0;
}
