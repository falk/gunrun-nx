// Tells the menu of 3, 4 and 5 the options of 1, 2 and X, with the same tabs, names and words.
#include "slug_menu.h"
#include "slug_capture_menu.h"
#include "slug_qol_menu.h"
#include "slug_lag_menu.h"
#include "slug_train_menu.h"
extern "C" void (*slug_fps60)(int);
#include "slug_buttons.h"

#include "i18n.h"
#include "menu.h"
#include "menu_layout.h"
#include "slug_popup.h"
#include "slug_phone.h"
#include "slug_tabs.h"
#include "state_slots.h"
#include "slug_shader_menu.h"

#include <algorithm>

namespace recomp {
extern int (*MenuLock)(const std::string &page, const std::string &title); // menu.cpp
}

namespace recomp {
void MenuUsesPad(bool pad, bool select);
}

namespace {
int buttonsAt = -1; // Set up buttons is among the commands, and Reset buttons is the next one
recomp::Menu menu;
recomp::MenuConfig config; // Kept, because the Shader settings page changes with the preset
recomp::MenuRepeat again;
bool ready = false, fresh = false;

void Configure() {
#ifdef __ANDROID__ // (elsewhere these menus are English: their rows have no other texts yet)
    recomp::i18n::SetLanguage(recomp::i18n::Resolve("", recomp::i18n::FromEnvironment()));
#endif
    recomp::MenuConfig mc;
    // By SO_...: the words of the Settings tab, the same as in 3, 4 and 5.
    mc.features = {
        {slug::kPicture, "Preset", slug_fps60 ? SLUG_PRESET60_WORDS : SLUG_PRESET_WORDS, {SLUG_PRESET60_NAMES}},
        {slug::kPicture, "Screen shape",
            "The shape of the picture. 4:3 always uses the original play area. The game restarts right away and picks "
            "up where you were.",
            {"16:9", "16:10", "4:3"}},
        {slug::kPicture, "Play area",
            "Full width lets you walk and shoot across the whole picture. Your saves won't carry over to the other play "
            "area, but they'll be there when you switch back. Changing it restarts the game, and you'll be asked "
            "first.",
            {"Full width", "Original"}},
        {slug::kSystem, "Machine",
            "Arcade is the coin-op machine. Home console is the version people had at home, with its own options "
            "screen and a set number of credits. Each has its own saves. Changing it restarts the game, and you'll be "
            "asked first.",
            {"Arcade (MVS)", "Home console (AES)"}},
        {slug::kSystem, "Speed",
            "Optimized overclocks the Neo Geo's CPU to 200%, which gets rid of most of the original slowdown. Arcade "
            "keeps it at 100%, slowdown and all. Changes right away.",
            {"Optimized", "Arcade"}},
        {slug::kPicture, SLUG_SIZE, SLUG_SIZE_WORDS " Changes right away.", {"Off", "On"}},
        {slug::kAudio, "Volume", "How loud the game is. Changes right away.",
            {"100%", "90%", "80%", "70%", "60%", "50%", "40%", "30%", "20%", "10%", "Muted"}},
        {recomp::layout::kGame, "Difficulty", "Takes effect the next time you start the game.",
            {"4 (normal)", "1 (easiest)", "2", "3", "5", "6", "7", "8 (hardest)"}},
        {recomp::layout::kGame, "Lives",
            "How many lives each credit gives. Takes effect the next time you start the game.",
            {"3 (normal)", "1", "2", "4", "5", "6", "7", "8", "9"}},
#define X(key, title, words, ...)                                                                                      \
    {recomp::layout::kGame, title, words " Takes effect the next time you start the game.", {__VA_ARGS__}},
        SLUG_OPERATOR(X)
#undef X
            {slug::kPicture, "Full screen", "Off shows the game in a window. Changes right away."},
    };
    for (int i = SO_OPERATOR; i < SO_FULL; i++) {
        // A setting this game doesn't have, so no tab shows it.
        if (slug_option_get(i) < 0) mc.features[i].category = slug::kAbsent;
    }
    mc.value = [](size_t at) { return slug_option_get(static_cast<int>(at)); };
    // Custom is what other choices make.
    mc.offered = [](size_t at, int choice) { return at != SO_PRESET || (choice != 4 && (choice != 1 || slug_fps60)); };
    mc.setValue = [](size_t at, int value) { slug_option_set(static_cast<int>(at), value); };
    mc.defaultValue = [](size_t at) { return at == SO_FULL ? 1 : 0; };

    mc.confirmName = "Enter or A";
    mc.closeName = "Esc";
    mc.tabsName = "Q/E or LB/RB";
    mc.backName = "Backspace or B";
    mc.slots = 99; // As in 3, 4 and 5
    mc.slotInfo = [](int slot) { return recomp::slots::Read(slug_slot_file(slot)); };
    slug::AddQolRows(mc);
    slug::AddLagRows(mc);
    slug::AddCaptureRows(mc);
    slug::AddTrainingRows(mc);
    recomp::layout::Rows rows;
    // A row to another place. The rows from there to it move one down.
    const auto move = [&mc](const char *title, size_t from) {
        size_t at = from;
        while (at < mc.features.size() && mc.features[at].title != title) at++;
        if (at == mc.features.size()) return;
        std::rotate(mc.features.begin() + from, mc.features.begin() + at, mc.features.begin() + at + 1);
        const auto was = [from, at](size_t i) { return i == from ? at : i > from && i <= at ? i - 1 : i; };
        if (mc.value) mc.value = [f = mc.value, was](size_t i) { return f(was(i)); };
        if (mc.setValue) mc.setValue = [f = mc.setValue, was](size_t i, int v) { f(was(i), v); };
        if (mc.defaultValue) mc.defaultValue = [f = mc.defaultValue, was](size_t i) { return f(was(i)); };
        if (mc.offered) mc.offered = [f = mc.offered, was](size_t i, int choice) { return f(was(i), choice); };
    };
    // Vulcan Fix, a row of the training tools, comes after Lives, as in the launcher, and Show credits after Show level.
    move("Vulcan Fix", SO_OPERATOR);
    for (size_t i = SO_OPERATOR; i < mc.features.size(); i++) {
        if (mc.features[i].title != "Show level") continue;
        move("Show credits", i + 1);
        break;
    }
    move("Music volume", SO_VOLUME + 1);
    move("Effects volume", SO_VOLUME + 2);
    using recomp::MenuRow;
    // From slug_buttons.h, with the words of 3, 4 and 5.
    // These are commands, as there. A page's commands come before its options.
    buttonsAt = static_cast<int>(mc.commands.size());
    mc.commands.push_back({slug::kControls, "Set up buttons",
        "Shows a picture of the controls. Press the button you want for each one as it lights up, then try them out. "
        "Start keeps them. The launcher's Controllers page has the same buttons."});
    mc.commands.push_back({slug::kControls, "Reset buttons",
        "Puts every key and gamepad button back to the default, for both players. Press it twice."});
    rows.actions = {MenuRow(MenuRow::Action, SM_COIN, recomp::layout::kInsertCoin, "Puts a coin in slot 1."),
        MenuRow(MenuRow::Action, SM_TEST, recomp::layout::kTestMenu,
            "GunRun's settings override the ones in here, like Difficulty and Lives. "
            "The arcade board's test switch. It opens the game's test menu, with its settings, tests and "
            "bookkeeping.")};
    rows.resetDescription = "Restarts the game, as if you'd turned the machine off and on.";
    slug::AddShaderRows(mc, menu);
    recomp::layout::Tabbed(mc, rows);
    slug::Tabs(mc);
    for (auto &f : mc.features)
        if (f.title == "Game language") f.description = SLUG_LANGUAGE_WORDS;
    slug::Tidy(mc);
    slug::Phone(mc);
    config = std::move(mc);
    menu.Configure(config);
}

int Answer(const recomp::Menu::Chosen &chosen) {
    if (chosen.kind == recomp::Menu::Chosen::Kind::Command) {
        slug::ShaderCommand(chosen.id);
    }
    // Now that the menu is done with the press.
    if (slug::RefreshShaderRows(config, false)) {
        menu.Configure(config);
    }
    using Kind = recomp::Menu::Chosen::Kind;
    switch (chosen.kind) {
    case Kind::Save:
        return SM_SAVE;
    case Kind::Load:
        return SM_LOAD;
    case Kind::Quit:
        return SM_QUIT;
    case Kind::Reset:
        return SM_RESET;
    case Kind::Action:
        return chosen.id;
    case Kind::Command:
        if (const int did = slug::CaptureCommand(chosen.id)) {
            if (did == 2) return SM_NONE;
            menu.Close();
            return SM_CLOSED;
        }
        if (slug::TrainingCommand(chosen.id)) {
            menu.Close();
            return SM_CLOSED;
        }
        return SM_NONE;
    case Kind::ResetOptions:
        slug::ResetTraining();
        slug::ResetCapture();
        slug::ResetQol();
        slug::ResetLag();
        for (int i = 0; i < SO_COUNT; i++) {
            slug_option_set(i, i == SO_FULL ? 1 : 0);
        }
        slug::ResetShader();
        return SM_NONE;
    default:
        return menu.IsOpen() ? SM_NONE : SM_CLOSED;
    }
}
} // namespace

// The rows of the buttons are done here, while the menu stays open beneath.
static int Own(const recomp::Menu::Chosen &chosen) {
    const int which = chosen.kind == recomp::Menu::Chosen::Kind::Command ? chosen.id - buttonsAt : -1;
    if (which == 0)
        slug_buttons_start();
    else if (which == 1)
        slug_buttons_reset();
    else
        return Answer(chosen);
    return SM_NONE;
}

extern "C" {
void slug_menu_open(int slot) {
    if (!ready || slug::CaptureRowsOld()) {
        Configure();
        ready = true;
    } else if (slug::RefreshShaderRows(config, true)) {
        menu.Configure(config);
    }
    menu.SetSlot(slot);
    menu.Open();
    menu.ForgetSlots();
    slug::NoteShader();
    again = {};
    fresh = true;
}

int slug_menu_held(unsigned held) {
    const unsigned pressed = again.Step(held);
    // What was down when the menu opened isn't a press.
    if (fresh) {
        fresh = false;
        return SM_NONE;
    }
    return pressed ? Own(menu.Buttons(pressed)) : SM_NONE;
}

int slug_menu_rest(unsigned held) {
    again.Step(held);
    fresh = false;
    return SM_NONE;
}

int slug_menu_mouse(int what, float x, float y) {
    if (slug_buttons_open()) {
        if (what < 3) slug_buttons_mouse(what == 0 ? SBE_MOVE : what == 1 ? SBE_LEFT : SBE_RIGHT, x, y);
        return SM_NONE;
    }
    return Own(menu.Mouse(static_cast<recomp::MenuMouse>(what), x, y));
}

void slug_menu_ask(int what) {
    if (!menu.IsOpen()) {
        menu.Open();
    }
    if (what == 2)
        recomp::SlugAsk(SLUG_LANGUAGE_TITLE, SLUG_LANGUAGE_ASK);
    else if (what)
        recomp::SlugAsk("CHANGE MACHINE?",
            "Arcade and home console saves are kept apart, and the game will restart. Your place here is kept for when "
            "you switch back.");
    else
        recomp::SlugAsk("CHANGE PLAY AREA?",
            "Your saves won't carry over to the other play area, and the game will restart. Your place here is kept "
            "for when you switch back.");
}

int slug_menu_asking(void) { return recomp::SlugAsking(); }

int slug_menu_answer(void) { return recomp::SlugAnswer(); }

void slug_menu_drop(void) { recomp::SlugDrop(); }

int slug_menu_is_open(void) { return menu.IsOpen(); }

int slug_menu_slot(void) { return menu.Slot(); }

const char *slug_menu_slot_line(int slot) {
    static std::string line;
    if (!ready) {
        Configure();
        ready = true;
    }
    menu.ForgetSlots();
    line = menu.SlotLine(slot);
    for (char &c : line) c = c >= 'a' && c <= 'z' ? static_cast<char>(c - 32) : c; // The notes have capitals alone
    return line.c_str();
}

int slug_menu_state_locked(int load) {
    return recomp::MenuLock && recomp::MenuLock("", load ? "Load state" : "Save state") == -2;
}

void slug_menu_note(const char *text) { menu.Note(text); }

void slug_menu_saved(void) { menu.ForgetSlots(); }

void slug_menu_pad(int pad) { recomp::MenuUsesPad(pad != 0, slug_buttons_select(0) != 0); }

void slug_menu_draw(uint32_t *pixels, int width, int height) {
    if (slug_buttons_open()) return slug_buttons_draw(pixels, width, height);
    slug::DrawMenu(menu, pixels, width, height);
}
}
