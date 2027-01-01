// SPDX-License-Identifier: GPL-3.0-only
// Where a map ends inside the wide picture and the general rule (its last columns turned round) shows as a V: a few of
// those pixels, then another stretch of the same map, joined along the least visible cut. Worked out beforehand by
// tools/ends.py, so it stands as still as the map itself. All of it is the map's own art.
#pragma once
#include "../margin/scenes.h"
#include <algorithm>

namespace ms5::ends {
// Down to row `to`: from the cut on, the map's pixel at the end plus `from`, onward or (turned) backward. Counted from
// the map's left end, or for a right end from its right end leftward. (up: that stretch lies so many rows higher in the
// map)
struct Zone {
    uint8_t to;
    int16_t from;
    bool turned;
    int8_t up = 0;
};

// A map by its number; its right end or its left; how many pixels are turned round on each line (a hex digit or a
// letter after f; none written: none). A stretch from beyond the map: nothing stands there
struct End {
    uint8_t map;
    bool right;
    int zones;
    Zone zone[4];
    const char *cut;
};

constexpr End table[] = {
#include "ends.inc"
};

inline uint32_t base(const std::vector<uint8_t> &program, int map) {
    using margin::detail::pl;
    return 0x100004 + pl(program, 0x100000 + pl(program, 0x300004) + 4 * map);
}

// v pixels past that end (0 is the first), y lines down the map: the cell to show and the place in it
inline bool cell(const End &end, uint32_t base, int w, int h, int v, int y, uint32_t &cell, int &px) {
    if (y >= 16 * h) return false;
    const Zone *zone = end.zone;
    while (end.zones && zone < end.zone + end.zones - 1 && y >= 16 * zone->to) zone++;
    int cut = 0;
    for (int i = 0; end.cut && end.cut[i] && i <= y; i++)
        if (i == y) cut = end.cut[i] <= '9' ? end.cut[i] - '0' : end.cut[i] - 'a' + 10;
    // No zones: a wall that ends the map goes on, its last `from` pixels to and fro (the way beside a locked door stays
    // shut)
    if (!end.zones) cut = 48, v %= 2 * zone->from, v = std::min(v, 2 * zone->from - 1 - v);
    int at = v < cut ? v : zone->turned ? zone->from + 1 + v : zone->from - 1 - v; // From this end inward
    if (at < 0 || at >= 16 * w) return false;
    if (end.right) at = 16 * w - 1 - at;
    cell = base + 4u * (uint32_t(at >> 4) * h + (y >> 4) - (v < cut ? 0 : zone->up));
    px = at & 15;
    return true;
}

// Mission 3's scaffold: the hall's back wall is drawn in columns 20 to 51 of its map only, and the wide picture showed
// older columns of its ring past them. There it goes on as past a map's end, where the map has nothing itself
constexpr uint32_t kHall = 0x309d90;
constexpr int kHallFrom = 20, kHallTo = 52;
struct Storey {
    int16_t top, bottom, from; // Lines of the map; from and turned as in Zone
    bool turned;
    const char *cut; // As in End, from line `top` on
};
constexpr Storey hall[] = { // The left end, then the right end storey by storey
    {0, 448, 0, true,
        "2222223444444444444444444445566666666666666666666555555555555555555555555555554444444444444432100000"
        "0000122234567777777777777777777777777777777777777777777777777777777777777777777777776543321000000000"
        "000000000000000012223444444444443333444444443210000000000000000001233345677778889abbbbbbbbbbbbcccccb"
        "bbbba99aabaaabbcdccddddccbbcdddccccddddddcbbaaaaaaaaaaaaaaa99999999999999999999999999999999999999999"
        "999999999999999987666665444432100000000012223333"},
    {256, 336, 385, false,
        "00000000000000011011000111111111111111110000000000000000000111111112333223334444"},
    {336, 448, 127, true,
        "7777777777777766677788888888888888877666543222223455667899999999999999999999999999999999888777777777"
        "777777777777"},
    {448, 560, 447, true,
        "2222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222222100"
        "000123333333"},
    {560, 704, 381, false,
        "2211001111111110010001222345677777789a9899aaa987655555555555544444444566789aaaaaaaa98765432222222222"
        "23334567777677777777777777777777777777777777"}};

// Lines down the map; one over 32 rows does not come round
inline int down(const margin::Pick &pick) {
    const int y = pick.line - pick.l.oy;
    return pick.l.h <= 32 ? y & 511 : y < 0 ? 0x7fff : y;
}

inline int past(margin::Pick &pick, bool right) {
    const auto &l = pick.l;
    const int v = right ? pick.u - 16 * l.w : -1 - pick.u;
    if (v < 0 || v >= 48) return margin::kPass;
    for (const auto &entry : table) {
        if (entry.right != right || base(pick.prog, entry.map) != l.base) continue;
        const int y = down(pick);
        uint32_t p = 0;
        if (!cell(entry, l.base, l.w, l.h, v, y, p, pick.px)) return 0;
        pick.word(p);
        pick.py = y & 15;
        return 1;
    }
    return margin::kPass;
}

// The map before it stops in the same columns: at the left a slab of floor, at the right the big machine (its foot one
// column further, with a gap). Both turned round there
constexpr uint32_t kMachine = 0x3072ec;
inline int pastMachine(margin::Pick &pick) {
    const bool right = pick.u >= 16 * kHallTo;
    const int v = right ? pick.u - 16 * kHallTo : 16 * kHallFrom - 1 - pick.u, y = down(pick);
    if (v < 0 || v >= 48 || y < 336 || y >= (right ? 480 : 368)) return margin::kPass;
    const int u = right ? 16 * kHallTo - 1 - v : 16 * kHallFrom + v;
    pick.word(pick.l.base + 4u * (uint32_t(u >> 4) * pick.l.h + (y >> 4)));
    pick.px = u & 15;
    pick.py = y & 15;
    return 1;
}

inline int pastHall(margin::Pick &pick) {
    const bool right = pick.c >= kHallTo;
    const int v = right ? pick.u - 16 * kHallTo : 16 * kHallFrom - 1 - pick.u, y = down(pick);
    if (v < 0 || v >= 48 || y >= 16 * pick.l.h) return margin::kPass;
    if (margin::detail::pw(pick.prog, pick.l.base + 4u * (uint32_t(pick.c) * pick.l.h + (y >> 4))) != 0x100)
        return margin::kPass;
    const Storey &s = hall[!right ? 0 : y < 336 ? 1 : y < 448 ? 2 : y < 560 ? 3 : 4];
    if (y < s.top || y >= s.bottom) return margin::kPass;
    const char c = s.cut[y - s.top];
    const int cut = c <= '9' ? c - '0' : c - 'a' + 10, at = v < cut ? v : s.turned ? s.from + 1 + v : s.from - 1 - v,
              u = right ? 16 * kHallTo - 1 - at : 16 * kHallFrom + at;
    pick.word(pick.l.base + 4u * (uint32_t(u >> 4) * pick.l.h + (y >> 4)));
    pick.px = u & 15;
    pick.py = y & 15;
    return 1;
}

// The floor goes on past these right ends only in the picture: the game has none there, and the soldier leaving falls.
// From the line his feet walk on down to `to`, what is drawn there stands before him, so that he goes out of sight
// behind it. (order: above which sprites; Mission 3's wall by the door hides those who went through, but not the rubble
// before it)
struct Floor {
    uint8_t map, from, to;
    int order = 1000;
};

constexpr Floor floors[] = {{23, 192, 240}, {24, 128, 160}, {26, 104, 144}, {29, 96, 192}, {0, 0, 224, 284}};
inline thread_local uint8_t inks[24][48 * 16];

inline void floor(const margin::Screen &screen) {
    using margin::detail::pw;
    if (!screen.sprites || !screen.pal) return;
    for (int i = 0; i < margin::fill.n; i++)
        for (const auto &f : floors) {
            const auto &layer = margin::fill.L[i];
            const int x = layer.X + 16 * layer.w;
            if (!layer.ok || x < 312 || x >= 360 || base(screen.prog, f.map) != layer.base) continue;
            const End *end = table;
            while (end->map != f.map || !end->right) end++;
            int used = 0;
            for (int top = f.from & ~15; top < f.to; top += 16) {
                int slots[24];
                const int begin = used;
                for (int y = std::max<int>(top, f.from); y < top + 16; y++)
                    for (int v = 0; v < 48; v++) {
                        uint32_t p = 0;
                        int px = 0;
                        if (!cell(*end, layer.base, layer.w, layer.h, v, y, p, px)) continue;
                        const int a = pw(screen.prog, p + 2), slot = a >> 8;
                        const size_t tile = pw(screen.prog, p) | (a & 0xf0) << 12;
                        if (128 * (tile + 1) > screen.spriteBytes) continue;
                        int n = begin;
                        while (n < used && slots[n] != slot) n++;
                        if (n == used) {
                            if (used == 24 || fxedge::count == 96) continue;
                            slots[used++] = slot;
                            std::fill_n(inks[n], 48 * 16, uint8_t(0));
                            auto &o = fxedge::extra[fxedge::count++];
                            o = {x, (layer.oy + top) & 511, 1, f.order, {0, uint16_t(slot << 8)}};
                            o.made = inks[n];
                        }
                        int ink = screen.ink(tile, a & 1 ? 15 - px : px, (y & 15) ^ (a & 2 ? 15 : 0));
                        // Nothing there is darkness: the palette's darkest colour
                        if (!ink) {
                            int least = 99;
                            for (int c = 1; c < 16; c++) {
                                const int q = screen.pal[16 * slot + c], b = (q >> 8 & 15) + (q >> 4 & 15) + (q & 15);
                                if (b < least) least = b, ink = c;
                            }
                        }
                        inks[n][48 * (y & 15) + v] = uint8_t(ink);
                    }
            }
        }
}
} // namespace ms5::ends
