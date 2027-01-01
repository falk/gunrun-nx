// SPDX-License-Identifier: GPL-3.0-only
// neo SET FILE.neo FOLDER: takes a .neo file (one file for a whole cartridge) apart into the chips a MAME set has,
// which is what GunRun's loaders and translators look for. tools/neo.py builds and runs it and packs the zip.
//
// A .neo file of 3 or 4 holds the cartridge already decrypted, but the chips are encrypted. So what
// lib/neogecomp/machine/neogeo_cart.cpp does when a set is loaded is done the other way round here. Every step is an
// XOR or puts bytes in another order, so nothing is lost. The sprites' key is found as over there, by trying all 256.
// Every chip has to have the CRC-32 that MAME lists (cart_layouts.inc): what this writes is the chip, bit for bit, or
// the program says which one is not and ends with 1.
//
// The algorithms are those of MAME's src/devices/bus/neogeo/prot_cmc.cpp, prot_sma.cpp and prot_pcm2.cpp
// (BSD-3-Clause; copyright-holders: S. Smith, David Haywood, Fabio Priuli, iq_132). See THIRD_PARTY_NOTICES.md.
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace {
#include "../../lib/neogecomp/third_party/neogeo-launcher/cart_prot_tables.inc"

using Bytes = std::vector<uint8_t>;

struct CartLoad {
    const char *file;
    uint8_t region;
    uint32_t src, dst, len, crc;
};
struct CartLayout {
    const char *name;
    uint32_t size[4];
    int first, count;
};
#include "../../lib/neogecomp/third_party/neogeo-launcher/cart_layouts.inc"

// The chips cart_layouts.inc doesn't have: the letters (fix layer) and the sound program. 3 and 4 keep their
// letters at the sprites' end
struct Other {
    const char *set, *fix;
    uint32_t fix_crc;
    const char *sound;
    uint32_t sound_crc;
};
constexpr Other kOthers[] = {
    {"mslug", "201-s1.s1", 0x2f55958d, "201-m1.m1", 0xc28b3253},
    {"mslug2", "241-s1.s1", 0xf3d32f0f, "241-m1.m1", 0x94520ebd},
    {"mslugx", "250-s1.s1", 0xfb6f441d, "250-m1.m1", 0xfd42a842},
    {"mslug3", nullptr, 0, "256-m1.m1", 0xeaeec116},
    {"mslug4", nullptr, 0, "263-m1.m1", 0x46ac8228},
};

// CRC-32 as in a zip (here, so that no library is needed)
constexpr std::array<uint32_t, 256> kCrc = [] {
    std::array<uint32_t, 256> table{};
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t value = i;
        for (int bit = 0; bit < 8; bit++) {
            value = value & 1 ? value >> 1 ^ 0xEDB88320u : value >> 1;
        }
        table[i] = value;
    }
    return table;
}();

uint32_t Crc(const Bytes &bytes) {
    uint32_t value = ~0u;
    for (const uint8_t byte : bytes) {
        value = value >> 8 ^ kCrc[(value ^ byte) & 0xFF];
    }
    return ~value;
}

uint32_t Bitswap(uint32_t value, std::initializer_list<int> bits) {
    uint32_t result = 0;
    int place = static_cast<int>(bits.size());
    for (const int bit : bits) {
        result |= ((value >> bit) & 1u) << --place;
    }
    return result;
}

// ---- The sprites (CMC42 in 3, CMC50 in 4) ----
struct CmcTables {
    const uint8_t *type0_t03, *type0_t12, *type1_t03, *type1_t12;
    const uint8_t *xor8_15a, *xor8_15b, *xor16_23a, *xor16_23b, *xor0_7;
};
const CmcTables kCmc42{kof99_type0_t03,          kof99_type0_t12,          kof99_type1_t03,
                       kof99_type1_t12,          kof99_address_8_15_xor1,  kof99_address_8_15_xor2,
                       kof99_address_16_23_xor1, kof99_address_16_23_xor2, kof99_address_0_7_xor};
const CmcTables kCmc50{kof2000_type0_t03,          kof2000_type0_t12,          kof2000_type1_t03,
                       kof2000_type1_t12,          kof2000_address_8_15_xor1,  kof2000_address_8_15_xor2,
                       kof2000_address_16_23_xor1, kof2000_address_16_23_xor2, kof2000_address_0_7_xor};

void CmcPair(const CmcTables &t, uint8_t &c0, uint8_t &c1, uint8_t r0, uint8_t r1, const uint8_t *hi, const uint8_t *lo,
             const uint8_t *table1, uint32_t base, uint32_t invert) {
    const uint8_t tmp = table1[(base & 0xFF) ^ t.xor0_7[(base >> 8) & 0xFF]];
    const uint8_t xor0 = static_cast<uint8_t>((hi[(base >> 8) & 0xFF] & 0xFE) | (tmp & 0x01));
    const uint8_t xor1 = static_cast<uint8_t>((tmp & 0xFE) | (lo[(base >> 8) & 0xFF] & 0x01));
    c0 = invert ? r1 ^ xor1 : r0 ^ xor0;
    c1 = invert ? r0 ^ xor0 : r1 ^ xor1;
}

// Where the decrypted word p lies in the chips
uint32_t CmcWordFrom(const CmcTables &t, uint32_t p, uint32_t key, size_t size) {
    const uint32_t words = static_cast<uint32_t>(size / 4);
    uint32_t base = p ^ key;
    base ^= static_cast<uint32_t>(t.xor8_15a[(base >> 16) & 0xFF]) << 8;
    base ^= static_cast<uint32_t>(t.xor8_15b[base & 0xFF]) << 8;
    base ^= static_cast<uint32_t>(t.xor16_23a[base & 0xFF]) << 16;
    base ^= static_cast<uint32_t>(t.xor16_23b[(base >> 8) & 0xFF]) << 16;
    base ^= t.xor0_7[(base >> 8) & 0xFF];
    if (size == 0x3000000) {
        return p < 0x2000000 / 4 ? base & (0x2000000 / 4 - 1) : 0x2000000 / 4 + (base & (0x1000000 / 4 - 1));
    }
    return base & (words - 1);
}

Bytes CmcEncrypt(const CmcTables &t, const Bytes &plain, uint32_t key) {
    Bytes chips(plain.size());
    for (uint32_t p = 0; p < plain.size() / 4; p++) {
        const uint32_t at = CmcWordFrom(t, p, key, plain.size());
        const uint8_t *r = &plain[4 * static_cast<size_t>(p)];
        uint8_t *c = &chips[4 * static_cast<size_t>(at)];
        CmcPair(t, c[0], c[3], r[0], r[3], t.type0_t03, t.type0_t12, t.type1_t03, at, (at >> 8) & 1);
        CmcPair(t, c[1], c[2], r[1], r[2], t.type0_t12, t.type0_t03, t.type1_t12, at,
                ((at >> 16) ^ t.xor16_23b[(at >> 8) & 0xFF]) & 1);
    }
    return chips;
}

// The bytes of one chip in its region
Bytes Chip(const std::array<Bytes, 4> &regions, const CartLayout &layout, const char *file) {
    Bytes chip;
    for (int i = 0; i < layout.count; i++) {
        const CartLoad &e = cart_loads[layout.first + i];
        if (std::strcmp(e.file, file) != 0) {
            continue;
        }
        const Bytes &region = regions[e.region == 4 ? 0 : e.region];
        chip.resize(std::max<size_t>(chip.size(), e.src + e.len));
        for (uint32_t k = 0; k < e.len; k++) {
            // (the program in the order of the files here, not of the board: a word's low byte first in both)
            const size_t at = e.region == 1   ? (e.dst & ~1u) + 2 * static_cast<size_t>(k) + (e.dst & 1)
                              : e.region == 4 ? e.dst + (static_cast<size_t>(k >> 1) << 2) + (k & 1)
                                              : static_cast<size_t>(e.dst) + k;
            chip[e.src + k] = at < region.size() ? region[at] : 0;
        }
    }
    return chip;
}

// The one key of the 256 with which the first sprite chip is the chip MAME lists
bool CmcSolve(const CmcTables &t, const CartLayout &layout, Bytes &sprites) {
    const CartLoad *first = nullptr;
    for (int i = 0; i < layout.count && !first; i++) {
        first = cart_loads[layout.first + i].region == 1 ? &cart_loads[layout.first + i] : nullptr;
    }
    std::atomic<int> next{0}, found{-1};
    std::vector<std::thread> threads;
    // (each needs a copy of the sprites: 64 MB)
    for (unsigned n = std::clamp(std::thread::hardware_concurrency(), 1u, 10u); n; n--) {
        threads.emplace_back([&] {
            for (int key; found < 0 && (key = next++) < 256;) {
                std::array<Bytes, 4> regions;
                regions[1] = CmcEncrypt(t, sprites, static_cast<uint32_t>(key));
                if (Crc(Chip(regions, layout, first->file)) == first->crc) {
                    found = key;
                }
            }
        });
    }
    for (std::thread &thread : threads) {
        thread.join();
    }
    if (found < 0) {
        return false;
    }
    sprites = CmcEncrypt(t, sprites, static_cast<uint32_t>(found));
    return true;
}

// ---- The sound program (CMC50, 4) ----
int M1From(int address, uint16_t key) {
    static constexpr int kP1[8][16] = {
        {15, 14, 10, 7, 1, 2, 3, 8, 0, 12, 11, 13, 6, 9, 5, 4}, {7, 1, 8, 11, 15, 9, 2, 3, 5, 13, 4, 14, 10, 0, 6, 12},
        {8, 6, 14, 3, 10, 7, 15, 1, 4, 0, 2, 5, 13, 11, 12, 9}, {2, 8, 15, 9, 3, 4, 11, 7, 13, 6, 0, 10, 1, 12, 14, 5},
        {1, 13, 6, 15, 14, 3, 8, 10, 9, 4, 7, 12, 5, 2, 0, 11}, {11, 15, 3, 4, 7, 0, 9, 2, 6, 14, 12, 1, 8, 5, 10, 13},
        {10, 5, 13, 8, 6, 15, 1, 14, 11, 9, 3, 0, 12, 7, 4, 2}, {9, 3, 7, 0, 2, 12, 4, 11, 14, 10, 5, 8, 15, 13, 1, 6},
    };
    const int block = (address >> 16) & 7;
    uint32_t aux = static_cast<uint32_t>(address & 0xFFFF);
    aux ^= Bitswap(key, {12, 0, 2, 4, 8, 15, 7, 13, 10, 1, 3, 6, 11, 9, 14, 5});
    const int *q = kP1[block];
    aux = Bitswap(aux, {q[15], q[14], q[13], q[12], q[11], q[10], q[9], q[8],
                        q[7], q[6], q[5], q[4], q[3], q[2], q[1], q[0]});
    aux ^= m1_address_0_7_xor[(aux >> 8) & 0xFF];
    aux ^= static_cast<uint32_t>(m1_address_8_15_xor[aux & 0xFF]) << 8;
    aux = Bitswap(aux, {7, 15, 14, 6, 5, 13, 12, 4, 11, 3, 10, 2, 9, 1, 8, 0});
    return block << 16 | static_cast<int>(aux);
}

void M1Encrypt(Bytes &m1) {
    // (the key is the sum of the chip's first 64 KB, and those are only put in another order: the sum is the same here)
    uint16_t key = 0;
    for (size_t i = 0; i < 0x10000; i++) {
        key = static_cast<uint16_t>(key + m1[i]);
    }
    Bytes chip(m1.size());
    for (size_t i = 0; i < m1.size(); i++) {
        chip[static_cast<size_t>(M1From(static_cast<int>(i), key))] = m1[i];
    }
    m1 = chip;
}

// ---- The samples (NEO-PCM2) ----
// 4: the halves of each 8 bytes changed over. The other way round is the same step
void Pcm2Halves(Bytes &samples) {
    for (size_t i = 0; i + 8 <= samples.size(); i += 8) {
        std::swap_ranges(&samples[i], &samples[i + 4], &samples[i + 4]);
    }
}

// ---- The program: here in the board's order, a word's high byte first ----
void SwapWords(Bytes &p) {
    for (size_t i = 0; i + 1 < p.size(); i += 2) {
        std::swap(p[i], p[i + 1]);
    }
}

// 3: the SMA chip. Its 000000-0BFFFF is a copy of what the banks hold, so only the banks have to be put back
void SmaEncrypt3(Bytes &p) {
    Bytes block(0x10000);
    for (size_t bank = 0x100000; bank < 0x900000; bank += block.size()) {
        std::copy_n(&p[bank], block.size(), block.begin());
        for (uint32_t j = 0; j < block.size() / 2; j++) {
            const uint32_t from = Bitswap(j, {2, 11, 0, 14, 6, 4, 13, 8, 9, 3, 10, 7, 5, 12, 1});
            std::copy_n(&block[2 * j], 2, &p[bank + 2 * from]);
        }
    }
    // (bit 15 comes from bit 4, and so on)
    static constexpr int kData[16] = {4, 11, 14, 3, 1, 13, 0, 7, 2, 8, 12, 15, 10, 9, 5, 6};
    for (size_t i = 0x100000; i < 0x900000; i += 2) {
        const uint32_t word = static_cast<uint32_t>(p[i] << 8 | p[i + 1]);
        uint32_t chip = 0;
        for (int bit = 0; bit < 16; bit++) {
            chip |= (word >> (15 - bit) & 1) << kData[bit];
        }
        p[i] = static_cast<uint8_t>(chip >> 8);
        p[i + 1] = static_cast<uint8_t>(chip);
    }
}
} // namespace

int main(int count, char **words) {
    if (count != 4) {
        std::fprintf(stderr, "neo SET FILE.neo FOLDER\n");
        return 2;
    }
    const std::string set = words[1], folder = words[3];
    const CartLayout *layout = nullptr;
    for (const CartLayout &one : cart_layouts) {
        layout = set == one.name ? &one : layout;
    }
    const Other *other =
        std::find_if(std::begin(kOthers), std::end(kOthers), [&](const Other &one) { return set == one.set; });
    if (!layout || other == std::end(kOthers)) {
        std::fprintf(stderr, "%s: not a set known here\n", set.c_str());
        return 2;
    }

    // The .neo file: a header of 4 KB, then the program, the letters, the sound program, the samples and the sprites
    std::ifstream in(words[2], std::ios::binary);
    if (!in) {
        std::fprintf(stderr, "can't be read\n");
        return 2;
    }
    const Bytes file((std::istreambuf_iterator<char>(in)), {});
    constexpr size_t kHeader = 0x1000;
    if (file.size() < kHeader || std::memcmp(file.data(), "NEO\1", 4) != 0) {
        std::fprintf(stderr, "not a .neo file\n");
        return 2;
    }
    size_t sizes[6], at = kHeader;
    Bytes parts[6];
    for (int i = 0; i < 6; i++) {
        const uint8_t *n = &file[4 + 4 * static_cast<size_t>(i)];
        sizes[i] = static_cast<size_t>(n[0] | n[1] << 8 | n[2] << 16) | static_cast<size_t>(n[3]) << 24;
        if (at + sizes[i] > file.size()) {
            std::fprintf(stderr, "shorter than its header says\n");
            return 2;
        }
        parts[i].assign(&file[at], &file[at] + sizes[i]);
        at += sizes[i];
    }
    auto &[program, fix, sound, samples, samples_b, sprites] = parts;
    if (program.size() != layout->size[0] || sprites.size() != layout->size[1] || samples.size() != layout->size[2] ||
        samples_b.size() != layout->size[3] || sound.empty() || sound.size() % 0x10000 != 0) {
        std::fprintf(stderr, "another version of the game: its parts have other sizes than %s's\n", set.c_str());
        return 1;
    }

    // What the cartridge's chips do, the other way round
    const bool encrypted = set == "mslug3" || set == "mslug4";
    if (encrypted && !CmcSolve(set == "mslug3" ? kCmc42 : kCmc50, *layout, sprites)) {
        std::fprintf(stderr, "another version of the game: no key gives the sprites of %s\n", set.c_str());
        return 1;
    }
    if (set == "mslug3") {
        SwapWords(program);
        SmaEncrypt3(program);
        SwapWords(program);
    }
    if (set == "mslug4") {
        Pcm2Halves(samples);
        M1Encrypt(sound);
    }

    std::map<std::string, std::pair<Bytes, uint32_t>> chips;
    const std::array<Bytes, 4> regions{program, sprites, samples, samples_b};
    for (int i = 0; i < layout->count; i++) {
        const CartLoad &e = cart_loads[layout->first + i];
        if (!chips.count(e.file)) {
            chips[e.file] = {Chip(regions, *layout, e.file), e.crc};
        }
    }
    if (other->fix) {
        chips[other->fix] = {fix, other->fix_crc};
    }
    chips[other->sound] = {sound, other->sound_crc};

    int wrong = 0;
    for (const auto &[name, chip] : chips) {
        const bool right = Crc(chip.first) == chip.second;
        wrong += !right;
        std::printf("%s %08x %s\n", name.c_str(), Crc(chip.first), right ? "right" : "WRONG");
        if (right) {
            std::ofstream out(folder + "/" + name, std::ios::binary);
            out.write(reinterpret_cast<const char *>(chip.first.data()),
                      static_cast<std::streamsize>(chip.first.size()));
            if (!out.flush()) {
                std::fprintf(stderr, "%s: not written\n", name.c_str());
                return 2;
            }
        }
    }
    return wrong ? 1 : 0;
}
