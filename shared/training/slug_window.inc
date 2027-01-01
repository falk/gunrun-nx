/* The window's side of the training tools (appended to the players' window.c): the tools' buttons, the overlay over
 * the picture. The pause menu is launcher/shared's. */
#include "slug_training.h"

extern uint8_t *bus_wram(void);
int slug_attack_on(void);

enum { T_REWIND = 1 << 10, T_BACK = 1 << 11, T_SET = 1 << 12, T_FAST = 1 << 13, T_REPLAY = 1 << 14 }; /* bindings.h's */

static const uint32_t t_bit[5] = {T_REWIND, T_BACK, T_SET, T_FAST, T_REPLAY};

static const char *t_bind(int tool, int pad, int player) { /* Set up buttons may have changed it since the start */
    const char *n = slug_buttons_bind(tool, pad, player);
    return n ? n : slug_bind(tool, pad, player);
}

static SDL_Scancode t_key(int tool, int player) {
    static const SDL_Scancode usual[SLUG_BINDS] = {
        SDL_SCANCODE_R, SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_BACKSLASH, SDL_SCANCODE_TAB, SDL_SCANCODE_RIGHTBRACKET,
        SDL_SCANCODE_F5, SDL_SCANCODE_F9, SDL_SCANCODE_F6, SDL_SCANCODE_F7, SDL_SCANCODE_UNKNOWN,
        SDL_SCANCODE_P, SDL_SCANCODE_O, SDL_SCANCODE_F8, SDL_SCANCODE_F12, SDL_SCANCODE_F2, SDL_SCANCODE_F3,
        SDL_SCANCODE_UNKNOWN};
    const char *n = t_bind(tool, 0, player);
    if (!*n) return player ? SDL_SCANCODE_UNKNOWN : usual[tool];
    return SDL_GetScancodeFromName(n);
}

static int t_pad(SDL_GameController *c, int tool, int player) {
    static const char *const usual[SLUG_BINDS] = {
        "lefttrigger", "leftshoulder", "rightshoulder", "righttrigger", "rightstick", "", "", "", "", "", "", "", "", "", "", "", ""};
    const char *n = t_bind(tool, 1, player);
    if (!*n) n = usual[tool];
    const SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(n);
    if (b != SDL_CONTROLLER_BUTTON_INVALID) return SDL_GameControllerGetButton(c, b);
    const SDL_GameControllerAxis a = SDL_GameControllerGetAxisFromString(n);
    return a != SDL_CONTROLLER_AXIS_INVALID && SDL_GameControllerGetAxis(c, a) > 16000;
}

/* A key a tool that is on has is not also the game's (R is player 2's usual up) */
static int slug_key_taken(SDL_Scancode k) {
    for (int t = 0; t < 5; t++)
        if (slug_training_uses(t_bit[t]) && t_key(t, 0) == k) return 1;
    return 0;
}

/* A key the player chose for a tool or a save state */
static int slug_key_bound(SDL_Scancode k) {
    for (int t = 0; t < SLUG_BINDS; t++)
        for (int p = 0; p < 2; p++)
            if (k != SDL_SCANCODE_UNKNOWN && t_key(t, p) == k) return 1;
    return 0;
}

/* A hotkey (SLUG_BIND_PAUSE on) is this key, and no control of the game or tool has it */
static int slug_hot(int bind, SDL_Scancode k) {
    if (k == SDL_SCANCODE_UNKNOWN || (t_key(bind, 0) != k && t_key(bind, 1) != k)) return 0;
    for (int i = 0; i < NKEYS * 2; i++)
        if (i % NKEYS != K_SELECT && s_set.keys[i / NKEYS][i % NKEYS] == k) return 0;
    for (int t = 0; t < 5; t++)
        if (t_key(t, 0) == k || t_key(t, 1) == k) return 0;
    return 1;
}
static int slug_hot_held(int bind, const Uint8 *k) {
    for (int p = 0; p < 2; p++) {
        const SDL_Scancode key = t_key(bind, p);
        if (key != SDL_SCANCODE_UNKNOWN && k[key] && slug_hot(bind, key)) return 1;
    }
    return 0;
}

/* Save state, Load state, the slot before and after, Quit to launcher: bits 1, 2, 4, 8, 16 as they are pressed. The player's keys
 * and gamepad buttons */
static int s_state_starting = 1; /* A key held since before the start arrives as a press: none counts for half a second */

static unsigned slug_state_key(const SDL_Event *e) {
    unsigned bits = 0;
    if (e->type != SDL_KEYDOWN || e->key.repeat || s_state_starting) return 0;
    const SDL_Scancode k = e->key.keysym.scancode;
    if (k == SDL_SCANCODE_UNKNOWN) return 0; /* A key without a name is not one that was never chosen */
    for (int i = 0; i < 5; i++)
        if (slug_hot(SLUG_BIND_STATES + i, k))
            bits |= 1u << i;
    return bits;
}

static unsigned s_state_held = 31; /* What is down as the game starts or the menu closes is no press */

static unsigned slug_state_pads(void) {
    unsigned now = 0;
    for (int i = 0; i < 5; i++)
        for (int p = 0; p < 2; p++)
            if (s_pad[p] && t_pad(s_pad[p], SLUG_BIND_STATES + i, p)) now |= 1u << i;
    const unsigned pressed = now & ~s_state_held;
    s_state_held = now;
    static Uint32 began;
    if (!began) began = SDL_GetTicks() | 1;
    if (s_state_starting && SDL_GetTicks() - began > 500) s_state_starting = 0;
    return s_state_starting ? 0 : pressed;
}

/* Rewind's or Fast forward's button while it is off in the menu: says so, once a press. Their usual gamepad buttons, and
 * what plays the game, don't count */
static unsigned s_off_held = 3; /* What is down as the game starts or the menu closes is no press */

static void slug_tools_off(const Uint8 *k) {
    static const char *const words[2] = {"REWIND IS OFF. TURN IT ON UNDER TRAINING.", "FAST FORWARD IS OFF. TURN IT ON UNDER TRAINING."};
    static const int tool[2] = {0, 3};
    unsigned now = 0;
    for (int i = 0; i < 2; i++) {
        if (slug_training_uses(t_bit[tool[i]])) continue;
        for (int p = 0; p < 2; p++) {
            const SDL_Scancode key = t_key(tool[i], p);
            int game = key == SDL_SCANCODE_UNKNOWN;
            for (int a = 0; a < NKEYS * 2; a++) game |= s_set.keys[a / NKEYS][a % NKEYS] == key;
            const char *own = t_bind(tool[i], 1, p);
            if ((!game && k[key]) ||
                (*own && s_pad[p] && strcmp(own, i ? "righttrigger" : "lefttrigger") && t_pad(s_pad[p], tool[i], p) &&
                    !pad_plays(SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(s_pad[p])), own)))
                now |= 1u << i;
        }
    }
    const unsigned pressed = now & ~s_off_held;
    s_off_held = now;
    /* 10FDAF is 2 from Start until the game is over: not in the title and the demos */
    if (!pressed || bus_wram()[0xFDAF] != 2 || slug_attack_on() || slug_train_stopped()) return;
    slug_train_say(words[!(pressed & 1)]);
}

static uint32_t slug_tools(const ng_input_t *in) {
    (void)in;
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    uint32_t bits = 0;
    slug_tools_off(k);
    for (int t = 0; t < 5; t++) {
        if (!slug_training_uses(t_bit[t])) continue;
        for (int p = 0; p < 2; p++) {
            const SDL_Scancode key = t_key(t, p);
            if ((key != SDL_SCANCODE_UNKNOWN && k[key]) || (s_pad[p] && t_pad(s_pad[p], t, p))) bits |= t_bit[t];
        }
    }
    /* Frame advance's keys (and fast forward's, while stopped) */
    if (slug_hot_held(SLUG_BIND_PAUSE, k)) bits |= 1u << 15;
    if (slug_hot_held(SLUG_BIND_STEP, k)) bits |= 1u << 16;
    if (k[SDL_SCANCODE_RETURN]) bits |= 1u << 20; /* Score attack's box */
    if (slug_train_stopped() && (k[t_key(3, 0)] || (s_pad[0] && t_pad(s_pad[0], 3, 0)))) bits |= T_FAST;
    return bits;
}

static void slug_clear_audio(void) {
    if (s_audio) SDL_ClearQueuedAudio(s_audio);
}

void slug_window_init(void) {
    static const slug_window w = {slug_tools, slug_clear_audio};
    slug_train_window(&w);
}

/* A picture with red in the low byte over, or in place of, the game's */
static void slug_blit(const uint32_t *px, int w, int h, SDL_Rect dst, int blend) {
    static SDL_Texture *tex;
    static int tw, th;
    if (!tex || tw != w || th != h) {
        if (tex) SDL_DestroyTexture(tex);
        tex = SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        tw = w;
        th = h;
    }
    SDL_SetTextureBlendMode(tex, blend ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
    SDL_UpdateTexture(tex, NULL, px, w * 4);
    SDL_RenderCopy(s_ren, tex, NULL, &dst);
}

static int s_chord_wait; /* The menu has just closed: not again before Start and Back are let go */

static int t_chord(void) { /* Start and Back together, or Back alone (slug_buttons_select) */
    static int held;
    int both = 0, start = 0;
    for (int i = 0; i < 2; i++) start |= s_pad[i] && (SDL_GameControllerGetButton(s_pad[i], SDL_CONTROLLER_BUTTON_START) ||
                                                      SDL_GameControllerGetButton(s_pad[i], SDL_CONTROLLER_BUTTON_BACK));
    if (!start) s_chord_wait = 0;
    for (int i = 0; i < 2; i++)
        both |= s_pad[i] && (slug_buttons_select(i) || SDL_GameControllerGetButton(s_pad[i], SDL_CONTROLLER_BUTTON_START)) &&
            SDL_GameControllerGetButton(s_pad[i], SDL_CONTROLLER_BUTTON_BACK);
    const int now = both && !held && !s_chord_wait;
    held = both;
    return now;
}
