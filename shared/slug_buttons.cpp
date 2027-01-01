// slug_buttons.h. Compiled with SDL 3's headers, for button_panel.h and bindings.h as they are; the program has SDL 2.
// The few calls they make that SDL 2 has under the same name are the same there (the key names, the keyboard's state);
// the rest is here.
#include "slug_buttons.h"
#include "slug_env.h"
#include "slug_menu.h"

#include "button_panel.h"
#include "menu_buttons.h"
#include "../launcher/port/bindings.h"

#include <utility>
#include <cctype>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <tuple>
#include <vector>

// ---- SDL 3's gamepad calls, on the window's gamepads (a gamepad is its number; the names are the same in both)
namespace {
constexpr const char *kButtons[] = {"a", "b", "x", "y", "back", "guide", "start", "leftstick", "rightstick",
    "leftshoulder", "rightshoulder", "dpup", "dpdown", "dpleft", "dpright", "misc1", "paddle1", "paddle2", "paddle3",
    "paddle4", "touchpad"};
constexpr const char *kAxes[] = {"leftx", "lefty", "rightx", "righty", "lefttrigger", "righttrigger"};

template <size_t N> int Named(const char *const (&names)[N], const char *name) {
    for (size_t i = 0; name && i < N; i++) {
        if (!SDL_strcasecmp(names[i], name)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int Number(SDL_Gamepad *pad) { return static_cast<int>(reinterpret_cast<intptr_t>(pad)); }
} // namespace

extern "C" {
SDL_Gamepad *SDLCALL SDL_GetGamepadFromID(SDL_JoystickID id) {
    return reinterpret_cast<SDL_Gamepad *>(static_cast<intptr_t>(id));
}

bool SDLCALL SDL_GetGamepadButton(SDL_Gamepad *pad, SDL_GamepadButton button) {
    return slug_pad_down(Number(pad), button) != 0;
}

Sint16 SDLCALL SDL_GetGamepadAxis(SDL_Gamepad *pad, SDL_GamepadAxis axis) {
    return static_cast<Sint16>(slug_pad_axis(Number(pad), axis));
}

const char *SDLCALL SDL_GetGamepadStringForButton(SDL_GamepadButton b) {
    return b >= 0 && b < static_cast<int>(std::size(kButtons)) ? kButtons[b] : nullptr;
}

const char *SDLCALL SDL_GetGamepadStringForAxis(SDL_GamepadAxis a) {
    return a >= 0 && a < static_cast<int>(std::size(kAxes)) ? kAxes[a] : nullptr;
}

SDL_GamepadButton SDLCALL SDL_GetGamepadButtonFromString(const char *name) {
    return static_cast<SDL_GamepadButton>(Named(kButtons, name));
}

SDL_GamepadAxis SDLCALL SDL_GetGamepadAxisFromString(const char *name) {
    return static_cast<SDL_GamepadAxis>(Named(kAxes, name));
}

float SDLCALL SDL_GetWindowPixelDensity(SDL_Window *) { return 1.0f; }
}

extern "C" int slug_train_option_get(const char *name);

namespace {
constexpr int kOurs = 10, kPlayers = 2; // The ten actions these games have
recomp::sdl::ButtonSetup setup;
Uint32 asked = 0; // Reset buttons, pressed once: when
int shownW = 0, shownH = 0;
bool toolsChanged = false;
std::string tools[SLUG_BINDS][2][2]; // The training tools' and the save states' inputs: slug_bind

// As 3, 4 and 5 name them
const port::BoundTable &Table() { return port::MakeBoundTable(kPlayers, "Shot|Jump|Bomb|D"); }

// The game's settings.ini: beside the go-between's player.ini
std::filesystem::path Settings() {
    const auto *own = SLUG_ENV("SLUG_FEATURES"), *player = SLUG_ENV("SLUG_SETTINGS");
    return own && *own      ? std::filesystem::path(own)
        : player && *player ? std::filesystem::path(player).parent_path() / "settings.ini"
                            : std::filesystem::path();
}

using Line = std::tuple<std::string, std::string, std::string>; // section, key, value

// Every other line of the file stays as it is
void Write(const std::vector<Line> &set) {
    const std::filesystem::path path = Settings();
    if (path.empty() || set.empty()) {
        return;
    }
    std::vector<std::string> lines;
    {
        std::ifstream in(path);
        for (std::string line; std::getline(in, line);) {
            lines.push_back(line);
        }
    }
    const auto trim = [](const std::string &text) {
        const size_t from = text.find_first_not_of(" \t\r"), to = text.find_last_not_of(" \t\r");
        return from == std::string::npos ? std::string() : text.substr(from, to - from + 1);
    };
    for (const auto &[section, key, value] : set) {
        size_t end = lines.size() + 1; // Where a new key of the section goes; past the end: no such section yet
        bool in = false, done = false;
        for (size_t i = 0; i < lines.size() && !done; i++) {
            const std::string t = trim(lines[i]);
            if (!t.empty() && t[0] == '[') {
                in = t == "[" + section + "]";
                end = in ? i + 1 : end;
            } else if (in && !t.empty() && t[0] != ';' && t[0] != '#') {
                end = i + 1;
                if (trim(t.substr(0, t.find('='))) == key) {
                    lines[i] = key + "=" + value;
                    done = true;
                }
            }
        }
        if (done) {
            continue;
        }
        if (end > lines.size()) {
            if (!lines.empty() && !trim(lines.back()).empty()) {
                lines.push_back("");
            }
            lines.push_back("[" + section + "]");
            end = lines.size();
        }
        lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(end), key + "=" + value);
    }
    std::ofstream out(path);
    for (const std::string &line : lines) {
        out << line << "\n";
    }
}

recomp::Bindings Kept() { // What settings.ini says, and the usual where it says nothing: what the Controllers page
                          // shows
    const std::u8string path = Settings().u8string();
    return recomp::LoadBindings(std::string(path.begin(), path.end()), Table().table);
}

recomp::Bindings Now() { // What the game has
    recomp::Bindings bindings = Kept();
    for (int p = 0; p < kPlayers; p++) {
        for (int a = 0; a < kOurs; a++) {
            bindings.key[p][a] = static_cast<SDL_Scancode>(slug_key_get(p, a));
            bindings.pad[p][a] = recomp::PadFromText(slug_pad_get(p, a));
        }
    }
    return bindings;
}

// ---- which gamepad is which player's: bindings.h's [controllers], read once as the game starts (as 3, 4 and 5 do)
const recomp::PadChoices &Choices() {
    static const recomp::PadChoices choices = [] {
        const std::u8string path = Settings().u8string();
        return path.empty() ? recomp::PadChoices{} : recomp::LoadPadChoices(std::string(path.begin(), path.end()));
    }();
    return choices;
}

// The launcher writes SDL 3's GUID of a gamepad; SDL 2, here, can have another for the same one (its name's checksum,
// the driver it goes through). How alike two are: 0 the same, 1 but for the name's checksum, 2 the same maker, product
// and way in, 3 the same maker and product, 9 not the same
int Unlike(const std::string &a, const std::string &b) {
    if (a.size() != 32 || b.size() != 32) return 9;
    if (a == b) return 0;
    if (a.compare(0, 4, b, 0, 4) == 0 && a.compare(8, 24, b, 8, 24) == 0) return 1;
    const auto known = [](const std::string &g) {
        return g.compare(8, 4, "0000") != 0 && g.compare(12, 4, "0000") == 0 && g.compare(20, 4, "0000") == 0;
    };
    if (!known(a) || !known(b) || a.compare(8, 4, b, 8, 4) != 0 || a.compare(16, 4, b, 16, 4) != 0) return 9;
    return a.compare(0, 4, b, 0, 4) == 0 ? 2 : 3;
}

// PadIdentity of each connected gamepad, by the GUIDs settings.ini names: the closest kind there, each for one kind
// here
std::vector<std::string> Identities(char (*guid)[33], int connected) {
    std::vector<std::string> kinds, theirs, named;
    for (int i = 0; i < connected; i++) {
        if (std::find(kinds.begin(), kinds.end(), guid[i]) == kinds.end()) kinds.push_back(guid[i]);
    }
    for (const auto &[name, player] : Choices().player) {
        const std::string kind = name.substr(0, 32);
        if (std::find(named.begin(), named.end(), kind) == named.end()) named.push_back(kind);
    }
    theirs.resize(kinds.size());
    for (int unlike = 0; unlike <= 3; unlike++) {
        for (size_t k = 0; k < kinds.size(); k++) {
            for (size_t n = 0; theirs[k].empty() && n < named.size(); n++) {
                if (Unlike(kinds[k], named[n]) == unlike &&
                    std::find(theirs.begin(), theirs.end(), named[n]) == theirs.end())
                    theirs[k] = named[n];
            }
        }
    }
    std::vector<std::string> all;
    std::vector<int> count(kinds.size());
    for (int i = 0; i < connected; i++) {
        const size_t k = static_cast<size_t>(std::find(kinds.begin(), kinds.end(), guid[i]) - kinds.begin());
        const int nth = ++count[k];
        all.push_back((theirs[k].empty() ? kinds[k] : theirs[k]) + (nth > 1 ? "-" + std::to_string(nth) : ""));
    }
    return all;
}

void Tools(const recomp::Bindings &b) {
    static constexpr const char *const name[SLUG_BINDS] = {SLUG_BIND_NAMES};
    for (int t = 0; t < SLUG_BINDS; t++) {
        const int a = recomp::ActionNamed(Table().table, name[t]);
        for (int p = 0; p < kPlayers; p++) {
            tools[t][0][p] = recomp::KeyText(b.key[p][a]);
            tools[t][1][p] = recomp::PadText(b.pad[p][a]);
        }
    }
    toolsChanged = true;
}

void Said(recomp::sdl::ButtonSetup::Result result) {
    using Result = recomp::sdl::ButtonSetup::Result;
    if (result != Result::Done) {
        if (result == Result::Cancelled) slug_menu_note("Your buttons are as they were.");
        return;
    }
    const recomp::BindTable &table = Table().table;
    const int player = setup.Player();
    const bool gamepad = setup.Gamepad();
    const recomp::Bindings kept = Kept();
    recomp::Bindings bindings = Now();
    // What was changed alone: a key left as it was is taken from nobody
    const auto changed = recomp::sdl::ApplyButtonSetup(bindings, table, player, gamepad, setup.Changed());
    if (!changed.empty()) {
        std::vector<Line> set;
        const auto put = [&](int p, int a) {
            set.emplace_back(recomp::BindingSection(gamepad, p), table.actions[a].name,
                gamepad ? recomp::PadText(bindings.pad[p][a]) : recomp::KeyText(bindings.key[p][a]));
        };
        for (const auto &[p, a] : changed) {
            put(p, a);
            if (a < kOurs) {
                gamepad ? slug_pad_set(p, a, recomp::PadText(bindings.pad[p][a]).c_str())
                        : slug_key_set(p, a, bindings.key[p][a]);
            }
        }
        // And this player's others, where the file says something else: these games' own usual keys, or some set in
        // their old menu
        for (int a = 0; a < kOurs; a++) {
            if (gamepad ? bindings.pad[player][a] != kept.pad[player][a]
                        : bindings.key[player][a] != kept.key[player][a]) {
                put(player, a);
            }
        }
        Write(set);
        Tools(bindings);
    }
    slug_menu_note(changed.empty() ? "Your buttons are as they were." : "Your buttons are set.");
}

void Panel(int only);

void Event(const SDL_Event &event) {
    const recomp::sdl::MenuPlace place{0, 0, static_cast<float>(shownW), static_cast<float>(shownH), shownW, shownH, 0};
    Said(setup.Event(event, nullptr, &place));
}
} // namespace

extern "C" {
int slug_pads_seats(void) {
    static const bool chosen = std::any_of(
        Choices().player.begin(), Choices().player.end(), [](const auto &c) { return c.second != recomp::kPadAuto; });
    return chosen ? 8 : kPlayers;
}

void slug_pads_players(char (*guid)[33], int connected, const int *at, int seats, int out[2]) {
    const std::vector<std::string> all = Identities(guid, connected);
    std::vector<std::string> seated;
    for (int s = 0; s < seats; s++) {
        seated.push_back(at[s] == -1 ? std::string() : at[s] < 0 ? std::string("?") : all[static_cast<size_t>(at[s])]);
    }
    int seat[recomp::kBindMaxPlayers];
    recomp::AssignPads(Choices(), seated, kPlayers, seat);
    out[0] = seat[0];
    out[1] = seat[1];
}

int slug_buttons_free(void) { return slug_option_get(SO_OPERATOR + SLUG_OP_coins) <= 0; }

int slug_buttons_select(int player) {
    static const bool chosen = recomp::MenuButtonsFromEnvironment() != recomp::MenuButtons::Chord;
    if (!chosen || player < 0 || player >= kPlayers) return 0;
    static bool known = false; // (the practice tools' buttons are filled in when they change: here from the start)
    if (!std::exchange(known, true) && !toolsChanged) {
        Tools(Kept());
        toolsChanged = false;
    }
    const recomp::PadInput back{SDL_GAMEPAD_BUTTON_BACK, -1};
    for (int a = 0; a < kOurs; a++) {
        if (recomp::PadFromText(slug_pad_get(player, a)) == back && (a != kOurs - 1 || !slug_buttons_free())) return 0;
    }
    for (int t = 0; t < SLUG_BINDS; t++) {
        if (recomp::PadFromText(tools[t][1][player]) == back) return 0;
    }
    return 1;
}

void slug_buttons_coin(void) { Panel(kOurs - 1); }
void slug_buttons_start(void) { Panel(-1); }
}

namespace {
void Panel(int only) {
    const port::BoundTable &table = Table();
    std::vector<std::string> names, labels;
    std::vector<int> buttons;
    for (int a = port::kFirstButton; a < port::kFirstButton + port::kButtons; a++) {
        names.push_back(table.table.actions[a].title);
        labels.push_back(names.back().substr(0, 4));
        for (char &c : labels.back()) {
            c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
        }
        buttons.push_back(a);
    }
    const int ways[4] = {0, 1, 2, 3};
    const recomp::Bindings b = Now();
    setup.Start(
        recomp::sdl::SixButtonSteps(names, labels, ways, buttons, 8, only < 0 && slug_buttons_free() ? -1 : 9), kPlayers,
        [](SDL_JoystickID pad) { return slug_pad_player(static_cast<int>(pad)); },
        [b](int player, bool gamepad, int action) {
            return gamepad ? recomp::sdl::PanelInput{b.pad[player][action].button, b.pad[player][action].axis,
                                 SDL_SCANCODE_UNKNOWN}
                           : recomp::sdl::PanelInput{-1, -1, b.key[player][action]};
        },
        recomp::sdl::PanelLayout{port::kButtons, 1}, only);
}
} // namespace

extern "C" {

int slug_buttons_open(void) { return setup.IsOpen(); }

// The first time, as the game starts, only sees what the file says (it was read already)
void slug_buttons_again(void) {
    static recomp::Bindings was;
    static bool seen = false;
    if (setup.IsOpen() || Settings().empty()) return;
    const recomp::Bindings now = Kept();
    bool changed = false;
    for (int p = 0; seen && p < kPlayers; p++) {
        for (int a = 0; a < Table().table.count; a++) {
            const bool key = now.key[p][a] != was.key[p][a], pad = now.pad[p][a] != was.pad[p][a];
            if (key && a < kOurs) slug_key_set(p, a, now.key[p][a]);
            if (pad && a < kOurs) slug_pad_set(p, a, recomp::PadText(now.pad[p][a]).c_str());
            changed |= key || pad;
        }
    }
    if (changed) Tools(now);
    was = now;
    seen = true;
}

void slug_buttons_event(int what, int pad, int which, int value) {
    SDL_Event event{};
    switch (what) {
    case SBE_KEY:
    case SBE_KEY_UP:
        event.type = what == SBE_KEY ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.scancode = static_cast<SDL_Scancode>(which);
        break;
    case SBE_PAD:
    case SBE_PAD_UP:
        event.type = what == SBE_PAD ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
        event.gbutton.which = static_cast<SDL_JoystickID>(pad);
        event.gbutton.button = static_cast<Uint8>(which);
        break;
    default:
        event.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
        event.gaxis.which = static_cast<SDL_JoystickID>(pad);
        event.gaxis.axis = static_cast<Uint8>(which);
        event.gaxis.value = static_cast<Sint16>(value);
    }
    Event(event);
}

void slug_buttons_mouse(int what, float x, float y) {
    SDL_Event event{};
    if (what == SBE_MOVE) {
        event.type = SDL_EVENT_MOUSE_MOTION;
        event.motion.x = x, event.motion.y = y;
    } else {
        event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        event.button.button = what == SBE_LEFT ? SDL_BUTTON_LEFT : SDL_BUTTON_RIGHT;
        event.button.x = x, event.button.y = y;
    }
    Event(event);
}

void slug_buttons_draw(uint32_t *pixels, int width, int height) {
    shownW = width, shownH = height;
    setup.Draw(pixels, width, height, 0);
}

void slug_buttons_reset(void) {
    const Uint32 now = static_cast<Uint32>(SDL_GetTicks()) | 1; // SDL 2's: 32 bits
    if (!asked || now - asked > 5000) {
        asked = now;
        slug_menu_note("Press it again to put both players' buttons back.");
        return;
    }
    asked = 0;
    const recomp::BindTable &table = Table().table;
    const recomp::Bindings b = recomp::DefaultBindings(table);
    std::vector<Line> set;
    for (int p = 0; p < kPlayers; p++) {
        for (int a = 0; a < table.count; a++) {
            set.emplace_back(recomp::BindingSection(false, p), table.actions[a].name, recomp::KeyText(b.key[p][a]));
            set.emplace_back(recomp::BindingSection(true, p), table.actions[a].name, recomp::PadText(b.pad[p][a]));
            if (a < kOurs) {
                slug_key_set(p, a, -1);
                slug_pad_set(p, a, recomp::PadText(b.pad[p][a]).c_str());
            }
        }
    }
    // Nothing said: the Controllers page shows 5, and the game has 3 beside it as ever
    set.emplace_back("keyboard1", "coin", "");
    Write(set);
    Tools(b);
    slug_menu_note("Both players' buttons are back as they first were.");
}

const char *slug_buttons_bind(int tool, int pad, int player) {
    return toolsChanged ? tools[tool][pad][player].c_str() : nullptr;
}
}
