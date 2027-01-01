// SPDX-License-Identifier: GPL-3.0-only
// Once a frame: find the scenery layers in work RAM and lock each to the strips on screen.
// A record that names a map and a ring is tried in this order: the game's own rooms (Scene::lockFirst), a still picture
// one screen wide (backdrop), a map that repeats sideways (looping, wrapped), the game's stretches of a scroll
// (Scene::lockAt), and else a scroll of one or more maps end to end (in prepare itself).
#pragma once
#include "scenes.h"
#include "../../margin/select_scenes.h"
#include "still.h"

namespace margin {
namespace detail {
// A backdrop exactly one screen wide (the vertical shafts and skies of M5): its twenty strips stand still sideways
// and there is no more of it anywhere, so its own edge columns go on turned round.
inline bool backdrop(Look &look) {
    if (look.blank || look.w != 20 || look.ns != 20 || !Scene::isBackdrop(look.base)) return false;
    const auto &prog = look.prog;
    const uint16_t *v = look.v;
    const Strip *st = look.st;
    const int ns = look.ns, w = look.w, h = look.h, kFirst = look.kFirst;
    const uint32_t base = look.base;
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
    // nor is a neighbour's ring that happens to stand on the same places while this map waits beside the picture
    if (s16(rw(look.ram, look.obj + game.at.x)) + 16 * s16(rw(look.ram, look.obj + game.at.column))) {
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
        bool dup = false;
        for (int i = 0; i < look.count; i++) dup |= look.f.L[i].first == look.first;
        if (dup) return true;
        Layer &layer = look.add(base, w, h, 0, 0);
        layer.mirror = true;
        for (int side = 0; side < 2; side++) {
            int black = 0;
            for (int r = 0; r < h; r++)
                black += pw(prog, base + 4u * (uint32_t(side ? 19 : 0) * h + r)) == game.blackTile;
            look.f.dark[side] |= black * 4 >= h * 3;
        }
        for (int c = 0; c < 8; c++) {
            const Strip &e = st[at[c]];
            layer.mrows[c] = e.rows;
            layer.my[c] = e.y;
            for (int k = 0; k < 32; k++) {
                layer.mt[c][k] = v[e.n * 64 + 2 * k];
                layer.ma[c][k] = v[e.n * 64 + 2 * k + 1];
            }
        }
        return true;
    }
    return false;
}

// A 32-column map repeats every 512 pixels, as its ring does (the M5 sky): the camera word runs far past the
// map. Use it only where every cell of the strips is the map's and they show it wrapping (column 31, then 0).
inline bool looping(Look &look) {
    if (look.blank || look.w != 32 || look.ns < 18 || look.st[0].rows != look.h) return false;
    const auto &prog = look.prog;
    const uint16_t *v = look.v;
    const Strip *st = look.st;
    const int ns = look.ns, w = look.w, h = look.h;
    const uint32_t base = look.base;
    int origin = 0;
    bool found = false,
         wraps = Scene::wraps(base) ||
        Scene::goesRound(
            base, s16(rw(look.ram, look.obj + game.at.x)) + 16 * s16(rw(look.ram, look.obj + game.at.column)));
    for (int c0 = 0; c0 < 32 && !found; c0++) {
        origin = st[0].x - 16 * c0;
        found = true;
        for (int i = 0; i < ns && found; i++) {
            const int u = st[i].x - origin, c = (u >> 4) & 31;
            found = !(u & 15) && st[i].rows == h && st[i].y == st[0].y;
            for (int r = 0; r < h && found; r++) {
                const uint32_t p = base + 4u * (c * h + r);
                found = v[st[i].n * 64 + 2 * r] == pw(prog, p) && v[st[i].n * 64 + 2 * r + 1] == pw(prog, p + 2);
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
        look.add(base, w, h, origin, ((st[0].y + 256) & 511) - 256).loop = true;
        return true;
    }
    return false;
}

// The camera has run past the end of a map the game goes round and round (Metal Slug 4's roads): any width, and strips
// that show only some of its rows, each from its own height (a column's empty top is left out). The camera's word says
// which column is where; most of the cells must be the map's, so that damage, or a column being rewritten, does not
// take the layer away for a frame.
inline bool past(Look &look) {
    const int w = look.w, h = look.h, rows = look.ns ? look.st[0].rows : 0;
    if (look.blank || w < 20 || look.ns < 18 || rows < 1 || rows > h || rows > 32) return false;
    int mapx = s16(rw(look.ram, look.obj + game.at.x)) + 16 * s16(rw(look.ram, look.obj + game.at.column));
    // On a long run the word overflows and the map seems to be waiting far to the right: it is still past it
    if (mapx > 1024 || (mapx > 0 && memory.round[look.first] == look.base)) mapx -= 65536;
    const bool known = Scene::goesRound(look.base, mapx);
    if (mapx + 16 * w > 304 && !known) return false; // Its end is not in the picture yet
    // The first time round: only on what the picture shows
    const bool first = mapx + 16 * w > 0;
    for (int i = 0; i < look.count; i++)
        if (look.f.L[i].first == look.first) return false;
    int most = 0, all = 0, origin = 0, top = 0;
    for (int d = -1; d <= 1; d++) { // The word can be a step ahead of the strips
        const int c0 = ((look.st[0].x - mapx + 8) >> 4) + d, x0 = look.st[0].x - 16 * c0;
        for (int r0 = 0; r0 + rows <= h; r0++) {
            int same = 0, cells = 0, again = 0;
            bool fit = true;
            for (int i = 0; i < look.ns; i++) {
                const auto &s = look.st[i];
                const int lower = ((s.y - look.st[0].y + 256) & 511) - 256, top = r0 + (lower >> 4);
                if (((s.x - x0) & 15) || (lower & 15)) return false;
                if (top < 0 || top + s.rows > h) {
                    fit = false;
                    break;
                }
                const int c = (s.x - x0) / 16 % w;
                const bool round = (s.x - x0) / 16 >= w;
                for (int r = 0; r < s.rows; r++) {
                    const uint32_t p = look.base + 4u * (c * h + top + r);
                    const uint16_t t = look.v[s.n * 64 + 2 * r];
                    if (!t && !pw(look.prog, p)) continue;
                    const bool is = t == pw(look.prog, p) && look.v[s.n * 64 + 2 * r + 1] == pw(look.prog, p + 2);
                    cells++;
                    same += is;
                    again += round && is;
                }
            }
            if (!fit || (first && (same != cells || !(again || known)))) continue;
            if (same > most) {
                most = same;
                all = cells;
                origin = x0;
                top = look.st[0].y - 16 * r0;
            }
        }
    }
    if (most < 18 || most * 5 < all * 4) return false;
    memory.round[look.first] = first ? 0 : look.base;
    look.add(look.base, w, h, ((origin % (16 * w)) - 16 * w) % (16 * w), ((top + 256) & 511) - 256).loop = true;
    return true;
}

// The same in strips that wrap the screen (the M5 woods): the camera has long passed the map, whose columns come
// round again; the rows are placed by their tiles.
// (the camera's word overflows on a long run: once seen past its map, that map stays a looping one)
inline bool wrapped(Look &look) {
    if (look.blank || look.w != 32 || look.ns < 18 || look.st[0].rows != 32) return false;
    const auto &prog = look.prog;
    const uint16_t *v = look.v;
    const Strip *st = look.st;
    const int ns = look.ns, w = look.w, h = look.h, kFirst = look.kFirst;
    const uint32_t base = look.base;
    const int mapx = s16(rw(look.ram, look.obj + game.at.x)) + 16 * s16(rw(look.ram, look.obj + game.at.column));
    if (memory.looping != base && mapx + 16 * w > 0 && mapx < 320) return false;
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
                        if (line < kFirst || line >= kFirst + 224 || line < top || line >= top + 16 * h) continue;
                        const uint32_t p = base + 4u * (c * h + ((line - top) >> 4));
                        v[st[i].n * 64 + 2 * k] == pw(prog, p) && v[st[i].n * 64 + 2 * k + 1] == pw(prog, p + 2)
                            ? same++
                            : bad++;
                    }
                }
                found = same >= 60 && bad * 20 <= same;
            }
        }
    if (found) {
        memory.looping = base;
        look.add(base, w, h, origin, top).loop = true;
        return true;
    }
    return false;
}
} // namespace detail

// Once a frame, before line 16 is drawn: find and lock the layers.
inline void prepare(const Screen &screen) {
    using namespace detail;
    const uint8_t *const ram = screen.ram;
    const std::vector<uint8_t> &prog = screen.prog;
    const uint16_t *const v = screen.v;
    const int kFirst = screen.first;
    Fill &f = fill;
    f.active = false;
    f.objectsFirst = false;
    f.whole = false;
    f.title = f.panel = f.select = f.page = false;
    f.end = 320;
    Scene::menus(screen, f);
    f.dark[0] = f.dark[1] = false;
    for (auto &l : f.L) {
        l.ok = false;
        l.loop = false;
        l.head = false;
        l.mirror = false;
        l.repeat = false;
    }
    int count = 0;
    if (!ram || prog.size() < game.minProgram) {
        f.n = 0;
        return;
    }
    // The game's scroll records are at the same three places in every mission; anything else that looks like one is a
    // copy, or chance. They are read first, so that nothing else can claim their sprites.
    int made = 0;
    bool from3 = false;
    constexpr const auto &kOwn = game.scroll;
    constexpr auto at = game.at;
    // Where each record's scroll was found: two records with the same camera words move as one, so a map of which too
    // little is in the picture yet to be told by its own strips (M3's hanging platforms, coming in) is placed by the
    // other
    Mate mates[3] = {};
    // And where each was in the last frames: a ring caught while the game rewrites it is still where its camera says
    auto &last = memory.last;
    bool strict = false;
    for (auto &o : last) o.age++;
    for (auto &l : f.L) l.away = false;
    Mate moved{};
    for (uint32_t step = 0; step < 6 + 0xFFC0 / 2 && count < kL; step++) {
        const uint32_t obj = step < 6 ? kOwn[step % 3] : (step - 6) * 2;
        // (two of the questions below, the quickest first: nothing is done before them)
        static_assert(game.nodesTo <= 0x1000000 && at.first < 0x40 && at.map < 0x40);
        if (step >= 6 && (ram[obj + at.map] || ram[obj + at.first] > 1 || (ram[obj + at.map + 3] & 1))) continue;
        for (; made < count; made++) f.L[made].own = from3;
        from3 = step < 6;
        const Mate *mate = nullptr;
        if (step >= 3 && step < 6) {
            for (const Mate &o : mates)
                if (o.ok && o.x == rw(ram, obj + at.x) && o.y == rw(ram, obj + at.y)) mate = &o;
            if (mates[step - 3].ok) continue;
            const auto &o = last[step - 3];
            if (!mate && o.m.ok && o.age <= 3 && o.first == rw(ram, obj + at.first)) {
                strict = o.d != rl(ram, obj + at.map);
                const int dx = s16(rw(ram, obj + at.x) - o.m.x), dy = s16(rw(ram, obj + at.y) - o.m.y);
                if (std::abs(dx) <= 32 && std::abs(dy) <= 32) {
                    moved = {true, 0, 0, o.m.X + dx, o.m.top + dy};
                    mate = &moved;
                }
            }
            if (!mate) continue;
        }
        if (!from3 && (obj == kOwn[0] || obj == kOwn[1] || obj == kOwn[2])) continue;
        const int first = rw(ram, obj + at.first) + 1;
        if (first < 1 || first > 349) continue;
        const uint32_t d = rl(ram, obj + at.map);
        if (d < game.nodesFrom || d >= game.nodesTo || (d & 1)) continue;
        const uint32_t m = pl(prog, d);
        // A stretch with nothing in this layer: what is beside it may still be in the picture
        const bool blank = (!m || m == 0xFFFFFFFF) && d > game.nodesFrom + 2 && pw(prog, d - 2) == game.nodeKind &&
            (leftof(links(prog), d - 2) || above(prog, d - 2));
        if (!blank && (!m || (m >> 16) >= game.banks)) continue;
        const int w = pw(prog, d + 8), h = pw(prog, d + 10);
        if (w < 1 || w > 4096 || h < 1) continue;
        const uint32_t base = blank ? 0 : resolve(prog, m);
        if (h > kR) continue;
        if (base + 4u * w * h > prog.size()) continue;
        Look look{ram, prog, v, kFirst, f, count, obj, d, base, first, w, h, blank, {}, 0};
        const Strip(&st)[32] = look.st;
        const int ns = look.ns = strips(v, first, look.st);
        if (Scene::lockFirst(look)) continue;
        // No strip of the ring has any height: the game has switched this scroll off; a record left over there with
        // a living one's camera words must not put its map in the margin (seen in 3, under water in M1)
        if (!ns) continue;
        if (!mate) {
            if (ns < (blank ? 3 : 8)) continue;
            if (backdrop(look) || looping(look) || past(look) || wrapped(look)) continue;
        }
        // x: the strips' own positions, the RAM word only to tell the columns apart
        const int estimate = s16(rw(ram, obj + at.x));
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
        else if (best < (blank ? 3 : 6))
            continue;
        if (!mate && Scene::lockAt(look, X)) continue;
        Section sec[kSec] = {{base, w, h, s16(rw(ram, obj + at.column)), s16(rw(ram, obj + at.row)), 0, w, blank}};
        if (sec[0].C < -32 || sec[0].C > 4096) continue;
        int nsec = sections(prog, d, sec);
        Scene::moreSections(look, X, sec, nsec);
        // A second object naming the same ring is the same layer
        bool dup = false;
        for (int i = 0; i < count; i++) dup |= f.L[i].first == first;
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
        if (dup) continue;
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
                auto &held = memory.held;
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
                    int want = s16(rw(ram, obj + at.y));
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
                                     (vy >= 40 && same0 * 2 >= all0))) ||
                        (vy >= 2 && aligned >= 18 && good == aligned) ||
                        // A shaft's two walls: few columns, few tiles found once only, and every cell the map's but
                        // a row the game is rewriting as it scrolls
                        (vy >= 2 && all0 >= 100 && same0 * 10 >= all0 * 9);
                if (matched) {
                    if (keep < 0) keep = memory.next++ & 31;
                    held[keep] = {first, key, oy};
                } else if (!pass)
                    continue;
                // The other's origin as the line it is really at: a low map's is only kept mod 512
                else if (from >= 0 && sec[from].part == S.part)
                    oy = oys[from] - (oys[from] >= kFirst + 224 ? 512 : 0) + 16 * (sec[from].R - S.R);
                else if (keep >= 0 && !q) {
                    // No tile of its own to go by (landings and rails between bare stretches, M4's lift shaft): where
                    // it was, or where another record with the same camera is now, whichever more of its cells agree
                    // with
                    auto agree = [&](int at) {
                        int n = 0;
                        for (int i = 0; i < ns; i++) {
                            const int u = st[i].x - X, c = u >> 4;
                            if ((u & 15) || c < S.lo || c >= S.hi) continue;
                            for (int k = 0; k < st[i].rows; k++) {
                                const int line = (st[i].y + 16 * k) & 511,
                                          r = line < kFirst || line >= kFirst + 224 || ((line - at) & 15)
                                    ? h
                                    : rowat(line, at, h);
                                n += r < h && pw(prog, cell(c, r)) == v[st[i].n * 64 + 2 * k];
                            }
                        }
                        return n;
                    };
                    oy = held[keep].oy;
                    if (step < 3)
                        for (const Mate &o : mates)
                            if (o.ok && o.x == rw(ram, obj + at.x) && o.y == rw(ram, obj + at.y)) {
                                // Its strips may be a line ahead of or behind the other's as the game writes them
                                int now = agree(oy);
                                for (const int d : {0, -1, 1})
                                    if (const int n = agree(o.top - 16 * S.R + d); n > now) {
                                        now = n;
                                        oy = held[keep].oy = o.top - 16 * S.R + d;
                                    }
                            }
                } else
                    continue;
                // A low map known to lie above or below the picture must not come round into it
                const bool away =
                    h <= 32 && !same0 && (oy + 16 * h <= kFirst || oy >= kFirst + 224) && (mate || from >= 0);
                if (h <= 32) oy &= 511;
                locked[q] = true;
                oys[q] = oy;
                most = std::max(most, vy);
                if (step < 3 && matched && !mates[step].ok)
                    mates[step] = {true, rw(ram, obj + at.x), rw(ram, obj + at.y), X0,
                        oy - (oy >= kFirst + 224 ? 512 : 0) + 16 * S.R};
                if (step < 3 && matched)
                    last[step] = {mates[step], rw(ram, obj + at.first), 0, rl(ram, obj + at.map)};
                else if (from3 && matched && mate != &moved)
                    last[step - 3] = {{true, rw(ram, obj + at.x), rw(ram, obj + at.y), X0, mate->top},
                        rw(ram, obj + at.first), 0, rl(ram, obj + at.map)};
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
                    l.head &= !before(sec[i]) || !beside(sec[i]) || (sec[i].part != S.part && !locked[i]);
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
                if (l.head && !S.C && w > 6 && Scene::startsLate(base)) {
                    auto drawn = [&](int c) {
                        for (int r = 0; r < h; r++)
                            if (pw(prog, base + 4u * (uint32_t(c) * h + r))) return true;
                        return false;
                    };
                    while (l.lead < 3 && !drawn(l.lead)) l.lead++;
                }
                // A map by itself, narrower than the picture and moving on its own is a thing, not a place: M5's last
                // boss. One that moves with another record is part of that place: the barricades of M4's room
                bool alone = true;
                for (const uint32_t o : game.scroll)
                    alone &= o == obj || !rl(ram, o + at.map) || rw(ram, o + at.x) != rw(ram, obj + at.x) ||
                        rw(ram, o + at.y) != rw(ram, obj + at.y);
                const bool thing = nsec == 1 && w < 19 && alone;
                l.head &= !thing;
                l.tail = !thing;
                for (int i = 0; i < nsec; i++)
                    l.tail &= !after(sec[i]) || !beside(sec[i]) || (sec[i].part != S.part && !locked[i]);
                l.X = X;
                l.oy = oy;
                l.ok = true;
                l.missed = 0;
                l.cut = 1 << 20;
                // A map known to go round goes on past its walls
                if (h >= 12 && !Scene::goesRound(base, -4096))
                    for (int c = std::max(1, (272 - X) >> 4); c < w && X + 16 * c < 360; c++) {
                        if (X + 16 * c < 280) continue;
                        int wall = 0, next = 0;
                        for (int r = 0; r < h; r++) {
                            wall += pw(prog, base + 4u * (uint32_t(c - 1) * h + r)) != 0;
                            next += pw(prog, base + 4u * (uint32_t(c) * h + r)) != 0;
                        }
                        if (wall == h && 2 * next <= h) {
                            l.cut = X + 16 * c;
                            break;
                        }
                    }
                l.mark = false;
                l.cover = {};
                Scene::locked(look, l);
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
    // A ring of 32 whole columns, the second 16 the same as the first (Mission 5's great cloud)
    for (const int first : game.repeatRings) {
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
    stillBeside(ram, prog, v, f, count);
    stillSkies(v, f, count);
    Scene::found(prog, f, count);
    // back to front, as the sprites are drawn
    std::stable_sort(
        f.L.begin(), f.L.begin() + count, [](const Layer &a, const Layer &b) { return a.first < b.first; });
    for (int i = count; i < kL; i++) {
        f.L[i].ok = false;
        f.L[i].missed++;
    }
    f.n = count;
    f.active = count > 0;
}
} // namespace margin
