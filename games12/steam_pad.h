// The Steam Controller without Steam, for 1, 2, 2 Turbo and X: SDL2 knows neither the one of 2026 nor, unless told to,
// the one of 2015, but SDL3 (beside the program for 3, 4 and 5) does. It is loaded here for these two only: what it
// reads goes into a virtual gamepad of SDL2, which is then like any other. Without one nothing changes: every other
// gamepad stays SDL2's. Started by Steam, Steam's own gamepad is there instead.
#ifndef STEAM_PAD_H
#define STEAM_PAD_H
#include <SDL.h>
#include <stdbool.h>

static struct {
    void *lib;
    int state; // 0 not looked yet, 1 there, -1 not to be had
    bool (SDLCALL *SetHint)(const char *, const char *);
    void (SDLCALL *SetMainReady)(void);
    bool (SDLCALL *InitSubSystem)(Uint32);
    void (SDLCALL *UpdateGamepads)(void);
    Uint32 *(SDLCALL *GetGamepads)(int *);
    Uint16 (SDLCALL *GetGamepadVendorForID)(Uint32);
    Uint16 (SDLCALL *GetGamepadProductForID)(Uint32);
    void *(SDLCALL *OpenGamepad)(Uint32);
    void (SDLCALL *CloseGamepad)(void *);
    bool (SDLCALL *GamepadConnected)(void *);
    bool (SDLCALL *GetGamepadButton)(void *, int);
    Sint16 (SDLCALL *GetGamepadAxis)(void *, int);
    bool (SDLCALL *RumbleGamepad)(void *, Uint16, Uint16, Uint32);
    void (SDLCALL *free)(void *);
} s_sdl3;
typedef struct {
    void *pad;          // SDL3's
    SDL_Joystick *joy;  // SDL2's virtual one
    Uint32 id;
} SteamPad;
static SteamPad s_steam[4];

static bool steam_pad_load(void) {
#ifdef _WIN32
    static const char *const names[] = {"SDL3.dll"};
#elif defined(__APPLE__)
    static const char *const names[] = {"libSDL3.0.dylib"};
#else
    static const char *const names[] = {"libSDL3.so.0"};
#endif
    if (SDL_getenv("SteamGameId") || SDL_getenv("SteamAppId")) return false;
    char *base = SDL_GetBasePath(), path[1024];
    static const char *const in[] = {"", "lib/", NULL};
    for (int i = 0; i < 3 && !s_sdl3.lib; i++) {
        SDL_snprintf(path, sizeof path, "%s%s%s", in[i] && base ? base : "", in[i] ? in[i] : "", names[0]);
        s_sdl3.lib = SDL_LoadObject(path);
    }
    SDL_free(base);
    if (!s_sdl3.lib) return false;
#define GET(name) if (!(*(void **)&s_sdl3.name = SDL_LoadFunction(s_sdl3.lib, "SDL_" #name))) return false
    GET(SetHint); GET(SetMainReady); GET(InitSubSystem); GET(UpdateGamepads); GET(GetGamepads);
    GET(GetGamepadVendorForID); GET(GetGamepadProductForID); GET(OpenGamepad); GET(CloseGamepad); GET(GamepadConnected);
    GET(GetGamepadButton); GET(GetGamepadAxis); GET(RumbleGamepad); GET(free);
#undef GET
    // Only the driver for these controllers: SDL3 leaves all others alone
    static const char *const hints[][2] = {{"SDL_NO_SIGNAL_HANDLERS", "1"}, {"SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", "1"},
        {"SDL_JOYSTICK_HIDAPI", "0"}, {"SDL_JOYSTICK_HIDAPI_STEAM", "1"}, {"SDL_XINPUT_ENABLED", "0"},
        {"SDL_JOYSTICK_RAWINPUT", "0"}, {"SDL_JOYSTICK_WGI", "0"}, {"SDL_JOYSTICK_GAMEINPUT", "0"},
#ifdef __APPLE__
        {"SDL_JOYSTICK_MFI", "0"}, {"SDL_JOYSTICK_IOKIT", "0"},
#endif
        {"SDL_JOYSTICK_DIRECTINPUT", "0"}};
    for (size_t i = 0; i < SDL_arraysize(hints); i++) s_sdl3.SetHint(hints[i][0], hints[i][1]);
    s_sdl3.SetMainReady();
    return s_sdl3.InitSubSystem(0x2000 /* SDL_INIT_GAMEPAD */);
}

static bool steam_pad_ours(Uint16 vendor, Uint16 product) {
    if (vendor != 0x28de) return false;
    if (product >= 0x1302 && product <= 0x1305) return true; // 2026, by cable, Bluetooth and its puck
#if defined(_WIN32) || defined(__APPLE__)
    if (product == 0x1102 || product == 0x1105 || product == 0x1106 || product == 0x1142) return true; // 2015
#endif
    return false; // (on Linux the system itself makes a gamepad of the one of 2015)
}

// SDL2 asks for the state whenever it reads its gamepads
static void SDLCALL steam_pad_read(void *of) {
    SteamPad *s = of;
    if (!s->pad || !s->joy) return;
    s_sdl3.UpdateGamepads();
    // (the first 15 buttons and the axes have the same numbers in both; a trigger is 0 to 32767 there)
    for (int i = 0; i < 15; i++) SDL_JoystickSetVirtualButton(s->joy, i, s_sdl3.GetGamepadButton(s->pad, i));
    for (int i = 0; i < 6; i++) {
        const int v = s_sdl3.GetGamepadAxis(s->pad, i);
        SDL_JoystickSetVirtualAxis(s->joy, i, (Sint16)(i < 4 ? v : v * 2 - 32768));
    }
}
static int SDLCALL steam_pad_rumble(void *of, Uint16 low, Uint16 high) {
    SteamPad *s = of;
    return s->pad && s_sdl3.RumbleGamepad(s->pad, low, high, low || high ? 1000 : 0) ? 0 : -1;
}

static void steam_pad_gone(SteamPad *s) {
    const SDL_JoystickID id = SDL_JoystickInstanceID(s->joy);
    for (int i = 0; i < SDL_NumJoysticks(); i++)
        if (SDL_JoystickGetDeviceInstanceID(i) == id) {
            SDL_JoystickDetachVirtual(i);
            break;
        }
    SDL_JoystickClose(s->joy);
    s_sdl3.CloseGamepad(s->pad);
    SDL_memset(s, 0, sizeof *s);
}

// Looks for one that came or went, once a second
static void steam_pads(void) {
    static Uint32 next;
    const Uint32 now = SDL_GetTicks();
    if (s_sdl3.state < 0 || (s_sdl3.state && (Sint32)(now - next) < 0) || !SDL_WasInit(SDL_INIT_GAMECONTROLLER)) return;
    next = now + 1000;
    if (!s_sdl3.state && (s_sdl3.state = steam_pad_load() ? 1 : -1) < 0) return;
    s_sdl3.UpdateGamepads();
    for (int k = 0; k < 4; k++)
        if (s_steam[k].pad && !s_sdl3.GamepadConnected(s_steam[k].pad)) steam_pad_gone(&s_steam[k]);
    int n = 0;
    Uint32 *ids = s_sdl3.GetGamepads(&n);
    for (int i = 0; ids && i < n; i++) {
        const Uint16 vendor = s_sdl3.GetGamepadVendorForID(ids[i]), product = s_sdl3.GetGamepadProductForID(ids[i]);
        SteamPad *to = NULL;
        bool known = !steam_pad_ours(vendor, product);
        for (int k = 3; k >= 0; k--) {
            if (!s_steam[k].pad) to = &s_steam[k];
            else if (s_steam[k].id == ids[i]) known = true;
        }
        for (int k = 0; !known && k < SDL_NumJoysticks(); k++) // (SDL2 has it already, told to by hand)
            known = SDL_IsGameController(k) && !SDL_JoystickIsVirtual(k) && SDL_JoystickGetDeviceVendor(k) == vendor &&
                    SDL_JoystickGetDeviceProduct(k) == product;
        if (known || !to || !(to->pad = s_sdl3.OpenGamepad(ids[i]))) continue;
        to->id = ids[i];
        SDL_VirtualJoystickDesc d = {0};
        d.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
        d.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
        d.naxes = 6, d.nbuttons = 15;
        d.vendor_id = vendor, d.product_id = product;
        d.button_mask = (1u << 15) - 1, d.axis_mask = (1u << 6) - 1;
        d.name = "Steam Controller";
        d.userdata = to;
        d.Update = steam_pad_read;
        d.Rumble = steam_pad_rumble;
        const int index = SDL_JoystickAttachVirtualEx(&d);
        if (index >= 0) to->joy = SDL_JoystickOpen(index);
        if (!to->joy) {
            fprintf(stderr, "[neogeorecomp] Steam Controller: %s\n", SDL_GetError());
            s_sdl3.CloseGamepad(to->pad);
            SDL_memset(to, 0, sizeof *to);
        }
    }
    s_sdl3.free(ids);
}
#define SDL_PollEvent(e) (steam_pads(), SDL_PollEvent(e))
#define SDL_WaitEventTimeout(e, ms) (steam_pads(), SDL_WaitEventTimeout(e, ms))
#endif
