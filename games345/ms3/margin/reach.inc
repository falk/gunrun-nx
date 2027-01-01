// How far the player may go in Extended: 15 pixels from either edge of the wide picture, as in Metal Slug 1, 2 and X.
// The game keeps the limits as seven {left, top, width, height} rectangles, one for each thing the player can be or
// ride; only the two sideways numbers change. The first is for whoever walks. Where nothing is left to stand on from
// some place out to the picture's edge (the sky beside M4's pyramid), a walker is stopped at the last ground, never
// nearer than the game's own limit. Swimmers and flyers always have the full width.
// Each scroll record is followed by its ground: a ring of 64 columns of 64 cells (words, 8 pixels square),
// by level position, the rows counted upwards and stored from the top (the game's lookup is at 1A128).
// Past the first or last column of a level it is empty; there the end column goes on, as the picture does.
// Original and Widescreen keep the cartridge's own limits; NEOGEOMP_REACH=0 keeps them in Extended too (recorded play
// repeats exactly only with them).
#include "../../margin/demo.h"
#include "../../margin/foe.h"
#include "bridge.h"

namespace reach {
constexpr uint32_t kTable = 0x1e848;
constexpr int kRects = 7, kLeft = 28, kWidth = 264, kRight = kLeft + kWidth;
constexpr uint32_t kRecord[2] = {0xA0A0, 0xC120}, kGround = 0x80;
constexpr int kColumn = 128;

// Player shots live across the whole wide picture (Extended only). The cartridge drops them once
// the screen x leaves 0..319, so from the added sides an upward pistol or machine-gun shot was never seen. Only the
// player's weapons are touched: other objects share the box test and the generic removals, which keep their limits.
//   pistol / machine gun bullets (B21A8) and their pieces (B24D4): unsigned cmpi #320 at B2210 and B24EE, through a
//     stub that widens only when the object's own routine is in B2000..B25FF;
//   enemy chaser: two on-screen boxes {dx, dy, w, h} that only its code (B0990, B0DE8, B103C) points at;
//   laser: the beam's two stops, x 16 and 304, immediate words in its own loop (B18B8, B18C2).
// Shotgun, rockets and flame already reach the edges.
// (play false, in a demo: the cartridge's own again)
inline void shots(std::vector<uint8_t> &program, int pad, bool play) {
    using ms3rom::detail::pw;
    static bool done = false, wide = false;
    static int leave = 0; // The stub goes two frames after its last caller
    constexpr uint32_t kStub = 0x550;
    if (leave && !--leave && !play) std::fill(program.begin() + kStub, program.begin() + kStub + 32, uint8_t(0xff));
    if (done && wide == play) return;
    constexpr uint32_t kSite[2] = {0xb2210, 0xb24ee}, kBox[2] = {0xb09b6, 0xb0940}, kStop[2] = {0xb18b8, 0xb18c2};
    constexpr int kHalf[2] = {16, 32}, kWas[2] = {16, 304};
    if (!done)
        for (const uint32_t a : kSite)
            if (pw(program, a) != 0x0c40 || pw(program, a + 2) != 320) return;
    if (!done)
        for (int i = 0; i < 2; i++) {
            if (pw(program, kBox[i]) != uint16_t(-kHalf[i]) || pw(program, kBox[i] + 4) != 2 * kHalf[i]) return;
            if (pw(program, kStop[i]) != 0x0c6e || pw(program, kStop[i] + 2) != kWas[i] ||
                pw(program, kStop[i] + 4) != 0x3c)
                return;
        }
    const uint16_t code[] = {0x0c96, 0x000b, 0x2000, 0x6512, // cmpi.l #$B2000,(a6); bcs.s own
        0x0c96, 0x000b, 0x2600, 0x640a,                      // cmpi.l #$B2600,(a6); bcc.s own
        0x0640, uint16_t(pad), 0x0c40, uint16_t(320 + 2 * pad), 0x4e75, 0x0c40, 320,
        0x4e75}; // own: the cartridge's compare
    if (!done)
        for (uint32_t i = 0; i < sizeof code / 2; i++)
            if (pw(program, kStub + 2 * i) != 0xffff) return;
    auto word = [&](uint32_t at, int v) {
        program[at] = uint8_t(unsigned(v) >> 8);
        program[at + 1] = uint8_t(v);
    };
    for (uint32_t i = 0; i < sizeof code / 2; i++) word(kStub + 2 * i, code[i]);
    // jsr stub.w, or the compare
    for (const uint32_t a : kSite) {
        word(a, play ? 0x4eb8 : 0x0c40);
        word(a + 2, play ? kStub : 320);
    }
    if (!play) pad = 0;
    for (int i = 0; i < 2; i++) {
        word(kBox[i], -kHalf[i] - pad);
        word(kBox[i] + 4, 2 * (kHalf[i] + pad));
    }
    word(kStop[0] + 2, play ? -pad : kWas[0]);
    word(kStop[1] + 2, play ? 320 + pad : kWas[1]);
    done = true;
    wide = play;
    leave = play ? 0 : 3;
}

inline bool known = false, wide = false; // The rectangles are the expected ones; now wide
inline std::vector<uint8_t> lifts[2];    // The program's lift shapes: the cartridge's, and with more cells
constexpr uint32_t kUnder = 0xf87fe, kLifts = kUnder, kLiftsEnd = 0xf8884;

inline void rect(std::vector<uint8_t> &program, int i, int l, int r) {
    const uint32_t a = kTable + 8 * i;
    program[a] = uint8_t(unsigned(l) >> 8);
    program[a + 1] = uint8_t(l);
    program[a + 4] = uint8_t(unsigned(r - l) >> 8);
    program[a + 5] = uint8_t(r - l);
}

// SLUG_DEMO: the limits, shots and lifts only while somebody plays; in a demo the cartridge's own
// (demo.h)
inline void mode(std::vector<uint8_t> &program, const uint8_t *ram) {
    static const char *off = std::getenv("NEOGEOMP_REACH");
    const int pad = (ms3edge::width() - 320) / 2;
    if (pad <= 0 || program.size() < 0x110000) return;
    const bool play = margin::demo::playing(ram);
    if (off && *off == '0') return;
    shots(program, pad, play);
    foe::pad = play ? pad : 0;
    if (!known || wide == play) return;
    for (int i = 0; i < kRects; i++) rect(program, i, play ? 15 - pad : kLeft, play ? 305 + pad : kRight);
    std::copy(lifts[play].begin(), lifts[play].end(), program.begin() + kLifts);
    wide = play;
}

inline void frame(std::vector<uint8_t> &program, uint8_t *ram) {
    static const char *off = std::getenv("NEOGEOMP_REACH");
    using ms3rom::detail::pw;
    using ms3rom::detail::rw;
    using ms3rom::detail::rl;
    using ms3rom::detail::s16;
    const int pad = (ms3edge::width() - 320) / 2;
    if (pad > 0 && off && *off == '0') mode(program, ram);
    if (pad <= 0 || (off && *off == '0') || program.size() < 0x110000) return;
    auto put = [&](int i, int l, int r) { rect(program, i, l, r); };
    const int L = 15 - pad, R = 305 + pad;
    if (!known) {
        lifts[0].assign(program.begin() + kLifts, program.begin() + kLiftsEnd);
        // Mission 3's factory lifts: their floor (shape at F8812) and body (F8852) are 8 cells of 8 pixels and end
        // where the old picture did, while the deck is drawn on past it and a walker may go there. Both get 5 more
        // cells. Rows that were alike share one, so the longer shapes fit where the old ones stood (offsets count from
        // the offset table).
        auto widen = [&](uint32_t at, int n, uint32_t sum) { // Only the expected shape: a sum over its n bytes
            uint32_t h = 2166136261u;
            for (int i = 0; i < n; i++) h = (h ^ program[at + i]) * 16777619u;
            return h == sum;
        };
        auto word = [&](uint32_t at, int v) {
            program[at] = uint8_t(v >> 8);
            program[at + 1] = uint8_t(v);
        };
        if (widen(0xf8812, 14, 0xf710856du)) {
            word(0xf8812 + 4, 13);
            word(0xf8812 + 10, 4);
            for (int i = 0; i < 13; i++) program[0xf8812 + 14 + i] = 0x5d;
        }
        if (widen(0xf8852, 22, 0x43b1151cu)) {
            word(0xf8852 + 4, 13);
            word(0xf8852 + 10, 26);
            for (int i = 1; i < 6; i++) word(0xf8852 + 10 + 2 * i, 12);
            for (int i = 0; i < 13; i++) {
                program[0xf8852 + 22 + i] = i == 0 ? 0x20 : i == 12 ? 0x21 : 0x58;
                program[0xf8852 + 36 + i] = 0x5a;
            }
        }
        // Before it comes down such a lift looks for a player under it, and waits: in this box, as wide as the old deck.
        // It gets the same 5 cells, on the same side (in the mirrored big lift that is the left one, see lift.h).
        if (pw(program, kUnder) == 0xffd0 && pw(program, kUnder + 4) == 64) word(kUnder + 4, 104);
        lifts[1].assign(program.begin() + kLifts, program.begin() + kLiftsEnd);
        for (int i = 0; i < kRects; i++)
            if (pw(program, kTable + 8 * i) != kLeft || pw(program, kTable + 8 * i + 4) != kWidth) return;
        known = true;
        wide = false;
        std::copy(lifts[0].begin(), lifts[0].end(), program.begin() + kLifts);
    }
    mode(program, ram);
    if (!margin::demo::playing(ram)) return;
    bridge::step(ram);
    int left = kLeft, right = kRight, edge = L;
    bool any = false;
    for (const uint32_t obj : kRecord) {
        const uint32_t d = rl(ram, obj + 0x2E);
        if (d < 0x400 || d >= 0x100000 || (d & 1)) continue;
        const int scroll = s16(rw(ram, obj + 0x14)), start = 2 * s16(rw(ram, obj + 0x32)),
                  end = start + 2 * pw(program, d + 8);
        if (end - start < 2 || end - start > 8192) continue;
        // Mission 5's brain in the sky: a swaying body with ground on it, not a level. Beside it is only air: no ground
        // goes on past its nose, and a walker keeps the game's own limits, where he stands safely
        if (d == 0x9e726) {
            any = true;
            continue;
        }
        // Mission 1's boss: the bridge begins at column 573; the sand under it is ground too, but a deadly one
        if (d == 0x2e088) edge = std::clamp(8 * 573 + scroll + 2, L, kLeft);
        uint8_t *ground = ram + obj + kGround;
        auto column = [&](int c) { return ground + (c & 63) * kColumn; };
        auto bare = [&](int c) {
            const uint8_t *p = column(c);
            for (int i = 0; i < kColumn; i++)
                if (p[i]) return false;
            return true;
        };
        // A map may begin with empty columns before the scroll's start (as in romfill.inc): the level begins after them
        int first = start;
        while (first < 0 && start >= -6 && bare(first)) first++;
        // Is this really where the scroll ends? (scenery maps found in the picture know; see romfill.inc)
        bool head = true, tail = true;
        for (const auto &l : ms3rom::fill.L)
            if (l.ok && l.first == int(rw(ram, obj + 0x26)) + 1) {
                head = l.head;
                tail = l.tail && !l.nextEnd;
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
        const int rise = s16(rw(ram, obj + 0x18));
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
        left = std::min(left, 8 * a + scroll + 2);
        right = std::max(right, 8 * b + 7 + scroll - 2);
    }
    if (!any) {
        left = L;
        right = R;
    }
    put(0, std::max(left, edge), std::min(right, R));
}
} // namespace reach
