// SPDX-License-Identifier: GPL-3.0-only
// slug_layout.h, as a part of menu.cpp: the host's rows go to their tabs here, so every host keeps its own places, and
// so do the locks (MenuLock).
#include "slug_help.h"
#include "slug_layout.h"
#include <map>

namespace recomp {
namespace place {
    struct Was {
        std::string page;
        bool turned = false; // On came first: the switch shows the opposite of the value
    };
    static std::map<std::string, Was> was; // By the page now and the title
    static std::vector<MenuRow> actions;   // The host's own rows: under System, Advanced
    static bool changed = false;           // A value changed, and with it maybe which rows are idle

    static const Was *Of(const std::string &page, const std::string &title) {
        const auto at = was.find(page + "\n" + title);
        return at == was.end() ? nullptr : &at->second;
    }
    static const std::string &Home(const std::string &page, const std::string &title) {
        const Was *of = Of(page, title);
        return of ? of->page : page;
    }
    static std::string More(const std::string &page) { return page + "/" + slug::kAdvanced; }
    static bool IsMore(const std::string &page) {
        const size_t at = page.find('/');
        return at != std::string::npos && page.compare(at + 1, std::string::npos, slug::kAdvanced) == 0;
    }
    // A page's name as the player sees it
    static std::string Name(const std::string &page) { return IsMore(page) ? slug::kAdvanced : page; }
    // Whether a page's rows are in the order of slug_layout.h
    static bool Sorted(const std::string &page) {
        return IsMore(page) || page == slug::kPick || !slug::TabOf(page).empty();
    }
    static int Order(const std::string &title) { return IsMore(title) ? slug::kSpotCount + 1 : slug::SpotOf(title); }

    static void Rows(MenuConfig &mc) {
        const auto hasTab = [&](const char *name) {
            return std::any_of(mc.tabs.begin(), mc.tabs.end(), [&](const MenuTab &tab) { return tab.name == name; });
        };
        if (!hasTab("Game") || !hasTab("Display")) return;
        was.clear();
        actions.clear();
        // (the page keeps the host's name for it: the locks know it)
        const std::string training = std::any_of(mc.tabs.begin(), mc.tabs.end(),
                                         [](const MenuTab &tab) {
                                             return std::find(tab.pages.begin(), tab.pages.end(), "Training mode") !=
                                                 tab.pages.end();
                                         })
            ? "Training mode"
            : "Training";
        const auto pageOf = [&](const std::string &tab) { return tab == "Training" ? training : tab; };
        const auto place = [&](std::string &page, const std::string &title) {
            std::string tab = slug::TabOf(page);
            if (tab.empty()) return;
            const std::string from = page;
            const int at = slug::SpotOf(title);
            bool more = tab != "Cheats";
            if (at < slug::kSpotCount && tab != "Cheats") {
                tab = slug::kSpots[at].tab;
                more = slug::kSpots[at].more;
            }
            if (from == SLUG_LESS_LAG) return; // (the page itself moves)
            page = more ? More(pageOf(tab)) : pageOf(tab);
            was[page + "\n" + title].page = from;
        };

        // Fast forward with its speeds
        const auto find = [&](const char *title) {
            size_t at = 0;
            while (at < mc.features.size() && mc.features[at].title != title) at++;
            return at;
        };
        if (const size_t fast = find("Fast forward"), speed = find("Fast forward speed");
            fast < mc.features.size() && speed < mc.features.size()) {
            std::vector<int> to;
            mc.features[fast].choices = slug::FastChoices(mc.features[speed].choices, to);
            mc.features[speed].category = "Absent";
            mc.value = [=, own = mc.value](size_t i) {
                if (i != fast || !own(fast)) return own(i);
                return static_cast<int>(std::find(to.begin(), to.end(), own(speed)) - to.begin()) + 1;
            };
            mc.setValue = [=, own = mc.setValue](size_t i, int v) {
                if (i == fast && v > 0) own(speed, to[static_cast<size_t>(v - 1)]);
                own(i, i == fast ? v > 0 : v);
            };
            if (mc.offered)
                mc.offered = [=, own = mc.offered](size_t i, int choice) { return i == fast || own(i, choice); };
        }

        // On and Off are a switch
        std::vector<bool> turned(mc.features.size());
        for (size_t i = 0; i < mc.features.size(); i++) {
            MenuFeature &feature = mc.features[i];
            if (feature.category != "Hit boxes" || feature.title == "Show hit boxes")
                feature.description = slug::HelpFor(feature.title, feature.description);
            place(feature.category, feature.title);
            if (feature.choices.size() != 2) continue;
            const bool on = feature.choices[0] == "On" && feature.choices[1] == "Off";
            if (!on && (feature.choices[0] != "Off" || feature.choices[1] != "On")) continue;
            feature.choices.clear();
            if (!on) continue;
            turned[i] = true;
            Was &one = was[feature.category + "\n" + feature.title];
            if (one.page.empty()) one.page = feature.category;
            one.turned = true;
        }
        mc.value = [turned, own = mc.value](size_t i) { return i < turned.size() && turned[i] ? !own(i) : own(i); };
        mc.setValue = [turned, own = mc.setValue](size_t i, int v) {
            own(i, i < turned.size() && turned[i] ? !v : v);
            changed = true;
        };
        mc.defaultValue = [turned, own = mc.defaultValue](size_t i) {
            const int v = own ? own(i) : 0;
            return i < turned.size() && turned[i] ? !v : v;
        };
        for (MenuCommand &command : mc.commands) place(command.category, command.title);

        // The pages under the tabs
        for (MenuPage &page : mc.pages) {
            if (!slug::TabOf(page.name).empty() && page.name != SLUG_LESS_LAG) {
                page.parent.clear();
                continue;
            }
            const std::string tab = slug::TabOf(page.parent);
            if (tab.empty()) continue;
            const int at = slug::SpotOf(page.name);
            page.parent = at == slug::kSpotCount ? More(pageOf(tab))
                : slug::kSpots[at].more          ? More(pageOf(slug::kSpots[at].tab))
                                                 : pageOf(slug::kSpots[at].tab);
        }
        mc.pages.push_back({slug::kPick, "Play", "Start at any mission, at a later part of it or at its boss.", false});
        for (const char *tab : slug::kTabOrder)
            mc.pages.push_back({More(pageOf(tab)), pageOf(tab), slug::kAdvancedWords, true});

        // The tabs
        std::vector<MenuTab> tabs;
        std::vector<MenuRow> system, loose;
        for (const char *tab : slug::kTabOrder) tabs.push_back({tab, {pageOf(tab)}});
        for (const MenuTab &tab : mc.tabs) {
            const bool ours = !slug::TabOf(tab.name).empty();
            if (!ours) tabs.push_back(tab);
            for (const MenuRow &row : tab.rows) {
                if (row.kind == MenuRow::Action) {
                    actions.push_back(row);
                } else if (row.kind == MenuRow::ResetOptions || row.kind == MenuRow::Restart ||
                    row.kind == MenuRow::Shutdown) {
                    system.push_back(row);
                } else if (ours && row.kind != MenuRow::Page) {
                    loose.push_back(row);
                }
            }
        }
        for (MenuTab &tab : tabs) {
            if (tab.name == "System") tab.rows = system;
            if (tab.name == "Game") tab.rows = loose;
        }
        mc.tabs = std::move(tabs);
    }
} // namespace place
} // namespace recomp
