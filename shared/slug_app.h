/* What the games tell the Android app (android/src/local/gunrun, GameMenu.java). Empty everywhere else. After SDL's
 * header, 2 or 3 */
#ifndef SLUG_APP_H
#define SLUG_APP_H
enum {
    SLUG_APP_MENU = 0x8000, /* 1: the menu opened, 0: it closed. The touch controls make room for it */
    SLUG_APP_END,           /* The code the game ends with */
    SLUG_APP_TOOLS,         /* The training tools that are on, for their touch buttons: the sum of these */
    SLUG_APP_GALLERY,       /* Open the folder: the phone's own app for pictures and videos */
    SLUG_APP_BORDER,        /* A picture of the player's, chosen in the phone's own way, for the row Border */
    SLUG_APP_HDR            /* 1: the picture is shown in HDR, 0: no more. The app's window goes along */
};
enum { SLUG_APP_REWIND = 1, SLUG_APP_POINT = 2, SLUG_APP_FAST = 4, SLUG_APP_STOPPED = 8 };

static inline void slug_app_tell(int what, int value) {
#if !defined(__ANDROID__)
    (void)what;
    (void)value;
#elif SDL_MAJOR_VERSION < 3
    SDL_AndroidSendMessage((Uint32)what, value);
#else
    SDL_SendAndroidMessage((Uint32)what, value);
#endif
}

/* Every frame */
static inline void slug_app_tools(int rewind, int point, int fast, int stopped) {
    static int told;
    const int now = (rewind ? SLUG_APP_REWIND : 0) | (point ? SLUG_APP_POINT : 0) | (fast ? SLUG_APP_FAST : 0) |
        (stopped ? SLUG_APP_STOPPED : 0);
    if (now != told) slug_app_tell(SLUG_APP_TOOLS, now);
    told = now;
}
#endif
