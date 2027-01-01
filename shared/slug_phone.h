// The in-game menu on a phone (docs/BUILDING.md): the rows that need a keyboard or a window are left out there. SLUG_PHONE is set by the app, so the same can be looked at on a computer.
#pragma once
#include "i18n.h"
#include "slug_tabs.h"
#include <cstdlib>
#include <cstring>

namespace slug {
inline bool OnPhone() {
    static const bool phone = getenv("SLUG_PHONE") != nullptr;
    return phone;
}

inline bool NotOnPhone(const std::string &title) {
    static const char *const titles[] = {
        // The app always fills the screen, and there is nothing to choose between for the shaders
        "Full screen", "V-Sync", "Graphics driver",
        // Android stops the game by itself when another app is in front
        "Pause when you switch away", "Mute in the background", "Esc closes the game",
        // The touch controls have settings of their own (TouchPad.java)
        "Touch controls", "Touch movement"};
    for (const char *one : titles)
        if (title == one) return true;
    return false;
}

// RECOMP_I18N_MISSING lists the texts without a translation as they are shown. This shows it all of them at once.
inline void ListTexts(const recomp::MenuConfig &mc) {
    if (!getenv("RECOMP_I18N_MISSING")) return;
    const auto list = [](const std::string &text) { recomp::i18n::Tr(text.c_str()); };
    for (const recomp::MenuFeature &feature : mc.features) {
        if (feature.category == kAbsent) continue;
        list(feature.title);
        list(feature.description);
        for (const std::string &choice : feature.choices) list(choice);
    }
    for (const recomp::MenuCommand &command : mc.commands) {
        if (command.category == kAbsent) continue;
        list(command.title);
        list(command.description);
    }
    for (const recomp::MenuPage &page : mc.pages) {
        list(page.name);
        list(page.description);
    }
    for (const recomp::MenuTab &tab : mc.tabs) {
        list(tab.name);
        for (const recomp::MenuRow &row : tab.rows) {
            list(row.title);
            list(row.description);
        }
    }
}

// 3, 4 and 5 list their commands anew now and then, and call this each time
inline void PhoneCommands(recomp::MenuConfig &mc) {
    if (!OnPhone()) return;
    for (recomp::MenuCommand &command : mc.commands)
        if (NotOnPhone(command.title)) command.category = kAbsent;
}

// After Tidy. The features and commands keep their places, by which their hosts know them.
inline void Phone(recomp::MenuConfig &mc) {
    if (!OnPhone()) return;
    for (recomp::MenuFeature &feature : mc.features)
        if (NotOnPhone(feature.title)) feature.category = kAbsent;
    PhoneCommands(mc);
    const auto left_out = [](const recomp::MenuRow &row) {
        return row.kind != recomp::MenuRow::Page && NotOnPhone(row.title);
    };
    for (recomp::MenuTab &tab : mc.tabs)
        tab.rows.erase(std::remove_if(tab.rows.begin(), tab.rows.end(), left_out), tab.rows.end());
    mc.hotkey = nullptr;
    ListTexts(mc);
}
} // namespace slug
