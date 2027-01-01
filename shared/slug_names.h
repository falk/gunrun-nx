// The words all eight games and the launcher share for the rows of the menu clean-up: the keys and values in
// settings.ini are the old ones.
#pragma once
// Training: starting somewhere
#define SLUG_MISSION "Mission"
#define SLUG_MISSION_OFF "The game's"
#define SLUG_MISSION_WORDS                                                                                             \
    "New games start at the mission you pick here. With The game's, they start the normal way. To go there right "     \
    "now, use Start there."
#define SLUG_PART "Start from"
#define SLUG_PART_WORDS                                                                                                \
    "Where each mission starts: the beginning, a later part or the boss. The part before it is played out of sight, "  \
    "and you drop in as if you'd just lost a life. To go there right now, use Start there."
#define SLUG_START "Start there"
#define SLUG_START_WORDS                                                                                               \
    "Starts a new game right now, at the place picked in Mission and Start from. With Mission on The "                  \
    "game's, that's Mission 1. You'll leave the game you're in."
// The Training tab's rows in their order, for the menus and the launcher
#define SLUG_TRAINING_ORDER                                                                                            \
    SLUG_MISSION, SLUG_PART, SLUG_START, "Frame advance", "Practice point", "Rewind", "Countdown after rewind",        \
        "Fast forward",                                                                                                \
        "Fast forward speed", "Sound in fast forward and rewind", "Sound while fast forwarding",                       \
        "Input display"
// Display: one row for two keys (picture, integer_scale)
#define SLUG_SIZE "Picture size"
#define SLUG_SIZE_NORMAL "Normal"
#define SLUG_SIZE_STRETCH "Stretch to fill"
#define SLUG_SIZE_WHOLE "Integer scale"
#define SLUG_SIZE_WORDS                                                                                                \
    "Normal is as big as fits with the right proportions. Stretch to fill covers the whole screen, which can look "    \
    "wider. Integer scale keeps every pixel the same size, with a frame around the picture."
#define SLUG_BORDER_ONLY                                                                                \
    "Only shows with 4:3, or when your screen is wider than the picture, and with Picture size on Normal."
// Display: the outer 8 pixels on each side. It is only offered with 4:3
#define SLUG_OVERSCAN "Overscan"
#define SLUG_OVERSCAN_CHOICES "Cropped (304x224)", "Full (320x224)"
#define SLUG_OVERSCAN_WORDS                                                                                            \
    "Only for 4:3. The Neo Geo draws 8 extra pixels on each side that arcade monitors usually hid. Cropped hides "    \
    "them too. Full shows them, and with them the rough edges some games have there. Metal Slug 5 can flicker black."
// Controls: the page of the input lag options
#define SLUG_LESS_LAG "Less input lag"
#define SLUG_LESS_LAG_WORDS                                                                                            \
    "Ways to see your button presses sooner. The game itself plays exactly the same with any of them."
#define SLUG_AHEAD "Skip the game's delay"
#define SLUG_EARLY "Answer mid-frame"
#define SLUG_SOONER "Show it a frame sooner"
#define SLUG_LATER "Read the buttons later" /* 6 */
