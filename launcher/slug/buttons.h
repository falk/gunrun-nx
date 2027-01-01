// SPDX-License-Identifier: GPL-3.0-only
// The buttons of the eight games. 1 to 5 and X have the four of the Neo Geo. 6 and XX have more moves, so each has a
// table of its own, and the table every game shares has those moves after the common ones. The usual buttons of a move
// are the same in every game that has it.
#pragma once
#include "../port/bindings.h"
#include <cstring>
#include <string>
#include <vector>

namespace slug {
using recomp::BindAction;
using recomp::BindTable;

inline BindAction Move(const char *name, const char *title, SDL_Scancode one, SDL_Scancode two, recomp::PadInput pad) {
    return {name, title, {one, two, SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UNKNOWN}, {pad, pad, pad, pad}};
}
inline recomp::PadInput Pad(int button) { return {button, -1}; }

// One of 1 to 5's actions, as it is there
inline BindAction Common(const char *name) {
    const BindTable &four = port::MakeBoundTable(2, "Shoot|Jump|Grenade|D").table;
    return four.actions[recomp::ActionNamed(four, name)];
}

inline std::vector<BindAction> CommonMoves() {
    std::vector<BindAction> all;
    for (const char *name : {"up", "down", "left", "right", "b1", "b2", "b3", "start", "coin"}) all.push_back(Common(name));
    return all;
}

// The moves only 6 or XX have. `marked`: the title in the table of every game
struct Extra {
    const char *action, *title, *marked;
    SDL_Scancode one, two;
    recomp::PadInput pad;
    const char *six, *xx; // the name in that game's settings.ini
};
inline const std::vector<Extra> &Extras() {
    static const std::vector<Extra> all = {
        {"weapon", "Change weapon", "Change weapon  (6 and XX)", SDL_SCANCODE_V, SDL_SCANCODE_K,
            Pad(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER), "b4", "b5"},
        {"slug", "Slug attack", "Slug attack  (only in 6)", SDL_SCANCODE_B, SDL_SCANCODE_L,
            Pad(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER), "b5", nullptr},
        {"special", "Special / Frontal attack", "Special / Frontal attack  (only in XX)", SDL_SCANCODE_B,
            SDL_SCANCODE_L, Pad(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER), nullptr, "b7"},
        {"action", "Special action", "Special action  (only in XX)", SDL_SCANCODE_N, SDL_SCANCODE_Y,
            Pad(SDL_GAMEPAD_BUTTON_NORTH), nullptr, "b4"},
        {"throw", "Throw weapon", "Throw weapon  (only in XX)", SDL_SCANCODE_M, SDL_SCANCODE_U,
            {-1, SDL_GAMEPAD_AXIS_LEFT_TRIGGER}, nullptr, "b6"},
        {"melee", "Special melee attack", "Special melee attack  (only in XX)", SDL_SCANCODE_COMMA, SDL_SCANCODE_I,
            {-1, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER}, nullptr, "b8"}};
    return all;
}

inline const BindTable &SharedTable() {
    static std::vector<BindAction> all;
    if (all.empty()) {
        all = CommonMoves();
        all.push_back(Common("b4"));
        all.back().title = "D  (1 to 5 and X)";
        for (const Extra &extra : Extras())
            all.push_back(Move(extra.action, extra.marked, extra.one, extra.two, extra.pad));
        const BindTable &four = port::MakeBoundTable(2, "Shoot|Jump|Grenade|D").table;
        for (int i = recomp::ActionNamed(four, "coin") + 1; i < four.count; i++) {
            all.push_back(four.actions[i]);
            const std::string name = four.actions[i].name;
            if (name == "rewind") all.back().title = "Rewind (hold), if on under Training  (not in XX)";
            if (name == "fast_forward") all.back().title = "Fast forward (hold), if on under Training";
            if (name == "point_back") all.back().title = "Back to the practice point, if on under Training  (not in XX)";
            if (name == "point_set") all.back().title = "Set the practice point, if on under Training  (not in XX)";
            if (name == "point_replay") all.back().title = "Replay the last attempt, if on under Training  (not in XX)";
            if (name == "rapid") all.back().title = "Rapid shot (hold)  (1 to 5 and X)";
            if (name == "state_save") all.back().title = "Save state  (not in XX)";
            if (name == "state_load") all.back().title = "Load state  (not in XX)";
            if (name == "state_slot_prev") all.back().title = "Save-state slot before  (not in XX)";
            if (name == "state_slot_next") all.back().title = "Save-state slot after  (not in XX)";
            if (name == "slower") all.back().title = "Slower  (3, 4 and 5)";
            if (name == "faster") all.back().title = "Faster  (3, 4 and 5)";
            if (name == "run_record") all.back().title = "Record a run, with Shift: play it  (not in XX)";
            if (name == "screenshot") all.back().title = "Screenshot, with Alt: video";
            if (name == "test") all.back().title = "Test button  (not in XX)";
            if (name == "service") all.back().title = "Service button  (not in XX)";
            if (name == "debug_menu") all.back().title = "Debug menu, if on under Training  (not in 1)";
            if (name == "quit") all.back().title = "Quit to launcher  (not in XX)";
        }
    }
    static const BindTable table = {all.data(), static_cast<int>(all.size()), 2};
    return table;
}

inline BindTable OwnTable(bool xx) {
    static std::vector<BindAction> tables[2];
    std::vector<BindAction> &all = tables[xx];
    if (all.empty()) {
        all = CommonMoves();
        for (const Extra &extra : Extras())
            if (const char *name = xx ? extra.xx : extra.six) all.push_back(Move(name, extra.title, extra.one, extra.two, extra.pad));
        // 6 has some of the tools. Its shoulders are moves, so two of them are elsewhere.
        for (const char *tool : {"rewind", "point_back", "point_set", "point_replay", "fast_forward", "state_save", "state_load",
                 "state_slot_prev", "state_slot_next", "pause", "step", "run_record", "screenshot", "test", "service", "debug_menu", "quit"}) {
            const std::string name = tool; // (XX has five of them)
            if (!xx || name == "fast_forward" || name == "pause" || name == "step" || name == "screenshot" || name == "debug_menu") all.push_back(Common(tool));
        }
        for (BindAction &one : all)
            for (recomp::PadInput &pad : one.pad) {
                if (!std::strcmp(one.name, "point_back")) pad = Pad(SDL_GAMEPAD_BUTTON_LEFT_STICK);
                if (!std::strcmp(one.name, "point_set")) pad = {-1, SDL_GAMEPAD_AXIS_LEFT_TRIGGER};
            }
    }
    return {all.data(), static_cast<int>(all.size()), 2};
}
} // namespace slug
