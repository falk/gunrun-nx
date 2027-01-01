// SPDX-License-Identifier: GPL-3.0-only
// What the Android app's first screen offers for each game (tools/android_rows.py): the PC launcher's rows with their
// tabs, places and words (slug_layout.h, slug_help.h), its missions (places.h) and bosses. Runs on a PC.
//
//     android_rows FOLDER > rows.txt       FOLDER: what each game's --list-features says, GAME.txt
//
// A line each, its parts separated by tabs:
//   game     id
//   row      name, tab, 1 under Advanced, 1 if each game has its own, title, words, choices, ids, numbered, joined
//            with, does nothing when (no tab: joined with another row, which shows both)
//   mission  where it is, its later parts
//   boss     the boss's number for --from (0: none)
//   bosses   a name for each mission
//   fr       a text and what it is in French
#define RECOMP_FRENCH // (only a phone has it: i18n.h)
#include "../lib/neogecomp/recomp-common/i18n.h"
#include "../launcher/recomp-common/settings.h"
#include "../launcher/slug/places.h"
#include "../shared/slug_boss_late.h"
#include "../shared/slug_boss_neo.h"
#include "../shared/slug_help.h"
#include "../shared/slug_layout.h"
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

using recomp::FeatureInfo;
using Texts = std::vector<std::string>;

// What a phone has no use for: a window, V-Sync, a CRT and a keyboard's hotkey
static const std::set<std::string> kNotHere = {"vsync", "crt_output", "crt_monitor", "crt_display", "esc_quits", "shader_driver"};

// What the games don't do on a phone yet: left out until they do
static const std::set<std::string> kNotYet = {"pause_unfocused", "mute_unfocused"};

static std::vector<std::string> said; // Every text the player reads, in its order

static std::string Say(const std::string &text) {
    if (!text.empty() && std::find(said.begin(), said.end(), text) == said.end()) said.push_back(text);
    return text;
}

template <class List> std::string Join(const List &list, char between = '|') {
    std::string all;
    bool first = true;
    for (const auto &one : list) {
        if (!first) all += between;
        all += one;
        first = false;
    }
    return all;
}

static size_t Find(const std::vector<FeatureInfo> &rows, const std::string &name) {
    return static_cast<size_t>(
        std::find_if(rows.begin(), rows.end(), [&](const FeatureInfo &row) { return row.name == name; }) - rows.begin());
}

// When slug::Idle says the row does nothing: "shape=0,1" or "rewind=0;fast_forward=0". Found by asking it for every
// choice of the rows it looks at
static std::string IdleWhen(const std::string &title, const std::vector<FeatureInfo> &rows) {
    Texts asked;
    const auto look = [&](const char *other) {
        if (std::find(asked.begin(), asked.end(), other) == asked.end()) asked.push_back(other);
        return 0;
    };
    slug::Idle(title, look);
    std::vector<const FeatureInfo *> others;
    for (const std::string &other : asked)
        for (const FeatureInfo &row : rows)
            if (row.title == other) others.push_back(&row);
    if (others.empty() || others.size() != asked.size()) return "";
    std::vector<std::set<int>> when(others.size());
    std::vector<int> now(others.size());
    const auto count = [](const FeatureInfo &row) { return static_cast<int>(std::max<size_t>(row.choices.size(), 2)); };
    for (;;) {
        const bool idle = slug::Idle(title, [&](const char *other) {
            for (size_t i = 0; i < others.size(); i++)
                if (others[i]->title == other) return now[i];
            return -1;
        });
        for (size_t i = 0; idle && i < others.size(); i++) when[i].insert(now[i]);
        size_t at = 0;
        while (at < now.size() && ++now[at] == count(*others[at])) now[at++] = 0;
        if (at == now.size()) break;
    }
    Texts all;
    for (size_t i = 0; i < others.size(); i++) {
        Texts values;
        for (int value : when[i]) values.push_back(std::to_string(value));
        all.push_back(others[i]->name + "=" + Join(values, ','));
    }
    return Join(all, ';');
}

static void Rows(const std::string &game, const std::string &folder) {
    std::ifstream file(folder + "/" + game + ".txt", std::ios::binary);
    std::stringstream text;
    text << file.rdbuf();
    std::vector<FeatureInfo> rows = recomp::ParseFeatureList(text.str());
    rows.erase(std::remove_if(rows.begin(), rows.end(), [](const FeatureInfo &row) { return kNotHere.count(row.name) || kNotYet.count(row.name); }),
        rows.end());
    if (rows.empty()) {
        fprintf(stderr, "no rows for %s\n", game.c_str());
        exit(1);
    }
    std::map<std::string, std::string> joined;
    std::map<std::string, Texts> shown;
    // As the launcher has them (feature_list in its app.cpp): one row for two settings
    if (const size_t size = Find(rows, "picture"), whole = Find(rows, "integer_scale");
        size < rows.size() && whole < rows.size()) {
        shown["picture"] = {SLUG_SIZE_NORMAL, SLUG_SIZE_STRETCH, SLUG_SIZE_WHOLE};
        joined["picture"] = "integer_scale";
        rows[whole].category = "";
    }
    if (const size_t fast = Find(rows, "fast_forward"), speed = Find(rows, "fast_forward_speed");
        fast < rows.size() && speed < rows.size()) {
        std::vector<int> to;
        shown["fast_forward"] = slug::FastChoices(rows[speed].choices, to);
        Texts numbers;
        for (int one : to) numbers.push_back(std::to_string(one));
        joined["fast_forward"] = "fast_forward_speed:" + Join(numbers, ',');
        rows[speed].category = "";
    }
    std::stable_sort(rows.begin(), rows.end(),
        [](const FeatureInfo &a, const FeatureInfo &b) { return slug::SpotOf(a.title) < slug::SpotOf(b.title); });
    for (const char *wanted : {"Game", "Display", "Audio", "Controls", "System", "Training", "Cheats", ""})
        for (const FeatureInfo &row : rows) {
            const int at = slug::SpotOf(row.title);
            std::string tab = row.category;
            bool more = false;
            if (!tab.empty() && tab != "Cheats") {
                // (Mode is on the page Pick a mission in the game's own menu: the launcher has it under Game, Advanced)
                more = at == slug::kSpotCount || slug::kSpots[at].more || slug::kSpots[at].tab == std::string(slug::kPick);
                tab = at < slug::kSpotCount ? slug::TabOf(slug::kSpots[at].tab) : slug::TabOf(tab);
                if (tab.empty() || tab == "Play") tab = row.category == "Debug" ? "Training" : "Game";
            }
            if (tab != wanted) continue;
            const Texts &choices = shown.count(row.name) ? shown[row.name] : row.choices;
            const std::string words = slug::HelpFor(row.title, row.description);
            if (!tab.empty()) {
                Say(row.title), Say(words);
                for (const std::string &choice : choices) Say(choice);
            }
            const Texts line = {"row", row.name, tab, more ? "1" : "0",
                row.flags & recomp::kFeatureOwn ? "1" : "0", row.title, words, Join(choices), Join(row.ids),
                Join(row.numbered), joined[row.name], IdleWhen(row.title, rows)};
            printf("%s\n", Join(line, '\t').c_str());
        }
}

static void Missions(const slug::Places &places) {
    for (size_t i = 0; i < places.missions.size(); i++)
        printf("mission\t%s\t%s\n", places.where[i], Join(places.missions[i]).c_str());
    printf("boss\t%d\n", places.boss);
    const std::string game = places.game;
    const Texts bosses = game == "mslugxx" ? slugboss::BossNames(slugboss::kXx)
        : game == "mslug6"                 ? slugboss::BossNames(slugboss::kSix)
        : game == "mslug"                  ? slugboss::BossNames('1')
        : game == "mslugx"                 ? slugboss::BossNames('X')
                                           : slugboss::BossNames(game.back());
    printf("bosses\t%s\n", Join(bosses).c_str());
}

int main(int count, char **arguments) {
    if (count < 2) return 2;
    for (const slug::Places &places : slug::kPlaces) {
        printf("game\t%s\n", places.game);
        Rows(places.game, arguments[1]);
        Missions(places);
    }
    for (const char *tab : slug::kTabOrder) Say(tab);
    Say(slug::kAdvanced);
    recomp::i18n::SetLanguage("fr");
    for (const std::string &text : said) {
        const std::string french = recomp::i18n::Tr(text);
        if (french != text)
            printf("fr\t%s\t%s\n", text.c_str(), french.c_str());
        else
            fprintf(stderr, "not in French: %s\n", text.c_str());
    }
}
