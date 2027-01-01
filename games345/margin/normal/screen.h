// SPDX-License-Identifier: GPL-3.0-only
// Decoding a sprite tile, and what the video shows the margin code of the board: read only, all of it.
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>

namespace margin {
// The C ROM pairs' bit planes (cartridge format: bytes 0, 2, 1, 3)
inline constexpr int kPlanes[4] = {0, 2, 1, 3};

// A 16 x 16 tile's colour number at x, y (128 bytes a tile)
inline int SpritePixel(const uint8_t *tile, int x, int y) {
    const int block = (x < 8 ? 2 : 0) + (y >= 8 ? 1 : 0);
    const uint8_t *p = tile + block * 32 + (y & 7) * 4;
    const int s = x & 7;
    return ((p[0] >> s) & 1) << kPlanes[0] | ((p[1] >> s) & 1) << kPlanes[1] | ((p[2] >> s) & 1) << kPlanes[2] |
        ((p[3] >> s) & 1) << kPlanes[3];
}

// The same as SpritePixel for x 0 to 15
struct Spread60 {
    uint64_t of[4][256];

    Spread60() {
        for (int k = 0; k < 4; k++)
            for (int b = 0; b < 256; b++) {
                of[k][b] = 0;
                for (int i = 0; i < 8; i++) of[k][b] |= uint64_t((b >> i & 1) << kPlanes[k]) << 8 * i;
            }
    }
};

static const Spread60 spread60;

inline bool inks60(const uint8_t *tile, int y, uint8_t *out) {
    uint64_t v[2];
    const uint8_t *p = tile + (y >= 8 ? 32 : 0) + (y & 7) * 4;
    const auto &o = spread60.of;
    v[1] = o[0][p[0]] | o[1][p[1]] | o[2][p[2]] | o[3][p[3]];
    p += 64;
    v[0] = o[0][p[0]] | o[1][p[1]] | o[2][p[2]] | o[3][p[3]];
    std::memcpy(out, v, 16);
    return v[0] | v[1];
}

struct Screen {
    const uint8_t *ram;               // work RAM, 64 KB
    const std::vector<uint8_t> &prog; // The 68000's program, unbanked
    const uint16_t *v;                // VRAM as it is now
    const uint8_t *sprites;           // The sprite tiles
    uint32_t spriteBytes;
    uint64_t frame;
    int line, first;               // The line about to be drawn, and the first one shown
    const uint16_t *pal = nullptr; // The colours now: 256 palettes of 16, as the game wrote them

    int ink(size_t tile, int x, int y) const { return SpritePixel(sprites + 128 * tile, x, y); }
};
} // namespace margin
