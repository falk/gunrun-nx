// What a boss's health bar and a Boss Rush see in the work RAM of 1, 2, 2 Turbo, X, 3, 4 and 5. Read only.
#pragma once
#include "slug_boss.h"
#include "slug_qol_watch.h"

#include <algorithm>

namespace slugboss {
// Where a game keeps its objects (+0: what one does now, its step in the game's program) and a boss's health in them:
// a word that a hit makes smaller and that ends at 0, never below. As it is set, it comes from a table by the
// difficulty and by one or two players
struct Objects {
    char game;
    uint32_t first, size, end, health;
    uint32_t guard; // While nothing can hurt it, these bits of this byte are on
    uint8_t guardBits;
    // What the game itself notes with the last hit on a mission's boss: these bits of this byte all go off (they are on
    // while the mission is played), or in 2 and X they go on
    uint32_t won;
    uint8_t wonBits;
    bool goesOn;
};

// The steps a mission's boss has from when he can be hit until he is beaten. Where there are two of them, or he has
// parts that must all go, all have their steps in here, and the bar shows them together. A mission with more than one
// row: one after the other, each with a bar of its own
struct Boss {
    char game;
    int mission; // From 1
    const char *name;
    uint32_t from, to;
    uint32_t over = 0; // The game notes the last hit only when he has blown up: the steps from `to` to here say it before
    uint32_t rest = 0; // He goes when less than this word in him is left, not at 0
    uint32_t turn = 0; // This byte in him counts how often his health has been filled up again, three times in all
};

inline const Objects *ObjectsOf(char game) {
    static const Objects all[] = {
        {'1', 0x100800, 0xA0, 0x106E00, 0x66, 0x13, 0, 0x106ED3, 0xFF, false},
        {'2', 0x1015E4, 0xA8, 0x105AE4, 0x4E, 0x14, 0x40, 0x10C322, 0xFF, true},
        {'X', 0x101624, 0xB0, 0x1063D4, 0x4E, 0x5F, 0x40, 0x10C300, 0xFF, true},
        {'3', 0x10002C, 0xB0, 0x10540C, 0x4E, 0x5B, 0x40, 0x10ED7D, 0x10, false},
        {'4', 0x10005C, 0xB0, 0x105BCC, 0x4E, 0x5B, 0x40, 0x10ED61, 0x10, false},
        {'5', 0x10000C, 0xC4, 0x104C9C, 0x54, 0x61, 0x40, 0x10D683, 0x10, false},
    };
    for (const Objects &one : all)
        if (one.game == game) return &one;
    return nullptr;
}

constexpr Boss kBosses[] = {
    // 2 is Turbo's too. More than one: in 2 and X, Mission 6, the saucer, then the one under the mothership; in 3, Mission 2, two forms; in 4, Mission 2, the
    // tower's five storeys, and Mission 6, his two vehicles, then the machine (its last hit in a row of its own, as in 5)
    {'1', 1, "Tetsuyuki", 0x751EC, 0x7524A}, {'1', 2, "Hairbuster Riberts", 0x6F31E, 0x6F9CC}, {'1', 3, "Tani Oh", 0x819E0, 0x81BFE}, {'1', 4, "Shoe & Karn", 0x713A2, 0x71584},
    {'1', 5, "Iron Nokana", 0x730BC, 0x7340A}, {'1', 6, "Hi-Do", 0x404EE, 0x40BE8},
    {'2', 1, "The Keesi II", 0x9F46C, 0x9F646}, {'2', 2, "Aeshi Nero", 0x20A58, 0x2135E}, {'2', 3, "Dragon Nosuke", 0xAEF34, 0xAF592}, {'2', 4, "Big Shiee", 0x15A48, 0x15D0C},
    {'2', 5, "Hozmi", 0x231AE, 0x237D0}, {'2', 6, "Dai-Manji", 0xA2EA6, 0xA30C0},
    {'2', 6, "Rugname", 0xA30C0, 0xA30E0, 0xA3180},
    {'X', 1, "Iron Nokana MK II", 0xD5AD4, 0xD5E5C}, {'X', 2, "Aeshi Nero", 0x26354, 0x26C62}, {'X', 3, "Dragon Nosuke", 0x4A380, 0x4A9D4}, {'X', 4, "Big Shiee", 0x22872, 0x22B36},
    {'X', 5, "Hozmi", 0xA0C9A, 0xA12C6}, {'X', 6, "Dai-Manji", 0x41578, 0x417EA},
    {'X', 6, "Rugname", 0x417EA, 0x4180A, 0x418D0},
    {'3', 1, "Huge Hermit", 0xA4FD8, 0xA54DA}, {'3', 2, "Monoeyes", 0xA7D44, 0xA847E}, {'3', 2, "Monoeye UFO", 0xE1E72, 0xE2122}, {'3', 3, "Jupiter King", 0x451C6, 0x45960},
    {'3', 4, "Sol Dae Rokker", 0x73A1C, 0x746F2}, {'3', 5, "Rootmars", 0x9F4A2, 0x9F6EA},
    {'4', 1, "Brave Guerrier", 0x16502, 0x16676, 0x166EC}, {'4', 2, "Toschka Dalanue", 0x6DD3A, 0x6DE70, 0, 0x92}, {'4', 2, "Toschka Dalanue", 0x6DFC2, 0x6E0FA, 0, 0x92},
    {'4', 2, "Toschka Dalanue", 0x6E2BC, 0x6E3A8, 0, 0x92}, {'4', 2, "Toschka Dalanue", 0x6E4C4, 0x6E5C6, 0, 0x92}, {'4', 2, "Toschka Dalanue", 0x6E812, 0x6E9AA, 0, 0x92},
    {'4', 3, "The Iron", 0x6B350, 0x6BA20}, {'4', 4, "Big John", 0x11056, 0x11060}, {'4', 5, "Sea Satan", 0x13B80, 0x13DF2, 0, 0, 0x96},
    {'4', 6, "Doctor", 0x70AB2, 0x70F00}, {'4', 6, "Doctor", 0x73246, 0x73246, 0x73350}, {'4', 6, "Doctor", 0x71D6A, 0x74000},
    {'5', 1, "Metal Rear", 0x59ED6, 0x5A880}, {'5', 2, "Shooting Ray", 0x5E0C0, 0x5E100}, {'5', 2, "Shooting Ray", 0x60980, 0x60980, 0x60B20},
    {'5', 3, "Screamer", 0x53102, 0x53A00}, {'5', 4, "Sand Marine", 0x55BB0, 0x5664A}, {'5', 5, "Avatar of Evil", 0x50CF6, 0x511C2},
};

inline std::vector<std::string> BossNames(char game) {
    std::vector<std::string> names;
    int before = 0;
    for (const Boss &boss : kBosses)
        if (boss.game == game) AddName(names, before, boss.mission, boss.name);
    return names;
}

// One a game, Step after each frame, Lost when the place has changed by itself (a save loaded, a rewind)
class Fight {
public:
    void Lost() { on = beaten = false, lost = true; }

    int Mission() const { return mission; } // Of the last Step, from 1; 0: none

    Look Step(const slugqol::Facts &facts, const uint8_t *ram) {
        using slugqol::Byte;
        const Objects *objects = ObjectsOf(facts.game);
        const uint32_t n = facts.missionWord ? slugqol::Word(ram, facts.mission) : Byte(ram, facts.mission);
        const int now = objects && slugqol::InGame(ram) && n < static_cast<uint32_t>(facts.missions) ? static_cast<int>(n) + 1 : 0;
        if (now != mission) *this = Fight(), mission = now;
        Look look;
        look.beaten = beaten;
        if (!now || beaten) return look;
        int health = 0;
        bool here = false, found = false, over = ((Byte(ram, objects->won) & objects->wonBits) != 0) == objects->goesOn;
        for (uint32_t at = objects->first; at + objects->size <= objects->end; at += objects->size) {
            const uint32_t step = slugqol::Long(ram, at);
            for (const Boss &boss : kBosses) {
                if (boss.game != facts.game || boss.mission != now || step < boss.from || step >= (boss.over ? boss.over : boss.to)) continue;
                int left = static_cast<int16_t>(slugqol::Word(ram, at + objects->health));
                if (step >= boss.to) over = true;
                if (step >= boss.to || left == 0x7FFF) break; // (0x7FFF: not set yet)
                left = std::max(0, left), found = true, name = boss.name;
                here |= left > 0 && !(Byte(ram, at + objects->guard) & objects->guardBits);
                if (boss.rest) left = std::max(0, left - static_cast<int>(slugqol::Word(ram, at + boss.rest)));
                if (boss.turn) once = std::max(once, left), left += once * std::max(0, 3 - static_cast<int>(Byte(ram, at + boss.turn)));
                health += left;
                break;
            }
        }
        if (over) {
            look.beaten = beaten = on;
            return look;
        }
        if (!on && !here) return look;
        if (!found) health = last; // (between two forms, or in a step that is not in the table)
        // More than before: his next form, or one more part of him, and a new bar. (A few points put back so that he stays
        // until his time is up are not)
        if (!on || health > last + 100) full = lost ? std::max(full, health) : health;
        on = true, lost = false, last = health;
        look.fight = true, look.health = health, look.full = full, look.name = name;
        return look;
    }

private:
    int mission = 0, last = 0, full = 0, once = 0;
    const char *name = "";
    bool on = false, beaten = false, lost = false;
};
} // namespace slugboss
