/* A finger on the in-game menu, as in 3, 4 and 5 (games345/main.cpp, MenuFinger): a tap is a click where it is lifted,
 * and sliding goes through the rows, one for each twentieth of the menu's height. For 1, 2, X (C) and 6 on a phone. */
#ifndef SLUG_FINGER_H
#define SLUG_FINGER_H

enum { SLUG_FINGER_DOWN, SLUG_FINGER_MOVES, SLUG_FINGER_UP };

/* What recomp::Menu::Mouse takes: MenuMouse */
enum { SLUG_FINGER_POINTS = 0, SLUG_FINGER_TAPS = 1, SLUG_FINGER_ROW_BEFORE = 3, SLUG_FINGER_ROW_AFTER = 4 };

typedef int (*slug_finger_tell)(int what, float x, float y);

/* x, y: in the menu's own picture. Returns what the menu answered last, or 0 */
static inline int slug_finger(int event, long long finger, float x, float y, float height, slug_finger_tell tell) {
    static long long held;
    static int down, slid;
    static float from_x, from_y, step_y;
    const float row = height / 20;
    int answer = 0;
    if (event == SLUG_FINGER_DOWN) {
        if (down) return 0;
        held = finger;
        down = 1;
        slid = 0;
        from_x = x;
        from_y = step_y = y;
        return tell(SLUG_FINGER_POINTS, x, y);
    }
    if (!down || finger != held) return 0;
    if (event == SLUG_FINGER_UP) {
        down = 0;
        return slid ? 0 : tell(SLUG_FINGER_TAPS, x, y);
    }
    {
        const float across = x < from_x ? from_x - x : x - from_x;
        const float along = y < from_y ? from_y - y : y - from_y;
        if (across + along > row * 0.6f) slid = 1;
    }
    for (; slid && y - step_y <= -row; step_y -= row) answer = tell(SLUG_FINGER_ROW_AFTER, x, y);
    for (; slid && y - step_y >= row; step_y += row) answer = tell(SLUG_FINGER_ROW_BEFORE, x, y);
    return answer;
}

#endif
