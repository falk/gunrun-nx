// SPDX-License-Identifier: GPL-3.0-only
// Ways that are locked, or that the picture fades away from into a new area, closed beside the old picture; and pieces
// of scenery that stopped at its edge. Extended's margins only, all from the game's own art. One row a place: false =
// as it was.
#pragma once
#include "bank.h"

namespace edges {
enum Place { kGates, kDoor, kIceCave, kCloud, kCrests, kLift, kSmoke, kPlaces };

constexpr bool on[kPlaces] = {
    true,  // Mission 5, the hull: the two gates with three eyes go on to the edge
    true,  // Mission 3, the hall of lifts: the door under the sign 7-24 is whole
    false, // Mission 2, the ice cave: a bank of snow at its right end, instead of the cave going on
    true,  // Mission 5, the flight's start: the zoomed cloud is whole past the old picture's edges
    true,  // Mission 5, the clouds under the rockets: their lit crests go round past both edges
    true,  // Mission 3, the factory: the lift's deck goes on past the old picture's edge
    true,  // Mission 5, the rocket's start: its smoke rolls on past both edges
};

inline bool scene(uint32_t base) {
    for (int i = 0; i < ms3rom::fill.n; i++)
        if (ms3rom::fill.L[i].ok && ms3rom::fill.L[i].base == base) return true;
    return false;
}

// Every strip of an object, on screen or clipped beside it, for which want() holds
template <int N, class Want>
inline int strips(const uint16_t *v, uint64_t frame, int line, fxedge::Extra (&out)[N], Want want) {
    int n = 0;
    for (int q = 1; q < 381 && n < N; q++) {
        const int t = v[0x8200 + q], h = t & 63;
        int x = v[0x8400 + q] >> 7;
        if ((t & 64) || !h || h > 32 || !want(v[64 * q], v[64 * q + 1])) continue;
        if (x >= 440) x -= 512;
        fxedge::Extra extra{x, (-(t >> 7)) & 511, h, q, {}};
        std::copy_n(&v[64 * q], 2 * h, extra.words);
        out[n++] = extra;
    }
    static thread_local fxedge::Extra seen[96];
    const int m = preclip::resolve(frame, line, v, seen);
    for (int i = 0; i < m && n < N; i++)
        if (want(seen[i].words[0], seen[i].words[1])) out[n++] = seen[i];
    return n;
}

// The door under 7-24 is drawn as far as the old picture's edge, a little past the middle of its cross: the rest is
// made from its first half, along the door's own lines
inline void door(const uint16_t *v, uint64_t frame, int line, const uint8_t *sprites) {
    static thread_local fxedge::Extra part[24];
    static thread_local uint8_t made[8][144][48];
    static thread_local int tile[8], used = 0;
    const int n = strips(v, frame, line, part, [](int t, int a) { return a == 0x4230 && t >= 0xf345 && t < 0xf3a0; });
    for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++)
            for (int k = 0; k < n; k++) {
                const auto &a = part[i], &b = part[j], &c = part[k];
                if ((a.words[0] != 0xf345 && a.words[0] != 0xf365 && a.words[0] != 0xf37e) || a.rows != 8 ||
                    b.rows != 8 || c.rows != 8 || b.x != a.x + 16 || c.x != a.x + 32 || a.y != b.y || a.y != c.y ||
                    b.words[0] != a.words[0] + 8 || c.words[0] != a.words[0] + 16 || a.x + 48 >= 360 || a.x + 96 < 312)
                    continue;
                int m = 0;
                while (m < used && tile[m] != a.words[0]) m++;
                if (m == 8) return;
                if (m == used) {
                    uint8_t art[48][128];
                    int top[48], end[48];
                    for (int x = 0; x < 48; x++) {
                        const auto &s = x < 16 ? a : x < 32 ? b : c;
                        top[x] = 128;
                        end[x] = 0;
                        for (int y = 0; y < 128; y++) {
                            art[x][y] = uint8_t(
                                SpritePixel(sprites + 128 * size_t(0x30000 | s.words[2 * (y >> 4)]), x & 15, y & 15));
                            if (art[x][y]) {
                                top[x] = std::min(top[x], y);
                                end[x] = y + 1;
                            }
                        }
                    }
                    std::fill_n(made[m][0], 144 * 48, uint8_t(0));

                    // The game has drawn the door three times, as it is seen while it goes up. Each picture's own lines
                    // run on straight: {x, y, slope} of the upper frame's line, the four lines of the cross left of its
                    // middle and right of it, the lower beam's line and the door's lower edge. The right post stands at
                    // column 70; what lies between two lines is what lies between the same two on the left, turned
                    // round
                    struct Line {
                        float x, y, k;

                        float at(float u) const { return y + k * (u - x); }
                    };

                    struct Look {
                        Line T, L[4], R[4], I, B;
                    };

                    static constexpr Look looks[3] = {
                        {{14, 13.3f, 0}, {{14, 13, 1.52f}, {8, 20.5f, 1.35f}, {8, 100, -1.48f}, {14, 107, -1.58f}},
                            {{48, 41.3f, -1.55f}, {48, 55, -1.6f}, {48, 64.5f, 1.75f}, {48, 77.8f, 0}},
                            {14, 107.5f, .262f}, {3, 115.5f, .25f}},
                        {{14.5f, 17.2f, -.078f},
                            {{14.5f, 17, 1.42f}, {8.5f, 24, 1.37f}, {8.5f, 104, -1.51f}, {14.5f, 111.5f, -1.7f}},
                            {{48, 43.5f, -1.55f}, {48, 56, -1.6f}, {48, 64.5f, 1.75f}, {48, 77.3f, 0}},
                            {14.5f, 112, .135f}, {3, 122, .12f}},
                        {{14.5f, 17, -.21f},
                            {{14.5f, 17, 1.31f}, {8.5f, 25, 1.25f}, {8.5f, 105, -1.66f}, {14.5f, 112, -1.83f}},
                            {{48, 39.3f, -1.5f}, {48, 53, -1.55f}, {48, 62.5f, 1.8f}, {48, 74.3f, 0}},
                            {14.5f, 112.7f, 0}, {3, 123, 0}}};
                    const Look &d = looks[a.words[0] == 0xf345 ? 0 : a.words[0] == 0xf365 ? 1 : 2];
                    Line R[4];
                    std::copy_n(d.R, 4, R);
                    R[3].k = (d.I.at(70) - R[3].y) / 22;
                    const float tip =
                        48 + (d.T.at(48) - R[0].y) / (R[0].k - d.T.k); // Where the cross meets the upper frame

                    struct Piece {
                        float from;
                        int q;
                        float s0, s1;
                    };

                    for (int u = 48; u < 78; u++) {
                        const auto turn = [](float q, int low) { return std::clamp(int(q + .5f), low, 31); };
                        const int tq = turn(14 + (tip - u) * 17 / (tip - 48), 14),
                                  mq = turn(8 + (70 - u) * 23.f / 22, 8), bq = turn(14 + (70 - u) * 17.f / 22, 14),
                                  fq = 77 - u, hq = u <= 70 ? mq : fq;
                        Piece k[8];
                        int n = 0;
                        k[n++] = {1 + d.T.at(u) - d.T.at(14), hq, 1, d.T.at(hq)};
                        if (u <= 70) {
                            k[n++] = {d.T.at(u), tq, d.T.at(tq), d.L[0].at(tq)};
                            for (int i = 0; i < 3; i++) k[n++] = {R[i].at(u), mq, d.L[i].at(mq), d.L[i + 1].at(mq)};
                            k[n++] = {R[3].at(u), bq, d.L[3].at(bq), d.I.at(bq)};
                            k[n++] = {d.I.at(u), bq, d.I.at(bq), d.B.at(bq)};
                        } else
                            k[n++] = {d.T.at(u), fq, d.T.at(fq), d.B.at(fq)};
                        const float low = d.B.at(u);
                        for (int i = 1; i < n; i++) k[i].from = std::min(std::max(k[i].from, k[i - 1].from), low);
                        for (int y = 0; y < 144 && y + .5f < low; y++) {
                            int i = n - 1;
                            while (i >= 0 && k[i].from > y + .5f) i--;
                            if (i < 0) continue;
                            const float end = i + 1 < n ? k[i + 1].from : low;
                            int q = k[i].q;
                            float v = k[i].s0 +
                                (y + .5f - k[i].from) * std::max(k[i].s1 - k[i].s0, 1.f) /
                                    std::max(end - k[i].from, 1.f);
                            if (n > 3 && i >= 5 && v >= std::max(96.f, d.L[3].at(q) + 3) &&
                                v <= d.I.at(q) + 1.5f) { // plain wood for the worn corner
                                const int plain = std::min(q + 17, 47);
                                v += d.I.k * (plain - q);
                                q = plain;
                            }
                            made[m][y][u - 48] = art[q][std::clamp(int(v), 0, 127)];
                        }
                    }
                    tile[used++] = a.words[0];
                }
                if (fxedge::count == 96) return;
                fxedge::Extra e = c;
                e.x = a.x + 48;
                e.rows = 9;
                std::copy_n(&e.words[14], 2, &e.words[16]);
                e.made = made[m][0];
                fxedge::extra[fxedge::count++] = e;
                return;
            }
}

// The cave's rock repeats and says nothing of where it ends: the last pool does, 276 pixels before the bank
inline void cave(const uint16_t *v, uint64_t frame, int line, const uint8_t *sprites, size_t bytes) {
    static thread_local fxedge::Extra part[8];
    static thread_local uint8_t made[bank::H][48];
    static thread_local bool ready = false;
    if (strips(v, frame, line, part, [](int t, int a) { return a == 0x8730 && t == 0x7584; }) < 1) return;
    fxedge::Extra e{};
    e.x = part[0].x + 276;
    if (e.x >= 360 || e.x < 304 || bytes / 128 <= 0x3e520 || fxedge::count == 96) return;
    if (!ready) {
        bank::make(made, [&](uint32_t t, int x, int y) { return SpritePixel(sprites + 128 * size_t(t), x, y); });
        ready = true;
    }
    e.y = 497;
    e.rows = bank::H / 16;
    e.priority = 380;
    e.made = made[0];
    for (int r = 0; r < e.rows; r++) {
        e.words[2 * r] = 0xe4c2;
        e.words[2 * r + 1] = 0x6d30;
    }
    fxedge::extra[fxedge::count++] = e;
}

// The game writes no strip of this cloud past the old picture and draws it zoomed, so preclip.h never hears of it: its
// ten columns, where each stands beside the first (as the game places them), from any of them that is on the picture
inline void cloud(const uint16_t *v, const uint8_t *sprites, size_t bytes, const uint8_t *zoomX, const uint8_t *zoomY) {
    struct Column {
        uint16_t tile;
        int rows, x, y;
    };

    static constexpr Column col[10] = {{0xfe8e, 2, 0, 0}, {0xfe90, 3, 15, -11}, {0xfe93, 6, 30, -46},
        {0xfe99, 6, 45, -46}, {0xfe9f, 6, 60, -46}, {0xfea5, 5, 76, -33}, {0xfeaa, 5, 91, -33}, {0xfeaf, 4, 106, -22},
        {0xfeb3, 4, 121, -21}, {0xfeb7, 3, 136, -15}};
    static thread_local uint8_t made[10][96][48];
    static thread_local bool ready = false;
    if (bytes / 128 <= 0x3feba) return;
    if (!ready) {
        for (int k = 0; k < 10; k++)
            for (int y = 0; y < 96; y++) {
                const int from = zoomY[y], row = from >> 4;
                for (int x = 0, at = 0; x < 16; x++) {
                    if (k != 4 && !zoomX[x]) continue; // The fifth column is drawn 16 wide, the rest 15
                    made[k][y][at++] = row < col[k].rows
                        ? uint8_t(SpritePixel(sprites + 128 * size_t(0x30000 + col[k].tile + row), x, from & 15))
                        : 0;
                }
            }
        ready = true;
    }

    struct Seen {
        int x, y, priority;
        unsigned have;
    } seen[4];

    int n = 0;
    for (int q = 1; q < 381; q++) {
        const int t = v[0x8200 + q], zoom = v[0x8000 + q] & 4095;
        if ((t & 64) || !(t & 63) || v[64 * q + 1] != 0x1630 || (zoom != 0xef0 && zoom != 0xff0)) continue;
        for (int k = 0; k < 10; k++) {
            if (v[64 * q] != col[k].tile) continue;
            int x = v[0x8400 + q] >> 7;
            if (x >= 440) x -= 512;
            const int x0 = x - col[k].x, y0 = (-(t >> 7) - col[k].y) & 511;
            int i = 0;
            while (i < n && (std::abs(seen[i].x - x0) > 2 || std::abs(((seen[i].y - y0 + 256) & 511) - 256) > 2)) i++;
            if (i == n) {
                if (n == 4) break;
                seen[n++] = {x0, y0, q, 0u};
            }
            seen[i].have |= 1u << k;
        }
    }
    for (int i = 0; i < n; i++)
        for (int k = 0; k < 10; k++) {
            const int x = seen[i].x + col[k].x;
            if ((seen[i].have >> k & 1) || !(x + 16 > 312 || x < -8) || x >= 360 || x <= -56 || fxedge::count == 96)
                continue;
            fxedge::Extra e{x, (seen[i].y + col[k].y) & 511, col[k].rows, seen[i].priority, {}};
            for (int r = 0; r < e.rows; r++) {
                e.words[2 * r] = uint16_t(col[k].tile + r);
                e.words[2 * r + 1] = 0x1630;
            }
            e.made = made[k][0];
            fxedge::extra[fxedge::count++] = e;
        }
}

// The lit crests over the cloud bank under the rockets are twenty sprites across the old picture. Past its right end
// they go on as they ran sixteen sprites earlier. The first one is cut straight where the old picture begins: its own
// columns, each shorter than the last, round it off to the left
inline void crests(const uint16_t *v, const uint8_t *sprites, size_t bytes) {
    static thread_local uint8_t made[64][48];
    static thread_local int tiles[4] = {-1, -1, -1, -1};
    for (int q = 1; q < 381; q++) {
        const int t = v[0x8200 + q], h = t & 63;
        if ((t & 64) || !h || h > 4 || v[64 * q + 1] != 0x3840 || v[64 * q] < 0x0800 || v[64 * q] > 0x09c7) continue;
        int x = v[0x8400 + q] >> 7;
        if (x >= 440) x -= 512;
        const int y = (-(t >> 7)) & 511;
        if (x + 255 >= 319 && x + 255 < 360 && fxedge::count < 96) {
            fxedge::Extra e{x + 255, y, h, 400, {}}; // A pixel early, over the last one's dark rim
            std::copy_n(&v[64 * q], 2 * h, e.words);
            fxedge::extra[fxedge::count++] = e;
        }
        if (x != 0 || h != 3 || (0x09c7 - v[64 * q]) % 38 != 0 || bytes / 128 <= 0x409c7 || fxedge::count == 96)
            continue;
        if (tiles[0] != v[64 * q] || tiles[1] != v[64 * q + 2] || tiles[2] != v[64 * q + 4]) {
            std::fill_n(made[0], 64 * 48, uint8_t(0));
            for (int r = 0; r < 3; r++) tiles[r] = v[64 * q + 2 * r];
            for (int k = 0; k < 14; k++) {
                uint8_t column[48];
                int top = 48, end = 0;
                for (int l = 0; l < 48; l++) {
                    column[l] = uint8_t(SpritePixel(sprites + 128 * size_t(0x40000 | tiles[l >> 4]), 15 - k, l & 15));
                    if (column[l]) {
                        top = std::min(top, l);
                        end = l + 1;
                    }
                }
                if (end <= top) continue;
                // A quarter circle: the column keeps this share of its height about a line below the middle
                int f = 0;
                while (f * f < 256 * (196 - k * k) / 196) f++;
                const int mid = top + (end - top) * 3 / 5, a = mid - (mid - top) * f / 16,
                          z = mid + (end - mid) * f / 16;
                for (int l = a; l < z; l++) made[l][15 - k] = column[top + (l - a) * (end - top) / (z - a)];
            }
        }
        fxedge::Extra e{-16, y, 3, q, {}};
        std::copy_n(&v[64 * q], 6, e.words);
        e.made = made[0];
        fxedge::extra[fxedge::count++] = e;
    }
}

// The lift with the machine on it is drawn as far as the old picture's edge (four columns, its art ends there): the
// deck goes on, its last column's two lower rows again, to the edge the deck's two rows in each of the lift's animation
// pictures (the machine on it moves)
inline bool deck(uint16_t top, uint16_t foot) {
    return foot == top + 1 &&
        (top == 0xf2ab || top == 0xf2c6 || top == 0xf2e9 || top == 0xf30f || top == 0xf32c || top == 0xf343);
}

inline void lift(const uint16_t *v) {
    int done = -1000;
    for (int q = 1; q < 381 && on[kLift]; q++) {
        const int t = v[0x8200 + q], x = v[0x8400 + q] >> 7;
        const uint16_t *w = &v[64 * q];
        if ((t & 63) != 5 || x + 16 < 312 || x >= 360 || x == done || w[1] != 0x5930 || !deck(w[6], w[8])) continue;
        done = x;
        fxedge::Extra e{x + 16, (-(t >> 7)) & 511, 5, q, {}};
        e.words[6] = w[6];
        e.words[7] = w[7];
        e.words[8] = w[8];
        e.words[9] = w[9];
        for (; e.x < 360 && fxedge::count < 96; e.x += 16) fxedge::extra[fxedge::count++] = e;
    }
}

// The smoke under the starting rocket is twenty columns, just the old picture across. Past both ends its own columns go
// on turned round; in its first low pictures, which rise towards the rocket, the end column alone
inline void smoke(const uint16_t *v, bool first) {
    static thread_local fxedge::Extra side[6];
    static thread_local int n = 0;
    if (first) {
        int at[20], left = 999, have = 0;
        n = 0;
        for (int pass = 0; pass < 2; pass++)
            for (int q = 1; q < 381; q++) {
                const int t = v[0x8200 + q], h = t & 63, tile = v[64 * q];
                if (v[64 * q + 1] != 0x6d40 || (t & 64) || !h || h > 5 || tile < 0x0200 || tile > 0x0480) continue;
                int x = v[0x8400 + q] >> 7;
                if (x >= 440) x -= 512;
                if (!pass)
                    left = std::min(left, x);
                else if (const int i = (x - left) >> 4; !((x - left) & 15) && i < 20 && !(have >> i & 1)) {
                    at[i] = q;
                    have |= 1 << i;
                }
            }
        if (have != 0xfffff) return;
        const bool low = v[64 * at[0]] < 0x0313;
        for (int k = 0; k < 6; k++) {
            const int d = k >> 1, q = at[k & 1 ? 19 - (low ? 0 : d) : low ? 0 : d];
            fxedge::Extra e{left + (k & 1 ? 320 + 16 * d : -16 - 16 * d), (-(v[0x8200 + q] >> 7)) & 511,
                v[0x8200 + q] & 63, q, {}};
            for (int r = 0; r < e.rows; r++) {
                e.words[2 * r] = v[64 * q + 2 * r];
                e.words[2 * r + 1] = uint16_t(v[64 * q + 2 * r + 1] ^ (low && (d & 1) ? 0 : 1));
            }
            side[n++] = e;
        }
    }
    for (int i = 0; i < n && fxedge::count < 96; i++) fxedge::extra[fxedge::count++] = side[i];
}

// On every line, before the clipped columns are placed
inline void objects(const uint16_t *v, uint64_t frame, int line, bool first, const uint8_t *sprites, size_t bytes,
    const uint8_t *zoomX, const uint8_t *zoomY) {
    static thread_local bool clouds = false, rockets = false, launch = false;
    static thread_local bool gates = false, lifts = false, ice = false;
    static thread_local int base = 0;
    if (first) {
        gates = on[kGates] && scene(0x3680b8);
        lifts = on[kDoor] && scene(0x357a00);
        ice = on[kIceCave] && scene(0x231240);
        clouds = on[kCloud] && scene(0x23a140);
        rockets = on[kCrests] && scene(0x5b5160);
        launch = on[kSmoke] && scene(0x23ab40);
        base = fxedge::count;
    }
    if (!gates && !lifts && !ice && !clouds && !rockets && !launch) return;
    if (!ice) fxedge::count = base; // In the ice cave the snow slide's code starts each line afresh
    if (launch) {
        smoke(v, first);
        return;
    }
    if (clouds) {
        cloud(v, sprites, bytes, zoomX, zoomY);
        return;
    }
    if (rockets) {
        crests(v, sprites, bytes);
        return;
    }
    if (lifts) {
        door(v, frame, line, sprites);
        lift(v);
        return;
    }
    if (ice) {
        cave(v, frame, line, sprites, bytes);
        return;
    }
    // The gate is five columns of door, its rails and its eyes, and slides up when they are gone: its last two columns
    // go on, each time 19 lines further down, as the door itself runs away from the viewer
    static thread_local fxedge::Extra part[96];
    const int n = strips(v, frame, line, part, [](int t, int a) { return a == 0x1440 && t >= 0x0ec1 && t < 0x0fc0; });
    int end = 999;
    for (int i = 0; i < n; i++)
        if (part[i].words[0] == 0x0ec1) end = part[i].x;
    if (end >= 328 || end < 240) return;
    for (int step = 0; step < 3; step++)
        for (int i = 0; i < n && fxedge::count < 96; i++) {
            fxedge::Extra e = part[i];
            const bool door = e.rows > 8;
            if ((e.x != end && e.x != end - 16) || (!step && !door)) continue;
            e.x += step > 1 ? 64 : 32;
            e.y = (e.y + 19 * step) & 511;
            if (e.x < 360) fxedge::extra[fxedge::count++] = e;
            if (!step && e.x + 32 < 360 && fxedge::count < 96) {
                e.x += 32;
                fxedge::extra[fxedge::count++] = e;
            }
        }
}
} // namespace edges
