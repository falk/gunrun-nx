// SPDX-License-Identifier: GPL-3.0-only
// How far the player may go in Extended: 15 pixels from either edge of the wide picture, as in Metal Slug 1, 2 and X.
// The game keeps the limits as {left, top, width, height} rectangles, one for each thing the player can be or
// ride; only the two sideways numbers change. The first is for whoever walks. Where nothing is left to stand on from
// some place out to the picture's edge (the sky beside Metal Slug 3's pyramid), a walker is stopped at the last ground,
// never nearer than the game's own limit. Swimmers and flyers always have the full width. Each scroll record is
// followed by its ground: a ring of 64 columns of 64 cells (words, 8 pixels square), by level position, the rows
// counted upwards and stored from the top (Metal Slug 3's lookup is at 1A128). Past the first or last column of a level
// it is empty; there the end column goes on, as the picture does. Original and Widescreen keep the cartridge's own
// limits; NEOGEOMP_REACH=0 keeps them in Extended too (recorded play repeats exactly only with them).
#pragma once
#include "lock.h"
#include "../../margin/shots.h"
#include "../../margin/early.h"
#include "../../margin/demo.h"
#include "../../margin/foe.h"

namespace margin::reach {
constexpr auto &limits = game.limits;
constexpr uint32_t kTable = limits.table, kGround = limits.ground;
constexpr int kRects = limits.rects, kLeft = limits.left, kWidth = limits.width, kRight = kLeft + kWidth, kColumn = 128;
// The rectangles are the expected ones; the last one too; now wide
inline bool known = false, more = false, wide = false;
// The boss of Mission 3's building: where he has shot a floor away, the next one comes up as a platform (the shape at
// 53330: 24 cells from the old picture's edge on). Whoever stood left of that fell past it and out of the picture, so it
// gets 5 more cells on the left. Its row then uses a longer stretch of the same cells (at 588A7) in the cartridge.
constexpr uint32_t kFloor = 0x53330;
constexpr uint16_t kOld[6] = {0, 0, 24, 1, 0x8000, 2}, kNew[6] = {0xfffb, 0, 29, 1, 0x8000, 0x588a7 - kFloor - 10};
inline bool rises = false; // The shape is the expected one

inline void shape(std::vector<uint8_t> &program, const uint16_t *words) {
    for (int i = 0; i < 6; i++) {
        program[kFloor + 2 * i] = uint8_t(words[i] >> 8);
        program[kFloor + 2 * i + 1] = uint8_t(words[i]);
    }
}

inline void rect(std::vector<uint8_t> &program, uint32_t a, int l, int r) {
    program[a] = uint8_t(unsigned(l) >> 8);
    program[a + 1] = uint8_t(l);
    program[a + 4] = uint8_t(unsigned(r - l) >> 8);
    program[a + 5] = uint8_t(r - l);
}

// SLUG_DEMO: the limits, shots and early things only while somebody plays; in a demo the cartridge's own (demo.h)
inline void mode(std::vector<uint8_t> &program, const uint8_t *ram) {
    static const char *off = std::getenv("NEOGEOMP_REACH");
    const int pad = (ms3edge::width() - 320) / 2;
    if (pad <= 0 || (off && *off == '0') || program.size() < game.minProgram) return;
    const bool play = demo::playing(ram);
    margin::early::set(play ? pad : 0);
    demo::choose(program, ram, play);
    shots::frame(program, play ? pad : 0);
    foe::pad = play ? pad : 0;
    if (!known || wide == play) return;
    const int l = play ? 15 - pad : kLeft, r = play ? 305 + pad : kRight;
    for (int i = 0; i < kRects; i++) rect(program, kTable + 8 * i, l, r);
    if (more) rect(program, limits.more, l, r);
    if (rises) shape(program, play ? kNew : kOld);
    wide = play;
}

inline void frame(std::vector<uint8_t> &program, uint8_t *ram) {
    static const char *off = std::getenv("NEOGEOMP_REACH");
    using detail::pw;
    using detail::rw;
    using detail::rl;
    using detail::s16;
    constexpr auto &at = game.at;
    const int pad = (ms3edge::width() - 320) / 2;
    margin::early::set(pad);
    if (pad <= 0 || (off && *off == '0') || program.size() < game.minProgram) return;
    margin::early::arrange(program);
    if (kRects && !known) {
        for (int i = 0; i < kRects; i++)
            if (pw(program, kTable + 8 * i) != kLeft || pw(program, kTable + 8 * i + 4) != kWidth) return;
        more = limits.more && pw(program, limits.more) == kLeft && pw(program, limits.more + 4) == kWidth;
        rises = true;
        for (int i = 0; i < 6; i++) rises = rises && pw(program, kFloor + 2 * i) == kOld[i];
        for (int i = 0; i < 29; i++) rises = rises && program[0x588a7 + i] == 0x5d;
        known = true;
    }
    mode(program, ram);
    if (!kRects || !demo::playing(ram)) return;
    auto put = [&](int i, int l, int r) { rect(program, kTable + 8 * i, l, r); };
    const int L = 15 - pad, R = 305 + pad;
    int left = kLeft, right = kRight;
    bool any = false;
    for (int layer = 0; layer < 2; layer++) {
        const uint32_t obj = game.scroll[layer];
        const uint32_t d = rl(ram, obj + at.map);
        if (d < 0x400 || d >= 0x100000 || (d & 1)) continue;
        const int scroll = s16(rw(ram, obj + at.x)), start = 2 * s16(rw(ram, obj + at.column)),
                  end = start + 2 * detail::mapw(program, d);
        if (end - start < 2 || end - start > 8192) continue;
        uint8_t *ground = ram + obj + kGround;
        auto column = [&](int c) { return ground + (c & 63) * kColumn; };
        auto bare = [&](int c) {
            const uint8_t *p = column(c);
            for (int i = 0; i < kColumn; i++)
                if (p[i]) return false;
            return true;
        };
        // A map may begin with empty columns before the scroll's start (as in lock.h): the level begins after them
        int first = start;
        while (first < 0 && start >= -6 && bare(first)) first++;
        // Is this really where the scroll ends? (scenery maps found in the picture know; see lock.h)
        bool head = true, tail = true;
        for (const auto &l : fill.L)
            if (l.ok && l.first == int(rw(ram, obj + at.first)) + 1) {
                head = l.head;
                tail = l.tail;
            }
        const int from = (-pad - scroll) >> 3, to = (319 + pad - scroll) >> 3;
        if (head && first > from && first - from < 16 && !bare(first))
            for (int c = from; c < first; c++)
                if (bare(c)) std::memcpy(column(c), column(first), kColumn);
        if (tail && end <= to && to - end < 16 && !bare(end - 1))
            for (int c = end; c <= to; c++)
                if (bare(c)) std::memcpy(column(c), column(end - 1), kColumn);
        // Something to stand on in the picture (screen heights run from 272 at its bottom to 496). Past the level's
        // ends the ring still holds columns 64 further on: only the end column's own copies count there.
        const int rise = s16(rw(ram, obj + at.y));
        auto solid = [&](int c) {
            if (c < first && std::memcmp(column(c), column(first), kColumn)) return false;
            if (c >= end && std::memcmp(column(c), column(end - 1), kColumn)) return false;
            for (int i = 0; i < 64; i++)
                if (rw(column(c), 2 * i)) {
                    const int y = ((8 * (~i & 63) + rise - 128) & 511) + 128;
                    if (y >= 264 && y < 512) return true;
                }
            return false;
        };
        int a = from, b = to;
        while (a <= to && !solid(a)) a++;
        while (b >= from && !solid(b)) b--;
        if (a > to) continue; // No ground in this layer at all
        any = true;
        // Mission 5's boss with the two heads: the platform's ground ends at -16 and 319. The ledges of the towers
        // further out are no way on.
        if (d == 0xdde02 && scroll == -1296) {
            a = (-16 - scroll) >> 3;
            b = (319 - scroll) >> 3;
        }
        left = std::min(left, 8 * a + scroll + 2);
        right = std::max(right, 8 * b + 7 + scroll - 2);
    }
    if (!any) {
        left = L;
        right = R;
        // Nothing but ground carried by objects (the lifts of Mission 3's building): a walker is stopped at their ends,
        // never nearer than the game's own limit. Eight slots; a shape is {dx, dy, width, height} in columns of 8 pixels.
        int a = 4096, b = -4096;
        for (int i = 0; i < 8; i++) {
            const uint32_t slot = 0xD4E6 + 0x2C * i, shape = rl(ram, slot + 0x26);
            if (!shape || shape >= 0x100000 || (shape & 1)) continue;
            const int width = pw(program, shape + 4), rows = s16(pw(program, shape + 6));
            if (width <= 0 || width > 128 || rows <= 0) continue;
            const int x = s16(rw(ram, slot + 0x1C)) + 8 * s16(pw(program, shape));
            if (x + 8 * width <= -pad || x >= 320 + pad) continue;
            a = std::min(a, x);
            b = std::max(b, x + 8 * width);
        }
        if (a < b) {
            left = std::min(kLeft, a + 2);
            right = std::max(kRight, b - 3);
        }
    }
    put(0, std::max(left, L), std::min(right, R));
}
} // namespace margin::reach
