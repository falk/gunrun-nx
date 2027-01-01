// The comforts all six games have, the same names, words and behavior everywhere: the list (the launcher: go.cpp; the
// menus: slug_qol12.cpp for 1, 2 and X, games345/features.cpp for 3, 4 and 5) and what they look at in the game's own
// memory. Nothing here ever writes to the game. The first choice is the usual one.
// X(key in settings.ini, tab, title, what it does, choices...)
#pragma once
#define SLUG_QOL(X)                                                                                                    \
    X(pause_unfocused, "System", "Pause when you switch away",                                                         \
        "Pauses the game and its sound while you're in another window, and carries on when you come back.", "On",      \
        "Off")                                                                                                         \
    X(autosave, "System", "Autosave",                                                                                  \
        "Saves by itself at the start of each mission. It never touches your own saves. Load it from the launcher's "  \
        "Saves page.",                                                                                                 \
        "On", "Off")                                                                                                   \
    X(esc_quits, "System", "Esc closes the game",                                                                      \
        "Esc closes the game right away instead of opening the menu, like in MAME. F1 still opens the menu.", "Off",   \
        "On")                                                                                                          \
    X(sound_filter, "Audio", "Sound filter",                                                                           \
        "The Neo Geo's sound can be harsh on headphones and good speakers. Soft takes the edge off, and Softer takes " \
        "off more. Off leaves the sound as it is.",                                                                    \
        "Off", "Soft", "Softer")                                                                                       \
    X(mute_unfocused, "Audio", "Mute in the background",                                                               \
        "No sound while you're in another window. Only matters if Pause when you switch away is off.", "Off", "On")    \
    X(rapid_fire, "Controls", "Rapid fire",                                                                            \
        "Hold the shoot button to keep firing. In a Slug, Vulcan Fix comes first: with it on, holding still locks "    \
        "the angle.",                                                                                                  \
        "Off", "On")                                                                                                   \
    X(rumble, "Controls", "Controller rumble", "Shakes your controller when you fire and when you get hit.", "Off",    \
        "On")                                                                                                          \
    X(vsync, "Display", "V-Sync",                                                                                      \
        "Stops the picture from tearing by waiting for your screen. It adds a little input lag and needs a screen of " \
        "60 Hz or more.",                                                                                              \
        "Off", "On")                                                                                                   \
    X(fps60, "Display", "60fps",                                                                                       \
        "Draws an extra picture between every two of the game's own, so everything moves more smoothly. The game "     \
        "itself "                                                                                                      \
        "doesn't change. Works best with Speed on Optimized. It adds 1/60 of a second of input lag, and you may see "  \
        "glitches. Turns the options under Less input lag off.",                                                       \
        "Off", "On")

// The same for the rows that came later: behind all others in the launcher's list, whose first ones are read by their place
#define SLUG_FLASH(X)                                                                                                  \
    X(screen_flashes, "Display", "Screen flashes",                                                                     \
        "The white flashes that fill the screen when you fire the shotgun, and in some explosions. Turn them off if "  \
        "they bother your eyes. Smaller flashes, like the ones on enemies you hit, stay.",                             \
        "On", "Off")                                                                                                   \
    X(show_credits, "Game", "Show credits",                                                                            \
        "The number of coins at the bottom of the screen. With Free play on, you don't need it.",                      \
        "On", "Off")                                                                                                   \
    X(boss_health, "Display", "Boss health bar", SLUG_BOSS_WORDS, "Off", "On")                                         \
    X(slug_attack, "Controls", "Slug attack", SLUG_ATTACK_WORDS, "Shoot + Jump", "D")

// (1, 2, 2 Turbo, X and 3: in 4 and 5 D is the game's own button for it)
#define SLUG_ATTACK_WORDS                                                                                              \
    "The button that makes your Slug charge and blow up. With D, pressing Shoot and Jump together no longer does it, so " \
    "you can jump while you keep firing. D is V on the keyboard and Y on a gamepad, unless you changed it."

#define SLUG_BOSS_WORDS "Shows a boss's name and how much health it has left, at the top of the screen."

// ... and one that says itself when it changes (slug_music.h)
#define SLUG_MUSIC(X)                                                                                                  \
    X(custom_soundtrack, "Audio", "Custom soundtrack",                                                                 \
        "Plays your own music instead of the game's, from the game's soundtrack folder. Give a file the name of the "   \
        "song it replaces (songs.txt in the folder lists them), or put in any music and it plays one file after "       \
        "another. Ogg, MP3, FLAC and WAV. If you change this while you play, it starts with the next song.",            \
        "On", "On, shuffled", "Off")

// The two right after Volume (slug_parts.h)
#define SLUG_LEVELS "100%", "90%", "80%", "70%", "60%", "50%", "40%", "30%", "20%", "10%", "Muted"
#define SLUG_VOLUMES(X)                                                                                                \
    X(music_volume, "Audio", "Music volume", "How loud the music is.", SLUG_LEVELS)                                    \
    X(effects_volume, "Audio", "Effects volume", "How loud the sound effects and voices are.", SLUG_LEVELS)

enum {

#define X(key, ...) SLUG_QOL_##key,
    SLUG_QOL(X)
    SLUG_FLASH(X)
    SLUG_MUSIC(X)
    SLUG_VOLUMES(X)
#undef X
        SLUG_QOL_COUNT
};
#ifdef __cplusplus
// Controller rumble was Off, Light or Strong once: Light's number is On's, and Strong is On now too. Before the choices
// are read
template <class Ini> bool SlugOldChoices(Ini &ini) {
    if (ini.get("features", "rumble") != "2") {
        return false;
    }
    ini.set("features", "rumble", "1");
    return true;
}
#endif
// The same for one start: GunRun --play GAME --esc-quits
#include <stdlib.h>
static inline int SlugEscQuits(void) {
    const char *asked = getenv("RECOMP_ESC_QUITS");
    return asked && asked[0] == '1';
}
#define SLUG_AUTOSAVE_SLOT 100 /* The player's are 1 to 99, and 0 keeps the place over a restart */
