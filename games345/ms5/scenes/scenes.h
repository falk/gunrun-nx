// SPDX-License-Identifier: GPL-3.0-only
// Metal Slug 5's scene hooks (margin/scenes.h): its pages without scrolling layers.
#pragma once
#include "../margin/scenes.h"
#include "../../margin/edge.h"
#include "exits.h"
#include "ends.h"
#include "hull.h"
#include "mouth.h"
#include "shake.h"

namespace ms5 {
struct Scenes : margin::NoScenes {
    static inline thread_local bool opening = false;

    static void menus(const margin::Screen &screen, margin::Fill &fill) {
        if (!screen.ram) return;
        using margin::detail::rl;
        using margin::detail::rw;
        const uint16_t *v = screen.v;
        const uint32_t o = margin::game.scroll[0];
        // The opening (a sight over a dark sheet) and the title: one sheet of twenty sprites, each with the next
        // sixteen tiles. (Looked at whatever their height: every other frame shows a second set of sprites.) The title
        // is of one colour at the sides, which go on as its edge. The opening's sheet moves with the sight and is no
        // wider than the picture, so what lies under it shows beside it: the sides take the sheet's own colour instead.
        const int tile = v[64];
        bool sheet = tile == 0x276e || tile == 0x260e;
        for (int c = 0; c < 20 && sheet; c++) sheet = v[64 * (1 + c)] == tile + 16 * c;
        // How to Play: its backdrop's own edges, turned round. (The record lets go of the map while the page still
        // fades.)
        const uint32_t map = rl(screen.ram, o + margin::game.at.map);
        // Its first picture is made of the second set: then only the record tells, which names the page but no ring
        opening = (sheet && tile == 0x276e) ||
            (!sheet && map == 0xde01c && rw(screen.ram, o + margin::game.at.first) == 0xffff);
        const int first = 289;
        const bool how = (map == 0xe6ee8 || !map) && rw(screen.ram, o + margin::game.at.first) + 1 == first &&
            (v[0x8200 + first] & 127) == 33 && (v[0x8200 + first + 19] & 127) == 33 && (v[0x8400 + first] >> 7) == 0 &&
            (v[0x8400 + first + 19] >> 7) == 304;
        // Soldier Select needs nothing here: its map is a column wider than the picture on either side, and goes on
        // turned round
        fill.select = sheet || how || opening;
    }

    // The last boss's sky is sprites (33 to 89, sheets one above the other) no wider than the picture, which the game
    // moves and rewrites between one line and the next to make it ripple: at the sides it could end straight down,
    // short of the edge. It goes on turned round from wherever it ends on the line being drawn. Its tiles tell it: its
    // palette is whichever was free.
    static void sky(const margin::Screen &screen, const fxedge::Extra *pre, int npre) {
        const uint16_t *v = screen.v;
        struct Strip {
            const uint16_t *words = nullptr;
            int y, rows, priority;
        } at[32]; // The strip standing on each 16 px step from x = -96
        int lo = 1000, hi = -1000, x = 0, y = 0, rows = 0;
        const auto lit = [](const uint16_t *w) { return (w[1] & 0xf0) == 0x20 && w[0] >= 0xf354 && w[0] < 0xf700; };
        // One that is part of the sky here: nothing but its tiles and blank ones
        const auto put = [&](int sx, const Strip &s) {
            if (sx < -96 || sx >= 368 || ((screen.line - s.y) & 511) >= 16 * s.rows) return;
            for (int r = 0; r < s.rows; r++)
                if (!lit(s.words + 2 * r) && s.words[2 * r] != 0x100 && s.words[2 * r]) return;
            at[(sx + 96) >> 4] = s, lo = std::min(lo, sx), hi = std::max(hi, sx);
        };
        for (int n = 33; n < 90; n++) {
            // A strip can hang on the one before it: its place and height are then that one's, 16 px further
            if (v[0x8200 + n] & 0x40)
                x = (x + 16) & 511;
            else
                x = v[0x8400 + n] >> 7, y = (512 - (v[0x8200 + n] >> 7)) & 511,
                rows = std::min(32, v[0x8200 + n] & 0x3f);
            if ((v[0x8000 + n] & 0xfff) == 0xfff) put(((x + 96) & 511) - 96, {v + 64 * n, y, rows, n});
        }
        // The strips the game has moved past the edge are its own too: the sky ends there
        for (int i = 0; i < npre; i++)
            put(((pre[i].x + 96) & 511) - 96, {pre[i].words, pre[i].y, std::min(32, pre[i].rows), pre[i].priority});
        for (const bool left : {false, true})
            for (int k = 0; k < 4; k++) {
                const int from = left ? lo + 16 * k : hi - 16 * k, to = left ? lo - 16 - 16 * k : hi + 16 + 16 * k;
                if (from < -96 || from >= 368 || to <= -56 || to >= 360 || fxedge::count >= 96) break;
                const Strip &s = at[(from + 96) >> 4];
                const int r = s.words ? ((screen.line - s.y) & 511) >> 4 : 32;
                if (r >= 32 || !lit(s.words + 2 * r)) break; // Black there: nothing goes on
                const uint16_t tile = s.words[2 * r], attr = s.words[2 * r + 1];
                if (!k) { // Cut off only where colour reaches the last column; else the figure ends by itself
                    int ink = 0;
                    for (int j = 0; j < 16; j++)
                        ink |= screen.ink(tile | uint32_t(attr & 0xf0) << 12, left == !(attr & 1) ? 0 : 15, j);
                    if (!ink) break;
                }
                auto &e = fxedge::extra[fxedge::count++];
                e = {to, s.y, s.rows, s.priority, {}};
                e.words[2 * r] = tile, e.words[2 * r + 1] = attr ^ 1;
            }
    }

    static void objects(const margin::Screen &screen) {
        follow(screen);
        if (screen.line == screen.first) exits::show(screen), ends::floor(screen);
        hull::show(screen, kSky);
        mouth::show(screen, kSea);
        shake::show(screen);
        vram = screen.v;
    }

    static void recolour(const margin::Screen &screen, fxedge::Extra *pre, int n) { sky(screen, pre, n); }

    // Mission 5's motorway: the road (map 37) is put together by the game from stretches of its map, so where the map
    // says nothing about what stands beside the picture. Its ring of 32 strips is 512 pixels wide, and the game fills
    // it well ahead of both edges: the margins show what the ring holds.
    static constexpr uint32_t kRoad = 0x36a7d0;
    // The wall and the town behind it (map 38) come in stretches too: at a join their place was lost, and the last
    // 16 pixels stood there again and again.
    static constexpr uint32_t kTown = 0x3836d4;

    static bool stretches(uint32_t map) { return map == kRoad || map == kTown; }

    // The road's ring holds all 32 strips: copying its edge outwards only drew a passing lamp's head again and again
    static bool wholeRing(int ring) {
        if (ring == 1)
            for (int i = 0; i < margin::fill.n; i++)
                if (margin::fill.L[i].ok && margin::fill.L[i].base == kRoad) return true;
        return false;
    }

    static inline thread_local const uint16_t *vram = nullptr;

    // The mission begins at the first column of the first stretch, with nothing left of it in the ring yet. The game
    // itself later puts that same column (32 is one like it) after column 31: so 31, 30 and 29 stand before it here
    // too.
    static bool bare(int n) {
        for (int i = 0; i < 32; i++)
            if (const int t = vram[n * 64 + 2 * i]; t && t != 0x100) return false;
        return true;
    }

    static int before(margin::Pick &pick, int x, int v) {
        for (int c = 1; c <= 4; c++)
            for (int n = pick.l.first; n < pick.l.first + 32; n++) {
                if ((vram[0x8400 + n] >> 7) != ((x + 16 * c) & 511) || bare(n)) continue;
                if (pick.l.base == kTown) { // nothing says what stands before it: its first columns, turned round
                    const int from = pick.l.first + (n - pick.l.first + c - 1) % 32;
                    pick.t = vram[from * 64 + 2 * (v >> 4)];
                    pick.a = vram[from * 64 + 2 * (v >> 4) + 1];
                    pick.px = 15 - pick.px;
                    pick.py = v & 15;
                    return 1;
                }
                for (int i = 20; i < 28; i++)
                    if (vram[n * 64 + 2 * i] != margin::detail::pw(pick.prog, kRoad + 4u * (17 + i))) return 0;
                pick.word(kRoad + 4u * ((32 - c) * 48 + 17 + (v >> 4)));
                pick.py = v & 15;
                return (v >> 4) < 31;
            }
        return 0;
    }

    static int road(margin::Pick &pick) {
        if (!vram) return 0;
        // A strip beside the screen is given no height, but holds its cells: all 32 are read, at the height of the
        // others
        int x = 0, y = -1;
        for (int n = pick.l.first; y < 0 && n < pick.l.first + 32; n++)
            if (vram[0x8200 + n] & 0x3f) y = (0x200 - (vram[0x8200 + n] >> 7)) & 0x1ff;
        for (int n = pick.l.first; y >= 0 && n < pick.l.first + 32; n++) {
            x = vram[0x8200 + n] & 0x40 ? (x + 16) & 0x1ff : vram[0x8400 + n] >> 7;
            const int u = pick.x - (((x + 128) & 511) - 128);
            if (u < 0 || u >= 16) continue;
            const int v = (pick.line - y) & 511;
            if (pick.x < 160 && bare(n)) {
                pick.px = u;
                return before(pick, x, v);
            }
            pick.t = vram[n * 64 + 2 * (v >> 4)];
            pick.a = vram[n * 64 + 2 * (v >> 4) + 1];
            pick.px = u;
            pick.py = v & 15;
            return 1;
        }
        return 0;
    }

    // Mission 2's sky: 32 columns that go round and round
    static constexpr uint32_t kSky = 0x399a7c;
    static constexpr uint32_t kSea = 0x3264a0;     // Mission 4's water (map 13)
    static constexpr uint32_t kCredits = 0x398a74; // The credits' clouds (map 50)

    // (the sea behind Mission 4's glass tunnel too: past its end stood a strip of whatever was last seen, again and again)
    static constexpr uint32_t kDeep = 0x334b5c;
    static bool wraps(uint32_t map) { return map == kSky || map == kCredits || map == kDeep; }

    // Mission 2's lift: the game takes the hall behind it (map 33) away as soon as its own picture shows no more of it.
    // Its last piece stays at the left of the shaft (map 32) and goes up with it: the first 24 of its 43 columns, as at
    // the right it would only shine through between two girders.
    static constexpr uint32_t kShaft = 0x35aafc, kHall = 0x3ab6dc;

    static void locked(const margin::Look &look, margin::Layer &shaft) {
        margin::detail::Strip st[32];
        if (shaft.base != kShaft || look.count >= margin::kL || margin::detail::strips(look.v, look.first - 32, st))
            return;
        shaft.mark = true;
        margin::Look hall = look;
        auto &l = hall.add(kHall, 24, 16, shaft.X >> 1, shaft.oy);
        l.first = look.first - 32;
        l.head = l.tail = l.mirror = l.repeat = l.loop = l.away = l.mark = false;
    }

    // Below that hall the map is open beside the shaft: its girder goes on there, every 22 dots. The ride goes round
    // and round over the map's last 31 rows, and shows the first of them again under the last. Only the first turn has
    // the walkway at the right (rows 21 to 26): the next one has it too, so it never comes or goes at the turn.
    static int shaft(margin::Pick &pick) {
        const int y = pick.line - pick.l.oy, w = 16 * pick.l.w;
        int r = y >> 4, u = pick.u;
        if (u >= w) u = 2 * w - 1 - u;
        if (r >= (pick.l.mark ? 14 : 15) && u >= 576 && u < 608) u = 608 + (u - 608 + 44) % 22;
        if (r >= (u >= w - 32 ? 51 : pick.l.h)) r -= 31;
        if (r == y >> 4 && u == pick.u) return margin::kPass;
        pick.word(kShaft + 4u * (uint32_t(u >> 4) * pick.l.h + r));
        pick.px = u & 15;
        pick.py = y & 15;
        return 1;
    }

    static int round(margin::Pick &pick) {
        const int c = (pick.u + 1024 >> 4) & 31, y = (pick.line - pick.l.oy) & 511;
        if (y >= 16 * pick.l.h) return 0;
        pick.word(pick.l.base + 4u * (uint32_t(c) * pick.l.h + (y >> 4)));
        pick.px = pick.u & 15;
        pick.py = y & 15;
        return 1;
    }

    // Mission 3's boss: map 8 is sixteen pictures of one room, 22 columns wide every 23, which the game shows in turn.
    // Beside one of them the next is no neighbour: at the left its own wall turned round, at the right another post of
    // its window.
    static constexpr uint32_t kRooms = 0x314200;

    // Which one is shown only the strips tell (the scroll record stays as it is): the one all their cells are found in.
    // The game changes it while a picture is being drawn, so it is looked at again on every line, from that line down.
    struct Room {
        int C, oy;
    };

    static bool cellSame(const std::vector<uint8_t> &prog, const uint16_t *v, const margin::detail::Strip &t, int k,
        int u, int C, int r) {
        const uint32_t p = kRooms + 4u * (uint32_t(C + u / 16) * 135 + r);
        return !(u & 15) && margin::detail::pw(prog, p) == v[t.n * 64 + 2 * k] &&
            margin::detail::pw(prog, p + 2) == v[t.n * 64 + 2 * k + 1];
    }

    // It writes the columns one after another from the left while the picture is drawn: each side goes by the two
    // nearest to it.
    static int side(const margin::detail::Strip *st, int ns, bool right, margin::detail::Strip *out) {
        int n = 0;
        for (int i = right ? ns - 1 : 0; i >= 0 && i < ns && n < 2; i += right ? -1 : 1)
            if (st[i].x >= 0 && st[i].x <= 304) out[n++] = st[i];
        return n;
    }

    static inline thread_local Room rightRoom{};

    static bool find(const std::vector<uint8_t> &prog, const uint16_t *v, const margin::detail::Strip *st, int ns,
        int X, int from, Room &room) {
        if (!ns) return false;
        const int top = ((st[0].y + 240 + 256) & 511) - 256;
        int most = 0, all = 0;
        for (int n = 0; n < 16; n++) {
            const int o = top - 272 * (n >> 1), C = n & 1 ? 23 : 0;
            int same = 0, seen = 0;
            for (int i = 0; i < ns; i++)
                for (int k = 0; k < st[i].rows; k++) {
                    const int u = st[i].x - X, line = (st[i].y + 16 * k) & 511, r = line - o >> 4;
                    if (line + 15 < from || line >= 240 || u < 0 || u >= 352 || r < 0 || r >= 135) continue;
                    seen++;
                    same += cellSame(prog, v, st[i], k, u, C, r);
                }
            if (same > most) most = same, all = seen, room = {C, o};
        }
        return most >= 8 && most * 4 >= all * 3;
    }

    // The last boss's storm sky, black for most of the fight (map 48)
    static constexpr uint32_t kNight = 0x397bec;
    static constexpr uint32_t kWay = 0x399278; // The credits' road (map 51)

    // These three are placed by the strips' own cells: every tile stands only once in its map. (The camera's word is a
    // step ahead of the strips, and the credits' maps, which come round every 512 pixels, were lost for a while at
    // their joins.)
    static bool byCells(margin::Look &look, bool loop) {
        using margin::detail::pw;
        for (int i = 0; i < look.count; i++)
            if (look.f.L[i].first == look.first) return true;
        if (look.ns < 18 || look.count >= margin::kL) return false;
        for (int c = 0; c < look.w; c++)
            for (int k = 0; k < std::min(32, look.st[0].rows); k++) {
                const uint16_t t = look.v[look.st[0].n * 64 + 2 * k];
                for (int r = 0; t && t != 0x100 && r < look.h; r++) {
                    if (pw(look.prog, look.base + 4u * (uint32_t(c) * look.h + r)) != t) continue;
                    const int X = look.st[0].x - 16 * c, oy = ((look.st[0].y + 16 * (k - r) + 256) & 511) - 256;
                    int same = 0, all = 0;
                    for (int i = 0; i < look.ns; i++) {
                        const int u = look.st[i].x - X, at = loop ? ((u >> 4) % look.w + look.w) % look.w : u >> 4;
                        if ((u & 15) || at < 0 || at >= look.w || look.st[i].y != look.st[0].y) return false;
                        for (int j = 0; j < std::min(32, look.st[i].rows); j++) {
                            const int m = j - k + r;
                            if (m < 0 || m >= look.h) continue;
                            all++;
                            same += look.v[look.st[i].n * 64 + 2 * j] ==
                                pw(look.prog, look.base + 4u * (uint32_t(at) * look.h + m));
                        }
                    }
                    if (same < 60 || same * 10 < all * 9) return false;
                    auto &l = look.add(look.base, look.w, look.h, X, oy);
                    l.head = l.tail = l.mirror = l.repeat = l.away = l.mark = false;
                    l.loop = loop;
                    l.lead = 0;
                    l.cut = 1 << 20;
                    l.lo = 0;
                    l.hi = look.w;
                    return true;
                }
            }
        return false;
    }

    static bool lockFirst(margin::Look &look) {
        using margin::detail::rw;
        using margin::detail::s16;
        // The last boss's sky, which the game takes away for the white flashes with the demon's shadow: only what its
        // strips show now, never what they showed before (black bars stood beside the white).
        if (look.base == kNight) {
            byCells(look, false);
            return true;
        }
        if ((look.base == kCredits || look.base == kWay) && byCells(look, true)) return true;
        if (stretches(look.base)) {
            for (int i = 0; i < look.count; i++)
                if (look.f.L[i].first == look.first) return true;
            if (look.base == kRoad && look.obj != margin::game.scroll[1]) return true;
            if (look.count >= margin::kL || look.ns < 8) return true;
            // X: left of every margin pixel, so pastRight answers
            auto &l = look.add(look.base, look.w, look.h, -200, 0);
            l.terrain = l.head = l.tail = l.mirror = l.repeat = l.loop = l.away = l.mark = false;
            l.own = true;
            l.lead = 0;
            l.cut = 1 << 20;
            l.lo = 0;
            l.hi = look.w;
            return true;
        }
        if (look.base != kRooms) return false;
        Room room{};
        const int X = s16(rw(look.ram, look.obj + margin::game.at.x));
        margin::detail::Strip near[2];
        if (look.obj != margin::game.scroll[1] || look.count >= margin::kL || look.ns < 8 ||
            !find(look.prog, look.v, near, side(look.st, look.ns, false, near), X, 16, room))
            return true;
        rightRoom = room;
        find(look.prog, look.v, near, side(look.st, look.ns, true, near), X, 16, rightRoom);
        auto &l = look.add(look.base, look.w, look.h, X - 16 * room.C, room.oy);
        // room() answers for every pixel
        l.terrain = l.head = l.tail = l.mirror = l.repeat = l.loop = l.away = l.mark = false;
        l.own = true;
        l.lead = 0;
        l.cut = 1 << 20;
        l.lo = 0;
        l.hi = look.w;
        return true;
    }

    // Is the room still the one these columns show on this line? If not, which one is
    static void look(const margin::Screen &screen, const margin::detail::Strip *st, int ns, int X, Room &room) {
        int same = 0, seen = 0;
        for (int j = 0; j < ns; j++) {
            const int u = st[j].x - X, k = ((screen.line - st[j].y) & 511) >> 4, r = screen.line - room.oy >> 4;
            if (k >= st[j].rows || u < 0 || u >= 352 || r < 0 || r >= 135) continue;
            seen++;
            same += cellSame(screen.prog, screen.v, st[j], k, u, room.C, r) && !((st[j].y + 16 * k - room.oy) & 15);
        }
        Room other{};
        if (same < seen && find(screen.prog, screen.v, st, ns, X, screen.line, other)) room = other;
    }

    static void follow(const margin::Screen &screen) {
        if (screen.line == screen.first) return;
        for (int i = 0; i < margin::fill.n; i++) {
            auto &layer = margin::fill.L[i];
            if (!layer.ok || layer.base != kRooms) continue;
            margin::detail::Strip st[32], near[2];
            const int ns = margin::detail::strips(screen.v, layer.first, st);
            Room room{layer.X < -200 ? 23 : 0, layer.oy};
            const int X = layer.X + 16 * room.C;
            look(screen, near, side(st, ns, false, near), X, room);
            look(screen, near, side(st, ns, true, near), X, rightRoom);
            layer.X = X - 16 * room.C;
            layer.oy = room.oy;
        }
    }

    static int room(margin::Pick &pick) {
        const int here = pick.u - pick.x > 184 ? 368 : 0, v = pick.u - here;
        const bool right = pick.x > 160;
        const int from = right ? 16 * rightRoom.C : here, y = right ? pick.line - rightRoom.oy : ends::down(pick);
        const int at = from + (v < 0 ? -1 - v : v < 352 ? v : v - 72);
        if (v < -48 || v >= 400 || y < 0 || y >= 16 * pick.l.h) return 0;
        pick.word(pick.l.base + 4u * (uint32_t(at >> 4) * pick.l.h + (y >> 4)));
        pick.px = at & 15;
        pick.py = y & 15;
        return 1;
    }

    static int pastLeft(margin::Pick &pick) {
        if (pick.l.base == kRooms) return room(pick);
        return wraps(pick.l.base) ? round(pick) : ends::past(pick, false);
    }

    static int pastRight(margin::Pick &pick) {
        if (stretches(pick.l.base)) return road(pick);
        if (pick.l.base == kShaft) return shaft(pick);
        if (pick.l.base == kRooms) return room(pick);
        if (pick.l.base == ends::kHall) return ends::pastHall(pick);
        if (pick.l.base == ends::kMachine) return ends::pastMachine(pick);
        return wraps(pick.l.base) ? (pick.c >= pick.l.w || pick.l.base == kCredits ? round(pick) : margin::kPass)
            : pick.l.tail && pick.c >= pick.l.w ? ends::past(pick, true)
                                                : margin::kPass;
    }

    static bool page(int, int, uint32_t, uint32_t &p) {
        if (!opening) return false;
        // The sight never comes down here; the flash at the end does
        const uint32_t *low = ms3edge::edge.rgb[223];
        if (low[24] != low[160] || low[160] != low[296]) return false;
        p = low[160];
        return true;
    }
};
} // namespace ms5
