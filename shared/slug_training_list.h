// The rows of the menu's Training and Cheats tabs and the Debug page for the launcher's Game settings, from the game's own list of them.
// Mission and Start from stay in the menu: kept there, every new game would start in the middle (the launcher has Pick a
// mission). So do the hit boxes' colors.
#pragma once
#include "settings.h"
#include "slug_names.h"
#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

namespace slug {
// all: any of the game's settings, in the menu's order. Only this game's, never the global settings' (kFeatureOwn)
inline std::vector<recomp::FeatureInfo> TrainingRows(const std::vector<recomp::FeatureInfo> &all) {
    static const char *const order[] = {SLUG_TRAINING_ORDER};
    const auto place = [](const recomp::FeatureInfo &row) {
        return row.category == "Debug" ? std::size(order) + 2
            : row.category == "Cheats"
            ? std::size(order) + 1
            : static_cast<size_t>(std::find(std::begin(order), std::end(order), row.title) - std::begin(order));
    };
    std::vector<recomp::FeatureInfo> rows;
    for (recomp::FeatureInfo row : all) {
        if (row.category == "Training mode") row.category = "Training";
        if (row.name == "hit_boxes") {
            row.category = "Training";
            row.description = row.description.substr(0, row.description.find(" You can change the color"));
        }
        if (row.category != "Training" && row.category != "Cheats" && row.category != "Debug") continue;
        if (row.title == SLUG_MISSION || row.title == SLUG_PART) continue;
        row.flags = recomp::kFeatureLauncher | recomp::kFeatureOwn;
        rows.push_back(row);
    }
    std::stable_sort(rows.begin(), rows.end(), [&](const auto &a, const auto &b) { return place(a) < place(b); });
    return rows;
}
} // namespace slug
