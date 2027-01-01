// SPDX-License-Identifier: GPL-3.0-only
// In Mission 3's boss fight a blast shakes the room: for some frames the game takes the room's layer away and shows a
// ready picture of it, distorted, twenty strips wide and as high as the picture. Its outer strips go on turned round.
#pragma once
#include "../margin/scenes.h"

namespace ms5::shake {
inline void show(const margin::Screen &screen) {
    using margin::detail::rl;
    if (!screen.ram || rl(screen.ram, margin::game.scroll[1] + margin::game.at.map) != 0xda518) return;
    const auto *v = screen.v;
    for (int n = 65; n < 381; n++) {
        const int x = v[0x8400 + n] >> 7;
        if ((v[0x8200 + n] & 127) != 14 || (v[0x8200 + n] >> 7) != 496 || (x & 15) || (x > 32 && x < 272) || x > 304)
            continue;
        // Its palette is whichever the game has free (0xab, 0xd7): known by its tiles, 1e000 and up
        if ((v[64 * n + 1] & 0xf0) != 0x10 || v[64 * n] < 0xe000 || fxedge::count >= 96) continue;
        auto &e = fxedge::extra[fxedge::count++];
        e = {x <= 32 ? -16 - x : 624 - x, 16, 14, n, {}};
        for (int r = 0; r < 14; r++) e.words[2 * r] = v[64 * n + 2 * r], e.words[2 * r + 1] = v[64 * n + 2 * r + 1] ^ 1;
    }
}
} // namespace ms5::shake
