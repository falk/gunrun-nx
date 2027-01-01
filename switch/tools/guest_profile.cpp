// Host only. Profile the fixed cartridge window where the AOT translator works.
// All counters use emulated CPU time, independent of host scheduling.
#include "../gameplay_script.hpp"
#include "romset.h"
#include "guest_trial.hpp"
#include "guest_updates.hpp"
#include "state.h"
#include <zlib.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <charconv>
#include <string_view>
#include <memory>
#include <vector>

namespace {
constexpr unsigned fixedSize = 0x100000;
struct Counts {
    uint64_t cycles = 0, hits = 0, taken = 0;
};
struct Site {
    Counts frame, total[2];
    unsigned target = 0;
};
Site sites[fixedSize / 2];
std::vector<unsigned> touched;
Updates updates;
bool measuring;
uint64_t outside;

// PC spans count the instructions in the address interval, excluding calls
// outside it. Nested spans overlap and must not be added together.
void report(const std::vector<uint8_t>& image, bool candidates) {
    struct Loop {
        unsigned head, branch;
        uint64_t taken, cycles, lateCycles;
    };
    std::vector<Loop> loops;
    auto scratch = image;
    for (unsigned pc = 0x80; pc + 1 < image.size(); pc += 2) {
        const auto& site = sites[pc / 2];
        const auto& early = site.total[0];
        const auto& late = site.total[1];
        if (candidates && early.hits + late.hits >= 100000) {
            if (const char* rule = trial::rewrite(scratch, pc)) {
                std::fprintf(stderr, "candidate=%s pc=%06X hits=%llu\n", rule, pc,
                             (unsigned long long)(early.hits + late.hits));
                std::copy_n(image.begin() + pc, 90, scratch.begin() + pc);
            }
        }
        const unsigned op = image[pc] * 256 + image[pc + 1];
        // Direct BRA/Bcc and DBcc only. Exclude subroutine calls and returns.
        if (!((op >> 12 == 6 && (op >> 8) != 0x61) || (op & 0xF0F8) == 0x50C8)) continue;
        if (early.taken + late.taken < 1000 || pc - site.target > 512) continue;
        Loop loop{site.target, pc, early.taken + late.taken, 0, 0};
        for (unsigned addr = loop.head; addr <= pc; addr += 2) {
            const auto& v = sites[addr / 2].total;
            loop.cycles += v[0].cycles + v[1].cycles;
            loop.lateCycles += v[1].cycles;
        }
        loops.push_back(loop);
    }
    std::sort(loops.begin(), loops.end(), [](const Loop& a, const Loop& b) { return a.cycles > b.cycles; });
    if (loops.size() > 10) loops.resize(10);
    for (const auto& loop : loops)
        std::fprintf(stderr, "span=%06X-%06X taken=%llu cycles=%llu late_cycles=%llu\n", loop.head, loop.branch,
                     (unsigned long long)loop.taken, (unsigned long long)loop.cycles, (unsigned long long)loop.lateCycles);
}
}

namespace neogecomp {
void ProfileInstruction(uint32_t pc, uint32_t next, uint64_t cycles) {
    if (updates.log) updates.observe(pc, next, cycles);
    if (!measuring) return;
    if (pc >= fixedSize || (pc & 1)) {
        outside += cycles;
        return;
    }
    auto& site = sites[pc / 2];
    if (!site.frame.hits++) touched.push_back(pc);
    site.frame.cycles += cycles;
    if (next <= pc && pc - next < 0x1000) {
        ++site.frame.taken;
        site.target = next;
    }
}
}

int main(int argc, char** argv) {
    using namespace neogecomp;
    if (argc < 3) {
        std::fprintf(stderr, "usage: guest_profile ROM_FOLDER GAME [--windows] [trial_pc_hex ...]\n       guest_profile ROM_FOLDER GAME --cross PREFIX DISPATCH_HEX SYNC_HEX RELEASE_HEX\n");
        return 2;
    }
    GameConfig cfg;
    for (const auto& game : AllGames()) {
        if (std::string(argv[2]) == game.id) ParseGameConfig(game.config, cfg);
    }
    auto b = std::make_unique<NeoGeo>();
    std::string err;
    if (cfg.empty() || !LoadSet(argv[1], cfg, *b, err)) {
        std::fprintf(stderr, "Unable to load %s %s\n", argv[2], err.c_str());
        return 1;
    }
    b->mode = M68K::Mode::Interpreter;
    b->Reset();
    int skip = std::atoi(cfg["title_frame"].c_str());
    if (skip > 0 && skip < 3000) {
        b->noPicture = b->sound.held = true;
        for (int i = 0; i < skip; ++i) b->RunFrame();
        b->noPicture = b->sound.held = false;
        b->SoundOut().clear();
    }
    const bool windows = argc > 3 && std::string_view(argv[3]) == "--windows";
    const auto bytes = std::min<size_t>(b->program.size(), fixedSize);
    std::vector<uint8_t> original(b->program.begin(), b->program.begin() + bytes);
    const bool cross = argc > 3 && std::string_view(argv[3]) == "--cross";
    if (cross) {
        if (argc != 8) return 2;
        unsigned* markers[] = {&updates.dispatcher, &updates.sync, &updates.release};
        for (int i = 0; i < 3; ++i) {
            std::string_view arg(argv[i + 5]);
            auto [end, ec] = std::from_chars(arg.data(), arg.data() + arg.size(), *markers[i], 16);
            if (ec != std::errc{} || end != arg.data() + arg.size() || *markers[i] >= bytes) return 2;
        }
        const std::string prefix = argv[4];
        FILE* rom = std::fopen((prefix + ".bin").c_str(), "wb");
        if (!rom || std::fwrite(original.data(), 1, bytes, rom) != bytes || std::fclose(rom)) return 5;
        updates.current.resize(fixedSize / 2);
        updates.delayed.resize(fixedSize / 2);
        updates.regular.resize(fixedSize / 2);
        updates.log = std::fopen((prefix + ".frames.csv").c_str(), "w");
        if (!updates.log) return 5;
        std::fprintf(updates.log, "frame,late,passes,exits\n");
    }
    std::vector<unsigned> moved;
    for (int i = cross ? argc : windows ? 4 : 3; i < argc; ++i) {
        unsigned pc = 0;
        std::string_view arg(argv[i]);
        auto [end, ec] = std::from_chars(arg.data(), arg.data() + arg.size(), pc, 16);
        if (ec != std::errc{} || end != arg.data() + arg.size()) return 2;
        const char* rule = trial::rewrite(b->program, pc);
        if (!rule) {
            std::fprintf(stderr, "No matching trial at %06X\n", pc);
            return 3;
        }
        if (std::string_view(rule) == "slots") moved.push_back(pc);
        std::fprintf(stderr, "%s trial=%s pc=%06X\n", argv[2], rule, pc);
    }
    std::vector<uint8_t> modified(b->program.begin(), b->program.begin() + bytes);
    if (windows) std::copy(original.begin(), original.end(), b->program.begin());
    b->SetCpuSpeed(1);
    const auto resets = b->l.resets;
    unsigned changes = 0, trialResets = 0, skipped = 0;
    uint32_t previous = 0;
    unsigned frames[2]{};
    uint64_t elapsed[2]{}, other[2]{};
    auto step = [&](int f) {
        b->system = 0;
        gameplay_script(f, b->inputs[0], b->system);
        b->RunFrame();
        b->SoundOut().clear();
    };
    auto picture = [&] {
        const auto& pixels = b->PictureData();
        return crc32(0, reinterpret_cast<const Bytef*>(pixels.data()), pixels.size() * sizeof(pixels[0]));
    };
    constexpr int window = 30;
    std::vector<uint8_t> saved;
    uint64_t state = 0;
    unsigned startResets = 0;
    for (int f = 0; f < 3600; ++f) {
        measuring = f >= kAutoPlayFrom;
        if (windows && measuring && f % window == 0) {
            // A saved PC can be at an instruction boundary that moved.
            // Keep the entire window unmodified in that case.
            const bool inside = std::any_of(moved.begin(), moved.end(), [&](unsigned pc) {
                return b->cpu.pc > pc && b->cpu.pc < pc + 28;
            });
            saved.clear();
            Archive save(saved, true);
            b->Serialize(save);
            if (!save.Ok()) return 4;
            state = b->StateHash();
            startResets = b->l.resets;
            if (inside) ++skipped;
            else std::copy(modified.begin(), modified.end(), b->program.begin());
        }
        updates.frame = measuring ? f - kAutoPlayFrom + 1 : 0;
        const unsigned passes = updates.passes, exits = updates.exits;
        const auto start = b->cpu.cycles;
        step(f);
        auto hash = picture();
        if (measuring && hash != previous) ++changes;
        previous = hash;
        if (!measuring) continue;
        const unsigned late = b->frameLate;
        if (cross) std::fprintf(updates.log, "%u,%u,%u,%u\n", updates.frame, late,
                                updates.passes - passes, updates.exits - exits);
        ++frames[late];
        elapsed[late] += b->cpu.cycles - start;
        other[late] += outside;
        outside = 0;
        for (unsigned pc : touched) {
            Site& site = sites[pc / 2];
            Counts& dst = site.total[late];
            dst.cycles += site.frame.cycles;
            dst.hits += site.frame.hits;
            dst.taken += site.frame.taken;
            site.frame = {};
        }
        touched.clear();
        // Advance the original program to the next checkpoint without recording
        // its instructions. No trial feeds its state into the following window.
        if (windows && (f + 1) % window == 0) {
            trialResets += b->l.resets - startResets;
            measuring = false;
            std::copy(original.begin(), original.end(), b->program.begin());
            Archive restore(saved, false);
            b->Serialize(restore);
            if (!restore.Ok() || state != b->StateHash()) {
                std::fprintf(stderr, "Restore mismatch at frame %d\n", f);
                return 4;
            }
            for (int n = f + 1 - window; n <= f; ++n) step(n);
            previous = picture();
        }
    }
    std::fprintf(stderr, "%s picture_changes=%u resets=%u\n", argv[2], changes, windows ? trialResets : b->l.resets - resets);
    if (windows) std::fprintf(stderr, "unmodified_windows=%u\n", skipped);
    if (cross) {
        if (std::fclose(updates.log)) return 5;
        std::fprintf(stderr, "delayed_intervals=%u delayed_frames=%u\n", updates.gaps, updates.slowFrames);
    }
    std::printf("pc,hits,cycles,back,late_hits,late_cycles,late_back,target%s\n", cross ? ",delayed_cycles,regular_cycles" : "");
    for (unsigned pc = 0; pc < fixedSize; pc += 2) {
        auto& site = sites[pc / 2];
        if (!site.total[0].hits && !site.total[1].hits) continue;
        std::printf("%06X", pc);
        for (auto v : site.total) std::printf(",%llu,%llu,%llu", (unsigned long long)v.hits,
            (unsigned long long)v.cycles, (unsigned long long)v.taken);
        std::printf(",%06X", site.target);
        if (cross) std::printf(",%llu,%llu", (unsigned long long)updates.delayed[pc / 2],
                               (unsigned long long)updates.regular[pc / 2]);
        std::putchar('\n');
    }
    report(modified, argc == (windows ? 4 : 3));
    for (int i = 0; i < 2; ++i)
        std::fprintf(stderr, "%s late=%d frames=%u cycles=%llu outside=%llu\n", argv[2], i, frames[i],
                     (unsigned long long)elapsed[i], (unsigned long long)other[i]);
}
