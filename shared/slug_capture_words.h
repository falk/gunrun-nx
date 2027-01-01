// The Capture page's rows and the notes of a run, the same in all six games (slug_capture12.cpp, games345/main.cpp).
#pragma once
#define SLUG_CAP_PAGE "Videos, screenshots and recorded runs. They all go in one folder."
#define SLUG_CAP_VIDEO "Record video"
#define SLUG_CAP_VIDEO_WORDS                                                                                           \
    "Starts a video of your game with its sound. Choose this again to stop and save it. The picture is the game's "    \
    "own, three times its size, without menus, shaders or anything else drawn over it. Keys: Alt+F12. Gamepad: press " \
    "both sticks in."
#define SLUG_CAP_LAST "Save the replay"
#define SLUG_CAP_LAST_WORDS                                                                                            \
    "Saves the last 30 seconds you played as a video. Needs Instant replay turned on first. Keys: Alt+Shift+F12."
#define SLUG_CAP_SHOT "Take a screenshot"
#define SLUG_CAP_SHOT_WORDS "Saves the picture as a PNG, three times the game's size. Key: F12."
#define SLUG_CAP_RUN "Record a run"
#define SLUG_CAP_RUN_WORDS                                                                                             \
    "Remembers every button you press, so the game can play the same run back exactly. Choose this again to stop. "    \
    "Loading a save, a reset or changing a setting that affects the game also ends it. Rewinding takes the run back "  \
    "with you. Key: F8."
#define SLUG_CAP_PLAY "Play a run"
#define SLUG_CAP_PLAY_WORDS                                                                                            \
    "Plays the run picked in Run. Your own game waits and comes back when it's over. Left and right skip 10 seconds, " \
    "and Start lets you take over. Keys: Shift+F8."
#define SLUG_CAP_FOLDER "Open the folder"
#define SLUG_CAP_FOLDER_WORDS                                                                                          \
    "Opens the folder with your videos, screenshots and runs. To delete one, delete its file there."
#define SLUG_CAP_KEEP "Instant replay"
#define SLUG_CAP_KEEP_WORDS                                                                                            \
    "Always keeps the last 30 seconds ready to save. This takes some extra processor time and battery while you play."
#define SLUG_CAP_SLOT "Run"
#define SLUG_CAP_SLOT_WORDS                                                                                            \
    "The run that Play a run plays. A new recording gets the next free number and never replaces another one."
#define SLUG_CAP_SLOTS 20
#define SLUG_CAP_NO_RUN "NO RUN: THE FOLDER CAN'T BE WRITTEN TO"
#define SLUG_CAP_FULL_WORDS "NO RUN: ALL 20 PLACES ARE TAKEN. DELETE ONE IN THE FOLDER"
