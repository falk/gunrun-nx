// The second copy's quicker way to the same margins (the game's own drawing keeps its own): in margin/line.h, before
// showLayers. A scenery layer's margin pixels are looked up in its map once for every row of cells (16 lines) instead
// of on every line: between them only the line within the tile goes on. Layers for which that is not so (still
// backdrops turned round, places past the end of a map that are cut line by line) are drawn as the game's copy draws
// them.
namespace fast60 {
struct Slot {
    const uint8_t *data;
    uint16_t pens;
    uint8_t px, turn;
    bool there;
};

struct Rows {
    bool plain = false, any = false, off = false;
    int line = -9;
    uint8_t anim = 0;
    Slot at[2 * kS];
};

static Rows rows[kL];

static int pad() {
    static const int p = ext_view(ms3edge::width(), 304).pad;
    return p;
}

inline bool shown(int sx) { return sx >= -pad() && sx < 320 + pad(); }

// Is a margin pixel that is shown at the map's pixels from..to-1?
inline bool touch(const Layer &layer, int from, int to) {
    return (8 - layer.X > from && -pad() - layer.X < to) || (320 + pad() - layer.X > from && 312 - layer.X < to);
}
#if MARGIN_GAME == 5
static bool plain(const Layer &layer, const std::vector<uint8_t> &prog) {
    if (layer.mirror || ms5::Scenes::stretches(layer.base) || layer.base == ms5::Scenes::kRooms) return false;
    if ((layer.base == ms5::ends::kHall || layer.base == ms5::ends::kMachine) &&
        (touch(layer, 16 * ms5::ends::kHallFrom - 48, 16 * ms5::ends::kHallFrom) ||
         touch(layer, 16 * ms5::ends::kHallTo, 16 * ms5::ends::kHallTo + 48)))
        return false;
    if (layer.terrain || layer.repeat || ms5::Scenes::wraps(layer.base)) return true;
    for (const auto &entry : ms5::ends::table)
        if ((entry.right ? touch(layer, 16 * layer.w, 16 * layer.w + 48) : touch(layer, -48, 0)) &&
            ms5::ends::base(prog, entry.map) == layer.base)
            return false;
    return true;
}
#endif
// false: not a layer for this
template <class Colour>
static bool layer(int i, const Screen &screen, uint32_t tiles, uint32_t mask, bool off, uint8_t anim, Colour colour) {
    auto &F = fill;
    const auto &l = F.L[i];
    Rows &r = rows[i];
    const int row = screen.line - screen.first;
    uint32_t *to = F.rgb[i][row];
    if (!l.ok || !screen.sprites) return false;
    const int py = (screen.line - l.oy) & 15;
    if (!row) r.plain = plain(l, screen.prog);
    if (!r.plain) return false;
    if (!row || !py || screen.line != r.line + 1 || off != r.off || anim != r.anim) {
        r.off = off;
        r.anim = anim;
        r.any = false;
        for (int j = 0; j < 2 * kS; j++) {
            const int sx = unslot(j);
            Slot &slot = r.at[j];
            slot.data = nullptr;
            slot.there = false;
            uint16_t lo, attr;
            int px, y;
            if (!shown(sx) || !cell(l, screen.prog, sx, screen.line, lo, attr, px, y)) continue;
            if (y != py) {
                r.plain = false;
                return false;
            }
            uint32_t tile = lo | uint32_t(attr & 0xF0) << 12;
            if (!off) {
                if (attr & 8)
                    tile = (tile & ~7u) | (anim & 7);
                else if (attr & 4)
                    tile = (tile & ~3u) | (anim & 3);
            }
            if (tile >= tiles) tile &= mask;
            if (tile >= tiles) continue;
            r.any = slot.there = true;
            slot.turn = attr & 2 ? 15 : 0;
            slot.px = uint8_t(attr & 1 ? 15 - px : px);
            slot.pens = uint16_t((attr >> 8) << 4);
            slot.data = screen.sprites + size_t(tile) * 128;
        }
    }
    r.line = screen.line;
    if (!r.any) {
        std::fill_n(to, 2 * kS, 0u);
        return true;
    }
    uint8_t ink[16];
    const uint8_t *had = nullptr;
    int turn = 0;
    for (int j = 0; j < 2 * kS; j++) {
        const Slot &slot = r.at[j];
        uint32_t out = 0;
        if (slot.there) {
            if (slot.data != had || slot.turn != turn) inks60(had = slot.data, py ^ (turn = slot.turn), ink);
            if (const int c = ink[slot.px]) out = colour(slot.pens | c, j < kB ? 0 : 319) | 0xff000000u;
        }
        to[j] = out;
    }
    return true;
}
} // namespace fast60
