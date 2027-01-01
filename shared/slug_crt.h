// SPDX-License-Identifier: GPL-3.0-only
// CRT output in the games: the picture on a real CRT, at the game's own lines and rate. slug-go has a program of its own
// switch the screen before the game starts (launcher/crt/crt.cpp) and tells the game with these:
//   SLUG_CRT          "x y width height ask in out": the screen as it is now, whether the player has to be asked if it is
//                     fine, and the pipe to that program. Not set: the normal picture
//   SLUG_CRT_WHY      why it is the normal picture although CRT output is on
//   SLUG_CRT_NOW      "output monitor screen": the three settings. Not set: this game or this computer has none
//   SLUG_CRT_CHOICES  the file they are written to when the menu changes them
// slug_crt.inc, which is part of menu.cpp, has the rest: the rows, the questions and the locked rows of every game's menu.
#pragma once

// The rows, for the launcher as well. The order of the monitors is the one in crt.cpp.
#define SLUG_CRT_OUTPUT "CRT output (experimental)"
#define SLUG_CRT_OUTPUT_WORDS                                                                                          \
    "Only for a real CRT. Shows the game at its own resolution and exact speed, full screen at 4:3. Shaders, borders "  \
    "and the other picture settings are off meanwhile, and come back when you turn this off. Windows needs a Radeon "  \
    "card with CRT Emudriver, and Linux an X11 desktop."
#define SLUG_CRT_MONITOR "CRT type"
#define SLUG_CRT_MONITOR_WORDS                                                                                         \
    "What your CRT can show. Choose this before you turn on CRT output. The wrong type can damage an old screen, so "   \
    "check its manual if you aren't sure."
#define SLUG_CRT_MONITORS "Arcade 15 kHz", "TV 15 kHz", "Arcade 15, 25 and 31 kHz", "31 kHz only"
#define SLUG_CRT_SCREEN "CRT screen"
#define SLUG_CRT_SCREEN_WORDS                                                                                          \
    "Which of your screens is the CRT. Auto finds it if its desktop has 576 lines or fewer, or if it's your only "      \
    "screen."
#define SLUG_CRT_SCREENS "Auto", "Main", "Second", "Third", "Fourth"

#ifdef __cplusplus
extern "C" {
#endif
// The picture goes to a CRT.
int slug_crt_on(void);
// Where that screen is on the desktop
void slug_crt_screen(int *x, int *y, int *w, int *h);
// The picture's place in a full screen of ow x oh pixels, `lines` high: as wide as the screen, each line one line (or
// two), black above and below if the screen has more. The CRT itself gives the picture its 4:3.
void slug_crt_place(int ow, int oh, int lines, int *x, int *y, int *w, int *h);
// There is something to ask or say at the start. The host opens the menu, then calls slug_crt_ask.
int slug_crt_asks(void);
void slug_crt_ask(void);
// The game has to be started again: the host saves the player's place and ends with code 77. menu: it is open
int slug_crt_restart(int menu);
// Another window is in front: the desktop gets its own mode back. slug_crt_back when the game is in front again. Returns
// 0 if the mode couldn't be made again; the game then has to start again too.
void slug_crt_away(void);
int slug_crt_back(void);
#ifdef __cplusplus
}
#endif

// What CRT output decides, by the row's name in settings.ini or its title in the games' menus. The value is what the row
// shows meanwhile. -2: just locked. -1: not decided by it.
#ifdef __cplusplus
#include <string>

namespace slug {
struct CrtLock {
    const char *name, *title;
    int value;
};

constexpr CrtLock kCrtLocks[] = {{"slug_preset", "Preset", -2}, {"shape", "Screen shape", 2}, {"area", "Play area", 1},
    {"picture", "Picture size", 0}, {"integer_scale", "Integer scale", 0}, {"overscan", "Overscan", 1},
    {"fullscreen", "Full screen", 1}, {"fps60", "60fps", 0}, {"shader", "Shader", 0},
    {"shader_driver", "Graphics driver", -2}, {"hdr", "HDR", 0}, {"vsync", "V-Sync", 1}, {"", "Shader list", -2},
    {"", "Border", -2}, {"", "HDR settings", -2}};

inline int CrtLocked(const std::string &row, bool by_name = false) {
    for (const CrtLock &lock : kCrtLocks)
        if (row == (by_name ? lock.name : lock.title)) return lock.value;
    return -1;
}

#define SLUG_CRT_LOCKED "CRT output decides this. Your own choice is back when you turn it off."
} // namespace slug
#endif
