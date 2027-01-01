// SPDX-License-Identifier: GPL-3.0-only
// Extended margins drawn from the game's own scenery maps (display only): what is kept about each layer.
//
// Each scrolling scenery layer is a work-RAM object whose long at +0x2E points to its map's descriptor (a long naming
// the map's bank and offset, then the map's width at +8 and height at +A in 16-pixel cells); +0x26 is its first sprite
// less one and +0x14 the screen x of the map's first column. The map is column-major, a cell a (tile, attribute) word
// pair, exactly what the game copies into the layer's 32 sprite strips as it scrolls (routine 017A94). The margins
// show the map's cells: as the game drew them while they were on screen (so damage it stamped stays), otherwise as the
// map holds them. Each layer is locked to the strips on screen every frame (x from the strips themselves, the row
// origin from their tiles), and used only when its visible columns match the map.
//
// Files: layer.h (this), rom.h (reading ROM and RAM), links.h (maps joined end to end), lock.h (finding and locking the
// layers, once a frame), cell.h (what a margin pixel's cell is), scenes.h (where a game's exceptions are asked for).
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

namespace margin {
constexpr int kB = 48;     // margin pixels kept each side beyond the 320 picture
constexpr int kS = kB + 8; // And the picture's own 8 outside the 304 aperture
constexpr int kL = 12;     // layers at most
constexpr int kR = 128;    // rows kept per column

inline std::atomic<uint64_t> stamps{0}; // Never given twice, never put back

struct Layer {
    int first = 0;     // first sprite of its ring of 32
    uint32_t base = 0; // The map, as an index into the board's program
    int w = 0, h = 0;
    int lo = 0, hi = 0; // The columns this layer draws (a linked section leaves the named one its own)
    int X = 0, oy = 0;  // sprite x of column 0; line (mod 512) of row 0
    bool ok = false;
    bool mark = false; // For the game's own hooks (Scene::locked sets it anew every frame)

    // What stands in front of all that goes past it in the margins: the wall beside a way out to a new area. In the
    // map's own pixels, from..to across and top..bottom down; none if `to` is 0. (Scene::locked sets it anew every
    // frame.)
    struct Cover {
        int from = 0, to = 0, top = 0, bottom = 0;
    } cover;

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
    bool title = false; // The title: no scrolling layers, the live pixels as in Widescreen
    // That title stands on a panel whose pattern comes round every 4 pixels: it goes on over both sides
    bool panel = false;
    // A still page without any map (Game Over): its lit sand fades into the dark soil
    bool page = false;
    bool select = false;       // Soldier Select: its sides mirror the backdrop's own edges
    int end = 320;             // Where that backdrop ends on the right
    bool objectsFirst = false; // Every object is in front of the maps, whatever its sprite number (M4's dunes)
    // left, right: the room ends there in solid black (M4's pits), in front of everything
    bool dark[2] = {};
    // The maps say all there is to the sides: nothing synthesized between them (M5's brain room)
    bool whole = false;
    std::array<Layer, kL> L{};
    int n = 0;
    bool active = false;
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
    to.panel = from.panel;
    to.page = from.page;
    to.select = from.select;
    to.end = from.end;
    to.objectsFirst = from.objectsFirst;
    to.whole = from.whole;
    to.n = from.n;
    to.active = from.active;
    to.dark[0] = from.dark[0];
    to.dark[1] = from.dark[1];
    std::memcpy(to.sway, from.sway, sizeof to.sway);
}

// Where the layers were in the last frames. With `fill`, all that finding them remembers from one frame to the next: a
// view that starts in the middle of a game starts with both empty (ms3edge::drop in compose.h).
// A scroll record's camera words, and where its scroll was found
struct Mate {
    bool ok;
    int x, y, X, top;
};

struct Memory {
    struct {
        Mate m;
        int first, age;
        uint32_t d;
    } last[3];

    // The row origin each map was last locked at
    struct {
        int first;
        uint64_t base;
        int oy;
    } held[32];

    int next; // The entry of `held` to use next
    // per ring, by its first sprite: the map its camera has gone all the way past (lock.h)
    uint32_t round[381];
    uint32_t looping; // The map last seen coming round again
};

inline Memory memory;
// The fix layer over the margins, per line and slot (0 = none): its own pixels on the picture's 8 px bands, and past
// them the pattern of a row the layer fills edge to edge (a fade's dither), carried on in phase
inline thread_local uint32_t fixm[224][2 * kS]{};

inline int slot(int x) { return x >= -kB && x < 8 ? x + kB : x >= 312 && x < 320 + kB ? kS + x - 312 : -1; }

inline int unslot(int j) { return j < kS ? j - kB : 312 + j - kS; }
} // namespace margin
