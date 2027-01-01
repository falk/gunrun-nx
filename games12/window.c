/* From neogeorecomp by sp00nznet and Danilo P. da Silva's version of it (MIT). Modified by deaconblue5 for GunRun, December 2026. */
/*
 * window_sdl.c — the SDL2 window: presentation, sound, keyboard, gamepads,
 * frame pacing, and the pause menu with the player's settings.
 * Only built when SDL2 is found; see platform.c for the headless stubs.
 *
 * Default keys: player 1 arrows and Z/X/C/V = A/B/C/D, 1 = start,
 * 3 = select; player 2 R/F/D/G and A/S/Q/W, 2 = start, 4 = select
 * (MAME's layout); 5/6 = coin 1/2, 9 = service, F2 = test switch.
 * Esc, or a gamepad's Guide button, opens the menu.
 *
 * Gamepads: the first connected plays player 1, the second player 2.
 * D-pad or left stick move; the face buttons South/East/West/North
 * (Xbox A/B/X/Y) are A/B/C/D, Start is start, Back is select.
 *
 * Settings live in SDL's per-user folder for the game (on macOS,
 * ~/Library/Application Support/neogeorecomp/<game>/settings.ini). Only
 * the window reads them; headless runs stay the same on every machine.
 */
#include "ng_internal.h"
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font8x8_basic.h"
#include "steam_pad.h"
#include "../shared/slug_winsize.h"
#include "../shared/slug_crt.h"

static SDL_Window *s_win;
static SDL_Renderer *s_ren;
static SDL_Texture *s_tex;
static uint64_t s_next_tick;
static SDL_AudioDeviceID s_audio;
static SDL_GameController *s_pad[2];
static int s_reset;

#include "slug_training.h"
void lag_lost(void);
static int slug_key_taken(SDL_Scancode k);
static int slug_key_bound(SDL_Scancode k);
static int slug_hot(int bind, SDL_Scancode k);
static int slug_hot_held(int bind, const Uint8 *k);
static void slug_blit(const uint32_t *px, int w, int h, SDL_Rect dst, int blend);
static int s_overlay;
static int t_chord(void);
/* ---- settings ---- */

enum { K_UP, K_DOWN, K_LEFT, K_RIGHT, K_A, K_B, K_C, K_D, K_START, K_SELECT, NKEYS };
static const char *const k_key_names[NKEYS] = {"up", "down", "left", "right", "a", "b", "c", "d", "start", "select"};
static const char *const k_key_labels[NKEYS] = {"Up", "Down", "Left", "Right", "A", "B", "C", "D", "Start", "Select"};
static const SDL_Scancode k_default_keys[2][NKEYS] = {
    {SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
     SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_C, SDL_SCANCODE_V, SDL_SCANCODE_1, SDL_SCANCODE_3},
    {SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D,
     SDL_SCANCODE_G, SDL_SCANCODE_H, SDL_SCANCODE_J, SDL_SCANCODE_K, SDL_SCANCODE_2, SDL_SCANCODE_6},
};

static struct {
    int volume;         /* percent, in steps of 10 */
    int fullscreen, scanlines;
    int width;          /* the output width for the next start; 0 = the game's default */
    SDL_Scancode keys[2][NKEYS];
} s_set;
static char s_set_path[1024];
static int s_set_loaded;

static void settings_defaults(void) {
    s_set.volume = 100;
    s_set.fullscreen = 1;
    s_set.scanlines = 0;
    s_set.width = 0;
    memcpy(s_set.keys, k_default_keys, sizeof(s_set.keys));
}

// The launcher says whether it is full screen.
static void slug_full(void) {
    int a, b, c, d;
    const char *e = getenv("SLUG_SETUP");
    if (e && sscanf(e, "%d%d%d%d", &a, &b, &c, &d) == 4) s_set.fullscreen = d;
}
int window_settings_load(const char *game) {
    settings_defaults();
    s_set_loaded = 1;
    {
        const char *e = getenv("SLUG_SETTINGS");
        snprintf(s_set_path, sizeof s_set_path, "%s", e ? e : "settings.ini");
    }
    FILE *f = fopen(s_set_path, "r");
    if (!f) {
        slug_full();
        return 0;
    }
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char *val = eq + 1;
        val[strcspn(val, "\r\n")] = 0;
        if (!strcmp(line, "volume")) s_set.volume = atoi(val) < 0 ? 0 : atoi(val) > 100 ? 100 : atoi(val);
        else if (!strcmp(line, "fullscreen")) s_set.fullscreen = atoi(val) != 0;
        else if (!strcmp(line, "scanlines")) s_set.scanlines = atoi(val) != 0;
        else if (!strcmp(line, "opt_in_width")) s_set.width = atoi(val);
        else
            for (int p = 0; p < 2; p++)
                for (int k = 0; k < NKEYS; k++) {
                    char name[32];
                    snprintf(name, sizeof(name), "p%d_%s", p + 1, k_key_names[k]);
                    SDL_Scancode sc = SDL_GetScancodeFromName(val);
                    if (!strcmp(line, name) && (sc != SDL_SCANCODE_UNKNOWN || !strcmp(val, "none")))
                        s_set.keys[p][k] = sc;
                }
    }
    fclose(f);
    slug_full();
    return s_set.width;
}

static void settings_save(void) {
    if (!s_set_path[0]) return;
    FILE *f = fopen(s_set_path, "w");
    if (!f) { fprintf(stderr, "warning: cannot write %s\n", s_set_path); return; }
    fprintf(f, "volume=%d\nfullscreen=%d\nscanlines=%d\nopt_in_width=%d\n",
            s_set.volume, s_set.fullscreen, s_set.scanlines, s_set.width);
    for (int p = 0; p < 2; p++)
        for (int k = 0; k < NKEYS; k++)
            fprintf(f, "p%d_%s=%s\n", p + 1, k_key_names[k],
                s_set.keys[p][k] ? SDL_GetScancodeName(s_set.keys[p][k]) : "none");
    fclose(f);
}

int window_take_reset(void) {
    int r = s_reset;
    s_reset = 0;
    return r;
}

// The shaders (slug_shade.h, the same code as in 3, 4 and 5). With one, the window is an OpenGL one and SDL's renderer
// is not there. With none, or when it can't be drawn, everything works without them.
#include "slug_shade.h"
// Drawn through a shader now. 2: in HDR, with or without one. 3: by Vulkan, in a plain window instead of an OpenGL
// one.
static int s_gl;
// For how many more pictures the reason why there is no shader is shown over the game (ten seconds, as in 3, 4 and 5).
static int s_shade_say;
static SDL_Texture *s_menu_tex; // These belong to menu_show and the renderer, which may go
static uint32_t s_menu_fb[NG_MAX_SCREEN_W * NG_SCREEN_H];
static SDL_Texture *s_layer_tex, *s_words_tex; // The border and the FPS counter, which belong to the renderer
static int s_layer_w, s_layer_h, s_words_w, s_words_h;
static void box(int x, int y, int w, int h, uint32_t c);
static void text(int x, int y, const char *s, uint32_t color);

// The window's size in pixels.
static void window_pixels(int *w, int *h) {
    if (s_gl)
        SDL_GL_GetDrawableSize(s_win, w, h);
    else
        SDL_GetRendererOutputSize(s_ren, w, h);
}

// A picture laid over the renderer's, stretched to `at`.
static void lay(
    SDL_Texture **tex, int *tw, int *th, const uint32_t *px, int w, int h, int changed, const SDL_Rect *at, int from,
    int to) { /* from, to: the rows that changed */
    if (!px) return;
    if (!*tex || *tw != w || *th != h) {
        if (*tex) SDL_DestroyTexture(*tex);
        *tex = SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
        if (!*tex) return;
        SDL_SetTextureBlendMode(*tex, SDL_BLENDMODE_BLEND);
        *tw = w;
        *th = h;
        changed = 1, from = 0, to = h;
    }
    const SDL_Rect rows = {0, from, w, to - from};
    if (changed && to > from) SDL_UpdateTexture(*tex, &rows, px + (size_t)from * w, w * 4);
    SDL_RenderCopy(s_ren, *tex, NULL, at);
}

// A window that is full screen on the CRT, or for tests as large as it
static SDL_Window *crt_window(const char *title) {
    int x, y, w, h;
    slug_crt_screen(&x, &y, &w, &h);
#ifdef SLUG_TEST
    return SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, 0);
#endif
    return SDL_CreateWindow(title, x, y, w, h, SDL_WINDOW_FULLSCREEN_DESKTOP);
}
#ifdef SLUG_TEST // SLUG_CRT_SHOT=N:FILE.bmp: the window as it is at the Nth picture
static void crt_shot(void) {
    static int count;
    const char *shot = getenv("SLUG_CRT_SHOT"), *file = shot ? strchr(shot, ':') : NULL;
    if (!file || ++count != atoi(shot)) return;
    int w, h;
    SDL_GetRendererOutputSize(s_ren, &w, &h);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    SDL_RenderReadPixels(s_ren, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch);
    SDL_SaveBMP(s, file + 1);
    SDL_FreeSurface(s);
}
#else
#define crt_shot() ((void)0)
#endif
static int s_crt_pace; // The CRT sets the pace: present() waits for its refresh

// Draws the FPS counter and the border over the game's picture when there is no shader. With one, slug_shade.cpp does
// it.
static void display_draw(const SDL_Rect *at, int ow, int oh, int menu) {
    int w = 0, h = 0, changed = 0;
    const uint32_t *px = menu ? NULL : display_words(display_width(), &w, &h, &changed);
    lay(&s_words_tex, &s_words_w, &s_words_h, px, w, h, changed, at, display_from, display_to);
    px = display_layer(at, ow, oh, menu, &changed);
    lay(&s_layer_tex, &s_layer_w, &s_layer_h, px, ow, oh, changed, NULL, 0, oh);
}

// Writes to the log what draws the picture.
#ifdef __linux__
static void screen_say(SDL_Renderer *ren) {
    SDL_RendererInfo is;
    fprintf(stderr, "screen: by %s, drawn by SDL's renderer %s\n", SDL_GetCurrentVideoDriver(),
        ren && !SDL_GetRendererInfo(ren, &is) ? is.name : "(none)");
}
#endif
#ifdef __ANDROID__
// SDL 2 gives every window there to OpenGL, and Vulkan can't show HDR in such a one.
static void window_for_hdr(int hdr) { SDL_SetHint(SDL_HINT_VIDEO_EXTERNAL_CONTEXT, hdr ? "1" : "0"); }
#else
#define window_for_hdr(hdr) ((void)0)
#endif
// The game starts with a shader chosen: its window is made for it at once. Returns 0 if it has to do without one.
static int shade_start(const char *title, int full) {
    window_settings_load(NULL); // Read again when the game starts
    // The choice of the old row belongs to the Shader row now.
    if (s_set.scanlines && shade_lines()) {
        s_set.scanlines = 0;
        settings_save();
    }
    // HDR appears twice for a preset only OpenGL can draw. If HDR is refused, it goes on without it. Without Vulkan,
    // it uses OpenGL.
    int wide = 1280, high = 800;
    slug_winsize_read(&wide, &high);
    for (int kind = shade_wanted(), was = 0, n = 0; kind && (kind != was || (kind == 2 && n < 2));
        was = kind, kind = shade_wanted(), n++) {
        shade_attributes(kind == 1);
        window_for_hdr(kind == 2);
        s_win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, wide, high,
            (full ? SDL_WINDOW_FULLSCREEN_DESKTOP : SDL_WINDOW_RESIZABLE) | (kind == 1 ? SDL_WINDOW_OPENGL : 0));
        window_for_hdr(0);
        if (s_win && shade_open(s_win, kind == 2) && shade_load(0)) return s_gl = kind;
        shade_close();
        if (s_win) SDL_DestroyWindow(s_win);
        s_win = NULL;
        shade_attributes(0);
    }
    if (*shade_problem()) s_shade_say = 600;
    return 0;
}

#ifdef __ANDROID__
// SDL has one window at a time there, so the old one goes first. By gl: for a shader (1, OpenGL ES), for HDR (2).
// Without either, or if it can't be had (then 0 comes back): SDL's renderer.
static int shade_window(int gl) {
    const Uint32 full = SDL_GetWindowFlags(s_win) & SDL_WINDOW_FULLSCREEN_DESKTOP;
    SDL_Texture **const all[] = {&s_menu_tex, &s_layer_tex, &s_words_tex, &s_tex};
    shade_close();
    for (int i = 0; i < 4; i++) {
        if (*all[i]) SDL_DestroyTexture(*all[i]);
        *all[i] = NULL;
    }
    if (s_ren) SDL_DestroyRenderer(s_ren);
    s_ren = NULL;
    for (s_gl = gl;; s_gl = 0) {
        if (s_win) SDL_DestroyWindow(s_win);
        shade_attributes(s_gl == 1);
        window_for_hdr(s_gl == 2);
        s_win = SDL_CreateWindow("GunRun", 0, 0, 1280, 800,
            (full ? full : SDL_WINDOW_RESIZABLE) | (s_gl == 1 ? SDL_WINDOW_OPENGL : 0));
        window_for_hdr(0);
        if (!s_gl) break;
        const int fine = s_win && shade_open(s_win, s_gl == 2) && shade_load(0);
        shade_attributes(0);
        if (fine) return 1;
        shade_close();
    }
    if (s_win) s_ren = SDL_CreateRenderer(s_win, -1, SDL_RENDERER_ACCELERATED);
    if (s_win && !s_ren) s_ren = SDL_CreateRenderer(s_win, -1, SDL_RENDERER_SOFTWARE);
    if (s_ren)
        s_tex =
            SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, ng_screen_w, NG_SCREEN_H);
    return s_tex != NULL && !gl;
}
#else
// Puts another window in this one's place: for a shader (gl 1, or 3 by Vulkan), for HDR (2) or for SDL's renderer (0).
// The old one goes when the new one works.
static int shade_window(int gl) {
    const Uint32 was = SDL_GetWindowFlags(s_win), full = was & SDL_WINDOW_FULLSCREEN_DESKTOP;
    int x, y, w = 1280, h = 800;
    const int d = SDL_GetWindowDisplayIndex(s_win);
    x = y = SDL_WINDOWPOS_CENTERED_DISPLAY(d < 0 ? 0 : d);
    if (!full) {
        SDL_GetWindowPosition(s_win, &x, &y);
        SDL_GetWindowSize(s_win, &w, &h);
    }
    if (!gl) shade_close();
    shade_attributes(gl == 1);
    SDL_Window *made = SDL_CreateWindow(SDL_GetWindowTitle(s_win), x, y, w, h,
        full | (was & (SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | SDL_WINDOW_MAXIMIZED)) |
            (gl == 1 ? SDL_WINDOW_OPENGL : 0));
    SDL_Renderer *ren = NULL;
    SDL_Texture *tex = NULL;
    int fine = made != NULL;
    if (fine && gl) {
        fine = shade_open(made, gl == 2) && shade_load(0);
        if (!fine) shade_close();
    } else if (fine) {
        ren = SDL_CreateRenderer(made, -1, SDL_RENDERER_ACCELERATED);
        if (!ren) ren = SDL_CreateRenderer(made, -1, SDL_RENDERER_SOFTWARE);
        if (ren)
            tex =
                SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, ng_screen_w, NG_SCREEN_H);
        fine = tex != NULL;
#ifdef __linux__
        if (fine) screen_say(ren);
#endif
    }
    if (gl) shade_attributes(0);
    if (!fine) {
        if (ren) SDL_DestroyRenderer(ren);
        if (made) SDL_DestroyWindow(made);
        return 0;
    }
    if (s_menu_tex) SDL_DestroyTexture(s_menu_tex);
    s_menu_tex = NULL;
    if (s_layer_tex) SDL_DestroyTexture(s_layer_tex);
    if (s_words_tex) SDL_DestroyTexture(s_words_tex);
    s_layer_tex = s_words_tex = NULL;
    if (s_tex) SDL_DestroyTexture(s_tex);
    if (s_ren) SDL_DestroyRenderer(s_ren);
    SDL_DestroyWindow(s_win);
    s_win = made;
    s_ren = ren;
    s_tex = tex;
    s_gl = gl;
    return 1;
}
#endif

// The shaders were changed in the menu. They are drawn with at once.
void shade_follow(int again) {
    s_shade_say = 0; // The menu says it
    if (!s_win) return;
    // If HDR is refused, it is tried once more without it. If Vulkan is refused too, with OpenGL.
    for (int i = 0; i < 4; i++) {
        const int wanted = shade_wanted();
        if (wanted && wanted == s_gl && shade_fine()) {
            if (shade_load(again)) return;
            // In HDR with a preset only OpenGL can draw, the window is made again for that.
            if (shade_wanted() != wanted || !shade_fine()) continue;
            shade_window(0);
            return;
        }
        if (!wanted) {
            if (s_gl) shade_window(0);
            return;
        }
        if (shade_window(wanted)) return;
        if (wanted == 1) break;
    }
    if (s_gl && !shade_fine()) shade_window(0);
}

// If a preset couldn't be drawn at the start, the reason is shown over the game's picture. Only then is the picture
// not `fb` itself.
static const uint32_t *shade_said(const uint32_t *fb) {
    char line[48];
    const char *s = shade_problem();
    int y = 8;
    if (!s_shade_say || s_gl || fb == s_menu_fb) return fb;
    s_shade_say--;
    memcpy(s_menu_fb, fb, sizeof(uint32_t) * (size_t)ng_screen_w * NG_SCREEN_H);
    const int most = (ng_screen_w - 24) / 8 < 47 ? (ng_screen_w - 24) / 8 : 47;
    while (*s && y < 80) {
        int n = (int)strlen(s);
        if (n > most) {
            n = most;
            while (n > 1 && s[n] != ' ') n--;
            if (n < 2) n = most;
        }
        memcpy(line, s, n);
        line[n] = 0;
        box(8, y - 2, n * 8 + 8, 12, 0xFF11110Bu);
        text(12, y, line, 0xFFFFFFFFu);
        for (s += n; *s == ' '; s++) {
        }
        y += 12;
    }
    return s_menu_fb;
}

/* ---- window ---- */

void slug_window_init(void);
int window_open(const char *title, int scale) {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "error: SDL_Init: %s\n", SDL_GetError());
        return -1;
    }
    if (!s_set_loaded) settings_defaults();
    SDL_SetWindowTitle(s_win, title);
    if (!s_gl)
        s_tex =
            SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                              ng_screen_w, NG_SCREEN_H);
    if (!s_gl && !s_tex) return -1;
    if (!slug_crt_on()) SDL_SetWindowFullscreen(s_win, s_set.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    s_next_tick = SDL_GetPerformanceCounter();
    /* Sound at the YM2610's own rate; SDL converts it for the device. A
     * missing audio device leaves the game silent, not stopped. */
    SDL_AudioSpec want = {0};
    want.freq = NG_AUDIO_RATE; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0)
        s_audio = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
    if (!s_audio) fprintf(stderr, "warning: no sound: %s\n", SDL_GetError());
    /* Pads already connected arrive as device-added events. */
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0)
        fprintf(stderr, "warning: no gamepads: %s\n", SDL_GetError());
    slug_window_init();
    return 0;
}

#include "../shared/slug_capture.h"
#include "../shared/slug_buttons.h"
// The gamepads as 3, 4 and 5 have them. Each connected one has a seat, and the seat of one that is unplugged stays
// empty for the next. Each player's gamepad (s_pad) comes from the seats by the launcher's Controllers page
// (slug_buttons.cpp: [controllers] of settings.ini, AssignPads of bindings.h). With nothing chosen there, the two seats
// are the two players, and a third gamepad is not opened.
static SDL_GameController *s_seat[8];

static void pads_seated(void) {
    static char guid[32][33];
    SDL_JoystickID id[32];
    int n = 0, at[8], out[2];
    const int seats = slug_pads_seats();
    for (int i = 0; i < SDL_NumJoysticks() && n < 32; i++) {
        if (!SDL_IsGameController(i)) continue;
        id[n] = SDL_JoystickGetDeviceInstanceID(i);
        SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(i), guid[n++], 33);
    }
    for (int s = 0; s < seats; s++) {
        at[s] = s_seat[s] ? -2 : -1;
        for (int i = 0; s_seat[s] && i < n; i++)
            if (id[i] == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(s_seat[s]))) at[s] = i;
    }
    slug_pads_players(guid, n, at, seats, out);
    for (int p = 0; p < 2; p++) s_pad[p] = out[p] < 0 ? NULL : s_seat[out[p]];
}
static void pad_added(int index) {
    for (int s = 0; s < slug_pads_seats(); s++) {
        if (s_seat[s]) continue;
        s_seat[s] = SDL_GameControllerOpen(index);
        pads_seated();
        if (s_seat[s]) {
            const int p = s_seat[s] == s_pad[0] ? 1 : s_seat[s] == s_pad[1] ? 2 : 0;
            if (p)
                fprintf(stderr, "[neogeorecomp] gamepad \"%s\" is player %d\n", SDL_GameControllerName(s_seat[s]), p);
            else
                fprintf(stderr, "[neogeorecomp] gamepad \"%s\" is no player's\n", SDL_GameControllerName(s_seat[s]));
        }
        return;
    }
}

static void pad_removed(SDL_JoystickID id) {
    for (int s = 0; s < 8; s++)
        if (s_seat[s] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(s_seat[s])) == id) {
            SDL_GameControllerClose(s_seat[s]);
            s_seat[s] = NULL;
        }
    pads_seated();
}

#include "../shared/slug_buttons.h"
// The launcher's Controllers page: ten button names for each player.
static char s_pads[20][24];

static void pads_ready(void) {
    static int ready;
    if (ready) return;
    ready = 1;
    const char *e = getenv("SLUG_PADS"), *usual = "dpup dpdown dpleft dpright x a b y start none ";
    char t[600];
    snprintf(t, sizeof t, "%s%s", e ? e : usual, e ? "" : usual);
    int n = 0;
    for (char *q = strtok(t, " "); q && n < 20; q = strtok(NULL, " ")) snprintf(s_pads[n++], 24, "%s", q);
}

int slug_key_get(int p, int a) { return s_set.keys[p][a]; }

void slug_key_set(int p, int a, int key) { s_set.keys[p][a] = key < 0 ? k_default_keys[p][a] : (SDL_Scancode)key; }

const char *slug_pad_get(int p, int a) {
    pads_ready();
    return s_pads[p * 10 + a];
}

void slug_pad_set(int p, int a, const char *name) {
    pads_ready();
    snprintf(s_pads[p * 10 + a], 24, "%s", name);
}

int slug_pad_player(int pad) {
    for (int p = 0; p < 2; p++)
        if (s_pad[p] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(s_pad[p])) == pad - 1) return p;
    return -1;
}

// Also one that belongs to nobody, because it can leave Set up buttons.
int slug_pad_down(int pad, int button) {
    SDL_GameController *c = SDL_GameControllerFromInstanceID(pad - 1);
    return c && SDL_GameControllerGetButton(c, button);
}

int slug_pad_axis(int pad, int axis) {
    SDL_GameController *c = SDL_GameControllerFromInstanceID(pad - 1);
    return c ? SDL_GameControllerGetAxis(c, axis) : 0;
}

// A gamepad's button is one of its player's, so it isn't the menu's.
static int pad_plays(int id, const char *button) {
    const int p = slug_pad_player(id + 1);
    pads_ready();
    for (int i = 0; p >= 0 && i < 10; i++)
        if (!strcmp(s_pads[p * 10 + i], button)) return 1;
    return 0;
}

// Then Start and Back together open the menu.
__attribute__((unused)) static int pads_shoulder(void) {
    for (int p = 0; p < 2; p++)
        if (s_pad[p] && pad_plays(SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(s_pad[p])), "leftshoulder"))
            return 1;
    return 0;
}

// A key belongs to one player only. Player 2's usual ones give way to what player 1 chose.
static int key_first(SDL_Scancode k) {
    for (int i = 0; i < NKEYS; i++)
        if (s_set.keys[0][i] == k) return 1;
    return 0;
}

// A key chosen for something in the game stops being the board's fixed one too (5, 6, 9, F2).
static int key_plays(SDL_Scancode k) {
    for (int p = 0; p < 2; p++)
        for (int i = 0; i < NKEYS; i++)
            if (i != K_SELECT && s_set.keys[p][i] == k) return 1;
    return slug_key_bound(k);
}
static void read_pad(SDL_GameController *c, uint8_t *pad, uint8_t *start, uint8_t *select) {
    const int dead = 16384;
    int x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX);
    int y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
    if (y < -dead) *pad |= NG_UP;
    if (y > dead) *pad |= NG_DOWN;
    if (x < -dead) *pad |= NG_LEFT;
    if (x > dead) *pad |= NG_RIGHT;
    pads_ready();
    static const uint8_t bit[8] = {NG_UP, NG_DOWN, NG_LEFT, NG_RIGHT, NG_A, NG_B, NG_C, NG_D};
    int base = c == s_pad[1] ? 10 : 0;
    for (int i = 0; i < 10; i++) {
        const char *n = s_pads[base + i];
        int on;
        SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(n);
        if (b != SDL_CONTROLLER_BUTTON_INVALID)
            on = SDL_GameControllerGetButton(c, b);
        else {
            SDL_GameControllerAxis t = SDL_GameControllerGetAxisFromString(n);
            on = t != SDL_CONTROLLER_AXIS_INVALID && SDL_GameControllerGetAxis(c, t) > dead;
        }
        if (!on) continue;
        if (i < 8)
            *pad |= bit[i];
        else if (i == 8)
            *start = 1;
        else
            *select = 1;
    }
}

/* The frame loop and the sound card both run at the board's rates, so the
 * queue stays level; it is kept between about 30 and 120 ms, dropping a
 * frame's samples when it runs long (after a stall) and padding with
 * silence when it runs dry. */
static int qol_away(void);
int qol_mutes(void);
void qol_sound(int16_t *samples, size_t frames, unsigned rate);
long window_audio_waiting(void) { return s_audio ? (long)(SDL_GetQueuedAudioSize(s_audio) / 4) : -1; }

void window_audio(const int16_t *samples, size_t frames) {
    if (!s_audio) return;
    const Uint32 bytes_per_ms = NG_AUDIO_RATE * 4 / 1000;
    Uint32 queued = SDL_GetQueuedAudioSize(s_audio);
    if (queued > 120 * bytes_per_ms) return;
    if (queued < 30 * bytes_per_ms && !slug_train_loud()) {
        static const int16_t silence[2 * 2048];   /* 37 ms */
        SDL_QueueAudio(s_audio, silence, (Uint32)(30 * bytes_per_ms - queued) & ~3u);
    }
    static int16_t scaled[4096 * 2];
    const int volume = qol_mutes() && qol_away() ? 0 : s_set.volume; // For Mute in the background
    if (frames > 4096) frames = 4096;
    memcpy(scaled, samples, frames * 4);
    qol_sound(scaled, frames, NG_AUDIO_RATE); // For Sound filter
    for (size_t i = 0; i < frames * 2; i++) scaled[i] = (int16_t)(scaled[i] * volume / 100);
    SDL_QueueAudio(s_audio, scaled, (Uint32)(frames * 4));
    SDL_PauseAudioDevice(s_audio, 0);
}

// Of two opposite directions that are held, the one pressed last counts. If both came in the same frame, neither does.
// Looking while waiting changes nothing that is remembered.
static int s_way_look;

static uint8_t one_way(int player, uint8_t held) {
    static uint8_t before[2], last[2]; // What was held at the last reading, and the directions that won then
    static const uint8_t pairs[2] = {NG_LEFT | NG_RIGHT, NG_UP | NG_DOWN};
    uint8_t now = held;
    for (int i = 0; i < 2; i++) {
        const uint8_t pair = pairs[i], fresh = held & (uint8_t)~before[player] & pair;
        if ((held & pair) == pair)
            now = (uint8_t)((now & ~pair) | (fresh == pair ? 0 : fresh ? fresh : last[player] & pair));
    }
    if (!s_way_look) {
        before[player] = held;
        last[player] = now;
    }
    return now;
}

static int s_pulse_coin, s_pulse_test;
static void read_keys(ng_input_t *in) {
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    static const uint8_t bit[8] = {NG_UP, NG_DOWN, NG_LEFT, NG_RIGHT, NG_A, NG_B, NG_C, NG_D};
    for (int i = 0; i < 8; i++) {
        if (k[s_set.keys[0][i]] && !slug_key_taken(s_set.keys[0][i])) in->p1 |= bit[i];
        if (k[s_set.keys[1][i]] && !key_first(s_set.keys[1][i]) && !slug_key_taken(s_set.keys[1][i])) in->p2 |= bit[i];
    }
    in->start1 = k[s_set.keys[0][K_START]];
    in->select1 = k[s_set.keys[0][K_SELECT]];
    in->start2 = k[s_set.keys[1][K_START]] && !key_first(s_set.keys[1][K_START]);
    in->select2 = k[s_set.keys[1][K_SELECT]] && !key_first(s_set.keys[1][K_SELECT]);
    if (s_pad[0]) read_pad(s_pad[0], &in->p1, &in->start1, &in->select1);
    if (s_pad[1]) read_pad(s_pad[1], &in->p2, &in->start2, &in->select2);
    in->p1 = one_way(0, in->p1);
    in->p2 = one_way(1, in->p2);
    in->coin1 = (k[SDL_SCANCODE_5] && !key_plays(SDL_SCANCODE_5)) || in->select1;
    in->coin2 = (k[SDL_SCANCODE_6] && !key_plays(SDL_SCANCODE_6)) || in->select2;
    in->service = slug_hot_held(SLUG_BIND_SERVICE, k);
    in->test = slug_hot_held(SLUG_BIND_TEST, k);
    if (s_pulse_coin) {
        s_pulse_coin--;
        in->coin1 = 1;
    }
    if (s_pulse_test) {
        s_pulse_test--;
        in->test = 1;
    }
}

/* The picture, scaled to fit the window with its aspect kept, and with
 * scanlines: every source line's lower half darkened, as a CRT's gaps
 * between lines look. */
static void now_read(void);
static int s_stretch;

// V-Sync. Not while fast forwarding, and not on a screen slower than the game, which would slow the game down.
int qol_vsync(void);
static void follow_vsync(void) {
    static SDL_Renderer *seen;
    static int was, fast_enough;
    static unsigned look;
    if (look++ % 60 == 0) {
        SDL_DisplayMode mode;
        fast_enough = SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(s_win), &mode) || !mode.refresh_rate ||
            mode.refresh_rate >= 59;
    }
    const int on = (slug_crt_on() ? s_crt_pace : qol_vsync() && fast_enough) && !slug_train_fast();
    if (s_gl) {
        shade_vsync(on);
        seen = NULL;
    } else if (seen != s_ren || was != on) { // A new renderer doesn't wait
        if (on || seen == s_ren) SDL_RenderSetVSync(s_ren, on);
        seen = s_ren;
        was = on;
    }
}

static void present(const uint32_t *fb) {
    shade_poll(); // HDR is on, and the screen may be another one now
    follow_vsync();
    fb = shade_said(fb);
    int sw = ng_screen_w;
    const uint32_t *part = display_crop(fb, &sw);
    int ow, oh;
    if (!s_gl) SDL_UpdateTexture(s_tex, NULL, fb, ng_screen_w * 4);
    window_pixels(&ow, &oh);
    SDL_Rect dst;
    now_read(); // s_stretch: the launcher's Picture setting
    display_place(ow, oh, sw, s_stretch, &dst);
    if (s_gl) {
        {
            int w = 0, h = 0;
            shade_overlay(s_overlay ? slug_overlay(&w, &h) : NULL, w, h);
        }
        if (!shade_show(part, sw, NG_SCREEN_H, &dst, fb != s_menu_fb) && shade_window(0)) present(fb);
        return;
    }
    SDL_SetRenderDrawColor(s_ren, 0, 0, 0, 255);
    SDL_RenderClear(s_ren);
    {
        SDL_Rect from = {(ng_screen_w - sw) / 2, 0, sw, NG_SCREEN_H};
        SDL_RenderCopy(s_ren, s_tex, &from, &dst);
    }
    if (s_set.scanlines && dst.h >= NG_SCREEN_H * 2) {
        static SDL_Rect r[NG_SCREEN_H];
        for (int y = 0; y < NG_SCREEN_H; y++) {
            int top = dst.y + y * dst.h / NG_SCREEN_H, bottom = dst.y + (y + 1) * dst.h / NG_SCREEN_H;
            r[y].x = dst.x; r[y].w = dst.w;
            r[y].y = top + (bottom - top + 1) / 2; r[y].h = bottom - r[y].y;
        }
        SDL_SetRenderDrawBlendMode(s_ren, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(s_ren, 0, 0, 0, 96);
        SDL_RenderFillRects(s_ren, r, NG_SCREEN_H);
    }
    display_draw(&dst, ow, oh, fb == s_menu_fb);
    if (s_overlay) {
        int w, h;
        const uint32_t *o = slug_overlay(&w, &h);
        if (o) {
            SDL_Rect all = dst;
            all.w = dst.w * ng_screen_w / sw;
            all.x = dst.x - (all.w - dst.w) / 2;
            SDL_RenderSetClipRect(s_ren, &dst);
            slug_blit(o, w, h, all, 1);
            SDL_RenderSetClipRect(s_ren, NULL);
        }
    }
    crt_shot();
    SDL_RenderPresent(s_ren);
}

/* ---- the pause menu ---- */

enum {
    M_RESUME,
    M_SLOT,
    M_SAVE,
    M_LOAD,
    M_VOLUME,
    M_FULLSCREEN,
    M_SCANLINES,
    M_SCREEN,
    M_KEYS1,
    M_KEYS2,
    M_DEBUG,
    M_RESET,
    M_QUIT,
    M_COUNT
};
enum { EV_NONE, EV_UP, EV_DOWN, EV_LEFT, EV_RIGHT, EV_OK, EV_BACK };

static uint32_t s_menu_fb[NG_MAX_SCREEN_W * NG_SCREEN_H];

static void text(int x, int y, const char *s, uint32_t colour) {
    for (; *s; s++, x += 8)
        for (int r = 0; r < 8; r++)
            for (int c = 0; c < 8; c++)
                if ((font8x8_basic[(unsigned char)*s & 0x7F][r] >> c) & 1) {
                    int px = x + c, py = y + r;
                    if (px >= 0 && px < ng_screen_w && py >= 0 && py < NG_SCREEN_H)
                        s_menu_fb[py * ng_screen_w + px] = colour;
                }
}

static void box(int x, int y, int w, int h, uint32_t colour) {
    for (int py = y; py < y + h; py++)
        for (int px = x; px < x + w; px++)
            if (px >= 0 && px < ng_screen_w && py >= 0 && py < NG_SCREEN_H)
                s_menu_fb[py * ng_screen_w + px] = colour;
}

#include "arcade_font.h"

// The menu's look, the same as the launcher's: an olive plate with rivets, camouflage and a stripe, gold letters, the
// chosen line on red.
static void arcade(int x, int y, const char *s, int unit) {
    for (int pass = 0; pass < 2; pass++) {
        int at = x;
        for (const char *c = s; *c; c++) {
            const struct slug_glyph *g = slug_glyph_of(*c);
            if (!g) {
                at += 4 * unit;
                continue;
            }
            for (int r = 0; r < 7; r++)
                for (int b = 0; b < g->width; b++)
                    if (g->rows[r] >> b & 1) {
                        if (pass)
                            box(at + b * unit, y + r * unit, unit, unit, 0xFF000000u | slug_gold[r]);
                        else
                            box(at + b * unit - 1, y + r * unit - 1, unit + 2, unit + 3, 0xFF240E06u);
                    }
            at += (g->width + 1) * unit;
        }
    }
}
static void draw_menu(const uint32_t *game, const char *title, char lines[][40], int n, int sel, const char *hint) {
    for (int i = 0; i < ng_screen_w * NG_SCREEN_H; i++) {
        uint32_t c = game[i];
        s_menu_fb[i] = 0xFF000000u | (((c >> 16) & 0xFF) / 3 << 16) | (((c >> 8) & 0xFF) / 3 << 8) | ((c & 0xFF) / 3);
    }
    int w = 232, h = 32 + n * 12 + 14, x = (ng_screen_w - w) / 2, y = (NG_SCREEN_H - h) / 2;
    box(x, y, w, h, 0xFF11110Bu);
    box(x + 1, y + 1, w - 2, h - 2, 0xFF5A5C46u);
    box(x + 1, y + 2, w - 2, h - 3, 0xFF26281Bu);
    // Camouflage, hardly visible.
    for (int cy = 0; cy * 4 < h - 6; cy++)
        for (int cx = 0; cx * 4 < w - 6; cx++) {
            const int t = slug_camo(cx, cy), cw = w - 6 - cx * 4, ch = h - 6 - cy * 4;
            if (t)
                box(x + 3 + cx * 4, y + 3 + cy * 4, cw < 4 ? cw : 4, ch < 4 ? ch : 4,
                    t == 1 ? 0xFF2D3020u : 0xFF202217u);
        }
    // Rivets.
    for (int i = 0; i < 4; i++) {
        const int rx = i & 1 ? x + w - 8 : x + 5, ry = i & 2 ? y + h - 8 : y + 5;
        box(rx, ry + 1, 3, 3, 0xFF0E0E09u);
        box(rx, ry, 3, 3, 0xFF969276u);
        box(rx, ry, 1, 1, 0xFFDED8B8u);
    }
    const int wide = slug_arcade_width(title);
    if (wide >= 0)
        arcade(x + (w - wide * 2) / 2, y + 4, title, 2);
    else
        text(x + (w - (int)strlen(title) * 8) / 2, y + 8, title, 0xFFFFD040u);
    // The stripe.
    for (int py = 0; py < 3; py++)
        for (int px = x + 2; px < x + w - 2; px++)
            box(px, y + 21 + py, 1, 1, ((px - x + py) % 12) < 6 ? 0xFFECAC24u : 0xFF18140Cu);
    for (int i = 0; i < n; i++) {
        int ly = y + 26 + i * 12;
        if (i == sel) {
            box(x + 4, ly - 2, w - 8, 12, 0xFF5E1208u);
            box(x + 4, ly - 2, w - 8, 11, 0xFFB22816u);
            box(x + 4, ly - 2, w - 8, 1, 0xFFDC6A50u);
            // The marker.
            for (int k = 0; k < 4; k++) box(x + 7 + k, ly + k, 1, 8 - 2 * k, 0xFFFFD946u);
        }
        text(x + 14, ly, lines[i], i == sel ? 0xFFFFFFFFu : 0xFFD6CEB0u);
    }
    if (hint) text(x + (w - (int)strlen(hint) * 8) / 2, y + h - 12, hint, 0xFFA29A7Cu);
    present(s_menu_fb);
}

static int menu_event(const SDL_Event *e) {
    if (e->type == SDL_KEYDOWN) {
        switch (e->key.keysym.scancode) {
        case SDL_SCANCODE_UP: return EV_UP;
        case SDL_SCANCODE_DOWN: return EV_DOWN;
        case SDL_SCANCODE_LEFT: return EV_LEFT;
        case SDL_SCANCODE_RIGHT: return EV_RIGHT;
        case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE: return EV_OK;
        case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_BACKSPACE: return EV_BACK;
#ifdef SLUG_ANDROID
        // The touch controls are player 1's keys, so their A and B work the menus, as the hint at the bottom says.
        // The system's Back goes back.
        case SDL_SCANCODE_AC_BACK: return EV_BACK;
        default:
            // The first menu comes before the settings are read: the default keys then
            if (e->key.keysym.scancode == (s_set_loaded ? s_set.keys[0][K_A] : k_default_keys[0][K_A])) return EV_OK;
            if (e->key.keysym.scancode == (s_set_loaded ? s_set.keys[0][K_B] : k_default_keys[0][K_B])) return EV_BACK;
            return EV_NONE;
#else
        default: return EV_NONE;
#endif
        }
    }
    if (e->type == SDL_CONTROLLERBUTTONDOWN) {
        switch (e->cbutton.button) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP: return EV_UP;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return EV_DOWN;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return EV_LEFT;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return EV_RIGHT;
        case SDL_CONTROLLER_BUTTON_A: return EV_OK;
        case SDL_CONTROLLER_BUTTON_B: case SDL_CONTROLLER_BUTTON_GUIDE: return EV_BACK;
        default: return EV_NONE;
        }
    }
    return EV_NONE;
}

/* Remaps one player's keys: OK on a line waits for the next key. */
static int keys_menu(const uint32_t *game, int player) {
    int sel = 0, waiting = 0;
    char title[40];
    snprintf(title, sizeof(title), "PLAYER %d KEYS", player + 1);
    for (;;) {
        char lines[NKEYS + 2][40];
        for (int k = 0; k < NKEYS; k++)
            snprintf(lines[k], 40, "%-7s %s", k_key_labels[k],
                     waiting && sel == k ? "press a key..." : SDL_GetScancodeName(s_set.keys[player][k]));
        snprintf(lines[NKEYS], 40, "Defaults");
        snprintf(lines[NKEYS + 1], 40, "Back");
        draw_menu(game, title, lines, NKEYS + 2, sel, waiting ? "Esc cancels" : "Enter changes a key");
        SDL_Event e;
        if (!SDL_WaitEventTimeout(&e, 100)) continue;
        if (e.type == SDL_QUIT) return 0;
        if (e.type == SDL_CONTROLLERDEVICEADDED) pad_added(e.cdevice.which);
        if (e.type == SDL_CONTROLLERDEVICEREMOVED) pad_removed(e.cdevice.which);
        if (waiting) {
            if (e.type == SDL_KEYDOWN) {
                if (e.key.keysym.scancode != SDL_SCANCODE_ESCAPE) s_set.keys[player][sel] = e.key.keysym.scancode;
                waiting = 0;
            }
            continue;
        }
        switch (menu_event(&e)) {
        case EV_UP: sel = (sel + NKEYS + 1) % (NKEYS + 2); break;
        case EV_DOWN: sel = (sel + 1) % (NKEYS + 2); break;
        case EV_BACK: return 1;
        case EV_OK:
            if (sel < NKEYS) waiting = 1;
            else if (sel == NKEYS) memcpy(s_set.keys[player], k_default_keys[player], sizeof(s_set.keys[player]));
            else return 1;
            break;
        default: break;
        }
    }
}

/* The game's own lines (ng_debug_item_t) plus the machine's one slot.
 * Returns 0 when the window was closed. */
static int debug_menu(const uint32_t *game) {
    int sel = 0;
    for (;;) {
        int n = ng_debug_count();
        char lines[24][40];
        const char *st;
        if (n > 22) n = 22;
        for (int i = 0; i < n; i++) ng_debug_label(i, lines[i], 40);
        snprintf(lines[n], 40, "Back");
        st = ng_debug_status();
        draw_menu(game, "DEBUG", lines, n + 1, sel, st && st[0] ? st : "Esc back");
        SDL_Event e;
        if (!SDL_WaitEventTimeout(&e, 100)) continue;
        if (e.type == SDL_QUIT) return 0;
        if (e.type == SDL_CONTROLLERDEVICEADDED) pad_added(e.cdevice.which);
        if (e.type == SDL_CONTROLLERDEVICEREMOVED) pad_removed(e.cdevice.which);
        int ev = menu_event(&e);
        switch (ev) {
        case EV_UP: sel = (sel + n) % (n + 1); break;
        case EV_DOWN: sel = (sel + 1) % (n + 1); break;
        case EV_BACK: return 1;
        case EV_LEFT: case EV_RIGHT: case EV_OK:
            if (sel == n) { if (ev == EV_OK) return 1; break; }
            if (ng_debug_adjustable(sel)) {
                if (ev == EV_LEFT) ng_debug_action(sel, -1);
                else if (ev == EV_RIGHT) ng_debug_action(sel, 1);
                else ng_debug_action(sel, 0);
            } else if (ev == EV_OK) {
                ng_debug_action(sel, 0);
            }
            break;
        default: break;
        }
    }
}

// Saves in the pause menu: nine slots, each with its time and a small picture for the launcher's Saves page. The
// format is the same as in 3, 4 and 5 (recomp-common/state_slots.h).
#include <time.h>
#include <sys/stat.h>
extern int ng_slot_get(void);
extern void ng_slot_set(int);
extern const char *ng_slot_file(void);
extern int ng_state_save(void), ng_state_load(void);

static void slot_when(char *out, size_t n) {
    struct stat s;
    if (stat(ng_slot_file(), &s)) {
        snprintf(out, n, "(empty)");
        return;
    }
    struct tm *t = localtime(&s.st_mtime);
    if (!t || !strftime(out, n, "%b %d %H:%M", t)) *out = 0;
}

// The mission a save was made in, from work RAM. 0: not in one. The places are neogecomp's, games/<game>/src/game.cpp
// (GPL-3.0).
extern uint8_t *bus_wram(void);

static int slot_mission(void) {
    const uint8_t *r = bus_wram();
    const char *name = ng_slot_file();
    // The system's mode. 2 is a game being played.
    if (r[0xFDAF] != 2) return 0;
    if (!strncmp(name, "mslugx", 6)) {
        const int m = r[0xC2F4] << 8 | r[0xC2F5];
        return m < 6 && !r[0x1364] && r[0x1365] == 0x01 && r[0x1366] == 0x86 && r[0x1367] == 0xA0 ? m + 1 : 0;
    }
    if (!strncmp(name, "mslug2", 6)) {
        const int m = r[0xC31E] << 8 | r[0xC31F];
        return m < 6 && !r[0x1344] && r[0x1345] == 0x08 && r[0x1346] == 0xF6 && r[0x1347] == 0xD4 ? m + 1 : 0;
    }
    return r[0x6ECE] < 6 && r[0x6ED0] < 6 && r[0x6ED3] == 1 ? r[0x6ED0] + 1 : 0;
}

void ng_slot_note(const uint32_t *game) {
    char p[1100];
    FILE *f;
    snprintf(p, sizeof p, "%s.info", ng_slot_file());
    if ((f = fopen(p, "wb"))) {
        const int m = slot_mission();
        fprintf(f, "when=%lld\nwhere=", (long long)time(NULL));
        if (m) fprintf(f, "Mission %d", m);
        fputc('\n', f);
        fclose(f);
    }
    snprintf(p, sizeof p, "%s.thumb", ng_slot_file());
    if (!(f = fopen(p, "wb"))) return;
    int w = ng_screen_w / 2, h = NG_SCREEN_H / 2;
    fwrite("RCTHUMB1", 1, 8, f);
    fputc(w & 255, f);
    fputc(w >> 8, f);
    fputc(h & 255, f);
    fputc(h >> 8, f);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            unsigned v[3] = {0, 0, 0};
            for (int k = 0; k < 4; k++) {
                uint32_t c = game[(2 * y + (k >> 1)) * ng_screen_w + 2 * x + (k & 1)];
                v[0] += c >> 16 & 255;
                v[1] += c >> 8 & 255;
                v[2] += c & 255;
            }
            for (int k = 0; k < 3; k++) fputc((int)(v[k] / 4), f);
        }
    fclose(f);
}

// The launcher's settings in the pause menu. SLUG_NOW has their numbers, as in the launcher. What is changed is
// written to SLUG_CHOICES, which slug-go keeps. Speed and Picture change at once. Screen and Play area end the game
// with code 77. Then slug-go starts it again where it was, or at the title when the play area changed, because each
// area has its own saves.
extern void ng_change_speed(int factor);
extern const int ng_optimized;
extern int ng_save_here(void);
#include "../shared/slug_operator.h"
static int s_now[7 + SLUG_OP_COUNT], s_now_ready, s_restart, s_stretch;

int window_wants_restart(void) { return s_restart; }

static void now_read(void) {
    const char *e = getenv("SLUG_NOW");
    if (s_now_ready) return;
    s_now_ready = 1;
    s_stretch = getenv("SLUG_STRETCH") != NULL;
    for (int i = 0, used; e && i < 7 + SLUG_OP_COUNT && sscanf(e, "%d%n", s_now + i, &used) == 1; i++) e += used;
}

static void now_write(void) {
#define X(key, ...) #key,
    static const char *const name[7 + SLUG_OP_COUNT] = {
        "shape", "area", "speed", "picture", "difficulty", "lives", "system_mode", SLUG_OPERATOR(X)};
#undef X
    const char *p = getenv("SLUG_CHOICES");
    FILE *f = p ? fopen(p, "wb") : NULL;
    if (!f) return;
    for (int i = 0; i < 7 + SLUG_OP_COUNT; i++)
        if (s_now[i] >= 0) fprintf(f, "%s=%d\n", name[i], s_now[i]);
    fprintf(f, "fullscreen=%d\n", s_set.fullscreen);
    fclose(f);
}

// Returns 0 when the game is to start again.
static int slug_settings_menu(const uint32_t *game) {
    static const char *const shape[] = {"16:9", "16:10", "4:3"}, *const area[] = {"Full width", "Original"},
                             *const speed[] = {"Optimized", "Arcade"}, *const picture[] = {"As drawn", "Stretched"},
                             *const level[] = {"4 (normal)", "1 (easiest)", "2", "3", "5", "6", "7", "8 (hardest)"},
                             *const lives[] = {"3 (normal)", "1", "2", "4", "5", "6", "7", "8", "9"};
    static const char *const *const names[6] = {shape, area, speed, picture, level, lives};
    static const int count[6] = {3, 2, 2, 2, 8, 9};
    static const char *const title[6] = {"Screen", "Play area", "Speed", "Picture", "Difficulty", "Lives"};
    static const char *const hint[6] = {"Restarts, same place", "Restarts at the title", "Changes at once",
        "Changes at once", "From the next start", "From the next start"};
    int sel = 0, first_shape, first_area;
    now_read();
    first_shape = s_now[0];
    first_area = s_now[0] == 2 || s_now[1];
    for (;;) {
        char lines[14][40];
        const int area_now = s_now[0] == 2 || s_now[1], restart = s_now[0] != first_shape || area_now != first_area;
        for (int i = 0; i < 6; i++)
            snprintf(lines[i], 40, "%-10s < %s >", title[i], i == 1 && s_now[0] == 2 ? "Original" : names[i][s_now[i]]);
        snprintf(lines[6], 40, restart ? "Restart now" : "Back");
        // What it means for the saves.
        const int note = sel == 1 || area_now != first_area;
        if (note) {
            lines[7][0] = 0;
            snprintf(lines[8], 40, "Your saves don't carry");
            snprintf(lines[9], 40, "over. They're back when");
            snprintf(lines[10], 40, "you switch back.");
        }
        draw_menu(game, "SETTINGS", lines,
            note ? 11 : 7,
            sel,
            sel == 6                                 ? !restart              ? "Esc back"
                                                    : area_now != first_area ? "Your place is saved first"
                                                                             : "Carries on where you are"
                : sel == 0 && area_now != first_area ? "Restarts at the title"
                : sel == 2                           ? s_now[2] ? "CPU at 100% (original)" : "CPU overclocked to 200%"
                                                     : hint[sel]);
        SDL_Event e;
        if (!SDL_WaitEventTimeout(&e, 100)) continue;
        if (e.type == SDL_QUIT) {
            SDL_PushEvent(&e);
            return 1;
        }
        if (e.type == SDL_CONTROLLERDEVICEADDED) pad_added(e.cdevice.which);
        if (e.type == SDL_CONTROLLERDEVICEREMOVED) pad_removed(e.cdevice.which);
        const int ev = menu_event(&e), step = ev == EV_LEFT ? -1 : ev == EV_RIGHT || ev == EV_OK ? 1 : 0;
        if (ev == EV_UP)
            sel = (sel + 6) % 7;
        else if (ev == EV_DOWN)
            sel = (sel + 1) % 7;
        else if (ev == EV_BACK || (sel == 6 && ev == EV_OK)) {
            // Not wanted after all.
            if (ev == EV_BACK && restart) {
                s_now[0] = first_shape;
                if (area_now != first_area) s_now[1] = first_area;
                now_write();
                return 1;
            }
            now_write();
            if (!restart) return 1;
            ng_save_here();
            s_restart = 1;
            return 0;
        } else if (step && sel < 6) {
            // A 4:3 screen always has the original play area.
            if (sel == 1 && s_now[0] == 2) continue;
            s_now[sel] = (s_now[sel] + step + count[sel]) % count[sel];
            if (sel == 2) ng_change_speed(s_now[2] ? 1 : ng_optimized);
            if (sel == 3) s_stretch = s_now[3];
        }
    }
}

/* Runs the menu over the paused game; returns 0 to quit. */
static int menu_old(const uint32_t *game) {
    int sel = 0, width_at_start = ng_screen_w;
    if (s_audio) { SDL_PauseAudioDevice(s_audio, 1); SDL_ClearQueuedAudio(s_audio); }
    for (;;) {
        char lines[M_COUNT][40];
        int next_width = s_set.width ? s_set.width : width_at_start;
        snprintf(lines[M_RESUME], 40, "Resume");
        char when[24];
        slot_when(when, sizeof when);
        snprintf(lines[M_SLOT], 40, "Slot < %d >  %s", ng_slot_get(), when);
        snprintf(lines[M_SAVE], 40, "Save");
        snprintf(lines[M_LOAD], 40, "Load");
        snprintf(lines[M_VOLUME], 40, "Volume       < %3d%% >", s_set.volume);
        snprintf(lines[M_FULLSCREEN], 40, "Fullscreen   < %s >", s_set.fullscreen ? "on " : "off");
        snprintf(lines[M_SCANLINES], 40, "Scanlines    < %s >", s_set.scanlines ? "on " : "off");
        snprintf(lines[M_SCREEN], 40, "Screen       < %s >%s", next_width == 360 ? "16:10" : next_width == 400 ? "16:9" : next_width == 320 ? "Original" : "Custom",
                 next_width != width_at_start ? " *" : "");
        if (getenv("SLUG_NOW")) snprintf(lines[M_SCREEN], 40, "Settings");
        snprintf(lines[M_KEYS1], 40, "Player 1 keys");
        snprintf(lines[M_KEYS2], 40, "Player 2 keys");
        snprintf(lines[M_DEBUG], 40, "Debug");
        snprintf(lines[M_RESET], 40, "Reset");
        snprintf(lines[M_QUIT], 40, "Quit");
        draw_menu(game, "PAUSED", lines, M_COUNT, sel,
                  next_width != width_at_start ? "* after a restart" : "Esc resumes");
        SDL_Event e;
        if (!SDL_WaitEventTimeout(&e, 100)) continue;
        if (e.type == SDL_QUIT) { settings_save(); return 0; }
        if (e.type == SDL_CONTROLLERDEVICEADDED) pad_added(e.cdevice.which);
        if (e.type == SDL_CONTROLLERDEVICEREMOVED) pad_removed(e.cdevice.which);
        int ev = menu_event(&e), step = ev == EV_LEFT ? -1 : ev == EV_RIGHT ? 1 : ev == EV_OK ? 1 : 0;
        if (ev == EV_UP) sel = (sel + M_COUNT - 1) % M_COUNT;
        else if (ev == EV_DOWN) sel = (sel + 1) % M_COUNT;
        else if (ev == EV_BACK) break;
        else if (step) {
            switch (sel) {
            case M_RESUME: if (ev == EV_OK) goto done; break;
            case M_SLOT:
                ng_slot_set(ng_slot_get() + step);
                break;
            case M_SAVE:
                if (ev == EV_OK) ng_state_save();
                break;
            case M_LOAD:
                if (ev == EV_OK && ng_state_load() == 0) goto done;
                break;
            case M_VOLUME:
                s_set.volume += step * 10;
                s_set.volume = s_set.volume < 0 ? 0 : s_set.volume > 100 ? 100 : s_set.volume;
                break;
            case M_FULLSCREEN:
                s_set.fullscreen = !s_set.fullscreen;
                SDL_SetWindowFullscreen(s_win, s_set.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                break;
            case M_SCANLINES: s_set.scanlines = !s_set.scanlines; break;
            case M_SCREEN:
                if (getenv("SLUG_NOW")) {
                    if (ev == EV_OK && !slug_settings_menu(game)) {
                        settings_save();
                        return 0;
                    }
                    break;
                }
                s_set.width = next_width == 320 ? (step > 0 ? 360 : 400)
                    : next_width == 360         ? (step > 0 ? 400 : 320)
                                                : (step > 0 ? 320 : 360);
                break;
                break;
            case M_KEYS1: case M_KEYS2:
                if (ev == EV_OK && !keys_menu(game, sel == M_KEYS1 ? 0 : 1)) { settings_save(); return 0; }
                break;
            case M_DEBUG:
                if (ev == EV_OK && !debug_menu(game)) { settings_save(); return 0; }
                break;
            case M_RESET: if (ev == EV_OK) { s_reset = 1; goto done; } break;
            case M_QUIT: if (ev == EV_OK) { settings_save(); return 0; } break;
            }
        }
    }
done:
    settings_save();
    s_next_tick = SDL_GetPerformanceCounter();
    return 1;
}

#include "../shared/training/slug_window.inc"

// ---- The pause menu of 3, 4 and 5 (shared/slug_menu.h), over the paused game at the window's own size ----
#include "../shared/slug_menu.h"
static uint32_t *s_menu_px;
static int s_menu_w, s_menu_h, s_menu_x, s_menu_y; // x, y: where the menu is in it
static int s_pulse_coin, s_pulse_test;
int qol_fps60(void);
void qol_fps60_set(int on);
void qol_leaves(const uint32_t *fb);
static int s_preset_undo60;
static int s_preset_undo[2] = {-1, -1}; // Speed and stretching before a preset was picked
static Uint32 s_preset_when;

#include "../shared/slug_app.h"
#ifdef __ANDROID__
// The code the game ends with: the app starts it again for some (GameActivity.java)
void window_tell_end(int code) { slug_app_tell(SLUG_APP_END, code); }
#endif

#include "../shared/slug_finger.h"

static int menu_finger(const SDL_Event *e) {
    const int event = e->type == SDL_FINGERDOWN ? SLUG_FINGER_DOWN
        : e->type == SDL_FINGERUP               ? SLUG_FINGER_UP
                                                : SLUG_FINGER_MOVES;
    return slug_finger(event, e->tfinger.fingerId, e->tfinger.x * s_menu_w - s_menu_x,
        e->tfinger.y * s_menu_h - s_menu_y, (float)s_menu_h, slug_menu_mouse);
}

int slug_option_get(int o) {
    now_read();
    if (o >= SO_OPERATOR && o < SO_FULL) return s_now[7 + o - SO_OPERATOR];
    switch (o) {
    case SO_PRESET:
        return slug_preset60_of(s_now[0], s_now[1], s_now[2], s_now[3], qol_fps60());
    case SO_SCREEN:
        return s_now[0];
    case SO_AREA:
        return s_now[0] == 2 || s_now[1];
    case SO_SYSTEM:
        return s_now[6];
    case SO_SPEED:
        return s_now[2];
    case SO_PICTURE:
        return s_now[3];
    case SO_VOLUME:
        return (100 - s_set.volume) / 10;
    case SO_DIFFICULTY:
        return s_now[4];
    case SO_LIVES:
        return s_now[5];
    case SO_FULL:
        return s_set.fullscreen;
    case SO_LINES:
        return s_set.scanlines;
    }
    return 0;
}

static int full_event(const SDL_Event *e);

void slug_option_set(int o, int v) {
    // -1: not in this game.
    if (o >= SO_OPERATOR && o < SO_FULL && s_now[7 + o - SO_OPERATOR] >= 0) s_now[7 + o - SO_OPERATOR] = v;
    switch (o) {
    case SO_PRESET: {
        if (v < 0 || v > 3) break;
        const int fps60 = v == 1;
        if (v) v--;
        if (s_preset_undo[0] < 0) {
            s_preset_undo60 = qol_fps60();
            s_preset_undo[0] = s_now[2];
            s_preset_undo[1] = s_now[3];
        }
        s_preset_when = SDL_GetTicks() | 1;
        int shape = v == 2 ? 2 : s_now[0];
        if (v != 2 && shape == 2) {
            SDL_DisplayMode m;
            shape = SDL_GetDesktopDisplayMode(SDL_GetWindowDisplayIndex(s_win), &m) || m.w * 100 > m.h * 168 ? 0 : 1;
        }
        s_now[0] = shape;
        if (v != 2) s_now[1] = v != 0; // 4:3 has one play area only: the choice stays
        qol_fps60_set(fps60);
        slug_option_set(SO_SPEED, v == 2);
        slug_option_set(SO_PICTURE, 0);
        break;
    }
    case SO_SCREEN:
        s_now[0] = v;
        break;
    case SO_AREA:
        if (s_now[0] != 2) s_now[1] = v;
        // A 4:3 screen always has the original play area.
        break;
    case SO_SYSTEM:
        s_now[6] = v;
        break;
    case SO_SPEED:
        if (s_now[2] != v) {
            s_now[2] = v;
            ng_change_speed(v ? 1 : ng_optimized);
        }
        break;
    case SO_PICTURE:
        s_now[3] = v;
        s_stretch = v;
        break;
    case SO_VOLUME:
        s_set.volume = 100 - v * 10;
        break;
    case SO_DIFFICULTY:
        s_now[4] = v;
        break;
    case SO_LIVES:
        s_now[5] = v;
        break;
    case SO_FULL:
        if (s_set.fullscreen != v) {
            s_set.fullscreen = v;
            SDL_SetWindowFullscreen(s_win, v ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
        }
        break;
    case SO_LINES:
        s_set.scanlines = v;
        break;
    }
}

const char *slug_slot_file(int slot) {
    static char path[1100];
    const int was = ng_slot_get();
    ng_slot_set(slot);
    snprintf(path, sizeof path, "%s", ng_slot_file());
    ng_slot_set(was);
    return path;
}

static unsigned menu_down(void) {
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    unsigned b = 0;
    if (k[SDL_SCANCODE_UP]) b |= SB_UP;
    if (k[SDL_SCANCODE_DOWN]) b |= SB_DOWN;
    if (k[SDL_SCANCODE_LEFT]) b |= SB_LEFT;
    if (k[SDL_SCANCODE_RIGHT]) b |= SB_RIGHT;
    if (k[SDL_SCANCODE_RETURN] || k[SDL_SCANCODE_KP_ENTER] || k[SDL_SCANCODE_SPACE]) b |= SB_OK;
    if (k[SDL_SCANCODE_BACKSPACE]) b |= SB_BACK;
#ifdef SLUG_ANDROID
    // The touch controls' A and B, as in menu_event
    if (k[s_set_loaded ? s_set.keys[0][K_A] : k_default_keys[0][K_A]]) b |= SB_OK;
    if (k[s_set_loaded ? s_set.keys[0][K_B] : k_default_keys[0][K_B]] || k[SDL_SCANCODE_AC_BACK]) b |= SB_BACK;
#endif
    if (k[SDL_SCANCODE_Q]) b |= SB_PREV;
    if (k[SDL_SCANCODE_E]) b |= SB_NEXT;
    if (k[SDL_SCANCODE_DELETE]) b |= SB_DEFAULT;
    for (int p = 0; p < 2; p++) {
        SDL_GameController *c = s_pad[p];
        if (!c) continue;
        const int x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX),
                  y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY), dead = 16000;
        if (y < -dead || SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_UP)) b |= SB_UP;
        if (y > dead || SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_DOWN)) b |= SB_DOWN;
        if (x < -dead || SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) b |= SB_LEFT;
        if (x > dead || SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) b |= SB_RIGHT;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_A)) b |= SB_OK;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_B)) b |= SB_BACK;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_X)) b |= SB_DEFAULT;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) b |= SB_PREV;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) b |= SB_NEXT;
    }
    return b;
}

static void menu_show(const uint32_t *game) {
    int ow, oh;
    SDL_Rect dst;
    shade_poll();
    int sw = ng_screen_w;
    const uint32_t *part = display_crop(game, &sw);
    window_pixels(&ow, &oh);
    if (ow < 1 || oh < 1) return;
    SDL_Rect crt; // On a CRT the menu has the game's own pixels.
    if (slug_crt_on()) {
        slug_crt_place(ow, oh, NG_SCREEN_H, &crt.x, &crt.y, &crt.w, &crt.h);
        ow = 320;
        oh = NG_SCREEN_H;
    }
    if ((!s_gl && !s_menu_tex) || ow != s_menu_w || oh != s_menu_h) {
        if (s_menu_tex) SDL_DestroyTexture(s_menu_tex);
        s_menu_tex =
            s_gl ? NULL : SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, ow, oh);
        s_menu_px = realloc(s_menu_px, (size_t)ow * oh * 4);
        s_menu_w = ow;
        s_menu_h = oh;
        if ((!s_gl && !s_menu_tex) || !s_menu_px) return;
    }
    display_place(ow, oh, sw, s_stretch, &dst); // Where the game's picture is: as present() has it
    if (!s_gl || !shade_through(part, sw, NG_SCREEN_H, &dst, s_menu_px, ow, oh))
        for (int y = 0; y < oh; y++) {
            uint32_t *row = s_menu_px + (size_t)y * ow;
            const int in = y >= dst.y && y < dst.y + dst.h;
            const uint32_t *from = in ? part + (int64_t)(y - dst.y) * NG_SCREEN_H / dst.h * sw : NULL;
            for (int x = 0; x < ow; x++) {
                uint32_t c = 0;
                if (in && x >= dst.x && x < dst.x + dst.w) c = from[(int64_t)(x - dst.x) * sw / dst.w];
                row[x] = 0xFF000000u | (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF);
            }
        }
    // In HDR the game itself is shown where the menu leaves it free.
    shade_under(part, sw, NG_SCREEN_H, &dst, s_menu_px, ow, oh);
    s_menu_x = s_menu_y = 0;
    if (!display_under(s_menu_px, ow, oh, &dst) || dst.h < NG_SCREEN_H * 2)
        slug_menu_draw(s_menu_px, ow, oh);
    else {
        // In the game's place, as in 3, 4 and 5, so the border is seen beside it.
        uint32_t *in = malloc((size_t)dst.w * dst.h * 4);
        if (!in) return;
        for (int y = 0; y < dst.h; y++)
            memcpy(in + (size_t)y * dst.w, s_menu_px + (size_t)(dst.y + y) * ow + dst.x, (size_t)dst.w * 4);
        slug_menu_draw(in, dst.w, dst.h);
        for (int y = 0; y < dst.h; y++)
            memcpy(s_menu_px + (size_t)(dst.y + y) * ow + dst.x, in + (size_t)y * dst.w, (size_t)dst.w * 4);
        free(in);
        s_menu_x = dst.x;
        s_menu_y = dst.y;
    }
    // The window is OpenGL's: the same picture, pixel for pixel.
    if (s_gl) {
        if (!shade_show_window(s_menu_px, ow, oh) && shade_window(0)) menu_show(game);
        return;
    }
    SDL_UpdateTexture(s_menu_tex, NULL, s_menu_px, ow * 4);
    if (slug_crt_on()) SDL_RenderClear(s_ren);
    SDL_RenderCopy(s_ren, s_menu_tex, NULL, slug_crt_on() ? &crt : NULL);
    crt_shot();
    SDL_RenderPresent(s_ren);
}

static void preset_undo(void) {
    if (s_preset_undo[0] >= 0) {
        qol_fps60_set(s_preset_undo60);
        slug_option_set(SO_SPEED, s_preset_undo[0]);
        slug_option_set(SO_PICTURE, s_preset_undo[1]);
    }
    s_preset_undo[0] = -1;
    s_preset_when = 0;
}

// Set up buttons is open: every key and gamepad event belongs to it. slug_menu_mouse has the mouse.
static int panel_event(const SDL_Event *e) {
    switch (e->type) {
    case SDL_KEYDOWN:
        if (!e->key.repeat) slug_buttons_event(SBE_KEY, 0, e->key.keysym.scancode, 0);
        return 1;
    case SDL_KEYUP:
        slug_buttons_event(SBE_KEY_UP, 0, e->key.keysym.scancode, 0);
        return 1;
    case SDL_CONTROLLERBUTTONDOWN:
        slug_buttons_event(SBE_PAD, e->cbutton.which + 1, e->cbutton.button, 0);
        return 1;
    case SDL_CONTROLLERBUTTONUP:
        slug_buttons_event(SBE_PAD_UP, e->cbutton.which + 1, e->cbutton.button, 0);
        return 1;
    case SDL_CONTROLLERAXISMOTION:
        slug_buttons_event(SBE_AXIS, e->caxis.which + 1, e->caxis.axis, e->caxis.value);
        return 1;
    }
    return 0;
}

// Returns 0 to quit, or to start again (s_restart).
void qol_still(void);

static int menu_open(const uint32_t *game) {
    if (!getenv("SLUG_NOW")) return menu_old(game);
    now_read();
    const int first_shape = s_now[0], first_area = s_now[0] == 2 || s_now[1], first_row = s_now[1],
              first_system = s_now[6];
    const int lang = 7 + SLUG_OP_game_language, first_lang = s_now[lang];
    int lang_seen = first_lang;
    Uint32 lang_when = 0;
    int shape_seen = first_shape, again = 0;
    Uint32 shape_when = 0;
    int redraw = 1, open = 1;
    s_preset_undo[0] = -1;
    s_preset_when = 0;
    unsigned was = 0;
    Uint32 shown = 0;
    if (s_audio) {
        SDL_PauseAudioDevice(s_audio, 1);
        SDL_ClearQueuedAudio(s_audio);
    }
    slug_menu_open(ng_slot_get());
    if (slug_crt_asks()) slug_crt_ask();
    // What opened it is usually still down.
    {
        int pad = 0;
        for (int p = 0; p < 2; p++)
            for (int b = 0; s_pad[p] && b < SDL_CONTROLLER_BUTTON_MAX; b++)
                pad |= SDL_GameControllerGetButton(s_pad[p], b);
        slug_menu_pad(pad);
    }
    int was_free = slug_buttons_free();
    while (open) {
        SDL_Event e;
        int did = SM_NONE, panel = slug_buttons_open();
        while (did == SM_NONE && SDL_PollEvent(&e)) {
            if (e.type == SDL_APP_WILLENTERBACKGROUND) qol_leaves(game);
            if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) slug_buttons_again();
            if (e.type == SDL_QUIT) {
                now_write();
                settings_save();
                return 0;
            }
            // The hints name what was used last.
            if (e.type == SDL_CONTROLLERBUTTONDOWN ||
                (e.type == SDL_CONTROLLERAXISMOTION && (e.caxis.value > 16000 || e.caxis.value < -16000))) {
                slug_menu_pad(1);
                redraw = 1;
            }
            if (e.type == SDL_KEYDOWN || e.type == SDL_MOUSEBUTTONDOWN) {
                slug_menu_pad(0);
                redraw = 1;
            }
            if (e.type == SDL_CONTROLLERDEVICEADDED) pad_added(e.cdevice.which);
            if (e.type == SDL_CONTROLLERDEVICEREMOVED) pad_removed(e.cdevice.which);
            if (full_event(&e)) {
                redraw = 1;
                continue;
            }
            if (e.type == SDL_WINDOWEVENT) redraw = 1;
            if (slug_buttons_open() && panel_event(&e)) {
                redraw = 1;
                continue;
            }
            if (e.type == SDL_KEYDOWN && !e.key.repeat &&
                (e.key.keysym.scancode == SDL_SCANCODE_ESCAPE || e.key.keysym.scancode == SDL_SCANCODE_F1 ||
                    e.key.keysym.scancode == SDL_SCANCODE_TAB))
                did = SM_CLOSED;
            // Start and Select together, as they open it.
            if (e.type == SDL_CONTROLLERBUTTONDOWN &&
                (e.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE ||
                    (slug_pad_player(e.cbutton.which + 1) >= 0 &&
                        ((e.cbutton.button == SDL_CONTROLLER_BUTTON_START &&
                             slug_pad_down(e.cbutton.which + 1, SDL_CONTROLLER_BUTTON_BACK)) ||
                            (e.cbutton.button == SDL_CONTROLLER_BUTTON_BACK &&
                                (slug_buttons_select(slug_pad_player(e.cbutton.which + 1)) ||
                                    slug_pad_down(e.cbutton.which + 1, SDL_CONTROLLER_BUTTON_START)))))))
                did = SM_CLOSED;
            if (e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION || e.type == SDL_FINGERUP) {
                slug_menu_pad(0);
                did = menu_finger(&e);
                redraw = 1;
            }
            // SDL makes a mouse of the first finger too
            if ((e.type == SDL_MOUSEMOTION && e.motion.which == SDL_TOUCH_MOUSEID) ||
                (e.type == SDL_MOUSEBUTTONDOWN && e.button.which == SDL_TOUCH_MOUSEID))
                continue;
            if (e.type == SDL_MOUSEMOTION || e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEWHEEL) {
                int mx, my, ww, wh;
                SDL_GetMouseState(&mx, &my);
                SDL_GetWindowSize(s_win, &ww, &wh);
                const float x = ww ? (float)mx * s_menu_w / ww : 0, y = wh ? (float)my * s_menu_h / wh : 0;
                const int what = e.type == SDL_MOUSEMOTION ? 0
                    : e.type == SDL_MOUSEWHEEL             ? (e.wheel.y > 0 ? 3 : 4)
                    : e.button.button == SDL_BUTTON_LEFT   ? 1
                    : e.button.button == SDL_BUTTON_RIGHT  ? 2
                                                           : -1;
                if (what >= 0) {
                    did = slug_menu_mouse(what, x - s_menu_x, y - s_menu_y);
                    redraw = 1;
                }
            }
        }
        const unsigned down = menu_down();
        // What closed the panel is no press in the menu.
        if (did == SM_NONE) did = panel || slug_buttons_open() ? slug_menu_rest(down) : slug_menu_held(down);
        if (down || down != was) redraw = 1;
        was = down;
        // Free play switched off: the coins need a button.
        const int free_now = slug_buttons_free();
        if (was_free && !free_now && did == SM_NONE) {
            for (int p = 0; p < 2; p++)
                if (s_pad[p] && !strcmp(slug_pad_get(p, K_SELECT), "none")) {
                    slug_buttons_coin();
                    break;
                }
        }
        was_free = free_now;
        switch (did) {
        case SM_CLOSED:
            open = 0;
            break;
        case SM_SAVE:
            ng_slot_set(slug_menu_slot());
            slug_menu_note(ng_state_save() == 0 ? "Saved." : "This couldn't be saved.");
            slug_menu_saved();
            redraw = 1;
            break;
        case SM_LOAD:
            ng_slot_set(slug_menu_slot());
            if (ng_state_load() == 0)
                open = 0;
            else {
                slug_menu_note("There's no save in this slot.");
                redraw = 1;
            }
            break;
        case SM_RESET:
            s_reset = 1;
            open = 0;
            break;
        case SM_COIN:
            s_pulse_coin = 8;
            open = 0;
            break;
        case SM_TEST:
            s_pulse_test = 8;
            for (int i = 0; i < 2; i++) { /* two notes, one after the other: 5 seconds */
                cap_say(SLUG_CAP_TEST_MENU);
            }
            open = 0;
            break;
        case SM_QUIT:
            now_write();
            settings_save();
            return 0;
        }
        const int said = slug_menu_answer(); // The settings at once, as in 3, 4 and 5
        if (said == 2) {
            preset_undo();
            s_now[0] = shape_seen = first_shape;
            s_now[1] = first_row;
            s_now[6] = first_system;
            s_now[lang] = lang_seen = first_lang;
            redraw = 1;
        }
        if (s_now[lang] != lang_seen) {
            lang_seen = s_now[lang];
            lang_when = SDL_GetTicks();
        }
        if (s_now[0] != shape_seen) {
            shape_seen = s_now[0];
            shape_when = SDL_GetTicks();
        }
        if ((s_now[0] == 2 || s_now[1]) != first_area || s_now[6] != first_system || s_now[lang] != first_lang) {
            const int only_lang = (s_now[0] == 2 || s_now[1]) == first_area && s_now[6] == first_system;
            if (said == 1)
                again = 1;
            else if (slug_menu_asking()) {
                if (!open) {
                    slug_menu_drop();
                    preset_undo();
                    s_now[0] = first_shape;
                    s_now[1] = first_row;
                    s_now[6] = first_system;
                    s_now[lang] = lang_seen = first_lang;
                }
            } else if (open && s_preset_when && (Sint32)(SDL_GetTicks() - s_preset_when) < 900) {
                // So the presets can be gone through first.
            } else if (open && only_lang && SDL_GetTicks() - lang_when < 900) {
                // The same for the languages.
            } else {
                slug_menu_ask(only_lang ? 2 : s_now[6] != first_system);
                open = 1;
                redraw = 1;
            }
        } else if (s_now[0] != first_shape)
            again = !open || SDL_GetTicks() - shape_when > 700;
        if (slug_crt_restart(open && slug_menu_is_open())) again = 1; // CRT output was changed
        if (again || !open) break;
        if (redraw || SDL_GetTicks() - shown > 60) {
            menu_show(game);
            redraw = 0;
            shown = SDL_GetTicks();
        }
        SDL_Delay(16);
    }
    ng_slot_set(slug_menu_slot());
    now_write();
    settings_save();
    if (again) {
        // slug-go starts it again where it was or, in the other play area, at its title.
        ng_save_here();
        s_restart = 1;
        return 0;
    }
    s_chord_wait = 1;
    slug_train_menu_closed();
    lag_lost();
    if (s_audio) SDL_PauseAudioDevice(s_audio, 0);
    s_next_tick = SDL_GetPerformanceCounter();
    return 1;
}

static int menu(const uint32_t *game) {
    qol_still(); // For Controller rumble
    slug_app_tell(SLUG_APP_MENU, 1);
    const int goes_on = menu_open(game);
    slug_app_tell(SLUG_APP_MENU, 0);
    return goes_on;
}

// ---- Another window in front (slug_qol.h): Pause when you switch away, Mute in the background ----
// It only counts as away once this window has been in front, and only when it hasn't been for a third of a second in a
// row. A full screen that starts or changes, or a new window for a shader, loses the front for less.
#include "../shared/slug_qol12.h"
static int s_was_front;     // It has been in front
static Uint32 s_front_when; // When it last was, or may have been changing
static Uint32 s_front_flags;
static SDL_Window *s_front_win;
static int s_behind;

static int qol_away(void) {
    const Uint32 now = SDL_GetTicks();
    Uint32 flags = SDL_GetWindowFlags(s_win);
#ifdef SLUG_TEST
    static int from = -1, to = -1; // For tests: SLUG_QOL_FOCUS=ms-ms, when another window is in front
    if (from == -1 && (!getenv("SLUG_QOL_FOCUS") || sscanf(getenv("SLUG_QOL_FOCUS"), "%d-%d", &from, &to) != 2))
        from = -2;
    if (from >= 0)
        flags = (int)now >= from && (int)now < to ? flags & ~(Uint32)SDL_WINDOW_INPUT_FOCUS
                                                  : flags | SDL_WINDOW_INPUT_FOCUS;
#endif
    // It is changing. A second is allowed for that.
    if (s_front_win != s_win || (flags ^ s_front_flags) & SDL_WINDOW_FULLSCREEN_DESKTOP) {
        if (s_front_win) s_front_when = now + 1000;
        s_front_win = s_win;
        s_front_flags = flags;
    }
    s_behind = s_was_front && !(flags & SDL_WINDOW_INPUT_FOCUS);
    if (flags & SDL_WINDOW_INPUT_FOCUS) {
        s_was_front = 1;
        if ((Sint32)(now - s_front_when) > 0) s_front_when = now;
        return 0;
    }
    return s_was_front && (Sint32)(now - s_front_when) > 333;
}

int qol_behind(void) { return s_behind; }

// When it is told nothing more for 150 ms because the game is stuck, it stops by itself.
void qol_shake(int player, int strength) {
    if (player >= 0 && player < 2 && s_pad[player])
        SDL_GameControllerRumble(s_pad[player], (Uint16)strength, (Uint16)strength, strength ? 150 : 0);
}

// The game waits in silence until the window is in front again. Returns 0 if it was closed.
static int qol_wait(const uint32_t *fb) {
    if (s_audio) {
        SDL_PauseAudioDevice(s_audio, 1);
        SDL_ClearQueuedAudio(s_audio);
    }
    qol_still();
    while (qol_away()) {
        SDL_Event e;
        if (!SDL_WaitEventTimeout(&e, 100)) continue;
        if (e.type == SDL_APP_WILLENTERBACKGROUND && fb) qol_leaves(fb);
        if (e.type == SDL_QUIT) return 0;
        if (e.type == SDL_CONTROLLERDEVICEADDED) pad_added(e.cdevice.which);
        if (e.type == SDL_CONTROLLERDEVICEREMOVED) pad_removed(e.cdevice.which);
        if (e.type == SDL_WINDOWEVENT &&
            (e.window.event == SDL_WINDOWEVENT_EXPOSED || e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) && fb)
            present(fb);
    }
    if (s_audio) {
        SDL_ClearQueuedAudio(s_audio);
        SDL_PauseAudioDevice(s_audio, 0);
    }
    s_next_tick = SDL_GetPerformanceCounter();
    return 1;
}

// The same on a CRT, but the desktop gets its own mode back meanwhile, whatever Pause when you switch away says.
static int crt_wait(const uint32_t *fb) {
    SDL_MinimizeWindow(s_win);
    slug_crt_away();
    if (!qol_wait(NULL)) return 0;
    if (!slug_crt_back()) { // No CRT any more: started again, slug-go says why and shows the normal picture
        now_write();
        settings_save();
        ng_save_here();
        s_restart = 1;
        return 0;
    }
    SDL_RestoreWindow(s_win);
#ifndef SLUG_TEST
    int x, y, w, h;
    slug_crt_screen(&x, &y, &w, &h);
    SDL_SetWindowFullscreen(s_win, 0);
    SDL_SetWindowPosition(s_win, x, y);
    SDL_SetWindowFullscreen(s_win, SDL_WINDOW_FULLSCREEN_DESKTOP);
#endif
    if (fb) present(fb);
    s_next_tick = SDL_GetPerformanceCounter();
    return 1;
}

// ---- Videos, screenshots and runs (slug_capture12.h): their keys, the same in every game ----
#include "../shared/slug_capture.h"
#include "../shared/slug_capture12.h"
static const uint32_t *s_cap_last; // The game's last picture

void slug_window_shot(void) {
    if (s_cap_last) cap12_shot(s_cap_last);
}

void slug_window_folder(const char *path) {
#ifdef __ANDROID__
    (void)path;
    slug_app_tell(SLUG_APP_GALLERY, 0); // What is in it is put there (Media.java)
#else
    SDL_OpenURL(path);
#endif
}

#ifdef __ANDROID__
void window_add_border(void) { slug_app_tell(SLUG_APP_BORDER, 0); }
#endif

// F11 and Alt+Enter: full screen, or the window again, in the game and in its menu. The launcher's row goes along.
static int full_event(const SDL_Event *e) {
    if (e->type != SDL_KEYDOWN || e->key.repeat || slug_crt_on()) return 0;
    if (e->key.keysym.scancode != SDL_SCANCODE_F11 &&
        !(e->key.keysym.scancode == SDL_SCANCODE_RETURN && (e->key.keysym.mod & KMOD_ALT)))
        return 0;
    slug_option_set(SO_FULL, !s_set.fullscreen);
    now_write();
    settings_save();
    return 1;
}

static void capture_event(const SDL_Event *e, const uint32_t *fb) {
    if (e->type == SDL_KEYDOWN && !e->key.repeat) {
        const int alt = (e->key.keysym.mod & KMOD_ALT) != 0, shift = (e->key.keysym.mod & KMOD_SHIFT) != 0;
        if (slug_hot(SLUG_BIND_SHOT, e->key.keysym.scancode)) {
            if (alt && shift)
                cap_last();
            else if (alt)
                cap_video();
            else if (!shift && !(e->key.keysym.mod & KMOD_CTRL))
                cap12_shot(fb);
        } else if (slug_hot(SLUG_BIND_DEBUG, e->key.keysym.scancode)) {
            slug_train_makers();
        } else if (slug_hot(SLUG_BIND_RECORD, e->key.keysym.scancode)) {
            if (shift)
                cap12_play();
            else
                cap12_run();
        }
    }
    // Both sticks pressed in: a video begins or ends.
    if (e->type == SDL_CONTROLLERBUTTONDOWN &&
        (e->cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSTICK ||
            e->cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSTICK)) {
        const int other = e->cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSTICK ? SDL_CONTROLLER_BUTTON_RIGHTSTICK
                                                                               : SDL_CONTROLLER_BUTTON_LEFTSTICK;
        if (slug_pad_player(e->cbutton.which + 1) >= 0 && slug_pad_down(e->cbutton.which + 1, other) &&
            !pad_plays(e->cbutton.which, "leftstick") && !pad_plays(e->cbutton.which, "rightstick"))
            cap_video();
    }
}

// ---- The wait for the next frame (slug_lag.h) ----
// Early frame looks at the controls in it, and the input lag readout hears of a press at once.
#include "../shared/slug_lag12.h"
// A press that isn't shown yet, in ms; the controls read for the next frame, and for the one on show.
static uint32_t s_press_at, s_read_at, s_read_was;

static void lag_heard(const SDL_Event *e) {
    int is = e->type == SDL_CONTROLLERBUTTONDOWN;
    if (e->type == SDL_KEYDOWN && !e->key.repeat)
        for (int p = 0; p < 2; p++)
            for (int i = 0; i < NKEYS; i++) is |= s_set.keys[p][i] == (int)e->key.keysym.scancode;
    if (is && !s_press_at) s_press_at = e->common.timestamp;
}

// The picture is handed to the screen.
static void lag_seen(void) {
    if (s_press_at && (Sint32)(s_press_at - s_read_was) <= 0) {
        lag_press((double)(Sint32)(SDL_GetTicks() - s_press_at));
        s_press_at = 0;
    }
    lag_presented();
}

// The controls as they are now.
static void lag_read(ng_input_t *in) {
    SDL_PumpEvents();
    memset(in, 0, sizeof *in);
    read_keys(in);
    s_read_at = SDL_GetTicks();
}

static void lag_wait(uint64_t freq) {
    const uint64_t earliest = s_next_tick - (uint64_t)((double)freq / 59.185606);
    for (;;) {
        const uint64_t now = SDL_GetPerformanceCounter();
        if (now >= s_next_tick) break;
        const int coin = s_pulse_coin, test = s_pulse_test;
        const uint32_t read = s_read_at;
        ng_input_t held;
        s_way_look = 1;
        lag_read(&held);
        s_way_look = 0;
        s_pulse_coin = coin;
        s_pulse_test = test;
        // Just a look, not the frame's own reading.
        s_read_at = read;
        const int what = lag_look(&held, now >= earliest);
        if (what == LAG_START) break;
        if (what == LAG_AGAIN) {
            const uint32_t *fb = lag_again(&held);
            s_read_was = SDL_GetTicks();
            s_overlay = 1;
            present(fb);
            s_overlay = 0;
            lag_seen();
            if (now < earliest) continue;
        }
        if (now >= earliest) lag_settle();
        if ((s_next_tick - now) * 1000 / freq < 1) break;
        SDL_Delay(1);
    }
    lag_settle();
}
// ---- The mouse pointer, as in 3, 4 and 5 (recomp-common's idle_cursor.h) ----
// Hidden after two seconds without moving, or always (Hide the mouse pointer); shown while the menu is open.
static Uint32 s_pointer_when; // The mouse last moved
static int s_pointer = 1;     // It is shown

static void pointer_show(int show) {
    if (show != s_pointer) SDL_ShowCursor(show ? SDL_ENABLE : SDL_DISABLE);
    s_pointer = show;
}
static void pointer_heard(const SDL_Event *e) {
    if ((e->type == SDL_MOUSEMOTION && e->motion.which != SDL_TOUCH_MOUSEID) ||
        (e->type == SDL_MOUSEBUTTONDOWN && e->button.which != SDL_TOUCH_MOUSEID) || e->type == SDL_MOUSEWHEEL)
        s_pointer_when = SDL_GetTicks();
}
static void pointer_frame(void) {
    static int always = -1;
    if (always < 0) {
        const char *v = getenv("RECOMP_HIDE_POINTER");
        always = v && !strcmp(v, "1");
    }
    if (!s_pointer_when) s_pointer_when = SDL_GetTicks();
    pointer_show(!always && SDL_GetTicks() - s_pointer_when < 2000);
}
static int menu_pointer(const uint32_t *game) {
    pointer_show(1);
    const int on = menu(game);
    s_pointer_when = SDL_GetTicks();
    s_state_held = 31;
    s_off_held = 3;
    return on;
}

// ---- Save states without the menu, as in 3, 4 and 5: the same slot as the menu's, and a word on what was done ----
const char *slug_attack_not_here(void);
static void state_do(unsigned press) {
    char words[64];
    const int slot = ng_slot_get(), load = !(press & 1);
    if (press & 3) {
        if (slug_menu_state_locked(load)) {
            slug_train_say(slug_attack_not_here());
            return;
        }
        const int done = (load ? ng_state_load() : ng_state_save()) == 0;
        if (load && done) {
            lag_lost();
            if (s_audio) SDL_ClearQueuedAudio(s_audio);
            s_next_tick = SDL_GetPerformanceCounter();
        }
        snprintf(words, sizeof words,
            load ? done ? "STATE LOADED  SLOT %d" : "NO STATE IN SLOT %d" : done ? "STATE SAVED  SLOT %d" : "STATE NOT SAVED",
            slot);
        slug_train_say(words);
    } else {
        ng_slot_set(slot + (press & 8 ? 1 : -1));
        slug_train_say(slug_menu_slot_line(ng_slot_get()));
    }
}

bool window_frame(const uint32_t *fb, ng_input_t *in) {
    static uint32_t last[NG_MAX_SCREEN_W * NG_SCREEN_H];
    if (fb) memcpy(last, fb, sizeof(uint32_t) * (size_t)ng_screen_w * NG_SCREEN_H);
    s_cap_last = last;
    unsigned state = 0;
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) slug_buttons_again();
        if (e.type == SDL_APP_WILLENTERBACKGROUND) qol_leaves(last);
        lag_heard(&e);
        pointer_heard(&e);
        if (e.type == SDL_QUIT) return false;
        if (e.type == SDL_CONTROLLERDEVICEADDED) pad_added(e.cdevice.which);
        if (e.type == SDL_CONTROLLERDEVICEREMOVED) pad_removed(e.cdevice.which);
        if (full_event(&e)) continue;
        capture_event(&e, last);
        state |= slug_state_key(&e);
        const SDL_Scancode key = e.type == SDL_KEYDOWN && !e.key.repeat ? e.key.keysym.scancode : SDL_SCANCODE_UNKNOWN;
        if (key == SDL_SCANCODE_ESCAPE && qol_esc_quits()) return false;
        if (key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_F1 ||
            (e.type == SDL_CONTROLLERBUTTONDOWN &&
                (e.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE ||
                    0 /* Start and Select together, as in every game */)))
            if (!menu_pointer(last)) return false;
    }
    slug_app_tools(slug_training_uses(T_REWIND) && !slug_attack_on(), slug_training_uses(T_SET) && !slug_attack_on(),
        slug_training_uses(T_FAST) && !slug_attack_on(), slug_train_stopped());
    state |= slug_state_pads();
    if (state & 16) return false; // Quit to launcher
    if (state) state_do(state);
#ifdef SLUG_TEST // SLUG_CRT_ESC=N: Esc is pressed at the Nth frame
    static int esc;
    if (getenv("SLUG_CRT_ESC") && ++esc == atoi(getenv("SLUG_CRT_ESC"))) {
        SDL_Event press = {.type = SDL_KEYDOWN};
        press.key.keysym.scancode = SDL_SCANCODE_ESCAPE;
        SDL_PushEvent(&press);
    }
#endif
    pointer_frame();
    if (qol_away() && slug_crt_on()) {
        if (!crt_wait(last)) return false;
    } else if (qol_away() && qol_pauses() && !qol_wait(last))
        return false;
    // The CRT's picture is there for the first time, or it couldn't be made: the menu asks or says so.
    static int seen;
    if (seen < 10)
        seen++;
    else if (slug_crt_asks() && !menu_pointer(last))
        return false;
    s_read_was = s_read_at;
    // Otherwise after the wait, which is up to a frame later.
    if (!lag_on()) {
        s_read_at = SDL_GetTicks();
        read_keys(in);
    }
    if (fb) {
        s_overlay = 1;
        present(fb);
        s_overlay = 0;
        lag_seen();
    }
    // Start and Select together always do, as in 3, 4 and 5.
    if (t_chord() && !menu_pointer(last)) return false;
    /* Pace to the MVS refresh rate, 59.1856 Hz. */
    uint64_t freq = SDL_GetPerformanceFrequency();
    s_next_tick += (uint64_t)((double)freq / 59.185606 / (slug_train_fast() ? slug_train_fast() : 1));
    uint64_t now = SDL_GetPerformanceCounter();
    if (s_crt_pace && !slug_train_fast()) {
        // present() has waited for the CRT's refresh. A frame still never comes sooner than nearly a refresh after the
        // last, in case it didn't.
        static uint64_t shown;
        s_next_tick = shown + (uint64_t)((double)freq / 59.185606 * 0.97);
        shown = now;
    }
    if (now < s_next_tick && lag_watch() && !slug_train_fast())
        lag_wait(freq);
    else if (now < s_next_tick)
        SDL_Delay((Uint32)((s_next_tick - now) * 1000 / freq));
    else if (now - s_next_tick > freq / 10) s_next_tick = now;
    if (lag_on()) lag_read(in);
    lag_awake();
    return true;
}

void window_close(void) {
    qol_still();
    settings_save();
    for (int s = 0; s < 8; s++)
        if (s_seat[s]) SDL_GameControllerClose(s_seat[s]);
    if (s_audio) SDL_CloseAudioDevice(s_audio);
    if (s_tex) SDL_DestroyTexture(s_tex);
    if (s_ren) SDL_DestroyRenderer(s_ren);
    shade_close();
    if (s_win) SDL_DestroyWindow(s_win);
    SDL_Quit();
}

#if SLUG_GAME == SLUG_MS1
#define DECK_TITLE "METAL SLUG 1"
#define DECK_SHOW 0
#elif SLUG_GAME == SLUG_MSX
#define DECK_TITLE "METAL SLUG X"
#define DECK_SHOW 1
#else
#define DECK_TITLE "METAL SLUG 2"
#define DECK_SHOW 1
#endif
#define DECK_HINT "Menu  Start    LB  Pause"

// A single SDL window stays open from the selector to gameplay.
#include "dips.h"
#define deck_free slug_settings.freeplay

int deck_select(int *speed, int *view, int *aspect) {
    int a = 0, b = 0, c = 0;
    *view = 2; // The whole picture of a Steam Deck, 16:10
#ifdef SLUG_ANDROID
    *aspect = 1; // A phone is wider than that: 16:9 to begin with
#endif
    int full = 1;
    const char *setup = getenv("SLUG_SETUP");
    if (setup && sscanf(setup, "%d%d%d%d", speed, view, aspect, &full) != 4) return -1;
    FILE *f = setup ? NULL : fopen("deck.ini", "r");
    if (f) {
        if (fscanf(f, "%d%d%d", &a, &b, &c) == 3 && (unsigned)a < 2 && (unsigned)b < 3 && (unsigned)c < 2) {
            *speed = a;
            *view = b;
            *aspect = c;
        }
        int sw = 1;
        if (fscanf(f, "%d", &sw) == 1 && (unsigned)sw < 2) deck_free = sw;
        char rest[80];
        if (fgets(rest, sizeof rest, f)) {
            char all[96];
            snprintf(all, sizeof all, "%d %s", deck_free, rest);
            slug_read(all, &slug_settings);
        }
        fclose(f);
    }
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER)) return -1;
    slug_winsize_start();
    if (setup && shade_start(DECK_TITLE, full)) return 1;
    int wide = 1280, high = 800;
    slug_winsize_read(&wide, &high);
    s_win = slug_crt_on() ? crt_window(DECK_TITLE) : SDL_CreateWindow(DECK_TITLE, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, wide, high,
        full ? SDL_WINDOW_FULLSCREEN_DESKTOP : SDL_WINDOW_RESIZABLE);
    if (!s_win) return -1;
    s_ren = SDL_CreateRenderer(s_win, -1, SDL_RENDERER_ACCELERATED);
    if (!s_ren) s_ren = SDL_CreateRenderer(s_win, -1, SDL_RENDERER_SOFTWARE);
    if (!s_ren) return -1;
#ifdef __linux__
    screen_say(s_ren);
#endif
    if (slug_crt_on()) s_crt_pace = !SDL_RenderSetVSync(s_ren, 1);
    if (setup) return 1;
    ng_screen_w = 360;
    s_tex = SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 360, NG_SCREEN_H);
    if (!s_tex) return -1;
    static const uint32_t blank[360 * NG_SCREEN_H];
    const char *views[] = {"Original", "Wide", "Extended"};
    int sel = 0, sub = 0;
    slug_dips *v = &slug_settings;
    for (;;) {
        char lines[8][40] = {"Play", "", "", "", "", "", DECK_HINT};
        snprintf(lines[1], 40, "Display    < %s >", views[*view]);
        snprintf(lines[2], 40, "Aspect     < %s >", !*view ? "Original" : *aspect ? "16:9" : "16:10");
        snprintf(lines[3], 40, "Timing     < %s >", *speed ? "Optimized" : "Arcade");
        strcpy(lines[4], "DIP Switches       >");
        if (!deck_free) strcpy(lines[5], "View  Add credit");
        if (sub) {
            snprintf(lines[0], 40, "Difficulty   < %d >", v->level);
            snprintf(lines[1], 40, "Lives        < %d >", v->lives);
            snprintf(lines[2], 40, "Continue     < %s >", v->cont ? "On" : "Off");
            snprintf(lines[3], 40, "Play time    < %d >", v->time);
            snprintf(lines[4], 40, "Free Play    < %s >", deck_free ? "On" : "Off");
            if (DECK_SHOW) snprintf(lines[5], 40, "Show level   < %s >", v->show ? "On" : "Off");
            strcpy(lines[5 + DECK_SHOW], "Arcade defaults");
            strcpy(lines[6 + DECK_SHOW], "Back");
            draw_menu(blank, "DIP SWITCHES", lines, 7 + DECK_SHOW, sel, "A  Select       B  Back");
        } else
            draw_menu(blank, DECK_TITLE, lines, 7, sel, "A  Select       B  Exit");
        SDL_Event e;
        if (!SDL_WaitEventTimeout(&e, 100)) continue;
        if (e.type == SDL_QUIT) return 0;
        if (e.type == SDL_CONTROLLERDEVICEADDED) pad_added(e.cdevice.which);
        if (e.type == SDL_CONTROLLERDEVICEREMOVED) pad_removed(e.cdevice.which);
        int ev = menu_event(&e);
        if (sub) {
            int step = ev == EV_LEFT ? -1 : 1;
            if (ev == EV_BACK || (ev == EV_OK && sel == 6 + DECK_SHOW)) {
                sub = 0;
                sel = 4;
            } else if (ev == EV_UP || ev == EV_DOWN)
                sel = (sel + (ev == EV_UP ? 6 + DECK_SHOW : 1)) % (7 + DECK_SHOW);
            else if (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_OK) {
                if (sel == 0) v->level = (v->level - 1 + 8 + step) % 8 + 1;
                if (sel == 1) v->lives = (v->lives - 1 + 9 + step) % 9 + 1;
                if (sel == 2) v->cont ^= 1;
                if (sel == 3) v->time = 60 + (v->time - 60 + 40 + step * 10) % 40;
                if (sel == 4) v->freeplay ^= 1;
                if (DECK_SHOW && sel == 5) v->show ^= 1;
                if (sel == 5 + DECK_SHOW && ev == EV_OK) *v = (slug_dips){0, 4, 3, 1, 60};
            }
            continue;
        }
        if (ev == EV_BACK) return 0;
        if (ev == EV_UP || ev == EV_DOWN) {
            int step = ev == EV_UP ? 4 : 1;
            sel = (sel + step) % 5;
            if (sel == 2 && !*view) sel = (sel + step) % 5;
        } else if (ev == EV_OK && !sel)
            break;
        else if (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_OK) {
            if (sel == 1)
                *view = (*view + (ev == EV_LEFT ? 2 : 1)) % 3;
            else if (sel == 2)
                *aspect ^= 1;
            else if (sel == 3)
                *speed ^= 1;
            else if (sel == 4) {
                sub = 1;
                sel = 0;
            }
        }
    }
    f = fopen("deck.ini", "w");
    if (f) {
        fprintf(f, "%d %d %d %d %d %d %d %d %d\n", *speed, *view, *aspect, deck_free, v->level, v->lives, v->cont,
            v->time, v->show);
        fclose(f);
    }
    SDL_DestroyTexture(s_tex);
    s_tex = NULL;
    return 1;
}
