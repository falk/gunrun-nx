// What the comforts (slug_qol.h) see in the game's work RAM: 64 KB at 100000, the bytes in the 68000's order. Read
// only.
#pragma once
#include <cstdint>
#include <cstring>

namespace slugqol {
struct Facts {
    char game;
    // The mission's number, from 0
    uint32_t mission;
    bool missionWord;
    int missions;
    uint32_t running, runningValue; // The long that says a mission is being played
    uint32_t lives[2];              // A byte each
    uint32_t soldier[2];
    uint32_t vehicle[2]; // While riding: a word that isn't 0
    // The soldier's routines (his first long) that the player steers: from, to
    uint32_t moves[2][2];
    // ... and how many frames of them a mission's beginning takes, its own steps in left out
    int settled;
    uint32_t vulcan;   // The game's own Vulcan Fix, a byte each (0: it has none)
    uint32_t dying[2]; // His routines when he is hit for good (1, 2, X) ...
    // ... or the byte in his vehicle's words that is 2 then (3, 4, 5)
    uint32_t state;
    // The weapon in his hands (a byte) and what is left of it (a word)
    uint32_t weapon[2], shots[2];
};

inline const Facts &FactsOf(char game) {
    static const Facts all[] = {
        {'1', 0x106ED0, false, 6, 0, 0, {0x100377, 0x100417}, {0x100440, 0x1004E0}, {0x100386, 0x100426},
            {{0x033E00, 0x037900}}, 120, 0, {0x037900, 0x037C60}, 0, {0x1004B1, 0x100551}, {0x1004C2, 0x100562}},
        {'2', 0x10C31E, true, 6, 0x101344, 0x08F6D4, {0x101276, 0x10131E}, {0x101494, 0x10153C}, {0x10E882, 0x10E8A6},
            {{0x0937F0, 0x094298}}, 120, 0, {0x094298, 0x0947F0}, 0, {0x10C346, 0x10C347}, {0x10C34C, 0x10C34E}},
        {'X', 0x10C2F4, true, 6, 0x101364, 0x0186A0, {0x101288, 0x101338}, {0x1014C4, 0x101574}, {0x10C608, 0x10C62C},
            {{0x0C1E00, 0x0C2950}}, 120, 0x10F084, {0x0C2950, 0x0C3000}, 0, {0x10C71E, 0x10C71F}, {0x10C724, 0x10C726}},
        {'3', 0x10ED7A, false, 5, 0x10039C, 0x0ED56C, {0x1002BB, 0x10036B}, {0x1004FC, 0x1005AC}, {0x10EC14, 0x10EC40},
            {{0x024D00, 0x025400}, {0x023780, 0x0238E0}}, 60, 0x10F028, {0, 0}, 0x22, {0x10EAF3, 0x10EB01},
            {0x10EAFA, 0x10EB08}},
        {'4', 0x10ED5E, false, 6, 0x100B5C, 0x0B9E42, {0x100A89, 0x100B39}, {0x100CBC, 0x100D6C}, {0x10ED88, 0x10EDB4},
            {{0x0C7400, 0x0C8000}, {0x0CC480, 0x0CC800}}, 120, 0x10F028, {0, 0}, 0x22, {0x10EDEA, 0x10EDFA},
            {0x10EDF2, 0x10EE02}},
        {'5', 0x10D680, false, 5, 0x100B30, 0x047C6C, {0x100A41, 0x100B05}, {0x100CB8, 0x100DA8}, {0x10DCBA, 0x10DCE6},
            {{0x01EB00, 0x01F3E0}}, 150, 0x10F024, {0, 0}, 0x22, {0x10D454, 0x10D464}, {0x10D45C, 0x10D46C}},
    };
    for (const Facts &facts : all) {
        if (facts.game == game) {
            return facts;
        }
    }
    return all[0];
}

inline uint32_t Byte(const uint8_t *ram, uint32_t at) { return ram[at & 0xFFFF]; }

inline uint32_t Word(const uint8_t *ram, uint32_t at) { return Byte(ram, at) << 8 | Byte(ram, at + 1); }

inline uint32_t Long(const uint8_t *ram, uint32_t at) { return Word(ram, at) << 16 | Word(ram, at + 2); }

// The system program's: 1 is the demos
inline bool InGame(const uint8_t *ram) { return Byte(ram, 0x10FDAF) == 2; }

// The mission being played, from 1; 0: none
inline int Mission(const Facts &facts, const uint8_t *ram) {
    const uint32_t n = facts.missionWord ? Word(ram, facts.mission) : Byte(ram, facts.mission);
    const bool on = facts.running ? Long(ram, facts.running) == facts.runningValue
                                  : Byte(ram, 0x106ECE) < 6 && Byte(ram, 0x106ED3) == 1;
    return InGame(ram) && on && n < static_cast<uint32_t>(facts.missions) ? static_cast<int>(n) + 1 : 0;
}

inline bool Playing(const uint8_t *ram, int side) { return Byte(ram, 0x10FDB6 + static_cast<uint32_t>(side)) == 1; }

// He is on foot and the player's to steer
inline bool Steered(const Facts &facts, const uint8_t *ram, int side, int from = 0) {
    const uint32_t routine = Long(ram, facts.soldier[side]);
    if (!Playing(ram, side) ||
        (facts.game == '1' && Byte(ram, facts.soldier[side] + 0x8C) & 4)) { // 1's own mark: the controls are left alone
        return false;
    }
    for (int i = from; i < 2; i++) {
        if (routine >= facts.moves[i][0] && routine < facts.moves[i][1]) {
            return true;
        }
    }
    return false;
}

inline bool Riding(const Facts &facts, const uint8_t *ram, int side) {
    // 1: its words are the armour alone, which may stay when he has left it
    return Playing(ram, side) && Word(ram, facts.vehicle[side]) != 0 &&
        (facts.game != '1' || (Byte(ram, facts.soldier[side] + 0x8C) & 1));
}

// Rapid fire: held, the button goes down for two frames and up for two, from the press on (fifteen presses a second)
struct RapidFire {
    uint64_t since[2] = {};
    bool down[2] = {};

    uint32_t Step(int side, uint32_t bits, uint32_t shoot, bool repeats, uint64_t frame) {
        if (!(bits & shoot)) {
            down[side] = false;
            return bits;
        }
        if (!down[side] || frame < since[side]) {
            down[side] = true;
            since[side] = frame;
        }
        return repeats && (frame - since[side]) % 4 >= 2 ? bits & ~shoot : bits;
    }
};

// Slug attack on D: in a Slug, D is shoot and jump together, and the two pressed by hand never are. The one pressed last
// counts: a jump goes down for four frames without the shot, then the shot goes on and the jump is spent until it is let
// go. Before Rapid fire, which then sees the shoot button as it is. (A frame may be asked for once more.)
struct AttackButton {
    struct Side {
        bool was = false, spent = false, attacks = false; // attacks: D is down now, and Rapid fire leaves it alone
        int jumping = 0;
    } sides[2], before[2];
    uint64_t at[2] = {~0ull, ~0ull};

    uint32_t Step(int side, uint32_t bits, uint32_t shoot, uint32_t jump, uint32_t attack, bool riding, uint64_t frame) {
        if (at[side] == frame) {
            sides[side] = before[side];
        } else {
            before[side] = sides[side], at[side] = frame;
        }
        Side &s = sides[side];
        const bool pressed = (bits & jump) != 0, begins = pressed && !s.was;
        s.was = pressed;
        s.attacks = riding && (bits & attack);
        if (!riding || !pressed) {
            s.spent = false, s.jumping = 0;
        } else if (begins) {
            s.spent = false, s.jumping = 4;
        }
        if (!riding) {
            return bits;
        }
        if (bits & attack) {
            return bits | shoot | jump;
        }
        if (s.jumping > 0) {
            s.jumping--;
            return bits & ~shoot;
        }
        s.spent = s.spent || (pressed && (bits & shoot));
        return s.spent ? bits & ~jump : bits;
    }
};

// ... only in a mission, and not in a Slug whose Vulcan is locked by holding the button (Vulcan Fix, ours or the game's
// own)
inline bool Repeats(const Facts &facts, const uint8_t *ram, int side, bool vulcanFix) {
    if (!Mission(facts, ram) || !Playing(ram, side)) {
        return false;
    }
    const bool fix = vulcanFix || (facts.vulcan && Byte(ram, facts.vulcan + static_cast<uint32_t>(side)));
    return !(fix && Riding(facts, ram, side));
}

// A mission has begun and a player can move: once for each mission, never for one a save, a rewind or a chosen start
// led into
struct MissionBegins {
    int done = 0, frames = 0;
    bool lost = true;

    int Step(const Facts &facts, const uint8_t *ram) {
        const int mission = Mission(facts, ram);
        if (!InGame(ram)) {
            done = 0;
        }
        if (lost) {
            lost = false;
            done = mission;
        }
        if (!mission || mission == done) {
            frames = 0;
            return 0;
        }
        // (the missions bring him in by steps of their own, which look like the player's for a moment: some frames of
        // them first) (3's third begins with a long walk of its own, seven seconds of it: there, not before he swims)
        const int from = facts.game == '3' && mission == 3 ? 1 : 0;
        frames += Steered(facts, ram, 0, from) || Steered(facts, ram, 1, from) || Riding(facts, ram, 0) ||
            Riding(facts, ram, 1);
        if (frames < facts.settled) {
            return 0;
        }
        return done = mission;
    }

    void Lost() { lost = true; }
};

// Controller rumble: Metal Slug XX's own, measured in that game. Both motors get the same strength (of 65535):
// all of it at once, then less by the same step every 1/60 s, and nothing after so many steps
struct Shake {
    int first, step, frames;
};

constexpr Shake kHurt = {30208, 512, 20};

// ... a shot's, by XX's number of the weapon, which X, 3, 4 and 5 number the same way
inline Shake ShotOf(int weapon) {
    static constexpr Shake all[] = {
        {0, 0, 0},         // 0: the pistol
        {29696, 1024, 20}, // 1: (XX's; here a pistol too, which uses no shots: never asked for)
        {19456, 1024, 16}, {24576, 1024, 20}, {24576, 1024, 16}, // 2-4: Shotgun, Rocket Launcher, Flame Shot
        {14592, 768, 20}, {27392, 768, 20},                      // 5, 6: Heavy Machine Gun, Laser Gun
        {29696, 1024, 20}, {29696, 1024, 20}, {29696, 1024, 20}, // 7-9: the big Shotgun, Rocket Launcher, Flame Shot
        {17152, 768, 20}, {27136, 1024, 20},                     // 10, 11: the big Heavy Machine Gun, Laser Gun
        {27136, 1024, 20}, {29696, 1024, 20}, {29696, 1024, 20},
        {29696, 1024, 20}, // 12-15: Enemy Chaser, Iron Lizard, Drop Shot, Super Grenade
        {14592, 768, 20},  // 16: 4 and 5's pod above the soldier
        {0, 0, 0},         // 17: Thunder Cloud (3, 4, 5): nothing, as XX has it
        {19712, 768, 20},  // 18: Two Machine Guns
    };
    return weapon >= 0 && weapon < static_cast<int>(sizeof all / sizeof *all) ? all[weapon] : Shake{};
}

// The weapon in his hands, by XX's number
inline int WeaponOf(const Facts &facts, const uint8_t *ram, int side) {
    const int n = static_cast<int>(Byte(ram, facts.weapon[side]));
    switch (facts.game) {
    case '1': {
        static constexpr int own[] = {0, 3, 4, 2, 5};
        return n < 5 ? own[n] : 0;
    }
    case '2':
        return n < 5 ? n + 2 : 0;
    case '3':
        return n == 16 || n == 17 ? 17 : n < 16 ? n : 0; // Its two clouds
    default:
        return n < 19 ? n : 0;
    }
}

// What is worth a shake, from what the game does by itself: he is hit for good, or a shot of the weapon in his hands
// leaves (the weapon's own count goes down with each; the pistol has none)
struct Moments {
    bool lost = true, dying[2] = {};
    int lives[2] = {}, quiet[2] = {}, weapon[2] = {}, shots[2] = {};
    bool before = false;
    int played = 0; // frames of this mission: his lives are only set in its first ones

    void Lost() { lost = true; }

    // The frame is about to run (after the cheats, which fill the weapon up again)
    void Before(const Facts &facts, const uint8_t *ram) {
        before = true;
        for (int side = 0; side < 2; side++) {
            weapon[side] = WeaponOf(facts, ram, side), shots[side] = static_cast<int>(Word(ram, facts.shots[side]));
        }
    }

    // It has run. shake(side, weapon): weapon -1 is he himself
    template <class F> void Step(const Facts &facts, const uint8_t *ram, F shake) {
        const bool first = lost || !Mission(facts, ram), whole = before;
        lost = before = false;
        played = first ? 0 : played + 1;
        for (int side = 0; side < 2; side++) {
            const bool on = Playing(ram, side);
            const uint32_t routine = Long(ram, facts.soldier[side]);
            const bool dies = on &&
                (facts.state ? Byte(ram, facts.vehicle[side] + facts.state) == 2
                             : routine >= facts.dying[0] && routine < facts.dying[1]);
            const int life = on ? static_cast<int>(Byte(ram, facts.lives[side])) : 0;
            quiet[side]++;
            if (!first && on) {
                const int now = WeaponOf(facts, ram, side), left = static_cast<int>(Word(ram, facts.shots[side]));
                // A death without the usual fall is only seen when the life goes
                if (((dies && !dying[side]) || life < lives[side]) && quiet[side] > 240 && played > 60) {
                    quiet[side] = 0;
                    shake(side, -1);
                } else if (whole && weapon[side] && shots[side] != 0xFFFF && !dies && quiet[side] > 240 &&
                    (now == weapon[side] ? left < shots[side]
                                         : !now && shots[side] == 1)) { // The last one: the pistol comes back
                    shake(side, weapon[side]);
                }
            }
            if (first || !on) {
                quiet[side] = 1000;
            }
            dying[side] = dies, lives[side] = life;
        }
    }
};

// The shake under way, one for each player, in real time whatever the game's speed is: a new one takes the old one's
// place. send(side, strength) is called only when there is something new to tell the pad
struct Rumble {
    struct {
        Shake shake;
        uint64_t from;
        int sent;
        bool on;
    } sides[2] = {};

    void Start(int side, Shake s, uint64_t ns) {
        if (s.first) {
            sides[side].shake = s, sides[side].from = ns, sides[side].on = true;
        }
    }

    template <class F> void Tick(uint64_t ns, F send) {
        for (int side = 0; side < 2; side++) {
            auto &a = sides[side];
            if (!a.on) {
                continue;
            }
            const uint64_t step = ((ns - a.from) * 60 + 500000000) / 1000000000;
            a.on = step < static_cast<uint64_t>(a.shake.frames);
            const int strength = a.on ? a.shake.first - a.shake.step * static_cast<int>(step) : 0;
            if (strength != a.sent) {
                a.sent = strength;
                send(side, strength);
            }
        }
    }

    template <class F> void Stop(F send) { // At once
        for (int side = 0; side < 2; side++) {
            auto &a = sides[side];
            a.on = false;
            if (a.sent) {
                a.sent = 0;
                send(side, 0);
            }
        }
    }

    bool On() const { return sides[0].on || sides[1].on; }
};

constexpr int kShakeHolds = 150; // ms: a pad told nothing for so long, the game being stuck, stops by itself
} // namespace slugqol
