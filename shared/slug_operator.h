/* The arcade operator's settings, the same names, words and order in the launcher (go.cpp) and in the menus of all six
 * games (1, 2, X: settings.inc, pause.inc, slug_menu.cpp; 3, 4, 5: games345/features.cpp). The first choice is the
 * usual one. X(key in settings.ini, title, what it does, choices...). C and C++. */
#ifndef SLUG_OPERATOR_H
#define SLUG_OPERATOR_H
/* The presets, as the launcher has them: one pick for the screen, the play area, the speed and stretching */
#define SLUG_PRESET_WORDS                                                                                              \
    "Not sure? Leave it on Modern. "                                                                                  \
    "Modern fills your screen, and you can walk and shoot all the way across it. Widescreen fills it too, but keeps "  \
    "the arcade's original edges. Arcade is the original 4:3 picture, limits and speed. The game restarts if it has "  \
    "to."
#define SLUG_PRESET_NAMES "Modern", "Widescreen", "Arcade", "Custom"

static inline int slug_preset_of(int shape, int area, int speed, int stretch) {
    return shape == 2 ? (speed && !stretch ? 2 : 3) : speed ? 3 : area ? 1 : 0;
}

/* The same with Modern 60 (a game with 60fps): 0 Modern, 1 Modern 60, 2 Widescreen, 3 Arcade, 4 Custom */
#define SLUG_PRESET60_WORDS                                                                                            \
    "Not sure? Leave it on Modern. "                                                                                  \
    "Modern fills your screen, and you can walk and shoot all the way across it. Modern 60 is the same with 60fps "    \
    "on. Widescreen fills it too, but keeps the arcade's original edges. Arcade is the original 4:3 picture, limits "  \
    "and speed. The game restarts if it has to."
#define SLUG_PRESET60_NAMES "Modern", "Modern 60", "Widescreen", "Arcade", "Custom"

static inline int slug_preset60_of(int shape, int area, int speed, int stretch, int fps60) {
    const int plain = slug_preset_of(shape, area, speed, stretch);
    return fps60 ? (plain ? 4 : 1) : plain ? plain + 1 : 0;
}

#define SLUG_OPERATOR(X)                                                                                               \
    X(blood, "Blood", "Red is how Japan's arcades had it. White is how most other countries got it.", "Red", "White")  \
    X(continues, "Continues", "Off means a Game Over is really the end.", "On", "Off")                                  \
    X(play_time, "Time limit", "How much time the clock gives you. The machines were set to 60.", "60 (normal)", "70", \
        "80", "90")                                                                                                    \
    X(coins, "Free play", "On needs no coins. Off is like the real machine: put a coin in first. On a gamepad, choose a button for Coin under Controls.", "On",   \
        "Off")                                                                                                         \
    X(demo_sound, "Demo sound", "Sound while the title screen and demos play on their own.", "On", "Off")              \
    X(how_to_play, "How to Play", "The instructions you see when you start a game.", "On", "Off")                      \
    X(show_level, "Show level",                                                                                        \
        "The difficulty level at the bottom of the screen. The first arcade game showed it, the others didn't.",       \
        "Like the arcade", "On", "Off")                                                                                \
    X(game_language, "Game language",                                                                                  \
        "The language of the text inside the game. Metal Slug 5 only has English and Japanese.", "English",            \
        "Japanese", "Portuguese", "Spanish")

enum {

#define X(key, ...) SLUG_OP_##key,
    SLUG_OPERATOR(X)
#undef X
        SLUG_OP_COUNT
};
#endif
/* The language: read once, as the machine starts, so changing it asks and starts the game again from its title */
#define SLUG_LANGUAGE_WORDS                                                                                            \
    "The language of the text inside the game. Changing it restarts the game from its title, and you'll be asked "     \
    "first."
#define SLUG_LANGUAGE_TITLE "CHANGE LANGUAGE?"
#define SLUG_LANGUAGE_ASK                                                                                              \
    "The game will restart from its title, and you'll lose your place. Save first if you want to keep it. A save "     \
    "keeps the language it was made in."
