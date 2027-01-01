// The boss health bar, the same in all eight games: each game only says what it sees in a frame (Look). Never writes to
// the game.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace slugboss {
struct Look {
    bool fight = false;  // A boss fight is on: show the bar
    bool beaten = false; // He has had the last hit (stays until the next mission)
    int health = 0, full = 0;
    const char *name = ""; // His own, not translated
};

// The bosses by name for the choice in a Boss Rush, a text a mission ("Monoeyes, Monoeye UFO"): the menus and the launcher
// have them from the lists in slug_boss_neo.h and slug_boss_late.h. where: the row's mission, or its stage
inline void AddName(std::vector<std::string> &names, int &before, int where, const std::string &name) {
    if (where != before) {
        names.push_back(name), before = where;
    } else if (names.back().find(name) == std::string::npos) {
        names.back() += ", " + name;
    }
}

// In the middle below the time, clear of the scores, the clock of a Speedrun and the FPS counter. mark: a box from
// x0, y0 to x1, y1 in parts of the picture, filled, with an outline (alpha 0: none). The colors: alpha, blue, green, red.
// text: words with their middle at x and their top at y
template <class Mark, class Text> void DrawBar(const Look &look, Mark mark, Text text) {
    if (!look.fight || look.full < 1 || look.health < 1) return; // (between two bosses: none)
    constexpr float left = 0.3f, right = 0.7f, top = 0.155f, low = 0.183f, x = 0.0025f, y = 0.0045f;
    const float part = look.health >= look.full ? 1.0f : static_cast<float>(look.health) / static_cast<float>(look.full);
    mark(left, top, right, low, 0xC0181010u, 0xF0E8E8E8u);
    if (part > 0) mark(left + x, top + y, left + x + (right - left - 2 * x) * part, low - y, 0xFF2838E8u, 0u);
    if (*look.name) text(0.5f, low + 0.012f, look.name);
}
} // namespace slugboss
