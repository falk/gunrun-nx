// What the clock of a Speedrun (slug_timer.h) sees in the work RAM of 1, 2, 2 Turbo, X, 3, 4 and 5. Read only.
#pragma once
#include "slug_qol_watch.h"
#include "slug_timer.h"

namespace slugtimer {
constexpr double kNeoRate = 59.185606; // The board's pictures a second

// He can be steered and his feet are on the ground. In 1 he can be steered as soon as he lets go of the parachute, still
// in the air: there the word of his speed up and down says it. In 4 he can already walk in the helicopter he comes with
// and steer his fall out of it: there it is the routine every landing begins with. In the others the routines of Steered
// begin with the landing (in 5 he stands there from the first)
inline bool Lands(const slugqol::Facts &facts, const uint8_t *ram, int side) {
    const uint32_t he = facts.soldier[side];
    if (!slugqol::Steered(facts, ram, side)) return false;
    if (facts.game == '1') return slugqol::Word(ram, he + 0x2A) == 0;
    return facts.game != '4' || slugqol::Long(ram, he) == 0x0C74CA;
}

// The last boss: where its own steps are in the game's program, and the bit an object gets with its last hit
struct Boss {
    uint32_t from, to, mark;
    uint8_t bit;
    uint32_t form; // The byte that isn't 0 once it is in its last form (0: it has only one)
};

inline const Boss *LastBoss(char game) {
    // (2 and X: the big ship, from the step it takes up with the last hit. 4: the third machine; after it there is only
    // the way out)
    static const Boss one = {0x40400, 0x40D00, 0x13, 1, 0}, two = {0xA30E0, 0xA3148, 0x14, 0x80, 0},
                      x = {0x4180A, 0x41872, 0x5F, 0x80, 0}, three = {0x9F4A0, 0x9F6EA, 0x5B, 0x80, 0x6E},
                      four = {0x72DBA, 0x73708, 0x5B, 0x80, 0}, five = {0x50C22, 0x5146C, 0x61, 0x80, 0};
    return game == '1' ? &one : game == '2' ? &two : game == 'X' ? &x : game == '3' ? &three : game == '4' ? &four
        : game == '5'                                                                                  ? &five
                                                                                                       : nullptr;
}

// It has had the last hit. Objects: +0 what it does now, +4 the one before it, +8 the next
inline bool Beaten(const slugqol::Facts &facts, const uint8_t *ram) {
    using slugqol::Long;
    const Boss *boss = LastBoss(facts.game);
    const auto object = [](uint32_t at) { return at >= 0x100000 && at < 0x107000 && !(at & 1); };
    for (uint32_t at = 0x100000; boss && at < 0x106F00; at += 2) {
        if (const uint32_t step = Long(ram, at); step < boss->from || step >= boss->to) continue;
        const uint32_t before = Long(ram, at + 4);
        if (object(before) && Long(ram, before + 8) == at && slugqol::Byte(ram, at + boss->mark) & boss->bit &&
            (!boss->form || slugqol::Byte(ram, at + boss->form)))
            return true;
    }
    return false;
}

inline Look LookAt(const slugqol::Facts &facts, const uint8_t *ram) {
    using slugqol::Byte;
    Look look;
    if (!slugqol::InGame(ram)) return look;
    look.plays = Byte(ram, 0x10FDB6) == 1;
    look.asked = Byte(ram, 0x10FDB6) == 2;
    // 3, 4 and 5 keep the buttons to themselves while this byte isn't 0
    const uint32_t held = facts.game == '3' ? 0x100203 : facts.game == '4' ? 0x1009C3 : facts.game == '5' ? 0x100967 : 0;
    const int mission = slugqol::Mission(facts, ram);
    look.lands = mission == 1 && Lands(facts, ram, 0) && !(held && Byte(ram, held));
    look.beaten = mission == facts.missions && Beaten(facts, ram);
    return look;
}
} // namespace slugtimer
