// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>
#include <cstdio>
#include <algorithm>
#include "../../margin/select.h"

// Private observer shared by CPU and video on the emulation thread. Keeps the columns the game submits, in its own
// order, with their decoded words (never pointers into banked memory). A column clipped past either side (x>=312, x<-8)
// is drawn on a scanline only while the columns submitted just before and after it are in the sprite list at the slots
// they were given: it then belongs to what that line shows, held pictures and lists swapped partway down the screen
// included.
namespace preclip {
struct Column {
    uint64_t frame;
    int slot, x, y, h;
    uint16_t attr, tiles[32], attrs[margin::game.rowAttr ? 32 : 1];
    // leavers.inc: the step whose list it is of, whose, which of its columns
    uint64_t tick;
    uint32_t key;
    uint8_t nth;
    // down: the routines that hand slots out from the top (Submit::down in the game's table); they form their own list
    bool clipped, down;

    // A row's attribute
    uint16_t word(int row) const {
        if constexpr (margin::game.rowAttr)
            return attrs[row];
        else
            return attr;
    }

    bool matches(const uint16_t *v) const {
        if (slot < margin::game.firstObject || slot >= 381 || (v[0x8000 + slot] & 4095) != 4095 ||
            (v[0x8400 + slot] >> 7) != (x & 511) || v[0x8200 + slot] != (((-y & 511) << 7) | h))
            return false;
        for (int i = 0; i < h; i++)
            if (v[64 * slot + 2 * i] != tiles[i] || v[64 * slot + 2 * i + 1] != word(i)) return false;
        return true;
    }
};

constexpr int kRing = 2048;
inline thread_local Column ring[kRing];
inline thread_local uint64_t total;
// things the game has deleted (leavers.inc): which of their columns the list on this line still has; newestStep: the
// newest step seen on it
inline thread_local uint32_t kept[32];
inline thread_local int keeps;
inline thread_local uint64_t still[32], newestStep;

inline int which(uint32_t key) {
    if (key)
        for (int i = 0; i < keeps; i++)
            if (kept[i] == key) return i;
    return -1;
}

// slots now holding a column the game submitted as part of an object: never scenery
inline thread_local bool actor[381];

inline void observe(uint64_t frame, bool down, bool flipped, bool skip, int slot, int x, int y, int h, unsigned attr,
    const uint8_t *data) {
    if (h < 1 || h > 32 || x >= 360 || x <= -56 || (skip && x < 312 && x >= -8)) return;
    auto &column = ring[total++ % kRing];
    column.frame = frame;
    column.slot = slot;
    column.x = x;
    column.y = y;
    column.h = h;
    column.attr = uint16_t(attr);
    column.clipped = skip;
    column.down = down;
    column.tick = 0;
    column.key = 0;
    column.nth = 0;
    if constexpr (margin::game.rowAttr) { // The routine adds the high byte and turns the low one
        for (int i = 0; i < h; i++) {
            const int k = flipped ? h - 1 - i : i;
            column.attrs[i] = uint16_t(((data[4 * k] << 8 | data[4 * k + 1]) + (attr & 0xff00)) ^ (attr & 0xff));
            column.tiles[i] = uint16_t(data[4 * k + 2] << 8 | data[4 * k + 3]);
        }
        return;
    }
    for (int i = 0; i < h; i++) {
        const int k = flipped ? h - 1 - i : i;
        column.tiles[i] = uint16_t(data[2 * k] << 8 | data[2 * k + 1]);
    }
}

// unwanted(column): one the game never means to show (Scene::neverShown)
template <class Extra, int N, class Unwanted>
inline int resolve(uint64_t frame, int scan, const uint16_t *v, Extra (&out)[N], Unwanted unwanted) {
    // A frame that does not follow the last one (reset, a loaded state, a rewind) starts afresh: columns of another
    // timeline are never used
    static thread_local uint64_t last = ~0ull;
    if (frame != last && frame != last + 1) total = 0;
    last = frame;
    int count = 0;
    std::fill_n(still, keeps, uint64_t(0));
    uint64_t seen = 0;
    std::fill_n(actor, 381, false);
    bool covered[381] = {}; // slots a newer live column holds: what an older list had there is gone
    // per list, the admitted column submitted after this one
    int next[2] = {-1, -1};
    bool live[2] = {};
    // A part of the list with nothing on screen (a player alone there, wholly in a margin) has no column to vouch for
    // the clipped ones: while its place and the ones beside it hold nothing, the newest submitted for it count
    // (only of the last frame that list was built in: an older one would be a second, late copy of a thing that moves)
    // shown: when the newest list now on the screen was built, per list
    uint64_t newest[382] = {}, built[2] = {}, shown[2] = {};
    // ... and only where nothing else of the lists is drawn: a late copy always lies over the thing itself
    const Column *sure[768], *lone[64];
    int sures = 0, lones = 0;
    auto bare = [&](int s) { return s < 1 || s > 380 || !(v[0x8200 + s] & 0x7f); };
    for (uint64_t i = total; i-- > 0 && total - i <= kRing;) {
        const auto &c = ring[i % kRing];
        if (c.frame + 8 < frame) break;
        if (!built[c.down]) built[c.down] = c.frame + 1;
        if (c.slot >= 0 && c.slot < 381 && !newest[c.slot]) newest[c.slot] = c.frame + 1;
        if (!c.clipped) {
            next[c.down] = c.slot;
            live[c.down] = c.matches(v);
            if (live[c.down]) {
                if (c.tick > seen) seen = c.tick;
                if (const int g = which(c.key); g >= 0) still[g] |= 1ull << (c.nth & 63);
                covered[c.slot] = actor[c.slot] = true;
                shown[c.down] = std::max(shown[c.down], c.frame + 1);
                if (sures < 768) sure[sures++] = &c;
            }
            continue;
        }
        const bool off = ((scan - c.y) & 511) >= 16 * c.h;
        const int g = which(c.key);
        if (off && g < 0) continue;
        if (unwanted(c)) continue;
        const Column *prev = nullptr;
        for (uint64_t k = i; k-- > 0 && total - k <= kRing;) {
            const auto &p = ring[k % kRing];
            if (p.down == c.down && !p.clipped) {
                prev = &p;
                break;
            }
        }
        // Its place in the list: just past the one before it, where the one after it went
        const bool before = prev && prev->slot == c.slot + (c.down ? 1 : -1), after = next[c.down] == c.slot;
        // four frames: the game may build its list only every fourth
        const bool alone = c.slot >= 0 && c.slot < 381 && c.frame + 4 >= frame && built[c.down] == c.frame + 1 &&
            newest[c.slot] == c.frame + 1 && bare(c.slot - 1) && bare(c.slot) && bare(c.slot + 1);
        if ((!before && !after) || (before && !prev->matches(v)) || (after && !live[c.down]) ||
            (before && covered[prev->slot])) { // covered: a newer list already reached this place
            // 5's last boss as a shadow on white, palette 77, is built in the two lists in turn: once the later one is
            // on the screen the earlier is gone, or pieces of its wings stay behind. Not for others: a player would
            // vanish
            const bool gone = MARGIN_GAME == 5 && (c.attr >> 8) == 0x77 && shown[!c.down] > c.frame + 1;
            if (alone && !gone && !off && lones < 64) lone[lones++] = &c;
            continue;
        }
        if (g >= 0) still[g] |= 1ull << (c.nth & 63);
        if (off) continue;
        if (sures < 768) sure[sures++] = &c;
        if (count == N) break;
        auto &extra = out[count++];
        extra.x = c.x;
        extra.y = c.y;
        extra.rows = c.h;
        extra.inks = nullptr;
        extra.soft = 0;
        extra.priority = 2 * (c.slot + c.down) + c.down;
        for (int k = 0; k < c.h; k++) {
            extra.words[2 * k] = c.tiles[k];
            extra.words[2 * k + 1] = c.word(k);
        }
    }
    for (int n = 0; n < lones; n++) {
        const auto &c = *lone[n];
        bool over = false;
        for (int k = 0; k < sures && !over; k++) {
            // y grows upwards
            const auto &q = *sure[k];
            const int dx = ((c.x - q.x + 256) & 511) - 256, dy = ((c.y - q.y + 256) & 511) - 256;
            over = dx > -16 && dx < 16 && dy < 16 * c.h && -dy < 16 * q.h;
        }
        if (over) continue;
        if (const int g = which(c.key); g >= 0) still[g] |= 1ull << (c.nth & 63);
        if (count == N) break;
        auto &extra = out[count++];
        extra.x = c.x;
        extra.y = c.y;
        extra.rows = c.h;
        extra.inks = nullptr;
        extra.soft = 0;
        extra.priority = 2 * (c.slot + c.down) + c.down;
        for (int k = 0; k < c.h; k++) {
            extra.words[2 * k] = c.tiles[k];
            extra.words[2 * k + 1] = c.word(k);
        }
    }
    // Two at one slot: the later submitted is on top going up, the earlier going down. The loop above ran newest
    // first, so the up ones are turned round and the down ones (odd here) are not: a flash in front of a blast
    if (seen) newestStep = seen;
    std::reverse(out, out + count);
    std::stable_sort(out, out + count, [](const Extra &a, const Extra &b) { return a.priority < b.priority; });
    for (int i = 0, k; i < count; i = k) {
        for (k = i + 1; k < count && out[k].priority == out[i].priority;) k++;
        if (out[i].priority & 1) std::reverse(out + i, out + k);
        for (int n = i; n < k; n++) out[n].priority >>= 1;
    }
    return count;
}

// What resolve() finds out about the list on the screen (newestStep), nothing else: for a line that is not drawn. Not
// for the first line of a frame, where resolve() may have to start afresh. Is there a clipped column needed(column)?
template <class Needed> inline bool glance(uint64_t frame, const uint16_t *v, Needed needed) {
    uint64_t seen = 0;
    bool any = false;
    for (uint64_t i = total; i-- > 0 && total - i <= kRing;) {
        const auto &c = ring[i % kRing];
        if (c.frame + 8 < frame) break;
        if (c.clipped)
            any |= needed(c);
        else if (c.tick > seen && c.matches(v))
            seen = c.tick;
    }
    if (seen) newestStep = seen;
    return any;
}
} // namespace preclip
