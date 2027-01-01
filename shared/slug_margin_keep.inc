// What the wide picture's sides remember from one frame to the next, kept and put back with the board (3, 4 and 5).
// Read after the game's margins (games345/msN/shared.cpp) in the same file, whose compose() is called
// ms3edge::slugComposeNow here. A frame run ahead is unseen by the game, so it must be unseen by the sides too: else
// they would scroll twice, and learn from a moment that has not been. The build puts those variables in one stretch of
// memory (`sides` in tools/sections.py), which is copied as it is; what owns memory of its own (the maps' cells) is
// copied by name.
#include <cstdio>
#include <algorithm>
#include <cstdlib>
#include <cstring>
extern "C" {     // __thread: no wrapper round it. slug_tls_lo.c, slug_keep_lo.c and their ends
#ifdef __APPLE__ // As on Linux; the linker names the ends itself: tools/mac.py
extern char slug_tls_lo[16] __asm("section$start$__DATA$slugtls"), slug_tls_hi[16] __asm("section$end$__DATA$slugtls");
extern char lag_bss_lo[] __asm("section$start$__DATA$slugkeepb"), lag_bss_hi[] __asm("section$end$__DATA$slugkeepb");
#else
#ifdef __linux__ // ordinary ones: games345/slug_one_copy.h
extern char slug_tls_lo[16], slug_tls_hi[16];
#else
extern __thread char slug_tls_lo[16], slug_tls_hi[16];
#endif
extern char lag_bss_lo[], lag_bss_hi[];
#endif
}

namespace ms3edge {
#if defined(MARGIN_GAME) && MARGIN_GAME != 3
namespace maps = ::margin;
constexpr const void *kPlain = &margin::early::pad;
#else
namespace maps = ::ms3rom;
constexpr const void *kPlain = &::reach::wide;
#endif
namespace {
struct Moment {
    std::vector<char> tls, data, actors;
    std::unique_ptr<maps::Fill> fill;
    std::vector<uint8_t> program;
    std::vector<uint16_t> palette;
    std::vector<char> on;
    std::vector<uint32_t> shown;
    bool held = false, full = false, lean = false;
    uint64_t samples = 0;
    int slots = 0;
};

Moment moments[6];              // NeoGeo's five kept moments, and the input lag readout's
std::vector<uint32_t> shownNow; // The picture handed on, made while the sides still knew it
bool heldNow = false;
bool aheadNow = false; // The board is in a frame ahead: its wide picture is kept as it is made
int framesRun = 0;

// The program's bytes that the sides change as they go (reach.inc; the camera lists' groups by themselves: demo.h)
template <class F> void programBytes(F &&at) {
#if defined(MARGIN_GAME) && MARGIN_GAME != 3
    if (margin::reach::kRects) at(margin::reach::kTable, 8 * margin::reach::kRects);
#if MARGIN_GAME == 5
    if (margin::reach::limits.more) at(margin::reach::limits.more, 8);
#endif
#else
    at(::reach::kTable, 8 * ::reach::kRects);
    at(::reach::kLifts, int(::reach::kLiftsEnd - ::reach::kLifts));
    at(0x550, 32);
    for (const uint32_t a : {0xb2210, 0xb24ee}) at(a, 4);
    for (const uint32_t a : {0xb09b6, 0xb0940, 0xb18b8, 0xb18c2}) at(a, 6);
#endif
}

size_t length(const char *lo, const char *hi) { return size_t(hi - lo); }

bool wide() { return width() != 320; }

// For a moment that a whole frame follows once it is put back, what every picture makes anew is left out. The
// readout's (5) is put back under a picture already made: all of it is kept.
template <class F> void stretch(F &&copy) { // (from, to): the pieces of the thread's stretch that are kept
    const struct Gap {
        const void *at;
        size_t n;
    } gaps[] = {{&edge, sizeof edge}, {streams.ring[0].index, sizeof streams.ring[0].index},
        {streams.ring[1].index, sizeof streams.ring[1].index}, {streams.ring[2].index, sizeof streams.ring[2].index},
        {streams.overlay, sizeof streams.overlay}, {maps::fixm, sizeof maps::fixm},
        {fxedge::rgb, sizeof fxedge::rgb}, {fxedge::pri, sizeof fxedge::pri}, {fxedge::live, sizeof fxedge::live},
        {fxedge::soft, sizeof fxedge::soft}, {fxedge::under, sizeof fxedge::under},
        {fxedge::underPri, sizeof fxedge::underPri},
#if defined(MARGIN_GAME) && MARGIN_GAME != 3
        {margin::spin::rgb, sizeof margin::spin::rgb}};
#else
        {spin::rgb, sizeof spin::rgb}, {howto::rgb, sizeof howto::rgb},
        {howto::dark, sizeof howto::dark}, {howto::lit, sizeof howto::lit}, {howto::dim, sizeof howto::dim}};
#endif
    std::pair<size_t, size_t> out[std::size(gaps)];
    const size_t all = length(slug_tls_lo, slug_tls_hi);
    for (size_t i = 0; i < std::size(gaps); i++) {
        const size_t from = size_t(static_cast<const char *>(gaps[i].at) - slug_tls_lo);
        out[i] = from < all ? std::pair{from, from + gaps[i].n} : std::pair{all, all};
    }
    std::sort(std::begin(out), std::end(out));
    size_t at = 0;
    for (const auto &[from, to] : out) {
        if (from > at) copy(at, from);
        at = std::max(at, to);
    }
    if (all > at) copy(at, all);
}
} // namespace

// The variables are where they should be? (else nothing may run ahead: said once)
bool slugGathered() {
    static const bool ok = [] {
        const auto in = [](const void *p, const char *lo, const char *hi) {
            return (const char *)p >= lo && (const char *)p < hi;
        };
        const bool all = in(&edge, slug_tls_lo, slug_tls_hi) && in(&streams, slug_tls_lo, slug_tls_hi) &&
            in(&::preclip::total, slug_tls_lo, slug_tls_hi) && in(kPlain, lag_bss_lo, lag_bss_hi) &&
            !in(&maps::fill, slug_tls_lo, slug_tls_hi) && !in(&margin::demo::groups, lag_bss_lo, lag_bss_hi) &&
            !in(moments, lag_bss_lo, lag_bss_hi);
        if (!all) std::fprintf(stderr, "run-ahead: the sides' variables are not together\n");
        if (std::getenv("SLUG_LAG_LOG"))
            std::fprintf(stderr, "sides kept: %zu + %zu + %zu + %zu bytes\n", length(slug_tls_lo, slug_tls_hi),
                length(lag_bss_lo, lag_bss_hi), sizeof(maps::Fill), sizeof(trims::Actors));
        return all;
    }();
    return ok;
}

// Whether frames may be run ahead yet: the sides set themselves up in their first frames
bool slugMayRunAhead() {
    // A check's
    static const int from = std::getenv("SLUG_LAG_FROM") ? std::max(60, std::atoi(std::getenv("SLUG_LAG_FROM"))) : 60;
    return !wide() || (framesRun >= from && slugGathered());
}

void slugKeep(int which, const std::vector<uint8_t> &program) {
    if (!wide()) return;
    if (which == 2) aheadNow = true;
    Moment &moment = moments[which];
    // Made before the first copy: what makes itself on its first use must not be undone, or it would be let go twice at
    // the end
    const char *actors = reinterpret_cast<const char *>(&trims::current());
    if (streams.palette.empty()) streams.palette.resize(H * 4096);
    moment.lean = which != 5;
    if (moment.lean) {
        moment.tls.resize(length(slug_tls_lo, slug_tls_hi));
        stretch([&](size_t from, size_t to) { std::memcpy(&moment.tls[from], slug_tls_lo + from, to - from); });
    } else {
        moment.palette = streams.palette;
        moment.tls.assign(slug_tls_lo, slug_tls_hi);
    }
    moment.data.assign(lag_bss_lo, lag_bss_hi);
    if (!moment.fill) moment.fill = std::make_unique<maps::Fill>();
    if (moment.lean) {
        // Of the strips seen nothing (each picture begins them anew), of the samples those there are
        const auto &now = trims::current();
        moment.actors.resize(sizeof(trims::Actors));
        auto &to = *reinterpret_cast<trims::Actors *>(moment.actors.data());
        to.frame = now.frame;
        to.used = now.used;
        std::memcpy(&to.good, &now.good, 4 * sizeof(int));
        if (!moment.samples || moment.samples != now.local.stamp) {
            int k = 0;
            while (k < trims::cap && now.local.slots[k].repeats.load(std::memory_order_relaxed)) k++;
            std::memcpy(static_cast<void *>(to.local.slots), now.local.slots, k * sizeof(trims::Sample));
            moment.slots = k;
            moment.samples = now.local.stamp;
        }
        maps::copy(*moment.fill, maps::fill);
    } else {
        moment.samples = 0;
        moment.actors.assign(actors, actors + sizeof(trims::Actors));
        *moment.fill = maps::fill;
    }
    moment.program.clear();
    programBytes([&](uint32_t a, int n) {
        if (a + n <= program.size())
            moment.program.insert(moment.program.end(), program.begin() + a, program.begin() + a + n);
    });
    moment.on.clear();
    for (const auto &g : margin::demo::groups) moment.on.push_back(g.on);
    moment.held = heldNow;
    if (which == 5 && heldNow) moment.shown = shownNow;
    moment.full = true;
}

void slugPut(int which, std::vector<uint8_t> &program) {
    Moment &moment = moments[which];
    if (!wide() || !moment.full) return;
    if (which == 2) aheadNow = false;
    // In place: the thread's own stretch, whose length never changes
    if (moment.lean)
        stretch([&](size_t from, size_t to) { std::memcpy(slug_tls_lo + from, &moment.tls[from], to - from); });
    else {
        std::memcpy(slug_tls_lo, moment.tls.data(), moment.tls.size()); // The palette's memory is never made anew: slugKeep
        std::copy(moment.palette.begin(), moment.palette.end(), streams.palette.begin());
    }
    std::memcpy(lag_bss_lo, moment.data.data(), moment.data.size());
    if (moment.lean) {
        const auto &from = *reinterpret_cast<const trims::Actors *>(moment.actors.data());
        auto &now = trims::current();
        now.frame = from.frame;
        now.used = from.used;
        std::memcpy(&now.good, &from.good, 4 * sizeof(int));
        for (auto &strip : now.strip) strip.stamp = -1; // None of a picture that has not been
        if (!moment.samples || now.local.stamp != moment.samples) {
            std::memcpy(static_cast<void *>(now.local.slots), from.local.slots, moment.slots * sizeof(trims::Sample));
            for (int k = moment.slots; k < trims::cap && now.local.slots[k].repeats.load(std::memory_order_relaxed); k++)
                now.local.slots[k].repeats.store(0, std::memory_order_relaxed);
            now.local.stamp = moment.samples;
        }
        maps::copy(maps::fill, *moment.fill);
    } else {
        std::memcpy(static_cast<void *>(&trims::current()), moment.actors.data(), moment.actors.size());
        maps::fill = *moment.fill;
    }
    size_t i = 0;
    programBytes([&](uint32_t a, int n) {
        if (a + n > program.size()) return;
        if (std::memcmp(&program[a], &moment.program[i], n)) std::memcpy(&program[a], &moment.program[i], n);
        i += n;
    });
    for (size_t g = 0; g < moment.on.size() && g < margin::demo::groups.size(); g++) {
        auto &one = margin::demo::groups[g];
        if (one.on == bool(moment.on[g])) continue;
        one.on = moment.on[g];
        const auto &to = one.on ? one.wide : one.own;
        std::copy(to.begin(), to.end(), program.begin() + one.at);
    }
    if (which == 5) {
        heldNow = moment.held;
        if (heldNow) shownNow = moment.shown;
    }
}

// The board is about to be put back, its picture still to be shown: the sides of it made now
void slugHold(const std::vector<uint32_t> &picture) {
    if (!wide() || heldNow) return;
    slugComposeNow(picture.data(), shownNow);
    heldNow = true;
}

// A frame begins, or a picture is drawn again from the board: the sides as they are are the picture's
void slugFresh(bool frame) {
    heldNow = false;
    if (frame) framesRun++;
}

// A check's: all of it as it is now, into a file
void slugDump(const char *file) {
    std::FILE *f = std::fopen(file, "wb");
    if (!f) return;
    const auto part = [&](const void *p, size_t n) { std::fwrite(&n, sizeof n, 1, f), std::fwrite(p, 1, n, f); };
    const char *tls = slug_tls_lo;
    std::fwrite(&tls, sizeof tls, 1, f);
    part(slug_tls_lo, length(slug_tls_lo, slug_tls_hi));
    part(lag_bss_lo, length(lag_bss_lo, lag_bss_hi));
    part(&trims::current(), sizeof(trims::Actors));
    part(streams.palette.data(), streams.palette.size() * 2);
    part(maps::fill.rgb, sizeof maps::fill.rgb);
    for (const auto &layer : maps::fill.L) {
        part(&layer, reinterpret_cast<const char *>(&layer.tile) - reinterpret_cast<const char *>(&layer));
        for (const auto *v : {&layer.tile, &layer.attr, &layer.ntile, &layer.nattr}) part(v->data(), v->size() * 2);
        for (const auto *v : {&layer.seen, &layer.held, &layer.obs, &layer.wrecked}) part(v->data(), v->size());
    }
    std::fclose(f);
}

void compose(const uint32_t *in, std::vector<uint32_t> &out) {
    if (!heldNow && aheadNow) {
        slugComposeNow(in, shownNow);
        heldNow = true;
    }
    if (heldNow)
        out = shownNow;
    else
        slugComposeNow(in, out);
}
} // namespace ms3edge
