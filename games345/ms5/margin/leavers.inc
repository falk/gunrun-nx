// leavers.h: which things stay, how they go on, when they end. One rule for all kinds: an object that the game's shared
// off-screen test turns down and that is deleted then, its last columns all beside the old picture, leaves those
// columns behind with the colours they had. To the right only what has been in the old picture before: what is still to
// come in never does. They go with the layer it stood on and at its own last speed. Whatever ends another way (killed,
// taken, blown up, finished) never fails that test first. Shots are left out: what tries to hit something and can not
// be hit itself, and what belongs to such a thing.
#include "../../margin/leavers.h"
#define LEAVERS_STANDS "../ms5/margin/stands.h"
#ifndef LEAVERS_NOTE
#define LEAVERS_NOTE(...) ((void)0) // tests: what is kept and how it ends
#endif
namespace leavers {
using neogecomp::NeoGeo;
bool on = false;
// 5: the list, a byte that changes with each step, where the game is
constexpr uint32_t kList = 0x7f34, kBeat = 0xd494, kMission = 0xd680, kPart = 0xbad;
// The objects end there: the scenery's layers lie behind them
constexpr uint32_t kSize = 0xc4, kObjects = 128, kEnd = 0x104ca0;
constexpr uint32_t kPlace = 0x2e, kBody = 0x56; // In an object: its place, what stands under it at +0x10; its hit box
constexpr int kLeft = 8, kRight = 312;          // The old picture
// pictures without going a dot further out; pictures the fade takes; steps at most
constexpr int kStill = 6, kFade = 10, kLife = 60;
// dots the scenery moves at once: another place; up or down faster than this (65536 = a dot a step) is moving too
constexpr int kJump = 160, kFalls = 0x6000;
constexpr int kCols = 40, kKept = 32, kHist = 8;
constexpr int kStands = 24; // places of their own for stands.inc, after the others

// seen: some of it has stood in the old picture
struct Obj {
    uint32_t start, parent, layer;
    uint64_t tick, rejected, struck;
    int32_t x[kHist], y[kHist];
    uint64_t at[kHist];
    uint8_t n;
    bool body, shot, seen;
    bool inert;           // stands.inc's list has it
    int16_t homeX, homeY; // its place in the level when it came
};

struct Col {
    int16_t x, y;
    uint8_t h;
    int prio;
    uint16_t attr, tiles[32], attrs[32];

    uint16_t word(int row) const { return attrs[row]; }
};

struct Set {
    // whose; the list its columns are of; left: the game has deleted it; side: 1 to the right, -1 to the left
    int obj;
    uint32_t alive;
    uint64_t tick, frame;
    int n;
    bool left;
    int side;
    // still to be put down by the game (stands.inc): on both sides, and it neither moves nor ends by itself
    bool stands;
    bool stays; // inert scenery the game has taken away: with its layer until it is out of the wide picture
    int16_t homeX, homeY;
    // From: the step the layer's place (fromX, fromY) is of
    uint32_t start, layer;
    int32_t vx, vy, fromX, fromY;
    uint64_t from, born;
    int best, still, going, pals;
    uint8_t pal[16];
    uint32_t rgb[16][16];
    Col c[kCols];
};

struct Entry {
    int obj;
    uint64_t tick;
    uint32_t life;
};

struct Layer {
    uint32_t at;
    uint64_t tick[16];
    int32_t x[16], y[16];
};

inline thread_local Obj objs[kObjects];
inline thread_local uint32_t lives[kObjects]; // counts the objects that had the place
inline thread_local Set sets[kKept + kStands];
inline thread_local Entry entries[256]; // whose each entry of the list is
inline thread_local Layer layers[16];
// The game's steps; the picture; the list the picture before showed
inline thread_local uint64_t tick = 16, frame = ~0ull, before = 0;
inline thread_local uint8_t beat;
inline thread_local uint16_t scene;
inline thread_local uint32_t light;
inline bool halfway = false; // 60fps' copy only: the picture halfway from the one before

inline unsigned w(const uint8_t *ram, uint32_t p) {
    p &= 0xffff;
    return unsigned(ram[p] << 8 | ram[(p + 1) & 0xffff]);
}

inline uint32_t l(const uint8_t *ram, uint32_t p) { return uint32_t(w(ram, p)) << 16 | w(ram, p + 2); }

inline int index(uint32_t a) {
    a &= 0xffffff;
    return a < 0x100000 || a >= kEnd ? -1 : int((a - 0x100000) / kSize);
}

inline bool isLayer(uint32_t p) { return p >= kEnd && p < 0x110000; }

namespace stands {
inline void forget();
}

inline void forget() {
    stands::forget();
    for (auto &set : sets) set = Set{};
    for (auto &thing : objs) thing = Obj{};
    for (auto &entry : entries) entry = Entry{-1, 0, 0};
}

inline void step(const uint8_t *ram) {
    if (ram[kBeat] != beat) beat = ram[kBeat], tick++;
}

inline void layer(const uint8_t *ram, uint32_t p) {
    Layer *q = nullptr;
    for (auto &e : layers)
        if (e.at == p) {
            q = &e;
            break;
        }
    if (!q) {
        for (auto &e : layers)
            if (!e.at) {
                q = &e;
                break;
            }
        if (!q) q = &layers[p >> 2 & 15];
        *q = Layer{};
        q->at = p;
    }
    const int k = tick & 15;
    q->tick[k] = tick;
    q->x[k] = int32_t(l(ram, p + 0x14));
    q->y[k] = int32_t(l(ram, p + 0x18));
}

inline bool layerAt(uint32_t p, uint64_t t, int32_t &x, int32_t &y) {
    if (!p) {
        x = y = 0;
        return true;
    }
    for (auto &layer : layers)
        if (layer.at == p)
            for (int k = 0; k < 4; k++)
                if (layer.tick[(t - k) & 15] == t - k) {
                    x = layer.x[(t - k) & 15];
                    y = layer.y[(t - k) & 15];
                    return true;
                }
    return false;
}

inline bool layerNow(uint32_t p, uint64_t t) {
    for (auto &layer : layers)
        if (layer.at == p) return layer.tick[t & 15] == t;
    return false;
}

#include "../../margin/stands.inc"

inline void drop(Set &set, const char *why) {
    LEAVERS_NOTE("E %llu %s obj %d after %d\n", (unsigned long long)frame, why, set.obj, int(tick - set.born));
    (void)why;
    set = Set{};
}

// deleted: do its last columns stay?
inline void ended(const NeoGeo &board, int i, bool own) {
    const auto &thing = objs[i];
    for (auto &set : sets)
        if (!set.left && set.n && set.obj == i && set.alive == lives[i]) {
            int right = -999, from = 999;
            for (int k = 0; k < set.n; k++)
                right = std::max<int>(right, set.c[k].x + 16), from = std::min<int>(from, set.c[k].x);
            set.side = right <= kLeft && right > -40 ? -1 : from >= kRight && from < 360 ? 1 : 0;
            const bool out = own && thing.tick && set.tick + 2 >= thing.tick && thing.tick + 3 >= tick && set.side &&
                (set.side < 0 || thing.seen || thing.inert);
            const bool shot = thing.shot || (thing.struck && (!thing.body || thing.struck + 3 >= tick));
            LEAVERS_NOTE("%c%c %llu m%d %d start %X body %d struck %d shot %d parent %X right %d cols %d\n",
                out                       ? shot ? 'X' : 'G'
                    : own && set.side > 0 ? 'N'
                                          : '-',
                set.side < 0   ? 'l'
                    : set.side ? 'r'
                               : ' ',
                (unsigned long long)board.frame, board.ram[kMission], i, thing.start, thing.body,
                thing.struck ? int(tick - thing.struck) : -1, thing.shot, thing.parent, right - 1, set.n);
            if (!out || shot) {
                set = Set{};
                continue;
            }
            set.left = true;
            set.born = tick;
            set.best = set.still = set.going = 0;
            set.from = 0;
            set.layer = thing.layer;
            set.start = thing.start;
            set.vx = set.vy = 0;
            set.stays = thing.inert;
            set.homeX = thing.homeX;
            set.homeY = thing.homeY;
            if (thing.n >= 2) {
                const int last = (thing.n - 1) % kHist, first = thing.n <= kHist ? 0 : thing.n % kHist,
                          t = int(thing.at[last] - thing.at[first]);
                if (t > 0 && t < 16)
                    set.vx = (thing.x[last] - thing.x[first]) / t, set.vy = (thing.y[last] - thing.y[first]) / t;
                if (set.vx * set.side < 0) set.vx = 0; // Never towards the picture
                set.stays &= !set.vx && !set.vy; // (a piece of a bridge as it falls)
            }
            set.pals = 0;
            for (int k = 0; k < set.n; k++)
                for (int row = 0; row < set.c[k].h; row++) {
                    const uint8_t p = set.c[k].word(row) >> 8;
                    int q = 0;
                    while (q < set.pals && set.pal[q] != p) q++;
                    if (q < set.pals || q == 16) continue;
                    set.pal[q] = p;
                    set.pals++;
                    for (int j = 0; j < 16; j++)
                        set.rgb[q][j] =
                            board.video.Colour(board.video.s.palette[board.video.s.paletteBank][16 * p + j]) |
                            0xff000000u;
                }
        }
}

void at(Place place, const void *board, const uint32_t *a) {
    const auto &b = static_cast<const NeoGeo &>(*static_cast<const neogecomp::M68KBus *>(board));
    const uint8_t *ram = b.ram.data();
    const int i = index(a[6]);
    if (i < 0) return;
    step(ram);
    auto &o = objs[i];
    const uint32_t self = a[6] & 0xffff;
    if (place == Reject) {
        o.rejected = tick;
        return;
    }
    if (place == Attack) {
        o.struck = tick;
        return;
    }
    if (place == Free) {
        const int up = index(o.parent);
        const auto lately = [](const Obj &q) { return q.rejected && q.rejected + 2 >= tick; };
        ended(b, i, lately(o) || (up >= 0 && lately(objs[up])));
        // Its parts, deleted after it, still ask
        const uint64_t rejected = o.rejected;
        o = Obj{};
        o.rejected = rejected;
        lives[i]++;
        return;
    }
    const uint32_t e = ((a[0] & 0xffff) - kList) / 12;
    if (e < 256) entries[e] = {i, tick, lives[i]};
    if (o.tick != tick) {
        if (o.tick + 16 < tick) {
            const uint64_t struck = o.struck;
            o = Obj{};
            if (struck + 2 >= tick) o.struck = struck;
        }
        o.tick = tick;
        o.parent = l(ram, self + 12);
        o.body = l(ram, self + kBody) != 0;
        if (const int up = index(o.parent); up >= 0 && (objs[up].shot || (objs[up].struck && !objs[up].body)))
            o.shot = true;
        uint32_t p = l(ram, self + kPlace + 0x10) & 0xffffff;
        int32_t x = int32_t(l(ram, self + kPlace)), y = int32_t(l(ram, self + kPlace + 4));
        for (int n = 0; n < 6 && p && !isLayer(p); n++) {
            x += int32_t(l(ram, p));
            y += int32_t(l(ram, p + 4));
            p = l(ram, p + 16) & 0xffffff;
        }
        if (!o.start) {
            o.start = l(ram, self);
            o.homeX = int16_t(x >> 16);
            o.homeY = int16_t(y >> 16);
            o.inert = stands::made(o.homeX, o.homeY);
            // To the right the game may make it anew: that one is the real one
            for (auto &set : sets)
                if (set.left && set.start == o.start &&
                    (set.stays ? set.homeX == o.homeX && set.homeY == o.homeY : set.side > 0))
                    drop(set, "again");
        }
        if (p != o.layer) o.n = 0;
        o.layer = isLayer(p) ? p : 0;
        const int k = o.n++ % kHist;
        o.x[k] = x;
        o.y[k] = y;
        o.at[k] = tick;
        if (o.n == 2 * kHist) o.n = kHist;
        if (o.layer) layer(ram, o.layer);
    }
    for (auto &set : sets)
        if (set.left && set.layer) layer(ram, set.layer);
}

// Nothing that has left the picture is kept just now
inline bool none() {
    for (const auto &set : sets)
        if (set.left) return false;
    return true;
}

inline uint32_t key(int obj, uint32_t life) { return uint32_t(obj + 1) << 24 | (life & 0xffffff); }

// Before a line's list is read: whose columns to look out for, so that a thing is never drawn twice while the list
// shown still has it
inline void keep() {
    preclip::keeps = 0;
    for (int i = 0; i < kKept; i++) {
        const auto &set = sets[i];
        preclip::kept[i] = set.left ? key(set.obj, set.alive) : 0;
        if (set.left) preclip::keeps = i + 1;
    }
}

void column(uint32_t a2) {
    auto &c = preclip::ring[(preclip::total - 1) % preclip::kRing];
    const uint32_t e = ((a2 & 0xffff) - kList) / 12;
    if (e >= 256 || entries[e].obj < 0) return;
    const auto &entry = entries[e];
    c.tick = entry.tick;
    c.key = key(entry.obj, entry.life);
    if (c.x >= kLeft - 16 && c.x < kRight && lives[entry.obj] == entry.life) objs[entry.obj].seen = true;
    Set *set = nullptr;
    for (auto &q : sets)
        if ((q.left || q.n) && q.obj == entry.obj && q.alive == entry.life) {
            set = &q;
            break;
        }
    if (!set) {
        if (c.x >= kLeft && c.x < kRight) return;
        for (int i = 0; i < kKept && !set; i++)
            if (!sets[i].n && !sets[i].left) set = &sets[i];
        for (int i = 0; i < kKept && !set; i++)
            if (!sets[i].left && sets[i].frame + 16 < c.frame) set = &sets[i];
        if (!set) return;
        *set = Set{};
        set->obj = entry.obj;
        set->alive = entry.life;
        set->tick = entry.tick;
        set->frame = c.frame;
    }
    if (set->tick != entry.tick || set->frame + 1 < c.frame) set->n = 0, set->tick = entry.tick;
    set->frame = c.frame;
    c.nth = uint8_t(set->n);
    if (set->n == kCols) return;
    auto &q = set->c[set->n++];
    q.x = int16_t(c.x);
    q.y = int16_t(c.y);
    q.h = uint8_t(c.h);
    q.attr = c.attr;
    q.prio = c.slot + c.down;
    std::copy_n(c.tiles, c.h, q.tiles);
    std::copy_n(c.attrs, c.h, q.attrs);
}

// How far it has gone, in dots, from where the list had it last to the list of step t
inline bool gone(Set &set, uint64_t t, int &dx, int &dy, bool &jump) {
    if (set.from != set.tick) {
        if (!layerAt(set.layer, set.tick, set.fromX, set.fromY)) return false;
        set.from = set.tick;
    }
    int32_t x, y;
    if (!layerAt(set.layer, t, x, y)) return false;
    const int64_t n = int64_t(t - set.tick);
    dx = int((x - set.fromX + set.vx * n) >> 16);
    dy = int((y - set.fromY + set.vy * n) >> 16);
    jump = std::abs(x - set.fromX) > (kJump << 16);
    return true;
}

inline void turn(bool now) {
    if (now != on) forget(), on = now;
}

// Once a picture, before its first line
template <class State> inline void picture(const NeoGeo &board, const State &video) {
    // SLUG_LEAVERS=0, tests: none
    static const char *const reach = std::getenv("NEOGEOMP_REACH"), *const off = std::getenv("SLUG_LEAVERS");
    // Not in the original play area, nor in a demo
    turn(!(reach && *reach == '0') && !(off && *off == '0') && margin::demo::playing(board.ram.data()));
    if (!on) return;
    const uint8_t *ram = board.ram.data();
    // A loaded state, a rewind, a reset
    if (frame != ~0ull && board.frame != frame && board.frame != frame + 1) forget();
    frame = board.frame;
    before = preclip::newestStep;
    step(ram);
    const uint16_t sc = uint16_t(ram[kMission] << 8 | ram[kPart]);
    if (sc != scene) {
        scene = sc;
        for (auto &set : sets)
            if (set.left && !set.stands) drop(set, "scene");
    }
    for (const uint32_t p : stands::layers) // also one nothing stands on yet
        if (!layerNow(p, tick)) layer(ram, p);
    stands::picture(board, (ms3edge::width() - 320) / 2);
    bool any = false;
    for (auto &set : sets) any |= set.left && !set.stands;
    if (!any) {
        light = 0;
        return;
    }
    uint32_t sum = 0;
    for (int i = 0; i < 4096; i += 3) {
        const int c = video.palette[video.paletteBank][i];
        sum += (c >> 8 & 15) + (c >> 4 & 15) + (c & 15);
    }
    if (!light) light = sum;
    if (sum * 4 < light * 3 || sum * 3 > light * 4) {
        for (auto &set : sets)
            if (set.left && !set.stands) drop(set, "fade");
        return;
    }
    for (auto &set : sets)
        if (set.left && !set.stands && preclip::newestStep > set.tick) {
            int dx, dy;
            bool jump;
            if (!gone(set, preclip::newestStep, dx, dy, jump) || jump) continue;
            if (set.going) {
                if (++set.going > kFade) drop(set, "still");
                continue;
            }
            if (set.stays || dx * set.side > set.best || std::abs(set.vy) > kFalls)
                set.best = std::max(set.best, dx * set.side), set.still = 0;
            else
                set.still++;
            if (set.still >= kStill || (tick > set.born + kLife && !set.stays)) set.going = 1;
        }
}

// As the scenery's: move.inc
inline int halfof(int v) { return v >= 0 ? v / 2 : -((1 - v) / 2); }

template <class Extra, int N> inline int line(int scan, int pad, Extra (&out)[N], int count) {
    if (!on) return count;
    const uint64_t shown = preclip::newestStep;
    const int had = count;
    for (auto &set : sets) {
        if (!set.left || shown < set.tick) continue; // The same list: its columns there are left out one by one below
        const int g = int(&set - sets);
        const uint64_t still = g < preclip::keeps ? preclip::still[g] : 0;
        int dx, dy, back = 0, up = 0;
        bool jump;
        if (!gone(set, shown, dx, dy, jump)) continue;
        if (jump && !set.stands) {
            drop(set, "jump");
            continue;
        }
        if (halfway) {
            int x, y;
            bool j;
            if (gone(set, before, x, y, j) && !j) back = halfof(dx - x), up = halfof(dy - y);
        }
        if (still) dx = dy = 0; // half of it is still in the list shown: the other half stays by it
        dx -= back;
        dy -= up;
        bool any = false;
        for (int k = 0; k < set.n; k++) {
            if (still >> (k & 63) & 1) {
                any = true;
                continue;
            }
            const auto &column = set.c[k];
            const int x = column.x + dx, y = (column.y - dy) & 511;
            const bool left = x + 16 > -pad && x < kLeft, right = x < 320 + pad && x + 16 > kRight;
            if (set.stands ? left || right : set.side < 0 ? left : right)
                any = true;
            else
                continue;
            if (((scan - y) & 511) >= 16 * column.h || count == N) continue;
            auto &extra = out[count++];
            extra = Extra{};
            extra.x = x;
            extra.y = y;
            extra.rows = column.h;
            extra.priority = column.prio;
            if (set.going)
                extra.soft =
                    uint8_t(std::max(1, (255 * 2 * (kFade + 1 - set.going) + (halfway ? 255 : 0)) / (2 * (kFade + 1))));
            extra.inks = set.rgb[0];
            int at[32];
            // More than sixteen: the colours of now
            for (int j = 0; j < column.h; j++) {
                at[j] = 0;
                while (at[j] < set.pals && set.pal[at[j]] != column.word(j) >> 8) at[j]++;
                if (at[j] == set.pals) extra.inks = nullptr;
            }
            for (int j = 0; j < column.h; j++)
                extra.words[2 * j] = column.tiles[j],
                                extra.words[2 * j + 1] =
                                    extra.inks ? uint16_t(at[j] << 8 | (column.word(j) & 255)) : column.word(j);
        }
        if (!any && !set.stands) drop(set, "out");
    }
    if (count != had)
        std::stable_sort(out, out + count, [](const Extra &a, const Extra &b) { return a.priority < b.priority; });
    return count;
}

// 60fps: this picture's things as they are before its first line, for the copy that draws the picture halfway to it
struct Given {
    uint64_t before;
    int n;
    Layer layers[16];
};

inline void give(std::vector<uint8_t> &v) {
    Given given{before, 0, {}};
    for (const auto &set : sets) given.n += set.left;
    v.clear();
    if (!on || !given.n) return;
    std::copy(std::begin(layers), std::end(layers), given.layers);
    v.resize(sizeof given + given.n * sizeof(Set));
    uint8_t *p = v.data();
    std::memcpy(p, &given, sizeof given);
    p += sizeof given;
    for (const auto &set : sets)
        if (set.left) std::memcpy(p, &set, sizeof set), p += sizeof set;
}

inline void take(const std::vector<uint8_t> &v) {
    on = !v.empty();
    for (auto &set : sets) set.left = false, set.n = 0;
    if (!on) return;
    Given given;
    const uint8_t *p = v.data();
    std::memcpy(&given, p, sizeof given);
    p += sizeof given;
    before = given.before;
    std::copy(std::begin(given.layers), std::end(given.layers), layers);
    for (int i = 0; i < given.n; i++, p += sizeof(Set)) std::memcpy(static_cast<void *>(&sets[i]), p, sizeof(Set));
}
} // namespace leavers
