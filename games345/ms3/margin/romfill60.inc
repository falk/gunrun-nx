// SPDX-License-Identifier: GPL-3.0-only
// MS3 Extended: margins drawn from the game's own scenery maps (display only).
//
// Each scrolling scenery layer is a work-RAM object whose long at +0x2E points to its map's descriptor (a long naming
// the map's bank and offset, then the map's width at +8 and height at +A in 16-pixel cells); +0x26 is its first sprite
// less one and +0x14 the screen x of the map's first column. The map is column-major, a cell a (tile, attribute) word
// pair, exactly what the game copies into the layer's 32 sprite strips as it scrolls (routine 017A94). The margins
// show the map's cells: as the game drew them while they were on screen (so damage it stamped stays), otherwise as the
// map holds them. Each layer is locked to the strips on screen every frame (x from the strips themselves, the row
// origin from their tiles), and used only when its visible columns match the map.
#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "bow.h"
#include "brainwall.h"
#include <algorithm>

namespace ms3rom {
constexpr int kB = 48;     // margin pixels kept each side beyond the 320 picture
constexpr int kS = kB + 8; // And the picture's own 8 outside the 304 aperture
constexpr int kL = 12;     // layers at most
constexpr int kR = 128;    // rows kept per column

struct Layer {
    int first = 0;     // first sprite of its ring of 32
    uint32_t base = 0; // The map, as an index into the board's program
    int w = 0, h = 0;
    int lo = 0, hi = 0; // The columns this layer draws (a linked section leaves the named one its own)
    int X = 0, oy = 0;  // sprite x of column 0; line (mod 512) of row 0
    bool ok = false;
    bool seabedOpen = false; // verified replacement for the last wall strip, current frame only
    // M2's boss arena, left and right tower: its lamps have gone out, current frame only
    bool lampsOut[2] = {};
    bool terrain = false; // verified scene-local window, no damage history
    bool head = false;    // The scroll begins with this map
    int lead = 0;         // Its empty first columns, when the scroll's own left edge is where they end
    int cut = 1 << 20;    // screen x right of a full-height wall that simply stops there (1 << 20: none)
    bool mirror = false;  // A backdrop exactly one screen wide: its live edge columns, turned round
    // A full ring whose two halves are the same 16 columns: right at any x as it stands
    bool repeat = false;
    uint16_t qt[16][32]{}, qa[16][32]{};
    uint16_t mt[8][32]{}, ma[8][32]{}; // Its columns 0-3 and 16-19 this frame
    int mrows[8]{}, my[8]{};
    uint64_t key = 0;                 // Its map and the scroll column it starts at (a map can follow itself)
    bool tail = false;                // The scroll ends with this map
    int nextTop = 0, nextEnd = 0;     // but these lines, where the next one, a lower map, stands beside it
    bool loop = false;                // Its map repeats sideways
    bool away = false;                // wholly above or below the picture this frame (a low map's lines are mod 512)
    bool own = false;                 // From one of the game's three scroll records, not a copy left elsewhere
    int score = 0;                    // cells of its ring found in its map this frame
    int missed = 0;                   // frames since this ring was last locked
    int age = 0;                      // frames it has been locked since
    uint64_t stamp = 0;               // A new one with every change of the lists below: the same number, the same lists
    std::vector<uint16_t> tile, attr; // The game's own cells, kept per column once shown
    std::vector<uint8_t> seen;
    std::vector<uint16_t> ntile, nattr; // A cell the game shows that is not the map's, until it has held long enough
    std::vector<uint8_t> held;
    std::vector<uint8_t> obs;     // cells the game has shown settled this play, as the map's or its own
    std::vector<uint8_t> wrecked; // per column: most of what the map draws there the game has taken away
};

struct Fill {
    bool title = false;
    // A still page without any map (Game Over): its lit sand fades into the dark soil
    bool page = false;
    bool select = false; // Soldier Select: its sides mirror the backdrop's own edges
    bool dunes = false;
    // left, right: the room ends there in solid black (M4's pits), in front of everything
    bool dark[2] = {};
    bool brain = false; // The M5 brain room: both walls are whole, nothing synthesized between them
    std::array<Layer, kL> L{};
    int n = 0;
    bool active = false;
    bool shipGone = false;           // The R724's hull is no longer the map's (wrecked): its drawn bow stops
    uint32_t rgb[kL][224][2 * kS]{}; // per layer, 0 = nothing there
    int sway[kL][256]{};             // per layer and line: how far down the game has moved a still backdrop by then
};

inline thread_local Fill fill;

// All but the pixels, which every picture makes anew before it reads them; of a layer's lists only those that differ
inline void copy(Fill &to, const Fill &from) {
    for (int i = 0; i < kL; i++) {
        Layer &a = to.L[i];
        const Layer &b = from.L[i];
        if (!b.stamp || a.stamp != b.stamp)
            a = b;
        else // (what stands before the lists is plain numbers)
            std::memcpy(static_cast<void *>(&a), &b, reinterpret_cast<const char *>(&b.tile) - reinterpret_cast<const char *>(&b));
    }
    to.title = from.title;
    to.page = from.page;
    to.select = from.select;
    to.dunes = from.dunes;
    to.dark[0] = from.dark[0];
    to.dark[1] = from.dark[1];
    to.brain = from.brain;
    to.n = from.n;
    to.active = from.active;
    to.shipGone = from.shipGone;
    std::memcpy(to.sway, from.sway, sizeof to.sway);
}
// The flight in Mission 5: its sky is the one map there is and goes round both ways
inline thread_local bool flight = false;
// The fix layer over the margins, per line and slot (0 = none): its own pixels on the picture's 8 px bands, and past
// them the pattern of a row the layer fills edge to edge (a fade's dither), carried on in phase
inline thread_local uint32_t fixm[224][2 * kS]{};

inline int slot(int x) { return x >= -kB && x < 8 ? x + kB : x >= 312 && x < 320 + kB ? kS + x - 312 : -1; }

inline int unslot(int j) { return j < kS ? j - kB : 312 + j - kS; }

namespace detail {
inline uint16_t pw(const std::vector<uint8_t> &program, uint32_t a) {
    return a + 1 < program.size() ? uint16_t(program[a] << 8 | program[a + 1]) : 0;
}

inline uint32_t pl(const std::vector<uint8_t> &program, uint32_t a) {
    return uint32_t(pw(program, a)) << 16 | pw(program, a + 2);
}

inline uint16_t rw(const uint8_t *ram, uint32_t a) {
    a &= 0xFFFF;
    return uint16_t(ram[a] << 8 | ram[(a + 1) & 0xFFFF]);
}

inline uint32_t rl(const uint8_t *ram, uint32_t a) { return uint32_t(rw(ram, a)) << 16 | rw(ram, a + 2); }

// The cartridge's bank table (as machine/neogeo_cart.cpp Mslug3Bank): where a bank register value puts 200000
inline uint32_t bank(uint16_t select) {
    static constexpr uint32_t k[] = {0x000000, 0x020000, 0x040000, 0x060000, 0x070000, 0x090000, 0x0b0000, 0x0d0000,
        0x0e0000, 0x0f0000, 0x120000, 0x130000, 0x140000, 0x150000, 0x180000, 0x190000, 0x1a0000, 0x1b0000, 0x1e0000,
        0x1f0000, 0x200000, 0x210000, 0x240000, 0x250000, 0x260000, 0x270000, 0x2a0000, 0x2b0000, 0x2c0000, 0x2d0000,
        0x300000, 0x310000, 0x320000, 0x330000, 0x360000, 0x370000, 0x380000, 0x390000, 0x3c0000, 0x3d0000, 0x400000,
        0x410000, 0x440000, 0x450000, 0x460000, 0x470000, 0x4a0000, 0x4b0000, 0x4c0000};
    static constexpr int bits[6] = {9, 3, 6, 15, 12, 14};
    uint32_t i = 0;
    for (int b : bits) i = i << 1 | ((select >> b) & 1);
    return 0x100000 + (i < std::size(k) ? k[i] : 0);
}

// A descriptor's first long: the map's place (bank table entry at 1000 + 2 + 8 x its high word)
inline uint32_t resolve(const std::vector<uint8_t> &program, uint32_t d) {
    const uint32_t e = 0x1002 + 8 * (d >> 16);
    const uint16_t select = pw(program, e);
    const uint32_t ptr = pl(program, e + 2);
    if (ptr < 0x200000) return ptr + (d & 0xFFFF);
    return bank(select) + ptr - 0x200000 + (d & 0xFFFF);
}

struct Strip {
    int n, x, y, rows;
};

// A height of 33 is all 32 rows, wrapping round the screen: the tall maps, and the M5 brain room's back wall
inline int strips(const uint16_t *v, int first, Strip *out) {
    int c = 0, x = 0, y = 0, rows = 0;
    for (int n = first; n < first + 32 && n < 381; n++) {
        const uint16_t t = v[0x8200 + n];
        if (t & 0x40)
            x = (x + 16) & 0x1FF;
        else {
            y = (0x200 - (t >> 7)) & 0x1FF;
            rows = t & 0x3F;
            x = v[0x8400 + n] >> 7;
        }
        if (rows && rows <= 33 && (v[0x8000 + n] & 0xFFF) == 0xFFF)
            out[c++] = {n, ((x + 128) & 511) - 128, y, std::min(rows, 32)};
    }
    return c;
}

inline int s16(uint16_t v) { return int16_t(v); }

// A long scroll is several maps end to end. A layer's record names the one being loaded, with the scroll's column and
// row it starts at (+32, +34). A map's node is a 4, its descriptor (map, map, w, h, table), then links to the nodes
// beside it: {op, 0, side, dx, dy, node}, op 8 side 100 = to the left, op C side with 200 = to the right, FFFF ends
// them. Most scrolls only ever go right and link only that way, so the map before one is found from the links into it.
struct Section {
    uint32_t base;
    int w, h, C, R, lo, hi;
    bool blank;
};

struct Link {
    uint32_t from, to;
    int dx, dy;
};

constexpr int kSec = 10;

struct Node {
    uint32_t base;
    int w, h;
    bool blank;
};

inline bool node(const std::vector<uint8_t> &program, uint32_t a, Node &o) {
    if (a < 0x400 || a >= 0x100000 || (a & 1) || pw(program, a) != 4) return false;
    const uint32_t m = pl(program, a + 2);
    o = {0, pw(program, a + 10), pw(program, a + 12), !m || m == 0xFFFFFFFF};
    if (o.w < 1 || o.w > 4096 || o.h < 1 || o.h > kR) return false;
    if (o.blank) return true; // A stretch with nothing in this layer
    if ((m >> 16) >= 64) return false;
    o.base = resolve(program, m);
    return o.base + 4u * o.w * o.h <= program.size();
}

inline const Link *rightof(const std::vector<Link> &all, uint32_t a) {
    for (const auto &k : all)
        if (k.from == a) return &k;
    return nullptr;
}

inline const Link *leftof(const std::vector<Link> &all, uint32_t a) { // Only when one map alone leads here
    const Link *one = nullptr;
    for (const auto &k : all)
        if (k.to == a) {
            if (one) return nullptr;
            one = &k;
        }
    return one;
}

inline const std::vector<Link> &links(const std::vector<uint8_t> &program) {
    static std::vector<Link> all;
    static bool done = false;
    if (done) return all;
    done = true;
    for (uint32_t a = 0x400; a < 0x100000; a += 2) {
        Node o, t;
        if (pw(program, a) != 4 || !node(program, a, o)) continue;
        // An entry with op 10 and no side leads to another list (what follows a climb that ends here: M3's factory)
        uint32_t q = a + 18;
        for (int i = 0; i < 8 && pw(program, q) != 0xFFFF; i++) {
            // op 18, eight bytes: the map to the right (side 200) is the node straight after it
            if (pw(program, q) == 0x18 && (pw(program, q + 2) & 0x200) && node(program, q + 8, t)) {
                all.push_back({a, q + 8, s16(pw(program, q + 4)), s16(pw(program, q + 6))});
                break;
            }
            if (pw(program, q) > 0x20 || (pw(program, q) & 3) || pw(program, q + 2)) break;
            const uint32_t to = pl(program, q + 10);
            if (pw(program, q) == 0x0C && (pw(program, q + 4) & 0x200) && node(program, to, t)) {
                // side 400: the two maps' bottom rows are level, not their top ones
                all.push_back({a, to, s16(pw(program, q + 6)),
                    s16(pw(program, q + 8)) + (pw(program, q + 4) & 0x400 ? t.h - o.h : 0)});
                break;
            }
            if (pw(program, q) == 0x10 && !pw(program, q + 4) && to >= 0x400 && to < 0x100000 && !(to & 1))
                q = to;
            else
                q += 14;
        }
    }
    return all;
}

// Shafts go on downwards the same way: op 14 side 800 leads to the map below, whose row number is the upper one's less
// its height plus the link's dy. The node of the map above this one, or 0
inline const std::vector<Link> &drops(const std::vector<uint8_t> &program) {
    static std::vector<Link> all;
    static bool done = false;
    if (done) return all;
    done = true;
    for (uint32_t a = 0x400; a < 0x100000; a += 2) {
        Node o, t;
        if (pw(program, a) != 4 || !node(program, a, o)) continue;
        for (uint32_t q = a + 18, i = 0; i < 8 && pw(program, q) != 0xFFFF; i++, q += 14) {
            if (pw(program, q) > 0x20 || (pw(program, q) & 3) || pw(program, q + 2)) break;
            const uint32_t to = pl(program, q + 10);
            if (pw(program, q) == 0x14 && (pw(program, q + 4) & 0x800) && node(program, to, t)) {
                all.push_back({a, to, s16(pw(program, q + 6)), s16(pw(program, q + 8))});
                break;
            }
        }
    }
    return all;
}

inline uint32_t above(const std::vector<uint8_t> &program, uint32_t a) {
    const Link *link = leftof(drops(program), a);
    return link ? link->from : 0;
}

inline int sections(const std::vector<uint8_t> &program, uint32_t d, Section *out) {
    int n = 1;
    if (pw(program, d - 2) != 4) return n;
    const auto &all = links(program);
    Node o;
    Section at = out[0];
    uint32_t a = d - 2;
    for (int i = 0; i < 3 && n < kSec; i++) { // To the right
        const Link *link = rightof(all, a);
        if (!link || !node(program, link->to, o)) break;
        Section s{o.base, o.w, o.h, at.C + at.w + link->dx, at.R + link->dy, 0, o.w, o.blank};
        s.lo = std::max(0, at.C + at.w - s.C);
        if (s.lo >= s.hi) break;
        out[n++] = at = s;
        a = link->to;
    }
    at = out[0];
    a = d - 2;
    for (int i = 0; i < 2 && n < kSec; i++) { // above
        const Link *link = leftof(drops(program), a);
        if (!link || !node(program, link->from, o)) break;
        out[n++] = at = Section{o.base, o.w, o.h, at.C - link->dx, at.R + o.h - link->dy, 0, o.w, o.blank};
        a = link->from;
    }
    at = out[0];
    a = d - 2;
    for (int i = 0; i < 1 && n < kSec; i++) { // below
        const Link *link = rightof(drops(program), a);
        if (!link || !node(program, link->to, o)) break;
        out[n++] = at = Section{o.base, o.w, o.h, at.C + link->dx, at.R - at.h + link->dy, 0, o.w, o.blank};
        a = link->to;
    }
    at = out[0];
    a = d - 2;
    for (int i = 0; i < 3 && n < kSec; i++) { // To the left
        const Link *link = leftof(all, a);
        if (!link || !node(program, link->from, o)) break;
        Section s{o.base, o.w, o.h, at.C - o.w - link->dx, at.R - link->dy, 0, o.w, o.blank};
        s.hi = std::min(o.w, at.C - s.C);
        if (s.hi <= 0) break;
        out[n++] = at = s;
        a = link->from;
    }
    return n;
}

// The row of a map h rows tall that a line shows; maps over 32 rows need the origin itself, not mod 512
inline int rowat(int line, int oy, int h) {
    if (h <= 32) return ((line - oy) & 511) >> 4;
    return line < oy ? h : (line - oy) >> 4;
}
} // namespace detail

// Once a frame, before line 16 is drawn: find and lock the layers. kFirst is the first line shown.
inline void prepare(const uint8_t *ram, const std::vector<uint8_t> &prog, const uint16_t *v, int kFirst) {
    using namespace detail;
    Fill &f = fill;
    f.active = false;
    f.dunes = false;
    f.brain = false;
    // The title's twenty backdrop strips share their bank with logo pieces.
    // They are not a scrolling ring. Use the live pixels as in Widescreen.
    f.title = true;
    for (int n = 1; n <= 20; n++) {
        if (v[0x8200 + n] != 16 || (v[0x8400 + n] >> 7) != 16 * (n - 1) || v[n * 64] != 0x15c7 ||
            v[n * 64 + 1] != 0x1540) {
            f.title = false;
            break;
        }
    }
    // Soldier Select's backdrop: twenty strips 33 tall in slots 285-304, as in Metal Slug 2 (its menu.h).
    f.select = (v[0x8200 + 285] & 127) == 33 && (v[0x8200 + 304] & 127) == 33 && (v[0x8400 + 285] >> 7) == 0 &&
        (v[0x8400 + 304] >> 7) == 304 && v[285 * 64 + 34] == 0x0008 && v[304 * 64 + 34] == 0x006f;
    f.dark[0] = f.dark[1] = false;
    for (auto &l : f.L) {
        l.ok = false;
        l.loop = false;
        l.head = false;
        l.mirror = false;
        l.repeat = false;
    }
    int count = 0;
    if (!ram || prog.size() < 0x110000) {
        f.n = 0;
        return;
    }
    // The game's scroll records are at A0A0, C120 and E1A0 in every mission; anything else that looks like one is a
    // copy, or chance. They are read first, so that nothing else can claim their sprites.
    int made = 0;
    bool from3 = false;
    static constexpr uint32_t kOwn[3] = {0xA0A0, 0xC120, 0xE1A0};

    // Where each record's scroll was found: two records with the same camera words move as one, so a map of which too
    // little is in the picture yet to be told by its own strips (M3's hanging platforms, coming in) is placed by the
    // other
    struct Mate {
        bool ok;
        int x, y, X, top;
    } mates[3] = {};

    // And where each was in the last frames: a ring caught while the game rewrites it is still where its camera says
    static struct {
        Mate m;
        int first, age;
        uint32_t d;
    } last[3];

    remember60(0, last, sizeof last);
    bool strict = false;
    for (auto &o : last) o.age++;
    for (auto &l : f.L) l.away = false;
    Mate moved{};
    for (uint32_t step = 0; step < 6 + 0xFFC0 / 2 && count < kL; step++) {
        const uint32_t obj = step < 6 ? kOwn[step % 3] : (step - 6) * 2;
        // (the same questions as below, the quickest first: nothing is done before them)
        if (step >= 6 && obj + 0x32 < 0x10000) {
            const uint8_t *o = ram + obj;
            if (o[0x2E] || o[0x2F] >= 0x10 || (o[0x31] & 1) || o[0x26] > 1 || !(o[0x2F] | (o[0x30] & 0xFC))) continue;
        }
        for (; made < count; made++) f.L[made].own = from3;
        from3 = step < 6;
        const Mate *mate = nullptr;
        if (step >= 3 && step < 6) {
            for (const Mate &o : mates)
                if (o.ok && o.x == rw(ram, obj + 0x14) && o.y == rw(ram, obj + 0x18)) mate = &o;
            if (mates[step - 3].ok) continue;
            const auto &o = last[step - 3];
            if (!mate && o.m.ok && o.age <= 3 && o.first == rw(ram, obj + 0x26)) {
                strict = o.d != rl(ram, obj + 0x2E);
                const int dx = s16(rw(ram, obj + 0x14) - o.m.x), dy = s16(rw(ram, obj + 0x18) - o.m.y);
                if (std::abs(dx) <= 32 && std::abs(dy) <= 32) {
                    moved = {true, 0, 0, o.m.X + dx, o.m.top + dy};
                    mate = &moved;
                }
            }
            if (!mate) continue;
        }
        if (!from3 && (obj == kOwn[0] || obj == kOwn[1] || obj == kOwn[2])) continue;
        const int first = rw(ram, obj + 0x26) + 1;
        if (first < 1 || first > 349) continue;
        // A second record naming the same ring (a copy left behind) is the same layer
        if (std::any_of(f.L.begin(), f.L.begin() + count, [&](const Layer &l) { return l.first == first; })) continue;
        const uint32_t d = rl(ram, obj + 0x2E);
        if (d < 0x400 || d >= 0x100000 || (d & 1)) continue;
        const uint32_t m = pl(prog, d);
        // A stretch with nothing in this layer: what is beside it may still be in the picture
        const bool blank = (!m || m == 0xFFFFFFFF) && d > 0x402 && pw(prog, d - 2) == 4 &&
            (leftof(links(prog), d - 2) || above(prog, d - 2));
        if (!blank && (!m || (m >> 16) >= 64)) continue;
        const int w = pw(prog, d + 8), h = pw(prog, d + 10);
        if (w < 1 || w > 4096 || h < 1) continue;
        const uint32_t base = blank ? 0 : resolve(prog, m);
        if (h > kR) continue;
        if (base + 4u * w * h > prog.size()) continue;
        Strip st[32];
        // The M5 brain room: its back wall (strips 33 cells tall, which wrap the screen) and the tubes in front. Both
        // maps are 30 columns; the room shows columns 10-29, so the left margin is theirs and the right is past their
        // end (cell() carries the wall of tubes on).
        if (w == 30 && h == 17 && (base == 0x2285e8 || base == 0x2295d8)) {
            const int n = strips(v, first, st);
            int top = 0, X = 0, hits = 0;
            for (int i = 0; i < n && !hits; i++)
                for (int c = 0; c < w && !hits; c++) {
                    const int x0 = st[i].x - 16 * c;
                    for (int dy = -32; dy <= 32 && !hits; dy++) {
                        int m = 0, tried = 0;
                        for (int j = 0; j < n; j++) {
                            const int u = st[j].x - x0;
                            if (u < 0 || (u & 15) || u / 16 >= w) continue;
                            for (int k = 0; k < st[j].rows && k < 32; k++) {
                                const int y = ((st[j].y + 16 * k + 128) & 511) - 128 - dy;
                                if (y < 0 || (y & 15) || y / 16 >= h) continue;
                                const uint32_t p = base + 4u * (u / 16 * h + y / 16);
                                const int q = st[j].n * 64 + 2 * k;
                                if (!v[q]) continue;
                                tried++;
                                m += v[q] == pw(prog, p) && v[q + 1] == pw(prog, p + 2);
                            }
                            if (tried > 24 && m * 2 < tried) break;
                        }
                        if (m >= 60 && m * 10 >= tried * 9) {
                            hits = m;
                            X = x0;
                            top = dy;
                        }
                    }
                }
            if (!hits) continue;
            auto &layer = f.L[count++];
            layer.key = 0;
            layer.base = base;
            layer.first = first;
            layer.w = w;
            layer.h = h;
            layer.X = X;
            layer.oy = top;
            layer.ok = true;
            layer.terrain = true;
            layer.missed = 0;
            continue;
        }
        const int ns = strips(v, first, st);
        // Every strip of the ring with no height at all: the game has switched this scroll off. A record left over with
        // the same camera words as a living one would otherwise put its map (M1 under water: a rock of the red cave) in
        // front of the margin.
        if (!ns) continue;
        // M5's last boss comes in from the side as a map: from his first strip on he is drawn whole, if all of them are his
        const bool boss = !blank && base == 0x5b6f90 && w == 14 && h == 12;
        if (!mate) {
            if (ns < (blank ? 3 : boss ? 1 : 8)) continue;
            // A backdrop exactly one screen wide (the vertical shafts and skies of M5): its twenty strips stand still
            // sideways and there is no more of it anywhere, so its own edge columns go on turned round.
            if (!blank && w == 20 && ns == 20 && base != 0x310000) {
                int at[8];
                std::fill_n(at, 8, -1);
                int fixed = 0;
                for (int i = 0; i < ns; i++) {
                    if (st[i].x & 15) break;
                    const int c = st[i].x >> 4;
                    if (c < 0 || c > 19) break;
                    fixed++;
                    if (c < 4)
                        at[c] = i;
                    else if (c > 15)
                        at[c - 12] = i;
                }
                // A ring that shows nothing is no backdrop, whatever happens to name it
                int ink = 0;
                for (int i = 0; i < ns; i++)
                    for (int k = 0; k < st[i].rows && k < 32; k++) {
                        const int at0 = (st[i].y + 16 * k) & 511;
                        ink += at0 < kFirst + 224 && at0 > kFirst - 16 && v[st[i].n * 64 + 2 * k];
                    }
                // nor is a neighbour's ring that happens to stand on the same places while this map waits beside the
                // picture
                if (s16(rw(ram, obj + 0x14)) + 16 * s16(rw(ram, obj + 0x32))) {
                    int own = 0;
                    for (int i = 0; i < ns && fixed == 20; i++)
                        for (int k = 0; k < st[i].rows && k < 32; k++) {
                            const uint16_t t = v[st[i].n * 64 + 2 * k];
                            for (int r = 0; t && r < h; r++)
                                if (pw(prog, base + 4u * (uint32_t(st[i].x >> 4) * h + r)) == t) {
                                    own++;
                                    break;
                                }
                        }
                    if (own * 4 < ink) fixed = 0;
                }
                if (ink >= 40 && fixed == 20 && *std::min_element(at, at + 8) >= 0) {
                    auto &layer = f.L[count++];
                    layer.key = 0;
                    layer.base = base;
                    layer.first = first;
                    layer.w = w;
                    layer.h = h;
                    layer.X = 0;
                    layer.oy = 0;
                    layer.ok = true;
                    layer.terrain = true;
                    layer.mirror = true;
                    layer.missed = 0;
                    for (int side = 0; side < 2; side++) {
                        int black = 0;
                        for (int r = 0; r < h; r++)
                            black += pw(prog, base + 4u * (uint32_t(side ? 19 : 0) * h + r)) == 0x00b9;
                        f.dark[side] |= black * 4 >= h * 3;
                    }
                    for (int c = 0; c < 8; c++) {
                        const Strip &q = st[at[c]];
                        layer.mrows[c] = q.rows;
                        layer.my[c] = q.y;
                        for (int k = 0; k < 32; k++) {
                            layer.mt[c][k] = v[q.n * 64 + 2 * k];
                            layer.ma[c][k] = v[q.n * 64 + 2 * k + 1];
                        }
                    }
                    continue;
                }
            }
            // A 32-column map repeats every 512 pixels, as its ring does (the M5 sky): the camera word runs far past
            // the map. Use it only where every cell in the picture is the map's and it shows it wrapping (column 31,
            // then 0).
            if (!blank && w == 32 && ns >= 18 && st[0].rows == h) {
                int origin = 0;
                bool found = false, wraps = base == 0x23a140;
                for (int c0 = 0; c0 < 32 && !found; c0++) {
                    origin = st[0].x - 16 * c0;
                    found = true;
                    for (int i = 0; i < ns && found; i++) {
                        if (st[i].x <= -16 || st[i].x >= 320) continue; // (not in the picture: the game may be filling it)
                        const int u = st[i].x - origin, c = (u >> 4) & 31;
                        found = !(u & 15) && st[i].rows == h && st[i].y == st[0].y;
                        for (int r = 0; r < h && found; r++) {
                            const uint32_t p = base + 4u * (c * h + r);
                            found = v[st[i].n * 64 + 2 * r] == pw(prog, p) &&
                                v[st[i].n * 64 + 2 * r + 1] == pw(prog, p + 2);
                        }
                    }
                }
                if (found && !wraps) {
                    uint32_t shown = 0;
                    for (int i = 0; i < ns; i++)
                        if (st[i].x >= -8 && st[i].x < 320) {
                            const int c = ((st[i].x - origin) >> 4) & 31;
                            if (c == 31) shown |= 1;
                            if (c == 0 && st[i].x > 8) shown |= 2;
                        }
                    wraps = shown == 3;
                }
                if (found && wraps) {
                    auto &layer = f.L[count++];
                    layer.key = 0;
                    layer.base = base;
                    layer.first = first;
                    layer.w = w;
                    layer.h = h;
                    layer.X = origin;
                    layer.oy = ((st[0].y + 256) & 511) - 256;
                    layer.ok = true;
                    layer.terrain = true;
                    layer.loop = true;
                    layer.missed = 0;
                    continue;
                }
            }
            // The same in strips that wrap the screen (the M5 woods): the camera has long passed the map, whose columns
            // come round again; the rows are placed by their tiles. (the camera's word overflows on a long run: once
            // seen past its map, that map stays a looping one)
            static uint32_t looping = 0;
            remember60(1, &looping, sizeof looping);
            const int mapx = s16(rw(ram, obj + 0x14)) + 16 * s16(rw(ram, obj + 0x32));
            if (!blank && w == 32 && ns >= 18 && st[0].rows == 32 &&
                (looping == base || mapx + 16 * w <= 0 || mapx >= 320)) {
                int origin = 0, top = 0;
                bool found = false;
                for (int c0 = 0; c0 < 32 && !found; c0++)
                    for (int k0 = 0; k0 < 32 && !found; k0++) {
                        const int line0 = (st[0].y + 16 * k0) & 511;
                        const uint16_t t0 = v[st[0].n * 64 + 2 * k0], a0 = v[st[0].n * 64 + 2 * k0 + 1];
                        if (!t0 || line0 < kFirst || line0 >= kFirst + 224) continue;
                        for (int r0 = 0; r0 < h && !found; r0++) {
                            const uint32_t p0 = base + 4u * (c0 * h + r0);
                            if (pw(prog, p0) != t0 || pw(prog, p0 + 2) != a0) continue;
                            origin = st[0].x - 16 * c0;
                            top = line0 - 16 * r0;
                            int same = 0, bad = 0;
                            for (int i = 0; i < ns && bad * 20 <= same + 40; i++) {
                                const int u = st[i].x - origin, c = (u >> 4) & 31;
                                if (u & 15) continue;
                                for (int k = 0; k < 32; k++) {
                                    const int line = (st[i].y + 16 * k) & 511;
                                    if (line < kFirst || line >= kFirst + 224 || line < top || line >= top + 16 * h)
                                        continue;
                                    const uint32_t p = base + 4u * (c * h + ((line - top) >> 4));
                                    v[st[i].n * 64 + 2 * k] == pw(prog, p) &&
                                            v[st[i].n * 64 + 2 * k + 1] == pw(prog, p + 2)
                                        ? same++
                                        : bad++;
                                }
                            }
                            found = same >= 60 && bad * 20 <= same;
                        }
                    }
                if (found) {
                    looping = base;
                    auto &layer = f.L[count++];
                    layer.key = 0;
                    layer.base = base;
                    layer.first = first;
                    layer.w = w;
                    layer.h = h;
                    layer.X = origin;
                    layer.oy = top;
                    layer.ok = true;
                    layer.terrain = true;
                    layer.loop = true;
                    layer.missed = 0;
                    continue;
                }
            }
        }
        // x: the strips' own positions, the RAM word only to tell the columns apart
        const int estimate = s16(rw(ram, obj + 0x14));
        int xs[32], nx = 0;
        for (int i = 0; i < ns; i++) {
            const int c = (st[i].x - estimate + 8 + 16 * 4096) / 16 - 4096;
            xs[nx++] = st[i].x - 16 * c;
        }
        int X = estimate, best = 0;
        for (int i = 0; i < nx; i++) {
            int n = 0;
            for (int j = 0; j < nx; j++) n += xs[j] == xs[i];
            if (n > best) {
                best = n;
                X = xs[i];
            }
        }
        if (mate)
            X = mate->X;
        else if (best < (blank ? 3 : boss ? std::min(ns, 6) : 6))
            continue;
        // These descriptors begin partway through a scroll. Verify the measured
        // strip phase against the local map before using any offscreen cells.
        const bool sand = !mate && first == 105 &&
            ((base == 0x5b4108 && w == 32 && h == 8) || (base == 0x222018 && w == 40 && h == 12 && X >= -2336));
        const bool desert = !mate &&
            (sand || (first == 1 && base == 0x222798 && w == 32 && h == 16) ||
                (first == 33 && base == 0x235340 && w == 40 && h == 16));
        // past the stretch each of these is for, the layer is locked like any other, below
        if (desert && [&] {
                const int origin = X + (sand ? 2048 : first == 1 ? 512 : 1120);
                const int top = sand ? 128 : 0;
                const uint32_t local = sand ? 0x5b4108 : base;
                const int rows = sand ? 8 : h, width = sand ? 32 : w;
                if (desert && (origin < -288 || origin > 160 || prog.size() < 0x5b4508)) return false;
                int hits = 0, columns = 0;
                for (int i = 0; i < ns; i++) {
                    const int u = st[i].x - origin;
                    if (u < 0 || (u & 15) || u / 16 >= width) continue;
                    int matched = 0;
                    for (int k = 0; k < st[i].rows; k++) {
                        const int y = ((st[i].y + 16 * k) & 511) - top;
                        if (y < 0 || (y & 15) || y / 16 >= rows) continue;
                        const auto addr = local + 4u * ((u / 16) * rows + y / 16);
                        const int q = st[i].n * 64 + 2 * k;
                        if (v[q] && v[q] == pw(prog, addr) && v[q + 1] == pw(prog, addr + 2)) matched++;
                    }
                    hits += matched;
                    columns += matched >= 2;
                }
                if (columns < 6 || hits < 20) return false;
                if (sand) f.dunes = true;
                auto &layer = f.L[count++];
                layer.key = 0;
                layer.base = local;
                layer.first = first;
                layer.w = width;
                layer.h = rows;
                layer.X = origin;
                layer.oy = top;
                layer.ok = true;
                layer.terrain = true;
                layer.missed = 0;
                return true;
            }())
            continue;
        Section sec[kSec] = {{base, w, h, s16(rw(ram, obj + 0x32)), s16(rw(ram, obj + 0x34)), 0, w, blank}};
        if (sec[0].C < -32 || sec[0].C > 4096) continue;
        int nsec = sections(prog, d, sec);
        // Mission 1's sunset: past its end the game goes round its last 32 columns (150-181) for as long as the boss
        // chases
        // Mission 4's flesh tunnel does the same up to the snail
        if ((base == 0x242f00 && w == 182 && h == 18) || (base == 0x427258 && w == 120 && h == 16)) {
            const int end = (base == 0x242f00 ? 0 : sec[0].C) + w;
            const int right = (320 + kB - X) / 16; // The scroll column at the picture's right end
            for (int C = end + 32 * std::max(0, (right - end) / 32 - 1); C <= right && nsec < kSec; C += 32)
                sec[nsec++] = {base + 4u * (w - 32) * h, 32, h, C, sec[0].R, 0, 32, false};
        }
        // The RAM word can run a frame ahead of the sprites, which reads every strip one column off: of X and its
        // neighbours a column either side, keep the one under which the strips' tiles are found in their columns.
        auto fits = [&](int Xc) {
            int n = 0;
            for (int q = 0; q < nsec; q++)
                if (!sec[q].blank)
                    for (int i = 0; i < ns; i++) {
                        const int u = st[i].x - Xc - 16 * sec[q].C;
                        if (u & 15) continue;
                        const int c = u / 16;
                        if (c < sec[q].lo || c >= sec[q].hi) continue;
                        for (int k = 0; k < st[i].rows; k++) {
                            const uint16_t tt = v[st[i].n * 64 + 2 * k];
                            if (!tt) continue;
                            for (int r = 0; r < sec[q].h; r++)
                                if (pw(prog, sec[q].base + 4u * (uint32_t(c) * sec[q].h + r)) == tt) {
                                    n++;
                                    break;
                                }
                        }
                    }
            return n;
        };
        if (!mate) {
            const int here = fits(X), before = fits(X - 16), after = fits(X + 16);
            if (before > here && before >= after)
                X -= 16;
            else if (after > here)
                X += 16;
        }
        const int X0 = X;
        // lock each section on its own cells; then the others beside it, whose places follow from its own
        int oys[kSec], from = -1, most = 0;
        const int start = count;
        bool locked[kSec] = {};
        for (int pass = 0; pass < 2; pass++)
            for (int q = 0; q < nsec && count < kL; q++) {
                if (locked[q] || sec[q].blank) continue;
                const Section S = sec[q];
                const uint32_t base = S.base;
                const int w = S.w, h = S.h, X = X0 + 16 * S.C;
                if (q && (X + 16 * S.lo > 320 + kB || X + 16 * S.hi < -kB)) continue; // nowhere near the picture
                auto cell = [&](int c, int r) { return base + 4u * (uint32_t(c) * h + r); };
                // row origin: tiles unique (and not blank) in their column vote for it
                static int votes[2560];
                std::fill_n(votes, 2560, 0);
                for (int i = 0; i < ns; i++) {
                    const int u = st[i].x - X;
                    if (u & 15) continue;
                    const int c = u / 16;
                    if (c < S.lo || c >= S.hi) continue;
                    for (int k = 0; k < st[i].rows; k++) {
                        const uint16_t t = v[st[i].n * 64 + 2 * k], a = v[st[i].n * 64 + 2 * k + 1];
                        if (!t) continue;
                        int hit = -1, hits = 0;
                        for (int r = 0; r < h; r++)
                            if (pw(prog, cell(c, r)) == t && pw(prog, cell(c, r) + 2) == a) {
                                hit = r;
                                hits++;
                            }
                        if (hits != 1) continue;
                        const int line = (st[i].y + 16 * k) & 511;
                        if (h <= 32)
                            votes[(line - 16 * hit) & 511]++;
                        else if (line >= kFirst - 15 && line < kFirst + 224)
                            votes[line - 16 * hit + 2048]++;
                    }
                }
                int oy = 0, vy = 0;
                for (int i = 0; i < 2560; i++)
                    if (votes[i] > vy) {
                        vy = votes[i];
                        oy = i;
                    }
                if (h > 32) oy -= 2048;

                // A layer the game has damaged (or left blank) where it shows: still on the map it was locked to, keep
                // that lock's row origin; its x is the strips' own either way
                static struct {
                    int first;
                    uint64_t base;
                    int oy;
                } held[32];

                remember60(2, held, sizeof held);
                const uint64_t key = uint64_t(uint32_t(S.C)) << 32 | base;
                int keep = -1;
                for (int i = 0; i < 32; i++)
                    if (held[i].first == first && held[i].base == key) keep = i;
                // A tall map that repeats downwards (the M3 factory's wall, every 14 rows) has no tile found once only:
                // then every place a tile is found votes, and of the origins that explain the picture equally the one
                // nearest to where the layer was, or to another layer of the same height, or to the camera, is meant.
                if (vy < 8 && h > 32 && from3) {
                    std::fill_n(votes, 2560, 0);
                    for (int i = 0; i < ns; i++) {
                        const int u = st[i].x - X, c = u >> 4;
                        if ((u & 15) || c < S.lo || c >= S.hi) continue;
                        for (int k = 0; k < st[i].rows; k++) {
                            const uint16_t t = v[st[i].n * 64 + 2 * k], a = v[st[i].n * 64 + 2 * k + 1];
                            const int line = (st[i].y + 16 * k) & 511;
                            if (!t || line < kFirst - 15 || line >= kFirst + 224) continue;
                            for (int r = 0; r < h; r++)
                                if (pw(prog, cell(c, r)) == t && pw(prog, cell(c, r) + 2) == a)
                                    votes[line - 16 * r + 2048]++;
                        }
                    }
                    const int top = *std::max_element(votes, votes + 2560);
                    int want = s16(rw(ram, obj + 0x18));
                    for (int j = 0; j < count; j++)
                        if (f.L[j].ok && f.L[j].h == h) want = f.L[j].oy;
                    if (keep >= 0) want = held[keep].oy;
                    if (top >= 100) {
                        int best = 1 << 20;
                        for (int i = 0; i < 2560; i++)
                            if (votes[i] * 20 >= top * 19 && std::abs(i - 2048 - want) < best) {
                                best = std::abs(i - 2048 - want);
                                oy = i - 2048;
                                vy = votes[i];
                            }
                    }
                }
                if (mate) {
                    oy = mate->top - 16 * S.R;
                    if (h <= 32) oy &= 511;
                    vy = 0;
                }
                // Which visible columns are the map's own (others: damage the game drew, kept below)
                int good = 0, aligned = 0, same0 = 0, all0 = 0;
                for (int i = 0; i < ns; i++) {
                    const int u = st[i].x - X;
                    if (u & 15) continue;
                    const int c = u / 16;
                    if (c < S.lo || c >= S.hi) continue;
                    int okc = 0, badc = 0;
                    for (int k = 0; k < st[i].rows; k++) {
                        const int line = (st[i].y + 16 * k) & 511;
                        if (line < kFirst || line >= kFirst + 224) continue;
                        const int r = rowat(line, oy, h);
                        if (r >= h) continue;
                        const bool same = pw(prog, cell(c, r)) == v[st[i].n * 64 + 2 * k] &&
                            pw(prog, cell(c, r) + 2) == v[st[i].n * 64 + 2 * k + 1];
                        same ? okc++ : badc++;
                    }
                    if (okc + badc) {
                        aligned++;
                        good += badc == 0;
                    }
                    same0 += okc;
                    all0 += okc + badc;
                }
                // (a section just coming in, or nearly gone, has few columns there: then all of them must be its own)
                // placed by its mate: nothing in the picture may speak against it, a drawn column with no strip
                // included
                if (mate)
                    for (int c = S.lo; c < S.hi; c++) {
                        const int x = X + 16 * c;
                        if (x < 8 || x > 296) continue;
                        bool there = false;
                        for (int i = 0; i < ns; i++) there |= st[i].x == x;
                        for (int k = 0; k < h && !there; k++)
                            if (pw(prog, cell(c, k)) && ((oy + 16 * k) & 511) >= kFirst &&
                                ((oy + 16 * k) & 511) < kFirst + 208)
                                all0++;
                    }
                const bool matched = mate == &moved ? same0 * 2 >= all0 && (all0 || !strict)
                    : mate                          ? same0 * 20 >= all0 * 19
                                                    : (vy >= 8 &&
                                 ((good >= 6 && good * 3 >= aligned) || (good >= 2 && good == aligned) ||
                                     // (two rows of footprints in the dunes)
                                     (vy >= 40 && same0 * 2 >= all0))) ||
                        (boss && vy && same0 >= 3 && same0 == all0) ||
                        (vy >= 2 && aligned >= 18 && good == aligned) ||
                        // A shaft's two walls: few columns, few tiles found once only, and every cell the map's but
                        // a row the game is rewriting as it scrolls
                        (vy >= 2 && all0 >= 100 && same0 * 10 >= all0 * 9);
                if (matched) {
                    if (keep < 0) {
                        static int next = 0;
                        remember60(3, &next, sizeof next);
                        keep = next++ & 31;
                    }
                    held[keep] = {first, key, oy};
                } else if (!pass)
                    continue;
                // The other's origin as the line it is really at: a low map's is only kept mod 512
                else if (from >= 0)
                    oy = oys[from] - (oys[from] >= kFirst + 224 ? 512 : 0) + 16 * (sec[from].R - S.R);
                else if (keep >= 0 && !q)
                    oy = held[keep].oy;
                else
                    continue;
                // A low map known to lie above or below the picture must not come round into it
                const bool away =
                    h <= 32 && !same0 && (oy + 16 * h <= kFirst || oy >= kFirst + 224) && (mate || from >= 0);
                if (h <= 32) oy &= 511;
                locked[q] = true;
                oys[q] = oy;
                most = std::max(most, vy);
                if (step < 3 && matched && !mates[step].ok)
                    mates[step] = {true, rw(ram, obj + 0x14), rw(ram, obj + 0x18), X0,
                        oy - (oy >= kFirst + 224 ? 512 : 0) + 16 * S.R};
                if (step < 3 && matched)
                    last[step] = {mates[step], rw(ram, obj + 0x26), 0, rl(ram, obj + 0x2E)};
                else if (from3 && matched && mate != &moved)
                    last[step - 3] = {{true, rw(ram, obj + 0x14), rw(ram, obj + 0x18), X0, mate->top},
                        rw(ram, obj + 0x26), 0, rl(ram, obj + 0x2E)};
                if (from < 0) from = q;
                // The slot this section had before (slots are sorted by sprite each frame, found here in RAM order)
                for (int j = count + 1; j < kL; j++)
                    if (f.L[j].first == first && f.L[j].key == key) {
                        std::swap(f.L[count], f.L[j]);
                        break;
                    }
                Layer &l = f.L[count++];
                l.terrain = false;
                l.away = away;
                // A new map, a ring gone for over a second (title, game over, a new play) or a cut in the camera: the
                // cells kept belong to another time
                const bool cut = l.ok && std::abs(X - l.X) > 64;
                if (l.key != key || l.w != w || l.h != h || l.first != first || l.missed > 60 || cut) {
                    l.key = key;
                    l.tile.assign(size_t(w) * kR, 0);
                    l.attr.assign(size_t(w) * kR, 0);
                    l.seen.assign(size_t(w) * kR, 0);
                    l.ntile.assign(size_t(w) * kR, 0);
                    l.nattr.assign(size_t(w) * kR, 0);
                    l.held.assign(size_t(w) * kR, 0);
                    l.obs.assign(size_t(w) * kR, 0);
                    l.wrecked.assign(size_t(w), 0);
                    l.stamp = ++stamps;
                    l.age = 0;
                }
                if (l.missed) l.age = 0;
                l.age++;
                l.first = first;
                l.base = base;
                l.w = w;
                l.h = h;
                l.lo = S.lo;
                l.hi = S.hi;
                // A map none of whose rows are level with this one's is above or below it, not beside it
                const auto beside = [&](const Section &o) { return o.R - o.h < S.R && S.R - S.h < o.R; };
                l.head = S.lo == 0;
                // nor is one that starts further off than the wide picture shows: the shafts of M1's sea, one screen
                // wide
                const auto before = [&](const Section &o) { return o.C < S.C && o.C + o.w > S.C - 3; };
                const auto after = [&](const Section &o) { return o.C + o.w > S.C + S.w && o.C < S.C + S.w + 3; };
                for (int i = 0; i < nsec; i++)
                    l.head &= !before(sec[i]) || !beside(sec[i]);
                // Empty columns before the map's first art, placed so that the art begins exactly at the scroll's
                // start: the map is continued from the art, not from them
                l.lead = 0;
                if (l.head && S.C < 0 && S.C >= -3 && w > 6) {
                    auto drawn = [&](int c) {
                        for (int r = 0; r < h; r++)
                            if (pw(prog, base + 4u * (uint32_t(c) * h + r))) return true;
                        return false;
                    };
                    int n = 0;
                    while (n < 4 && !drawn(n)) n++;
                    if (n == -S.C) l.lead = n;
                }
                // A map by itself, narrower than the picture and moving on its own is a thing, not a place: M5's last
                // boss. One that moves with another record is part of that place: the barricades of M4's room
                bool alone = true;
                for (const uint32_t o : kOwn)
                    alone &= o == obj || !rl(ram, o + 0x2E) || rw(ram, o + 0x14) != rw(ram, obj + 0x14) ||
                        rw(ram, o + 0x18) != rw(ram, obj + 0x18);
                const bool thing = nsec == 1 && w < 19 && alone;
                l.head &= !thing;
                l.tail = !thing;
                l.nextTop = l.nextEnd = 0;
                for (int i = 0; i < nsec; i++)
                    if (after(sec[i]) && beside(sec[i])) {
                        // What follows M3's climb is beside its top only
                        if (h > 32 && sec[i].h <= 32 && !l.nextEnd) {
                            l.nextTop = oy + 16 * (S.R - sec[i].R);
                            l.nextEnd = l.nextTop + 16 * sec[i].h;
                        } else
                            l.tail = false;
                    }
                l.X = X;
                l.oy = oy;
                l.ok = true;
                l.missed = 0;
                l.cut = 1 << 20;
                if (h >= 12)
                    for (int c = std::max(1, (272 - X) >> 4); c < w && X + 16 * c < 360; c++) {
                        if (X + 16 * c < 280) continue;
                        int wall = 0, next = 0;
                        for (int r = 0; r < h; r++) {
                            // (as the game has left it: one blown up is none any more)
                            const size_t at = size_t(c - 1) * kR + r;
                            wall += (l.seen[at] ? l.tile[at] : pw(prog, base + 4u * (uint32_t(c - 1) * h + r))) != 0;
                            next += pw(prog, base + 4u * (uint32_t(c) * h + r)) != 0;
                        }
                        if (wall == h && 2 * next <= h) {
                            l.cut = X + 16 * c;
                            break;
                        }
                    }
                // M3: the rightmost wall column can straddle the aperture for the
                // entire camera lock. Never cache an edge slot: verify all 16 cells
                // against the game's replacement map, including transparent rows.
                l.seabedOpen = false;
                if (base == 0x246230 && first == 73 && w == 196 && h == 16 && prog.size() >= 0x5b3778) {
                    const int x = X + 143 * 16;
                    if (x > 296 && x < 312)
                        for (int i = 0; i < ns; ++i) {
                            if (st[i].x != x || st[i].y != oy || st[i].rows != 16) continue;
                            int k = 0;
                            while (k < 32 && v[st[i].n * 64 + k] == pw(prog, 0x5b3738 + 2 * k)) ++k;
                            if (k == 32) {
                                l.seabedOpen = true;
                                break;
                            }
                        }
                }
                // Mission 2's boss arena: each big tower's lamps go out by the game drawing five rows over the map. The
                // strip at the old picture's edge tells, on the frame it happens.
                l.lampsOut[0] = l.lampsOut[1] = false;
                if (base == 0x355000 && w == 128 && h == 21 && prog.size() >= 0x5b237c)
                    for (int side = 0; side < 2; side++) {
                        const int c = side ? 126 : 108;
                        const uint32_t p =
                            side ? 0x5b2354 : 0x5b22b0; // That column's five cells in the game's own list
                        for (int i = 0; i < ns; i++) {
                            const int from = (oy + 16 * 6 - st[i].y) & 511; // The map's row 6 in the strip
                            if (st[i].x != X + 16 * c || (from & 15) || from / 16 + 5 > st[i].rows) continue;
                            int k = 0;
                            while (k < 10 && v[st[i].n * 64 + from / 8 + k] == pw(prog, p + 2 * k)) k++;
                            if (k == 10) l.lampsOut[side] = true;
                        }
                    }
                // keep what the game shows now, per cell: strips wholly in the 304 the game shows. Others are ring
                // slots the game may already have refilled with another column (x is taken mod 512) or not yet
                // rewritten.
                bool wrote = false;
                const auto put = [&](auto &to, auto now) {
                    if (to != now) to = now, wrote = true;
                };
                auto see = [&](int c, int r, uint16_t tv, uint16_t av) {
                    const size_t at = size_t(c) * kR + r;
                    const uint32_t p = base + 4u * (uint32_t(c) * h + r);
                    if (tv == pw(prog, p) && (av == pw(prog, p + 2) || !tv)) {
                        put(l.seen[at], uint8_t(0));
                        put(l.held[at], uint8_t(0));
                        put(l.obs[at], uint8_t(1));
                        return;
                    }
                    // The game's own change to its map (damage) holds. A ring still being filled (behind a fade, on a
                    // new play) shows passing columns for a few frames, so until it has settled a cell must hold for
                    // half a second; after that a few frames tell a change from a flicker.
                    if (l.ntile[at] == tv && l.nattr[at] == av) {
                        if (l.held[at] < 255) l.held[at]++, wrote = true;
                    } else {
                        l.ntile[at] = tv;
                        l.nattr[at] = av;
                        l.held[at] = 1;
                        wrote = true;
                    }
                    if (l.held[at] >= (l.age <= 60 ? 30 : tv ? 4 : 1)) {
                        put(l.tile[at], tv);
                        put(l.attr[at], av);
                        put(l.seen[at], uint8_t(1));
                        put(l.obs[at], uint8_t(1));
                    }
                };
                auto onscreen = [&](int line) { return line >= kFirst && line < kFirst + 224; };
                bool covered[24] = {};
                const int c0 = (8 - X + 16 * 4096) / 16 - 4096; // first column wholly shown
                for (int i = 0; i < ns; i++) {
                    if (st[i].x < 8 || st[i].x > 296) continue;
                    const int u = st[i].x - X;
                    if (u & 15) continue;
                    const int c = u / 16;
                    if (c < S.lo || c >= S.hi) continue;
                    if (c - c0 >= 0 && c - c0 < 24) covered[c - c0] = true;
                    // rows past the strip's end that fall on the screen are rows the game leaves empty
                    for (int k = 0; k < 32; k++) {
                        const int line = (st[i].y + 16 * k) & 511;
                        if (!onscreen(line)) continue;
                        const int r = rowat(line, oy, h);
                        if (r >= h) continue;
                        see(c, r, k < st[i].rows ? v[st[i].n * 64 + 2 * k] : 0,
                            k < st[i].rows ? v[st[i].n * 64 + 2 * k + 1] : 0);
                    }
                }
                // A column on the screen with no strip of the ring is one the game has taken away (a wreck cleared off)
                if (nx >= 16)
                    for (int j = 0; j < 24; j++) {
                        const int c = c0 + j, x = X + 16 * c;
                        if (covered[j] || c < S.lo || c >= S.hi || x < 8 || x > 296) continue;
                        for (int r = 0; r < h; r++)
                            if (onscreen((oy + 16 * r) & 511)) see(c, r, 0, 0);
                    }
                // A column counts as brought down when the game has cleared most of the cells the map draws in it:
                // bullet holes and other stamps change a few
                for (int c = std::max(0, c0 - 2); c < std::min(w, c0 + 24); c++) {
                    int drawn = 0, cleared = 0;
                    for (int r = 0; r < h; r++) {
                        const size_t at = size_t(c) * kR + r;
                        if (!l.obs[at] || !pw(prog, base + 4u * (uint32_t(c) * h + r))) continue;
                        drawn++;
                        cleared += l.seen[at] && !l.tile[at];
                    }
                    put(l.wrecked[c], uint8_t(drawn >= 3 && cleared * 3 >= drawn * 2));
                }
                if (wrote) l.stamp = ++stamps;
            }
        for (int i = start; i < count; i++) f.L[i].score = most;
    }
    for (; made < count; made++) f.L[made].own = from3;
    // Two rings never share a sprite. A record left over from earlier can name slots now inside another layer's ring,
    // and match through that layer's strips: the one with more of its cells there is the real one.
    {
        bool drop[kL] = {};
        for (int i = 0; i < count; i++)
            for (int j = 0; j < count; j++) {
                const Layer &a = f.L[i], &b = f.L[j];
                if (a.first == b.first || std::abs(a.first - b.first) >= 32) continue;
                if (a.own != b.own)
                    drop[i] |= b.own;
                else if (!a.terrain && !b.terrain && (a.score < b.score || (a.score == b.score && i > j)))
                    drop[i] = true;
            }
        int n = 0;
        for (int i = 0; i < count; i++)
            if (!drop[i]) {
                if (n != i) std::swap(f.L[n], f.L[i]), std::swap(drop[n], drop[i]);
                n++;
            }
        count = n;
    }
    // Mission 5's great cloud: a ring of 32 whole columns, the second 16 the same as the first
    for (const int first : {285, 33, 1}) {
        if (count >= kL) break;
        // A map 32 columns by 16 is such a ring's too, its right half the lower one: M5's stars. The ring says it
        // better
        int taken = -1;
        bool other = false;
        for (int i = 0; i < count; i++)
            if (std::abs(f.L[i].first - first) < 32) {
                if (taken < 0 && f.L[i].first == first && f.L[i].w == 32 && f.L[i].h == 16)
                    taken = i;
                else
                    other = true;
            }
        if (other || (v[0x8200 + first] & 64) || (v[0x8000 + first] & 0xFFF) != 0xFFF) continue;
        // strips off the old picture have no height
        bool same = true;
        int ink = 0, tall = 0, odd = 0;
        for (int i = 1, x = v[0x8400 + first] >> 7; i < 32 && same; i++) {
            const int q = first + i, b = v[0x8200 + q], rows = b & 63;
            x += 16;
            same = ((v[0x8000 + q] >> 8) & 15) == 15 &&
                ((b & 64) ||
                    (!((x ^ (v[0x8400 + q] >> 7)) & 511) && (b >> 7) == (v[0x8200 + first] >> 7) &&
                        (!rows || rows >= 32)));
            tall += (b & 64) || rows;
        }
        for (int i = 0; i < 16 && same; i++)
            for (int k = 0; k < 32 && same; k++) {
                const int at = (first + i) * 64 + 2 * k;
                // A few cells can be in the middle of being redrawn
                odd += v[at] != v[at + 16 * 64] || (v[at] && v[at + 1] != v[at + 16 * 64 + 1]);
                same = odd <= 24;
                ink += v[at] != 0;
            }
        if (!same || ink < 100 || tall < 19) continue;
        auto &layer = f.L[taken < 0 ? count++ : taken];
        layer.key = 0;
        layer.base = 0;
        layer.first = first;
        layer.w = 16;
        layer.h = 32;
        layer.X = v[0x8400 + first] >> 7;
        layer.oy = (512 - (v[0x8200 + first] >> 7)) & 511;
        layer.ok = true;
        layer.terrain = true;
        layer.repeat = true;
        layer.missed = 0;
        for (int i = 0; i < 16; i++) {
            const int q = first + i + ((v[0x8200 + first + i] & 127) || !(v[0x8200 + first + i + 16] & 127) ? 0 : 16);
            for (int k = 0; k < 32; k++) {
                layer.qt[i][k] = v[q * 64 + 2 * k];
                layer.qa[i][k] = v[q * 64 + 2 * k + 1];
            }
        }
    }
    // A few columns of foreground standing with a backdrop one screen wide (the pillar over M4's way up): they stop
    // where it stops, and go on turned round as it does. Their own map says which they are.
    for (const uint32_t obj : kOwn) {
        const uint32_t d = rl(ram, obj + 0x2E);
        const int first = rw(ram, obj + 0x26) + 1, C = s16(rw(ram, obj + 0x32));
        if (count >= kL || d < 0x400 || d >= 0x100000 || (d & 1) || first < 1 || first > 349) continue;
        const uint32_t m = pl(prog, d);
        const int w = pw(prog, d + 8), h = pw(prog, d + 10);
        if (!m || (m >> 16) >= 64 || w < 1 || w > 8 || h < 1 || h > 32 || C < 0 || C + w > 20 || (C > 3 && C + w < 17))
            continue;
        bool beside = false, taken = false;
        for (int i = 0; i < count; i++) {
            taken |= f.L[i].first == first;
            for (const uint32_t o : kOwn)
                beside |= f.L[i].mirror && f.L[i].first == rw(ram, o + 0x26) + 1 && o != obj &&
                    rw(ram, o + 0x14) == rw(ram, obj + 0x14) && rw(ram, o + 0x18) == rw(ram, obj + 0x18) &&
                    first > f.L[i].first;
        }
        const uint32_t base = resolve(prog, m);
        if (!beside || taken || s16(rw(ram, obj + 0x14)) || base + 4u * w * h > prog.size()) continue;
        Strip st[32];
        const int ns = strips(v, first, st);
        int oy = -1, same = 0, all = 0;
        for (int go = 0; go < 2; go++)
            for (int i = 0; i < ns; i++) {
                const int c = (st[i].x >> 4) - C;
                if ((st[i].x & 15) || c < 0 || c >= w) continue;
                for (int k = 0; k < st[i].rows && k < 32; k++) {
                    const int line = (st[i].y + 16 * k) & 511, q = st[i].n * 64 + 2 * k;
                    if (!v[q]) continue;
                    for (int r = 0; r < h && !go && oy < 0; r++)
                        if (v[q] == pw(prog, base + 4u * (uint32_t(c) * h + r))) oy = (line - 16 * r) & 511;
                    if (!go) continue;
                    const int r = ((line - oy) & 511) >> 4;
                    all++;
                    same += r < h && v[q] == pw(prog, base + 4u * (uint32_t(c) * h + r));
                }
            }
        if (all < 3 || same * 10 < all * 9) continue;
        auto &layer = f.L[count++];
        layer.key = 0;
        layer.base = base;
        layer.first = first;
        layer.w = 20;
        layer.h = h;
        layer.X = 0;
        layer.oy = 0;
        layer.ok = true;
        layer.terrain = true;
        layer.mirror = true;
        layer.missed = 0;
        for (int j = 0; j < 8; j++) {
            const int c = (j < 4 ? j : j + 12) - C;
            layer.mrows[j] = h;
            layer.my[j] = oy;
            for (int k = 0; k < 32; k++) {
                const uint32_t p = base + 4u * (uint32_t(c) * h + k);
                const bool in = c >= 0 && c < w && k < h;
                layer.mt[j][k] = in ? pw(prog, p) : 0;
                layer.ma[j][k] = in ? pw(prog, p + 2) : 0;
            }
        }
    }
    // The skies of Mission 5's ending are still pictures one screen wide. Only the strip of cloud in front has a map
    // (20 columns, two or three rows); every ring that stands as it does goes on turned round, that one too.
    bool still = false;
    for (int i = 0; i < count; i++) still |= f.L[i].w == 20 && f.L[i].h < 8 && f.L[i].X == 0 && f.L[i].first != 1;
    if (still)
        for (const int first : {1, 33, 285, 317, 329}) {
            int taken = -1;
            bool other = false;
            for (int i = 0; i < count; i++)
                if (std::abs(f.L[i].first - first) < 20) {
                    if (f.L[i].first == first && f.L[i].w == 20 && f.L[i].h < 8)
                        taken = i;
                    else
                        other = true;
                }
            if (other || (taken < 0 && count >= kL)) continue;
            bool whole = true;
            int ink = 0;
            for (int i = 0; i < 20 && whole; i++) {
                const int b = v[0x8200 + first + i];
                whole = !(b & 64) && (b & 63) >= 32 && (v[0x8400 + first + i] >> 7) == 16 * i &&
                    (b >> 7) == (v[0x8200 + first] >> 7);
                for (int k = 0; k < 32 && whole; k++) ink += v[(first + i) * 64 + 2 * k] != 0;
            }
            if (!whole || !ink) continue;
            auto &layer = f.L[taken < 0 ? count++ : taken];
            layer.key = 0;
            layer.base = 0;
            layer.first = first;
            layer.w = 20;
            layer.h = 32;
            layer.X = 0;
            layer.oy = 0;
            layer.ok = true;
            layer.terrain = true;
            layer.mirror = true;
            layer.repeat = layer.loop = false;
            layer.missed = 0;
            for (int c = 0; c < 8; c++) {
                const int q = first + (c < 4 ? c : c + 12);
                layer.mrows[c] = 32;
                layer.my[c] = (512 - (v[0x8200 + q] >> 7)) & 511;
                for (int k = 0; k < 32; k++) {
                    layer.mt[c][k] = v[q * 64 + 2 * k];
                    layer.ma[c][k] = v[q * 64 + 2 * k + 1];
                }
            }
        }
    // The R724's hull (front ring, map 0x420000): any of its last columns the game has redrawn means the wreck
    f.shipGone = false;
    for (int i = 0; i < count; i++) {
        const Layer &l = f.L[i];
        if (l.base != 0x420000 || l.h != 13 || l.w <= 104) continue;
        int changed = 0;
        for (int c = 98; c <= 101; c++)
            for (int r = 0; r < l.h; r++) changed += l.seen[size_t(c) * kR + r];
        f.shipGone = changed >= 3;
    }
    // After a loaded state nothing has been seen yet. The camera is held at the ship until it is destroyed, with column
    // 103 past the screen's right side: once that column is well inside the picture, the ship is gone
    for (int i = 0; i < count; i++) {
        const Layer &l = f.L[i];
        if (((l.base == 0x420000 && l.h == 13) || (l.base == 0x290000 && l.h == 18)) && l.w > 104)
            f.shipGone |= l.X + 16 * 103 < 288;
    }
    // back to front, as the sprites are drawn
    std::stable_sort(
        f.L.begin(), f.L.begin() + count, [](const Layer &a, const Layer &b) { return a.first < b.first; });
    for (int i = count; i < kL; i++) {
        f.L[i].ok = false;
        f.L[i].missed++;
    }
    int walls = 0;
    for (int i = 0; i < count; i++) walls += f.L[i].terrain && (f.L[i].base == 0x2285e8 || f.L[i].base == 0x2295d8);
    f.brain = walls == 2;
    f.n = count;
    f.active = count > 0;
}

#include "cliff.h"
constexpr bool cloudsGoRound = true; // Mission 5, the clouds under the rockets
constexpr bool cliffOn = true;       // Mission 4, the pyramid climb: the hill goes on to the left
#include "ends60.inc"

// The cell at sprite x / line for layer l: false if outside its map
inline bool cell(
    const Layer &layer, const std::vector<uint8_t> &prog, int x, int line, uint16_t &t, uint16_t &a, int &px, int &py) {
    if (flight) {
        x = layer.X + ((x - layer.X) & 511);
        line = layer.oy + ((line - layer.oy) & 255);
    }
    // M5's last boss: the sky ripples
    if (layer.mirror && line < 256) line -= fill.sway[&layer - fill.L.data()][line];
    if (layer.away) return false;
    // The low cloud bank over the desert begins inside the wide picture while the camera is near its start. It repeats
    // every 16 of its 32 columns (the game shows columns 26-31 left of column 0), so it goes on to the left edge
    const int u = layer.base == 0x5b3c88 && layer.w == 32 && x < layer.X ? (x - layer.X) & 511 : x - layer.X;
    if (layer.repeat) {
        const int c = ((u + 1024) >> 4) & 15, y = (line - layer.oy) & 511;
        t = layer.qt[c][y >> 4];
        a = layer.qa[c][y >> 4];
        px = u & 15;
        py = y & 15;
        return true;
    }
    // Mission 5, the cloud bank under the rockets: its map is 16 columns and four of them again, so past its two ends
    // it simply goes round, no column turned
    if (cloudsGoRound && layer.base == 0x5b5160 && layer.w == 20 && layer.h == 5) {
        const int k = (x - layer.X + 512) & 255, row = (line - (layer.mirror ? layer.my[0] : layer.oy)) & 511;
        if (row >= 16 * layer.h) return false;
        const uint32_t p = layer.base + 4u * (uint32_t(k >> 4) * layer.h + (row >> 4));
        t = detail::pw(prog, p);
        a = detail::pw(prog, p + 2);
        px = k & 15;
        py = row & 15;
        return true;
    }
    if (layer.mirror) {
        int c = (x + 512) / 16 - 32;
        const bool turned = c < 0 || c > 19;
        if (c < 0)
            c = -1 - c;
        else if (c > 19)
            c = 39 - c;
        if (c > 3 && c < 16) return false;
        if (c > 3) c -= 12;
        const int y = (line - layer.my[c]) & 511;
        if (y >= 16 * layer.mrows[c]) return false;
        t = layer.mt[c][y >> 4];
        a = layer.ma[c][y >> 4];
        py = y & 15;
        px = x & 15;
        if (turned) px = 15 - px;
        return true;
    }
    if (const End *end = endat(layer, x, line)) {
        if (end->what == End::Black) return false;
        const bool turned = end->what == End::Turned;
        const int k = turned ? end->u - (u - end->from) : u - end->from + end->u,
                  v = ((line - layer.oy) & 511) - end->top + end->v;
        const int h = end->map ? end->rows : layer.h;
        const uint32_t p = (end->map ? end->map : layer.base) + 4u * (uint32_t(k >> 4) * h + (v >> 4));
        if ((v >> 4) >= h) return false;
        t = detail::pw(prog, p);
        a = detail::pw(prog, p + 2);
        px = k & 15;
        py = v & 15;
        return true;
    }
    // Mission 4's pyramid climb: the hill goes on down its slope past the columns the map stops short of (cliff.h)
    if (cliffOn && layer.base == 0x317b3c && layer.w == 40 && layer.h == 52 && u >= -48 && u < 64) {
        const int r = detail::rowat(line, layer.oy, layer.h);
        if (r >= 0 && r < layer.h) {
            const int y = 16 * r + ((line - layer.oy) & 15);
            int su, sv;
            if (cliff::source(u, y, su, sv) < 0) return false;
            if (su != u || sv != y) {
                const uint32_t p = layer.base + 4u * (uint32_t(su >> 4) * layer.h + (sv >> 4));
                t = detail::pw(prog, p);
                a = detail::pw(prog, p + 2);
                px = su & 15;
                py = sv & 15;
                return true;
            }
        }
    }
    if (layer.terrain) {
        int col = (u + 512) / 16 - 32, y = line - layer.oy, height = layer.h;
        uint32_t map = layer.base;
        // Adjacent maps overlap at the seam but have different row counts.
        if (map == 0x235340 && col < 0) {
            map = 0x5b3c88;
            col += 32;
            height = 9;
            y -= 112;
        }
        if (map == 0x222798 || layer.loop) col &= 31;
        if (map == 0x5b4108) {
            if (col < 0) {
                col += 32;
                map = 0x414ec0;
            }
            if (col >= 32) {
                map = 0x222018;
                col -= 32;
                height = 12;
                y += 64;
            }
        }
        // The brain room's back wall past its last column: its dark outer cable columns, mirrored (the front cables,
        // brainwall.h, cover nearly all of it).
        const bool mirrored = map == 0x2285e8 && ((col >= 30 && col <= 33) || (col < 0 && col >= -4));
        if (mirrored) col = col < 0 ? -1 - col : 59 - col;
        if (col < 0 || col >= layer.w || y < 0 || y >= height * 16) return false;
        const uint32_t p = map + 4u * (col * height + y / 16);
        t = detail::pw(prog, p);
        a = detail::pw(prog, p + 2);
        px = u & 15;
        py = y & 15;
        if (mirrored) px = 15 - px;
        return true;
    }
    // Two scrolls whose left end has something better than itself turned round:
    if (u < 0 && u >= -48) {
        const int y = (line - layer.oy) & 511;
        // The last forest of Mission 5 is cut out of the longer one flown over before it: its column 0 is that one's
        // 24, seven rows further down, on other palettes at the ground
        if (layer.base == 0x439cac && layer.w == 90 && layer.h == 16 && y < 256) {
            const int r = y >> 4;
            const uint32_t p = 0x3bb480 + 4u * (uint32_t((u >> 4) + 24) * 24 + r + 7);
            t = detail::pw(prog, p);
            a = detail::pw(prog, p + 2);
            px = u & 15;
            py = y & 15;
            if (r >= 12) a = uint16_t((a & 255) | (r == 12 ? 0x1100 : 0x1200));
            return true;
        }
        // Mission 4's pyramid: the wooden ramp and the steps beside it go on down their slope
        if (layer.base == 0x433b84 && layer.w == 39 && layer.h == 30) {
            const int from = y - 38, k = u + 50;
            if (from < 0 || from >= 480) return false;
            const uint32_t p = layer.base + 4u * (uint32_t(k >> 4) * 30 + (from >> 4));
            t = detail::pw(prog, p);
            a = detail::pw(prog, p + 2);
            px = k & 15;
            py = from & 15;
            return true;
        }
    }
    // A scroll that begins inside the wide picture (the camera at its very start): its first columns, turned round
    if (layer.head && u < 16 * layer.lead && u >= 16 * layer.lead - 48 && layer.w >= 3) {
        int k = 32 * layer.lead - 1 - u;
        const int r = detail::rowat(line, layer.oy, layer.h);
        if (r < 0 || r >= layer.h) return false;
        // Mission 1's undersea shaft: its front rock is two columns wide, the second with a ragged edge. From there on the
        // same rock again instead of the empty third, or an eel behind it shows once more at the wide picture's edge
        if (layer.base == 0x310000 && k >= 28) k -= 16;
        const size_t at = size_t(k >> 4) * kR + r;
        const uint32_t p = layer.base + 4u * (uint32_t(k >> 4) * layer.h + r);
        t = layer.seen[at] ? layer.tile[at] : detail::pw(prog, p);
        a = layer.seen[at] ? layer.attr[at] : detail::pw(prog, p + 2);
        px = k & 15;
        py = (line - layer.oy) & 15;
        return true;
    }
    // M4's mummy corridor starts behind a black doorway two columns wide, in front of everything: the black goes on
    if (layer.base == 0x5b4ab0 && layer.w == 2 && u < 0 && u >= -48) {
        const int r = detail::rowat(line, layer.oy, layer.h);
        if (r < 0 || r >= layer.h) return false;
        t = detail::pw(prog, layer.base + 4u * r);
        a = detail::pw(prog, layer.base + 4u * r + 2);
        px = 0;
        py = (line - layer.oy) & 15;
        return true;
    }
    if (u < 0) return false;
    const int c = u >> 4;
    // Mission 4's pyramid face is drawn to half way across column 32 (rows 20-47), 8 pixels short of the wide picture
    // at the climb's right end: it goes on turned round
    if (layer.base == 0x317b3c && layer.w == 40 && layer.h == 52 && u >= 520 && u < 560) {
        const int r = detail::rowat(line, layer.oy, layer.h);
        if (r >= 20 && r < 48) {
            const int k = 1039 - u;
            const uint32_t p = layer.base + 4u * (uint32_t(k >> 4) * layer.h + r);
            t = detail::pw(prog, p);
            a = detail::pw(prog, p + 2);
            px = k & 15;
            py = (line - layer.oy) & 15;
            return true;
        }
    }
    // Mission 2's boss arena is drawn symmetrical (column c is column 234-c turned round) and stops two tiles short on
    // the right: the rest is its left end turned round
    const bool arena = layer.base == 0x355000 && layer.w == 128 && layer.h == 21 && c >= 128 && c < 134;
    // A scroll that ends inside the wide picture: its last columns, turned round
    const bool tail = !arena && layer.tail && c >= layer.w && c < layer.w + 3 && layer.w > 3 &&
        (line < layer.nextTop || line >= layer.nextEnd);
    if (!arena && !tail && (c < layer.lo || c >= layer.hi)) return false;
    const int vv = (line - layer.oy) & 511, r = detail::rowat(line, layer.oy, layer.h);
    if (r < 0 || r >= layer.h) return false;
    px = u & 15;
    py = vv & 15;
    if (tail) {
        int k = 2 * layer.w - 1 - c;
        if (layer.base == 0x310000 && u - 16 * layer.w >= 28) k++; // (the shaft's rock again)
        const size_t at = size_t(k) * kR + r;
        const uint32_t p = layer.base + 4u * (uint32_t(k) * layer.h + r);
        t = layer.seen[at] ? layer.tile[at] : detail::pw(prog, p);
        a = layer.seen[at] ? layer.attr[at] : detail::pw(prog, p + 2);
        px = 15 - px;
        return true;
    }
    if (arena) {
        const uint32_t p = layer.base + 4u * (uint32_t(234 - c) * layer.h + r);
        t = detail::pw(prog, p);
        a = detail::pw(prog, p + 2);
        px = 15 - px;
        return true;
    }
    if (layer.seabedOpen && c == 143 && x >= 312) {
        const uint32_t p = 0x5b3738 + 4 * r;
        t = detail::pw(prog, p);
        a = detail::pw(prog, p + 2);
        return true;
    }
    const size_t at = size_t(c) * kR + r;
    // The arena's big towers with their lamps out: the game's list has the whole lamp, the columns beyond its picture
    // too
    if (layer.base == 0x355000 && r >= 6 && r < 11 &&
        ((layer.lampsOut[0] && c >= 106 && c <= 110) || (layer.lampsOut[1] && c >= 124 && c < 128))) {
        const uint32_t p = (c < 124 ? 0x5b2288 + 20 * (c - 106) : 0x5b232c + 20 * (c - 124)) + 4 * (r - 6);
        t = detail::pw(prog, p);
        a = detail::pw(prog, p + 2);
        return true;
    }
    if (layer.seen[at]) {
        t = layer.tile[at];
        a = layer.attr[at];
        return true;
    }
    // The arena again: what the game has changed in a column's twin (its lamps going out) holds for the column
    if (layer.base == 0x355000 && layer.w == 128 && layer.h == 21 && c >= 107 && !layer.obs[at]) {
        const size_t twin = size_t(234 - c) * kR + r;
        if (layer.seen[twin]) {
            t = layer.tile[twin];
            a = layer.attr[twin];
            px = 15 - px;
            return true;
        }
    }
    // Mission 3's boss room: the floor is eaten away only as far as the old picture's edge columns; it goes on turned
    // round
    if (layer.base == 0x232fc0 && r >= 12) {
        const int L0 = (8 - layer.X) >> 4, R0 = (311 - layer.X) >> 4;
        const int k = c < L0 ? 2 * L0 - 1 - c : c > R0 ? 2 * R0 + 1 - c : c;
        if (k != c) {
            const Layer *o = k >= 0 && k < layer.w ? &layer : nullptr;
            const int kk = k & 31;
            for (int i = 0; i < fill.n && !o; i++)
                if (fill.L[i].ok && fill.L[i].base == layer.base && fill.L[i].X == layer.X + 16 * (k - kk))
                    o = &fill.L[i];
            const size_t from = size_t(kk) * kR + r;
            if (o && from < o->seen.size() && o->seen[from] && o->tile[from]) {
                t = o->tile[from];
                a = o->attr[from];
                px = 15 - px;
                return true;
            }
        }
    }
    // The factory hall's beams stop at columns 29 (upper floors) and 51, the old picture's edge when the camera is held
    // at the first lift: the rows that reach it go on
    if (const int L0 = c < 40 ? 29 : 51; layer.base == 0x363bd8 && c > L0 && c <= L0 + 3) {
        const auto word = [&](int cc) { return layer.base + 4u * (uint32_t(cc) * layer.h + r); };
        if (detail::pw(prog, word(L0)) && !detail::pw(prog, word(c))) {
            const uint32_t p = word(c == L0 + 1 ? L0 : L0 - 1);
            t = detail::pw(prog, p);
            a = detail::pw(prog, p + 2);
            if (c < L0 + 3) px = 15 - px;
            return true;
        }
    }
    // R724: the last strips enter view after the hull changes. Until observed,
    // use the game's wreck patches, not the intact map. Both patches end at
    // column 102; tower rows 0..5 are cleared above the 12-row replacement.
    // Either side: the camera also rises after the ship has gone and brings rows of these columns, never shown while it
    // was low, into the left margin; the intact map still holds the superstructure and masts there (columns 88-102).
    // The game's wreck lists reach further left than the last columns: the tower's (12 rows from row 6) from column 84,
    // the hull's (13 rows) from column 93. After a loaded state none of these has been seen, so they are read from
    // there.
    if (fill.shipGone && layer.base == 0x290000 && layer.h == 18 && c >= 88 && c <= 102 && r < 6 && !layer.obs[at]) {
        t = a = 0;
        return true;
    }
    {
        const bool tower = layer.base == 0x290000 && layer.h == 18 && c >= 84 && r >= 6;
        const bool hull = layer.base == 0x420000 && layer.h == 13 && c >= 93;
        if (fill.shipGone && c <= 102 && !layer.obs[at] && (tower || hull)) {
            const uint32_t p = tower ? 0x5b2198 + 4 * ((c - 98) * 12 + r - 6) : 0x5b0bf4 + 4 * ((c - 98) * 13 + r);
            t = detail::pw(prog, p);
            a = detail::pw(prog, p + 2);
            return true;
        }
    }
    // A column the game never showed this play, next to one it has changed: the change (a wall brought down)
    // reaches past the columns the game drew, so the row stays as the nearest column it did show
    // Only behind the camera (left): columns ahead are ones the game will still draw from its map.
    if (!layer.obs[at] && x < 160) {
        const int toward = 1;
        for (int d = 1; d <= 4; d++) {
            const int n = c + toward * d;
            if (n < 0 || n >= layer.w) break;
            const size_t nb = size_t(n) * kR + r;
            if (!layer.obs[nb]) continue;
            if (layer.seen[nb] && layer.wrecked[n]) {
                t = 0;
                a = 0;
                return true;
            }
            break;
        }
    }
    const int src = c;
    const uint32_t p = layer.base + 4u * (uint32_t(src) * layer.h + r);
    t = detail::pw(prog, p);
    a = detail::pw(prog, p + 2);
    return true;
}

// Mission 2's way down into the cave: older pieces of the near ring showed through the gaps of its map. There the map
// alone says what is there, empty cells included: from, to on screen
inline std::pair<int, int> bare() {
    for (int i = 0; i < fill.n && fill.active; i++) {
        const auto &l = fill.L[i];
        if (l.ok && l.first == 33 && l.base == 0x352800)
            return {l.X + (l.terrain ? 0 : 16 * l.lo), l.X + 16 * (l.terrain ? l.w : l.hi)};
    }
    return {0, 0};
}

// bow.h and brainwall.h are made from the ROM once, before the first line that could need them
template <class Pixel> void makeStrips(const std::vector<uint8_t> &prog, uint32_t tiles, Pixel pixel) {
    static thread_local bool done = false;
    if (done) return;
    done = true;
    auto word = [&](uint32_t a) { return detail::pw(prog, a); };
    bow::ready = bow::make(word, pixel, tiles);
    brainwall::ready = brainwall::make(word, pixel, tiles);
}

// The R724's bow end (mission 1): while the camera is held at the ship, the map's hull and tower stop at the screen
// edge and the deck beyond belongs to after the wreck. Until the game draws column 103 itself, cells 102-104 come
// from bow.h. Returns -1 for the map's own pixel, 0 for nothing, else a palette index.
inline int bowpixel(const Layer &layer, int x, int line) {
    if (layer.terrain && layer.base == 0x2295d8) { // The brain room's front cables past the end of their map
        // The room's two ends mirror each other: so do the walls past them
        const int at = x - layer.X, u = at < 0 ? -1 - at : at - 480, y = line - layer.oy;
        return brainwall::ready && u >= 0 && u < 40 && y >= 0 && y < 272 ? brainwall::front[y][u] : -1;
    }
    const bool hull = layer.base == 0x420000 && layer.h == 13, tower = layer.base == 0x290000 && layer.h == 18;
    if ((!hull && !tower) || !bow::ready) return -1;
    const int u = x - layer.X, c = u >> 4;
    if (u < 0 || c < 102 || c > 104 || layer.w <= 104) return -1;
    for (int q = 0; q < layer.h; q++)
        if (layer.obs[size_t(103) * kR + q]) return -1;
    if (fill.shipGone || layer.wrecked[101] || layer.wrecked[100]) return -1;
    const int vv = (line - layer.oy) & 511;
    if (vv >= 16 * layer.h) return -1;
    const uint16_t v = hull ? bow::hull[vv][u - 16 * 102] : bow::tower[vv][u - 16 * 102];
    return v == 0 ? -1 : v == 1 ? 0 : v & 0xfff;
}
} // namespace ms3rom
