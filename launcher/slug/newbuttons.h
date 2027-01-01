// SPDX-License-Identifier: GPL-3.0-only
// The settings.ini of a game from before player 2 had usual keys, and before all the moves of 6 and XX had a button of
// their own on the Controllers page. slug-go has no SDL, so the names are written out here; the buttons are those of
// buttons.h.
#pragma once
#include <string>
#include <vector>

namespace slug {
// A button that is still the usual one of then becomes the usual one of now, everything the player chose stays. Done
// once: the file says so afterwards. true: something was written.
template <typename Ini> bool NewButtons(const std::string &id, Ini &ini) {
    const bool xx = id == "mslugxx", six = id == "mslug6";
    // Select was Coin until it opened the menu. Who plays with coins and never chose a button for them keeps it.
    bool coins = false;
    if (!xx && ini.get("features", "coins") == "1")
        for (const char *pad : {"gamepad1", "gamepad2"})
            if (!ini.has(pad, "coin")) {
                ini.set(pad, "coin", "back");
                coins = true;
            }
    if (ini.get("buttons", "usual") == "2") return coins;
    ini.set("buttons", "usual", "2");
    struct Move {
        const char *name, *pad, *key, *second;
    };
    static const char *const all[] = {"up", "down", "left", "right", "b1", "b2", "b3", "b4", "b5", "b6", "b7", "b8",
        "start", "coin", "rewind", "point_back", "point_set", "fast_forward", "point_replay", "rapid", "state_save",
        "state_load", "state_slot_prev", "state_slot_next", "quit"};
    // Player 2 had no keys until some were chosen: with none at all, the usual ones are new to them.
    bool second = true;
    for (const char *name : all) {
        const std::string key = ini.get("keyboard2", name);
        second = second && (key.empty() || key == "none");
    }
    // Rapid shot was on S, which is player 2's Down now. (The launcher leaves out a button that is the usual one.)
    const std::string rapid = ini.get("keyboard1", "rapid");
    if (second && (rapid == "S" || (rapid.empty() && !xx && !six))) {
        bool free = true;
        for (const char *name : all) free = free && ini.get("keyboard1", name) != "F";
        ini.set("keyboard1", "rapid", free ? "F" : "none");
    }
    // With keys of their own, a move that isn't in the file has none, and Rapid shot stays where it was.
    if (!second) {
        for (const char *name : {"up", "down", "left", "right", "b1", "b2", "b3", "b4", "start", "coin"})
            if (!ini.has("keyboard2", name) && (std::string(name) != "b4" || (!xx && !six)))
                ini.set("keyboard2", name, "none");
        if (rapid.empty() && !xx && !six) ini.set("keyboard1", "rapid", "S");
    }
    std::vector<Move> moves;
    if (xx)
        moves = {{"b4", "y", "N", "Y"}, {"b5", "rightshoulder", "V", "K"}, {"b6", "lefttrigger", "M", "U"},
            {"b7", "leftshoulder", "B", "L"}, {"b8", "righttrigger", ",", "I"}};
    else if (six)
        moves = {{"b4", "rightshoulder", "V", "K"}, {"b5", "leftshoulder", "B", "L"}};
    for (const std::string player : {"1", "2"})
        for (const std::string kind : {"gamepad", "keyboard"}) {
            const std::string section = kind + player;
            const bool pad = kind == "gamepad";
            const std::string b4 = ini.get(section, "b4"), b5 = ini.get(section, "b5");
            // 6: Change weapon was on Y and the Slug attack on the right shoulder. XX: its fourth key was V.
            const bool old = xx ? !pad && !ini.has(section, "b5") && b4 == "V"
                                : pad && (b4.empty() || b4 == "y") && (b5.empty() || b5 == "rightshoulder");
            for (const Move &move : moves) {
                const std::string name = move.name;
                const bool again = old && (name == "b4" || (!xx && name == "b5"));
                if (ini.has(section, name) && !again) continue;
                std::string button = pad ? move.pad : move.key;
                // Another move has it: then none.
                for (const char *other : {"up", "down", "left", "right", "b1", "b2", "b3", "b4", "b5", "b6", "b7", "b8",
                         "start", "coin"})
                    for (const std::string who : {"1", "2"})
                        if ((!pad || who == player) && (name != other || who != player) &&
                            !(old && (std::string(other) == "b4" || (!xx && std::string(other) == "b5"))) &&
                            ini.get(kind + who, other) == button)
                            button = "none";
                if (!pad && player == "2") button = "none";
                ini.set(section, name, button);
            }
        }
    if (!second) return true;
    // Player 2's keys, but for those that are player 1's already.
    const std::vector<Move> usual = {{"up", "", "", "W"}, {"down", "", "", "S"}, {"left", "", "", "A"},
        {"right", "", "", "D"}, {"b1", "", "", "G"}, {"b2", "", "", "H"}, {"b3", "", "", "J"}, {"start", "", "", "2"},
        {"coin", "", "", "6"}};
    if (moves.empty()) moves = {{"b4", "", "", "K"}};
    moves.insert(moves.begin(), usual.begin(), usual.end());
    for (const Move &move : moves) {
        std::string key = move.second;
        for (const char *name : all)
            if (ini.get("keyboard1", name) == move.second) key = "none";
        ini.set("keyboard2", move.name, key);
    }
    return true;
}

// The hotkeys had fixed keys until they got rows of their own on the Controllers page, and the file said "none" for the
// save states'. Once: each gets the key it had, unless something else is on that key.
template <typename Ini> bool HotKeys(Ini &ini) {
    if (ini.get("buttons", "hotkeys") == "1") return false;
    ini.set("buttons", "hotkeys", "1");
    static const char *const hot[][2] = {{"state_save", "F5"}, {"state_load", "F9"}, {"state_slot_prev", "F6"},
        {"state_slot_next", "F7"}, {"pause", "P"}, {"step", "O"}, {"slower", "-"}, {"faster", "="}, {"run_record", "F8"},
        {"screenshot", "F12"}, {"test", "F2"}, {"service", "F3"}};
    static const char *const all[] = {"up", "down", "left", "right", "b1", "b2", "b3", "b4", "b5", "b6", "b7", "b8",
        "start", "coin", "rewind", "point_back", "point_set", "fast_forward", "point_replay", "rapid", "state_save",
        "state_load", "state_slot_prev", "state_slot_next", "quit"};
    for (const auto &one : hot) {
        const std::string now = ini.get("keyboard1", one[0]);
        if (!now.empty() && now != "none") continue; // (the player's own)
        bool free = true;
        for (const char *name : all)
            for (const char *who : {"keyboard1", "keyboard2"}) free = free && ini.get(who, name) != one[1];
        ini.set("keyboard1", one[0], free ? one[1] : "none");
    }
    return true;
}
} // namespace slug
