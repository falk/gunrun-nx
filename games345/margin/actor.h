// SPDX-License-Identifier: GPL-3.0-only
// Short soldiers cut at the right edge in scenes no map is found for (the table's `soldier`).
// In-memory completion of clipped 16-pixel sprite strips. Keep this pass
// strictly separate from the scrolling planes. Never make an actor without
// a matching live strip in this frame.
#pragma once
#include "streams.h"
#include <atomic>
#include <memory>
#include <cstdio>

namespace ms3edge {
namespace trims {
constexpr int maxH = 48, maxCols = 3, cap = 512;

struct Shape {
    uint8_t ink[maxH][16];
    int height;
};

struct Piece {
    Shape shape;
    int dy;
};

struct Entry {
    int count;
    Shape witness;
    Piece extra[maxCols];
};

struct Sample {
    std::atomic<int> repeats;
    Entry run;
};

static_assert(std::atomic<int>::is_always_lock_free);

struct Store {
    Sample slots[cap];
    uint64_t stamp = 0; // layer.h, margin::stamps: the same number, the same samples

    const Sample *lookup(const Shape &s) const {
        for (auto &p : slots) {
            int seen = p.repeats.load(std::memory_order_acquire);
            if (seen == 0) break;
            if (p.run.witness.height == s.height && !std::memcmp(p.run.witness.ink, s.ink, sizeof(s.ink))) return &p;
        }
        return nullptr;
    }

    void submit(const Entry &entry) {
        for (auto &p : slots) {
            int seen = p.repeats.load(std::memory_order_relaxed);
            if (!seen) {
                p.run = entry;
                p.repeats.store(1, std::memory_order_release);
                stamp = ++margin::stamps;
                return;
            }
            if (std::memcmp(&p.run.witness, &entry.witness, sizeof(Shape))) continue;
            if (seen < 0) return;
            // A single conflict, including observing the same strip as a
            // natural end of a pose, permanently disqualifies this entry.
            if (std::memcmp(&p.run, &entry, sizeof(Entry)))
                p.repeats.store(-1, std::memory_order_release), stamp = ++margin::stamps;
            else if (seen < 10)
                p.repeats.store(seen + 1, std::memory_order_release), stamp = ++margin::stamps;
            return;
        }
    }
};

static Store *shared = nullptr;
static bool worker = false;

struct Live {
    int x, y, pal, stamp, paint;
    uint32_t shades[16];
    Shape shape;
};

struct Actors {
    int frame = 0;
    Live strip[384]{};
    int ids[384]{}, used = 0;
    Store local{};
    uint32_t extension[H][48]{};
    int good = 0, unknown = 0, ambiguous = 0, end = 0;

    void start() {
        ++frame;
        used = 0;
    }

    Live *mark(int n, int x, int y, int rows, int zx, int zy, int pal, int row) {
        constexpr auto &k = margin::game.soldier;
        if (n <= k.after || n >= k.before || x > 319 || y < k.top || y + rows * 16 > H || rows < 1 || rows > 3 ||
            pal < k.palFrom || pal > k.palTo || zx != 15 || zy != 255)
            return nullptr;
        Live &live = strip[n];
        if (live.stamp != frame) {
            if (row != y) return nullptr;
            live.stamp = frame;
            live.x = x;
            live.y = y;
            live.pal = pal;
            live.paint = 0;
            live.shape = {};
            live.shape.height = rows * 16;
            ids[used++] = n;
        }
        if (live.x != x || live.pal != pal || live.y != y || row < y || row >= y + live.shape.height) return nullptr;
        return &live;
    }

    int next(int n) const {
        auto &a = strip[n];
        int match = 0;
        for (int j : {n - 1, n + 1}) {
            auto &b = strip[j];
            if (b.stamp != frame || b.x != a.x + 16 || b.pal != a.pal || std::abs(b.y - a.y) > 32) continue;
            if (match) return -1;
            match = j;
        }
        return match;
    }

    void train(int n, Store &db) {
        auto &a = strip[n];
        if (a.x < 8 || a.x >= 296 || a.paint < 28) return;
        Entry e{};
        e.witness = a.shape;
        for (int id = next(n); id; id = next(id)) {
            if (id < 0 || e.count >= maxCols || strip[id].x >= 296) return;
            auto &b = strip[id];
            e.extra[e.count++] = {b.shape, b.y - a.y};
        }
        db.submit(e);
    }

    void fill(int n) {
        auto &a = strip[n];
        if (a.x < 296 || a.x >= 320 || a.paint < 28 || next(n) != 0) return;
        auto *p = local.lookup(a.shape);
        auto *q = shared ? shared->lookup(a.shape) : nullptr;
        int pc = p ? p->repeats.load() : 0, qc = q ? q->repeats.load() : 0;
        if (pc < 0 || qc < 0 || (p && q && std::memcmp(&p->run, &q->run, sizeof(Entry)))) {
            ++ambiguous;
            return;
        }
        if (pc + qc < 2) {
            ++unknown;
            return;
        }
        auto &e = (p ? p : q)->run;
        if (!e.count) {
            ++end;
            return;
        }
        ++good;
        for (int j = 0; j < e.count; j++) {
            int base = a.x + 16 * (j + 1);
            auto &b = e.extra[j];
            for (int y = 0; y < b.shape.height; y++) {
                int row = a.y + b.dy + y;
                if (row < 0 || row >= H) continue;
                for (int dx = 0; dx < 16; dx++) {
                    int x = base + dx;
                    if (x < 312 || x >= 360) continue;
                    uint32_t c = b.shape.ink[y][dx];
                    if (c) extension[row][x - 312] = a.shades[c & 15];
                }
            }
        }
    }

    void finish(const Streams &streams) {
        std::memset(extension, 0, sizeof(extension));
        if (!streams.active || streams.ring[1].world < 0 || streams.ring[1].world > margin::game.soldier.maxWorld ||
            std::abs(2 * streams.ring[0].world - streams.ring[1].world) > 2)
            return;
        Store &db = worker && shared ? *shared : local;
        for (int k = 0; k < used; k++) train(ids[k], db);
        int old = good, miss = unknown, conflict = ambiguous;
        if (!worker)
            for (int k = 0; k < used; k++) fill(ids[k]);
        if (!worker && frame >= 5100 && std::getenv("NEOGEOMP_TRACE") &&
            (good != old || unknown != miss || ambiguous != conflict))
            std::fprintf(stderr, "actor-edge %d complete=%d no-match=%d conflict=%d\n", frame, good - old,
                unknown - miss, ambiguous - conflict);
    }

    ~Actors() {
        if (std::getenv("NEOGEOMP_STATS"))
            std::fprintf(stderr, "Animated edges: completed=%d no-witness=%d conflict=%d natural-end=%d\n", good,
                unknown, ambiguous, end);
    }
};

static std::unique_ptr<Actors> &storage() {
    static thread_local auto all = std::make_unique<Actors>();
    return all;
}

static Actors &current() { return *storage(); }
} // namespace trims
} // namespace ms3edge
