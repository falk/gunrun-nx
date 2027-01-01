// SPDX-License-Identifier: GPL-3.0-only
// Metal Slug XX's settings: the launcher's (settings.ini) and the game's own (options.txt), and how one becomes the
// other. For the PC (goxx.h) and the Android app (msxx/android/xxcopy.cpp).
#pragma once
#include "../../shared/slug_crt.h"
#include "../../shared/slug_training_list.h"
#include "xx/xxlaunch.h"
#include <cctype>

namespace double_x {
// One setting: its name in the launcher, its name in the game, and the game's choice for each choice of the launcher.
struct Same {
    const char *ours, *its;
    std::vector<int> to;
};

inline const std::vector<Same> &Table() {
    static const std::vector<Same> t = {{"xx_difficulty", "start_difficulty", {0, 1, 2}},
        {"xx_lives", "lives", {0, 1, 2, 3, 4, 5, 6, 7, 8, 9}}, {"blood", "blood_white", {0, 1}},
        {"play_time", "play_time", {0, 1, 2, 3}}, {"continues", "no_continue", {0, 1}},
        {"xx_language", "user_language", {0, 1, 2, 3, 4, 5, 6, 7}}, {"boot", "skip_logos", {0, 1}},
        {"shape", "widescreen", {0, 1, 2}}, {"area", "play_area", {0, 1}}, {"picture", "present_letterbox", {0, 1}},
        {"integer_scale", "present_integer_lines", {0, 1}}, {"input_lag", "input_lag", {0, 1}}, {"hdr", "hdr", {0, 1, 2}},
        {"vsync", "screen_vsync", {0, 1}}, {"fps60", "fps60", {0, 1}}, {"volume", "audio_volume", {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10}},
        {"music_volume", "music_volume", {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10}}, {"effects_volume", "effects_volume", {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10}},
        {"screen_flashes", "screen_flashes", {0, 1}}, {"boss_health", "boss_health", {0, 1}},
        {"sound_filter", "audio_filter_hz", {0, 1, 2}}, {"custom_soundtrack", "custom_soundtrack", {0, 1, 2}}, {"mute_unfocused", "audio_mute_unfocused", {0, 1}},
        {"rapid_fire", "rapid_fire", {0, 1}}, {"xx_frontal", "frontal_attack", {0, 1}}, {"xx_rumble", "input_rumble", {0, 1}},
        {"pause_unfocused", "pause_unfocused", {1, 0}}, {"esc_quits", "esc_quits", {0, 1}}};
    return t;
}

inline const metalslugxx::Row *RowOf(const std::string &name) {
    for (const auto &row : metalslugxx::Rows())
        if (name == row.setting) return &row;
    return nullptr;
}

// The rows of the game's own Training and Cheats tabs, by the game's names for them.
inline const std::vector<recomp::FeatureInfo> &Training() {
    static const std::vector<recomp::FeatureInfo> list = [] {
        std::vector<recomp::FeatureInfo> all;
        for (const metalslugxx::Row &row : metalslugxx::Rows())
            all.push_back({row.setting, row.shown.section, row.shown.name, row.shown.words, 0,
                row.values == metalslugxx::kSwitch ? std::vector<std::string>() : row.shown.choices});
        return slug::TrainingRows(all);
    }();
    return list;
}

inline int At(const recomp::Ini &ini, const std::vector<recomp::FeatureInfo> &settings, const char *name) {
    for (size_t i = 0; i < settings.size(); i++)
        if (settings[i].name == name) return recomp::FeatureValues(ini, settings)[i];
    return 0;
}

// Writes the launcher's settings into the game's options.
inline void Give(
    const recomp::Ini &ini, const std::vector<recomp::FeatureInfo> &settings, metalslugxx::Options &options, bool on_crt) {
    for (const Same &same : Table()) {
        const int crt = on_crt ? slug::CrtLocked(same.ours, true) : -1;
        const int choice = crt >= 0 ? crt : At(ini, settings, same.ours);
        xxlaunch::Choose(
            options, *RowOf(same.its), choice >= 0 && choice < static_cast<int>(same.to.size()) ? same.to[choice] : 0);
    }
    // One that settings.ini doesn't have yet stays as the game's menu left it.
    for (const recomp::FeatureInfo &row : Training())
        if (ini.has("features", row.name))
            xxlaunch::Choose(options, *RowOf(row.name), At(ini, settings, row.name.c_str()));
}

// Writes the settings that were changed in the game back into settings.ini.
inline void Take(
    recomp::Ini &ini, const std::vector<recomp::FeatureInfo> &settings, const metalslugxx::Options &options, bool on_crt) {
    for (const Same &same : Table()) {
        if (on_crt && slug::CrtLocked(same.ours, true) != -1) continue; // (the player's own choice stays)
        const int its = xxlaunch::Chosen(options, *RowOf(same.its)), now = At(ini, settings, same.ours);
        if ((now >= 0 && now < static_cast<int>(same.to.size()) ? same.to[now] : 0) == its) continue;
        for (size_t choice = 0; choice < same.to.size(); choice++)
            if (same.to[choice] == its) {
                for (size_t i = 0; i < settings.size(); i++)
                    if (settings[i].name == same.ours) recomp::SetFeature(ini, settings, i, static_cast<int>(choice));
                break;
            }
    }
    for (size_t i = 0; i < settings.size(); i++)
        if (settings[i].flags & recomp::kFeatureOwn)
            if (const int its = xxlaunch::Chosen(options, *RowOf(settings[i].name));
                its != recomp::FeatureValues(ini, settings)[i])
                recomp::SetFeature(ini, settings, i, its);
}

// The buttons: the name in settings.ini, the usual gamepad button, the usual key of player 1, the name in the game's
// metalslugxx.ini.
inline const char *const kButtons[][4] = {{"up", "dpup", "Up", "DpadUp"}, {"down", "dpdown", "Down", "DpadDown"},
    {"left", "dpleft", "Left", "DpadLeft"}, {"right", "dpright", "Right", "DpadRight"}, {"b1", "x", "Z", "ButtonX"},
    {"b2", "a", "X", "ButtonA"}, {"b3", "b", "C", "ButtonB"}, {"b4", "y", "N", "ButtonY"},
    {"b5", "rightshoulder", "V", "RightShoulder"}, {"b6", "lefttrigger", "M", "LeftTrigger"},
    {"b7", "leftshoulder", "B", "LeftShoulder"}, {"b8", "righttrigger", ",", "RightTrigger"},
    {"start", "start", "1", "Start"}, {"coin", "back", "5", "Back"}};

// Writes the gamepad buttons into the game's options, if they aren't the usual ones, and which gamepad belongs to which
// player (the [controllers] part of settings.ini).
inline void GivePads(const recomp::Ini &ini, metalslugxx::Options &options) {
    for (int player = 0; player < 2; player++) {
        const std::string number(1, static_cast<char>('1' + player));
        std::string line;
        bool changed = false;
        for (const auto &button : kButtons) {
            std::string name = ini.get("gamepad" + number, button[0]);
            if (name.empty()) name = button[1];
            changed = changed || name != button[1];
            line += (line.empty() ? "" : ",") + std::string(button[0]) + ":" + name;
        }
        if (changed)
            options["pad" + number] = line;
        else
            options.erase("pad" + number);
        // The keys go into metalslugxx.ini instead (GiveKeys).
        options.erase("key" + number);
    }
    std::string owners, line, section;
    std::ifstream file(ini.path());
    while (std::getline(file, line)) {
        while (!line.empty() && isspace(static_cast<unsigned char>(line.back()))) line.pop_back();
        if (!line.empty() && line[0] == '[') {
            section = line;
            continue;
        }
        const size_t at = line.find('=');
        if (section != "[controllers]" || at == std::string::npos) continue;
        std::string owner;
        for (char c : line)
            if (!isspace(static_cast<unsigned char>(c))) owner += c;
        if (owner.size() < 100 && owner.find(',') == std::string::npos && owner.find("=auto") == std::string::npos)
            owners += (owners.empty() ? "" : ",") + owner;
    }
    if (owners.empty())
        options.erase("pad_players");
    else
        options["pad_players"] = owners;
}

// Writes the buttons that were changed with "Set up buttons" in the game back into settings.ini.
inline void TakePads(recomp::Ini &ini, const metalslugxx::Options &given, const metalslugxx::Options &now) {
    for (const std::string kind : {"pad", "key"})
        for (int player = 0; player < 2; player++) {
            const std::string name = kind + static_cast<char>('1' + player);
            const auto at = now.find(name), before = given.find(name);
            if (at == now.end() || (before != given.end() && before->second == at->second)) continue;
            const std::string &line = at->second;
            for (size_t from = 0; from < line.size();) {
                const size_t end = std::min(line.find(',', from), line.size()), colon = line.find(':', from);
                if (colon < end)
                    for (const auto &button : kButtons)
                        if (line.compare(from, colon - from, button[0]) == 0)
                            ini.set((kind == "pad" ? "gamepad" : "keyboard") +
                                    std::string(1, static_cast<char>('1' + player)),
                                button[0],
                                line.compare(colon + 1, end - colon - 1, "Comma") == 0
                                    ? ","
                                    : line.substr(colon + 1, end - colon - 1));
                from = end + 1;
            }
        }
}
} // namespace double_x
