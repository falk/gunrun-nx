// SPDX-License-Identifier: GPL-3.0-only
// What the video chip's own code (machine/shared.cpp) calls while it makes a line, Extended only.
#pragma once
#include "../../margin/cell.h"
#include "../../margin/normal/streams.h"
#include "../../margin/actor.h"
#include "../../margin/extras.h"
#include "../margin/spin.h"
#include "../../../shared/extended/extended.h"
#include <cstring>

namespace margin {
// Before the sprites of a line are drawn
// unseen: a frame nobody sees, whose lines are not drawn
inline void beforeSprites(const Screen &screen, bool unseen) {
    auto &stream = ms3edge::streams;
    const bool first = screen.line == screen.first;
    if (first) {
        stream.choose(screen.v);
        fxedge::count = 0;
        if (!std::getenv("MS3_ROMFILL_OFF"))
            prepare(screen);
        else
            fill.active = false;
    }
    // A still backdrop hangs on its first strip: the game can move that one anew every few lines
    if (!unseen && fill.active && screen.line < 256)
        for (int i = 0; i < fill.n; i++) {
            const auto &layer = fill.L[i];
            static thread_local int top[kL];
            const int y = -(screen.v[0x8200 + layer.first] >> 7);
            if (first) top[i] = y;
            fill.sway[i][screen.line] = layer.mirror ? y - top[i] : 0;
        }
    if (first) fxedge::stillPicture(screen.v);
    fxedge::npre = 0;
    Scene::objects(screen);
    fxedge::npre = preclip::resolve(screen.frame, screen.line, screen.v, fxedge::pre, Scene::neverShown);
    Scene::recolour(screen, fxedge::pre, fxedge::npre);
    stream.open(first);
    std::fill_n(fxedge::owner[screen.line & 1], 96, 0);
}

#include "../sixty/fast.inc"

// The margin pixels of each locked scenery layer on the line being shown. colour(palette index, screen x) is that
// colour now, anim the auto-animation counter
template <class Colour> inline void showLayers(const Screen &screen, bool animOff, uint8_t anim, Colour colour) {
    const int row = screen.line - screen.first;
    const uint32_t tiles = screen.spriteBytes / 128;
    uint32_t mask = 1;
    while (mask < tiles) mask <<= 1;
    mask--;
    auto &F = fill;
    for (int i = 0; i < F.n; i++) {
        const auto &L = F.L[i];
        if (fast60::layer(i, screen, tiles, mask, animOff, anim, colour)) continue;
        for (int j = 0; j < 2 * kS; j++) {
            const int sx = unslot(j);
            if (!fast60::shown(sx)) continue;
            uint32_t out = 0;
            uint16_t lo, attr;
            int px, py;
            const int drawn = L.ok ? Scene::drawn(screen, L, sx) : -1;
            if (drawn >= 0) {
                if (drawn) out = colour(drawn, 319) | 0xff000000u;
            } else if (L.ok && cell(L, screen.prog, sx, screen.line, lo, attr, px, py)) {
                uint32_t tile = lo | uint32_t(attr & 0xF0) << 12;
                if (!animOff) {
                    if (attr & 8)
                        tile = (tile & ~7u) | (anim & 7);
                    else if (attr & 4)
                        tile = (tile & ~3u) | (anim & 3);
                }
                if (tile >= tiles) tile &= mask;
                if (tile < tiles && screen.sprites) {
                    if (attr & 2) py ^= 15;
                    if (attr & 1) px = 15 - px;
                    const int c = screen.ink(tile, px, py);
                    if (c) out = colour(((attr >> 8) << 4) | c, sx < 0 ? 0 : 319) | 0xff000000u;
                }
            }
            F.rgb[i][row][j] = out;
        }
    }
}

// The wipe between two scenes: a band of nine dithers, each three columns wide (black, game.fade[0] on, then clear),
// goes over the text map from the left. Past an edge it goes on in the same steps. entry(column) is the text map's word
// on this line, pen(tile, x) that tile's pixel there.
struct Wipe {
    bool on[2];
    uint8_t idx[2][kS];
};

inline thread_local Wipe wipe{};

template <class Entry, class Pen> inline void readWipe(Entry entry, Pen pen) {
    constexpr int clear = 10;
    auto level = [](int e) {
        const int c = e & 0xFFF;
        return !c ? 0 : c >= game.fade[0] && c < game.fade[0] + 9 ? c - game.fade[0] + 1 : clear;
    };
    for (int side = 0; side < 2; side++) {
        const int edge = side ? 38 : 1, in = side ? -1 : 1, first = level(entry(edge));
        int run = 1;
        while (run < 4 && level(entry(edge + in * run)) == first) run++;
        const int step = run < 4 ? first - level(entry(edge + in * run)) : 0;
        wipe.on[side] = step == 1 || step == -1;
        if (wipe.on[side])
            for (int j = 0; j < kS; j++) {
                // columns past the edge one
                const int x = unslot(side ? kS + j : j), n = side ? (x >> 3) - 38 : 1 - (x >> 3);
                const int l = std::clamp(first + step * ((n + run - 1) / 3), 0, clear);
                wipe.idx[side][j] = l == clear ? 0 : uint8_t(pen(l ? game.fade[0] + l - 1 : 0, x & 7));
            }
    }
}

// The text layer carried over the margins (fixm), and the colours of a page the game's hooks draw. entry(column) is the
// text map's word on this line, fixIdx the text layer's palette index at each x (0: transparent)
template <class Entry, class Colour> inline void showText(int row, const uint16_t *fixIdx, Entry entry, Colour colour) {
    // Sample inside the edge masks. The wipe can reach either edge alone;
    // tile 0 can be opaque even in palette 0. fixIdx filters transparent pixels.
    auto carryFix = [&](int col, int step) {
        const auto e = entry(col);
        const int code = e & 0xFFF;
        if (!code || (code >= game.fade[0] && code <= game.fade[1])) return true;
        return e == entry(col + step) && e == entry(col + 2 * step);
    };
    const bool leftRun = carryFix(1, 1), rightRun = carryFix(38, -1);
    for (int j = 0; j < 2 * kS; j++) {
        const int sx = unslot(j);
        uint16_t idx = 0;
        // The outer 8 px columns hold the game's own edge mask, which the extended picture replaces
        if (wipe.on[sx >= 160])
            idx = wipe.idx[sx >= 160][sx < 160 ? j : j - kS];
        else if (sx < 8 && leftRun)
            idx = fixIdx[8 + (sx & 7)];
        else if (sx >= 312 && rightRun)
            idx = fixIdx[304 + (sx & 7)];
        fixm[row][j] = idx ? colour(idx, std::clamp(sx, 0, 319)) : 0;
    }
    if (spin::on)
        for (int j = 0; j < 2 * spin::kM; j++) {
            const uint16_t idx = spin::pens[row][j];
            spin::rgb[row][j] = idx ? colour(idx, j < spin::kM ? 0 : 319) : 0;
        }
    Scene::pageColours(row, colour);
}
} // namespace margin
