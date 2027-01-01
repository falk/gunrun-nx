// SPDX-License-Identifier: GPL-3.0-only
// What is wrong with a ROM set that can't be used, for the player and for rom-check.txt (description.cpp). Only looks
// at an archive's list of files, so nothing is unpacked, and only once the real check has said no.
#pragma once
#include "../runtime/romset.h"
#include "archive.h"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace romcheck {
namespace fs = std::filesystem;

// Which files the games' sets have (runtime/romset.cpp reads them with the same table)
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
#include "../third_party/neogeo-launcher/cart_layouts.inc"

struct Need {
    std::string name;
    uint32_t crc;
};
using Needs = std::vector<Need>;

inline const Needs &Board() {
    static const Needs board = {{"sp-s2.sp1", 0x9036d879}, {"sfix.sfix", 0xc2ea0cfd}, {"sm1.sm1", 0x94416d67},
        {"000-lo.lo", 0x5a86cff2}};
    return board;
}

// The files of the game's own set
inline Needs Own(const char *config) {
    Needs needs;
    const auto add = [&](const std::string &name, uint32_t crc) {
        for (const Need &one : needs)
            if (one.crc == crc) return;
        needs.push_back({name, crc});
    };
    const std::string set = neogecomp::GameConfigValueIn(config, "rom_set");
    for (const CartLayout &layout : cart_layouts) {
        if (set != layout.name) continue;
        for (int i = 0; i < layout.count; i++) add(cart_loads[layout.first + i].file, cart_loads[layout.first + i].crc);
    }
    for (const char *key : {"fix", "sound_program"}) {
        const std::string value = neogecomp::GameConfigValueIn(config, key);
        if (const size_t colon = value.find(':'); colon != std::string::npos)
            add(value.substr(0, colon), static_cast<uint32_t>(std::strtoul(value.c_str() + colon + 1, nullptr, 16)));
    }
    return needs;
}

struct File {
    std::string name;
    bool there = false, opens = false;
    recomp::Archive archive;
    bool Has(uint32_t crc) const {
        return std::any_of(archive.entries.begin(), archive.entries.end(),
            [&](const recomp::Archive::Entry &entry) { return entry.hasCrc && entry.crc == crc; });
    }
    size_t Count(const Needs &needs) const {
        return static_cast<size_t>(
            std::count_if(needs.begin(), needs.end(), [&](const Need &need) { return Has(need.crc); }));
    }
};

inline File Read(const fs::path &path) {
    File file;
    std::error_code error;
    file.name = path.filename().u8string();
    file.there = !path.empty() && fs::is_regular_file(path, error);
    file.opens = file.there && file.archive.Open(path.u8string());
    return file;
}

struct Bad {
    Need need;
    bool other = false; // a file with this name is there, with this checksum. Some sets end every name in .bin
    uint32_t found = 0;
    std::string name = need.name; // (as it is called there)
};

inline std::string Lower(std::string text) {
    for (char &letter : text) letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    return text;
}

inline std::string Stem(const std::string &name) {
    return Lower(name.substr(0, name.find_last_of('.')));
}

// The files that none of the archives has
inline std::vector<Bad> Missing(const Needs &needs, const std::vector<const File *> &files) {
    std::vector<Bad> bad;
    for (const Need &need : needs) {
        if (std::any_of(files.begin(), files.end(), [&](const File *file) { return file->Has(need.crc); })) continue;
        Bad one{need};
        for (const File *file : files)
            for (const auto &entry : file->archive.entries) {
                const std::string name = entry.name.substr(entry.name.find_last_of("/\\") + 1);
                if (!one.other && entry.hasCrc && Stem(name) == Stem(need.name))
                    one.other = true, one.found = entry.crc, one.name = name;
            }
        bad.push_back(one);
    }
    return bad;
}

inline std::string More(size_t count) {
    return count > 1 ? " (and " + std::to_string(count - 1) + " more)" : "";
}

// "256-c1.c1 is missing (and 2 more)"
inline std::string Words(const std::vector<Bad> &bad) {
    return bad[0].name + (bad[0].other ? " is from another version" : " is missing") + More(bad.size());
}

// The same with the file's name, for the list of games
inline std::string Line(const std::string &file, const std::vector<Bad> &bad) {
    return (bad[0].other ? bad[0].name + " in " + file + " is from another version" : file + " has no " + bad[0].need.name) +
        More(bad.size());
}

inline std::string Hex(uint32_t value) {
    char text[9];
    std::snprintf(text, sizeof text, "%08x", static_cast<unsigned>(value));
    return text;
}

inline std::string Log(const std::vector<Bad> &bad) {
    std::string text;
    for (const Bad &one : bad)
        text += "  " + one.need.name + ": needs " + Hex(one.need.crc) + ", " +
            (one.other ? "found " + Hex(one.found) + (one.name == one.need.name ? "" : " (" + one.name + ")") : "not there") + "\n";
    return text;
}

constexpr const char *kArcadeSet = " GunRun needs the arcade set that current versions of MAME and FinalBurn Neo use.";
} // namespace romcheck
