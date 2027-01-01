#pragma once
// SPDX-License-Identifier: GPL-3.0-only
// Mission 1's boss: the game hands the bridge out in pieces of 32 pixels. Beside the old picture the piece it will make
// next is there already, as a picture (shared.cpp) and for the players' feet: nothing is made sooner and the ground in
// the game's memory stays as it is. Widescreen has the last piece turned round there.
#include "../../margin/demo.h"
#include "../../margin/leavers.h"
#include <initializer_list>

namespace bridge {
inline uint32_t word(const uint8_t *ram, uint32_t at) { return uint32_t(ram[at & 0xffff] << 8 | ram[(at + 1) & 0xffff]); }
inline uint32_t cell(const uint8_t *ram, int column, int row) {
    return word(ram, 0xc1a0 + (column & 63) * 128 + (~row & 63) * 2);
}
// The row of a column's planks, or -1
inline int planks(const uint8_t *ram, int column) {
    for (int row = 0; row < 64; row++)
        if (cell(ram, column, row) & 0x4000) return row;
    return -1;
}
// The piece at x (a place in the level): the last one made or the one after it. The game has them in stretches, each
// beginning and ending level (EA448, their table at F943A); which stretch comes is drawn by lot when the last has ended,
// until then a level piece stands here.
struct Piece {
    int picture = -1, x = 0; // 0 the level one, and the others in the program's order; its left edge
    int row = 0;             // Its ground: four cells in this row (less 0x58, as in the memory)
    const uint8_t *cells = nullptr;
};
inline Piece piece(const uint8_t *ram, const uint8_t *rom, int x) {
    auto get = [&](uint32_t at) {
        at &= 0xfffff; // All of it is in the first megabyte
        return uint32_t(rom[at] << 24 | rom[at + 1] << 16 | rom[at + 2] << 8 | rom[at + 3]);
    };
    for (uint32_t who = 0x4fc; who < 0x7efc; who += 0xb0) {
        if ((word(ram, who) << 16 | word(ram, who + 2)) != 0xea26e) continue; // What makes them
        Piece p;
        p.x = int16_t(word(ram, who + 0x76)) - 16;
        uint32_t kind = ram[who + 0x7c], at = ram[who + 0x7d];
        if (x < p.x) {
            const uint32_t last = word(ram, who + 0x70);
            p.x -= 32, kind = ram[(last + 0x7e) & 0xffff], at = ram[(last + 0x7f) & 0xffff];
        } else if (kind > 3 || at >= uint32_t(rom[get(0xf943a + 4 * kind) + 1])) {
            uint32_t list = word(ram, who + 0x6a) << 16 | word(ram, who + 0x6c);
            if (list >= 0xffff0) return p;
            if (rom[list] == 8) list = get(list + 2) & 0xfffff;
            kind = rom[list] ? 1 : rom[list + 1] & 3, at = 0;
        }
        if (x < p.x || x >= p.x + 32) return p;
        const uint32_t entry = get(0xf943a + 4 * (kind & 3));
        p.picture = (int(get(get(entry + 2) + 4 * at)) - 0x3d9ad8) / 36;
        const uint32_t ground = get(get(entry + 6) + 4 * at) & 0xfffff;
        p.row = 7 + rom[ground + 3], p.cells = rom + ground + 12;
        return p;
    }
    return {};
}

// The pictures: strips of 16 pixels, their tiles from the top
struct Strip {
    int picture, x, y, rows;
    uint16_t tile[5];
};
constexpr Strip strips[] = {
    {0, 0, 0, 3, {0xdd6f, 0xdd78, 0xdd79}},
    {0, 16, 0, 3, {0xdd6c, 0xdd76, 0xdd77}},
    {1, 0, 0, 3, {0xdd7d, 0xdd7e, 0xdd7f}},
    {1, 16, 0, 3, {0xdd7a, 0xdd7b, 0xdd7c}},
    {2, 0, 0, 3, {0xdd84, 0xdd85, 0xdd86}},
    {2, 16, -7, 1, {0xdd83}},
    {2, 16, 0, 3, {0xdd80, 0xdd81, 0xdd82}},
    {3, 0, -8, 4, {0xdd87, 0xdd88, 0xdd89, 0xdd8a}},
    {3, 16, -8, 1, {0xdd8e}},
    {3, 16, 0, 3, {0xdd8b, 0xdd8c, 0xdd8d}},
    {4, 0, -8, 4, {0xdd92, 0xdd93, 0xdd94, 0xdd95}},
    {4, 16, 0, 3, {0xdd8f, 0xdd90, 0xdd91}},
    {5, 0, 0, 3, {0xdd96, 0xdd97, 0xdd98}},
    {5, 16, 0, 3, {0xdd99, 0xdd9a, 0xdd9b}},
    {6, 0, -16, 4, {0xdd7d, 0xdd9f, 0xdda0, 0xdda1}},
    {6, 16, -16, 4, {0xdd7a, 0xdd9c, 0xdd9d, 0xdd9e}},
    {7, 0, -16, 4, {0xdd84, 0xdda7, 0xdda8, 0xdda9}},
    {7, 16, -32, 5, {0xdda2, 0xdda3, 0xdda4, 0xdda5, 0xdda6}},
    {8, 0, -32, 5, {0xdd6f, 0xddae, 0xddaf, 0xddb0, 0xddb1}},
    {8, 16, -32, 5, {0xddaa, 0xdd8b, 0xddab, 0xddac, 0xddad}},
    {9, 0, -32, 5, {0xddb5, 0xddb6, 0xddb7, 0xddb8, 0xddb9}},
    {9, 16, -16, 4, {0xdd8f, 0xddb2, 0xddb3, 0xddb4}},
    {10, 0, -16, 4, {0xdd96, 0xddbd, 0xddbe, 0xddb1}},
    {10, 16, -16, 4, {0xdd99, 0xddba, 0xddbb, 0xddbc}},
};

// The piece after the drawn ones, whose last strip is `end` (a sprite with x, y, rows and words): its strips to `to`
template <class Extra> inline int next(const uint8_t *ram, const uint8_t *rom, const Extra &end, Extra *to) {
    // (the picture is a few pixels behind the scroll in the memory)
    const Piece p = piece(ram, rom, int16_t(end.x + 24 - int16_t(word(ram, 0xc134))));
    int n = 0;
    for (const Strip &e : strips) {
        if (e.x != 16 || e.rows != end.rows || e.tile[0] != end.words[0] || e.tile[e.rows - 1] != end.words[2 * e.rows - 2])
            continue;
        for (const Strip &s : strips) {
            if (s.picture != p.picture) continue;
            if (end.x + 16 + s.x >= 360) continue;
            Extra &t = to[n++] = end;
            t.x = end.x + 16 + s.x, t.y = end.y - e.y + s.y, t.rows = s.rows;
            for (int i = 0; i < s.rows; i++) t.words[2 * i] = s.tile[i], t.words[2 * i + 1] = end.words[1];
        }
        break;
    }
    return n;
}

// The boss is made just past the old picture's left edge (x -118, walking right): his claw and then his wave would stand
// in the wide one at once. So many pixels further out they come in from its edge.
inline int late(const uint8_t *ram) {
    for (uint32_t who = 0x4fc; who < 0x7efc; who += 0xb0)
        if ((word(ram, who) << 16 | word(ram, who + 2)) == 0xa5200)
            if (const int x = int16_t(word(ram, who + 0x28)); x < -111) return 8 * (-111 - x);
    return 0;
}

// The full width and somebody plays: `on` of leavers.h, for the halfway pictures too (shared60.cpp has one of its own)
inline bool shown(const uint8_t *ram) {
    static const char *const reach = std::getenv("NEOGEOMP_REACH");
    return !(reach && *reach == '0') && margin::demo::playing(ram);
}

// In this scene, x (a place in the level) right of the old picture
inline bool beside(const uint8_t *ram, int x) {
    return leavers::on && (word(ram, 0xc14e) << 16 | word(ram, 0xc150)) == 0x2e088 && x + int16_t(word(ram, 0xc134)) >= 320;
}
// A soldier, or what one rides
inline bool player(const uint8_t *ram, uint32_t who) {
    return who == 0x4fc || who == 0x5ac || (who && (who == word(ram, 0xec14) || who == word(ram, 0xec40)));
}

// Mission 3's halls of lifts: outside the old picture, right of the shaft (column 56), the ground has the next hall's
// floors, 16 pixels higher than the beam that is drawn there. For a player's feet they are where the beam is.
inline bool higher(const uint8_t *ram, int column, int row) {
    return cell(ram, column, row) == 4 && !cell(ram, 55, row);
}

// The game has looked a cell of the ground up (18204: a0 the scroll, d0 and d1 the place, d7 the cell)
template <class Cpu> inline void look(Cpu &c) {
    const int x = int16_t(c.d[0]), column = x >> 3;
    if ((c.a[0] & 0xffffff) != 0x10c120 || !player(c.ram, c.a[6] & 0xffff)) return;
    if (leavers::on && (word(c.ram, 0xc14e) << 16 | word(c.ram, 0xc150)) == 0x2ef50 && column >= 56 &&
        x + int16_t(word(c.ram, 0xc134)) >= 320) {
        const int row = int16_t(c.d[1]) >> 3;
        const bool gone = higher(c.ram, column, row);
        if (!gone && !higher(c.ram, column, row + 2)) return;
        c.d[7] = (c.d[7] & 0xffff0000u) | (gone ? 0 : 4);
        c.Logic(gone ? 0 : 4, 1);
        return;
    }
    if (!beside(c.ram, x)) return;
    if (planks(c.ram, column) >= 0) return;
    const Piece p = piece(c.ram, c.rom, x);
    if (p.picture < 0 || (int16_t(c.d[1]) >> 3) != p.row) return;
    const uint32_t v = 0x4000 | uint8_t(p.cells[(x - p.x) >> 3] - 0x58);
    c.d[7] = (c.d[7] & 0xffff0000u) | v;
    c.Logic(v, 1);
}

// Once a picture: a piece has come that goes up where the level one stood for it. Who stands there is put a pixel above
// it, else he would fall through.
inline void step(uint8_t *ram) {
    for (const uint32_t who : {0x4fcu, 0x5acu, word(ram, 0xec14), word(ram, 0xec40)}) {
        const int x = int16_t(word(ram, who + 0x28)), y = int16_t(word(ram, who + 0x2c)), row = planks(ram, x >> 3);
        if (!player(ram, who) || !beside(ram, x) || row < 0 || int16_t(word(ram, who + 0x34)) < -2) continue;
        const uint32_t v = cell(ram, x >> 3, row);
        const int half = (x & 7) >> 2, up = (v & 0xf0) == 0xf0 ? ((v & 12) >> 1) + (v & 1 ? 1 - half : half) : 8,
                  top = 8 * row + up;
        if (top > y && top <= y + 8) ram[(who + 0x2c) & 0xffff] = uint8_t((top + 1) >> 8), ram[(who + 0x2d) & 0xffff] = uint8_t(top + 1);
    }
}
} // namespace bridge
