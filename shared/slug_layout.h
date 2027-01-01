// Where every option is, the same in the launcher and in the menus of all the games: its tab, its place there, and
// whether it is on the tab itself or under Advanced. By the rows' titles; the keys in the settings files don't change.
#pragma once
#include "slug_names.h"
#include <algorithm>
#include <functional>
#include <iterator>
#include <string>
#include <vector>

namespace slug {
struct Spot {
    const char *title, *tab;
    bool more; // Under Advanced
};

constexpr const char *kAdvanced = "Advanced", *kPick = "Pick a mission";
constexpr const char *kAdvancedWords = "Options you'll rarely need.";
constexpr const char *kTabOrder[] = {"Play", "Game", "Display", "Audio", "Controls", "System", "Training", "Cheats"};
constexpr Spot kSpots[] = {
    {kPick, "Play", false}, {"Score attack", "Play", false}, {"Speedrun", "Play", false}, {"Boss Rush", "Play", false},
    // The page Pick a mission
    {SLUG_MISSION, kPick, false}, {SLUG_PART, kPick, false}, {"Mode", kPick, false}, {SLUG_START, kPick, false},

    {"Difficulty", "Game", false}, {"Lives", "Game", false}, {"Continues", "Game", false}, {"Speed", "Game", false},
    {"Blood", "Game", false}, {"Vulcan Fix", "Game", false},
    {"Time limit", "Game", true}, {"Free play", "Game", true}, {"Machine", "Game", true}, {"Game language", "Game", true},
    {"Straight to the title", "Game", true}, {"Countdown after the menu", "Game", true}, {"Demo sound", "Game", true},
    {"How to Play", "Game", true}, {"Show level", "Game", true}, {"Show credits", "Game", true},

    {"Preset", "Display", false}, {"Screen shape", "Display", false}, {"Play area", "Display", false},
    {"Full screen", "Display", false}, {"Shader", "Display", false}, {"60fps", "Display", false},
    {"Boss health bar", "Display", false}, {"Screen flashes", "Display", false},
    {SLUG_SIZE, "Display", true}, {SLUG_OVERSCAN, "Display", true}, {"Border", "Display", true},
    {"Shader settings", "Display", true}, {"Shader list", "Display", true}, {"HDR", "Display", true},
    {"HDR settings", "Display", true}, {"Brighter picture", "Display", true}, {"Arcade black bars", "Display", true},
    {"V-Sync", "Display", true}, {"Graphics driver", "Display", true}, {"FPS counter", "Display", true},
    {"Input lag readout", "Display", true}, {"Overlay opacity", "Display", true},
    {"CRT output (experimental)", "Display", true}, {"CRT type", "Display", true}, {"CRT screen", "Display", true},

    {"Volume", "Audio", false}, {"Music volume", "Audio", false}, {"Effects volume", "Audio", false},
    {"Custom soundtrack", "Audio", false}, {"Sound filter", "Audio", true}, {"Mute in the background", "Audio", true},

    {"Set up buttons", "Controls", false}, {"Rapid fire", "Controls", false}, {"Slug attack", "Controls", false}, {"Controller rumble", "Controls", false},
    {SLUG_LESS_LAG, "Controls", true}, {SLUG_AHEAD, "Controls", true}, {SLUG_EARLY, "Controls", true},
    {SLUG_SOONER, "Controls", true}, {SLUG_LATER, "Controls", true}, {"Frontal attack", "Controls", true},
    {"Reset buttons", "Controls", true},

    {"Autosave", "System", false}, {"Pause when you switch away", "System", false},
    {"Esc closes the game", "System", true}, {"Insert coin", "System", true}, {"Test menu", "System", true},

    {"Practice point", "Training", false}, {"Rewind", "Training", false}, {"Fast forward", "Training", false},
    {"Input display", "Training", false}, {"Show hit boxes", "Training", false}, {"Hit boxes", "Training", false},
    {"Frame advance", "Training", true}, {"Countdown after rewind", "Training", true},
    {"Sound in fast forward and rewind", "Training", true}, {"Sound while fast forwarding", "Training", true},
    {"Debug", "Training", true},
};
constexpr int kSpotCount = static_cast<int>(std::size(kSpots));

// Its place in the list, or kSpotCount
inline int SpotOf(const std::string &title) {
    return static_cast<int>(
        std::find_if(std::begin(kSpots), std::end(kSpots), [&](const Spot &spot) { return title == spot.title; }) -
        std::begin(kSpots));
}

// The tab a page of the hosts belongs to ("": one of its own, whose rows stay on it)
inline std::string TabOf(const std::string &page) {
    if (page == "Board") return "Game";
    if (page == "Picture") return "Display";
    if (page == "Sound") return "Audio";
    if (page == "Training mode") return "Training";
    if (page == SLUG_LESS_LAG) return "Controls";
    return std::find(std::begin(kTabOrder), std::end(kTabOrder), page) == std::end(kTabOrder) ? "" : page;
}

// A row that does nothing at the moment. value: another row's choice by its title, -1 when there is no such row
inline bool Idle(const std::string &title, const std::function<int(const char *)> &value) {
    if (title == "Insert coin") return value("Free play") == 0;
    if (title == SLUG_OVERSCAN) return value("Screen shape") >= 0 && value("Screen shape") != 2;
    if (title == "HDR settings") return value("HDR") == 0;
    if (title == "Countdown after rewind") return value("Rewind") == 0;
    if (title == "Sound while fast forwarding") return value("Fast forward") == 0;
    if (title == "Sound in fast forward and rewind") return value("Fast forward") == 0 && value("Rewind") == 0;
    if (title == "CRT type" || title == "CRT screen") return value("CRT output (experimental)") == 0;
    return false;
}

// Fast forward and its speed are one row: Off, then the speeds, slowest first. speeds: the speed row's own choices.
// to[n]: what the choice n + 1 is there
inline std::vector<std::string> FastChoices(const std::vector<std::string> &speeds, std::vector<int> &to) {
    to.clear();
    for (size_t i = 0; i < speeds.size(); i++) to.push_back(static_cast<int>(i));
    const auto fast = [&](int i) {
        const char c = speeds[static_cast<size_t>(i)][0];
        return c >= '0' && c <= '9' ? c - '0' : 99;
    };
    std::stable_sort(to.begin(), to.end(), [&](int a, int b) { return fast(a) < fast(b); });
    std::vector<std::string> names = {"Off"};
    for (int i : to) names.push_back(speeds[static_cast<size_t>(i)]);
    return names;
}
} // namespace slug
