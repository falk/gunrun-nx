#include "metalslugxx_pads.h"

#include <array>
#include <chrono>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <utility>

#include <rex/cvar.h>
#include <rex/input/input.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/options.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>
#include <SDL3/SDL.h>
#if defined(_WIN32) || defined(__linux__) || defined(__APPLE__)
#include <windows.h>
#endif

#include "metalslugxx_settings.h"

// The panel (recomp-common's, as in the other games) asks SDL what is held. SDL is inside the runtime here, so these few answers
// come from what this file already knows.
namespace pads_sdl {
SDL_Gamepad* FromId(SDL_JoystickID id);
bool Button(SDL_Gamepad* pad, SDL_GamepadButton button);
Sint16 Axis(SDL_Gamepad* pad, SDL_GamepadAxis axis);
const bool* Keys(int* count);
const char* KeyName(SDL_Scancode key);
}  // namespace pads_sdl
#define SDL_GetGamepadFromID pads_sdl::FromId
#define SDL_GetGamepadButton pads_sdl::Button
#define SDL_GetGamepadAxis pads_sdl::Axis
#define SDL_GetKeyboardState pads_sdl::Keys
#define SDL_GetScancodeName pads_sdl::KeyName
#define SDL_GetWindowPixelDensity(w) 1.0f
#include "../menu/button_panel.h"

const char* msxx_makers_open();  // metalslugxx_own.cpp

namespace metalslugxx {
namespace {
using namespace rex::input;
constexpr int kActions = 14, kStartAt = 12;
constexpr const char* kNames[kActions] = {"up", "down", "left", "right", "b1", "b2", "b3", "b4", "b5", "b6", "b7", "b8", "start", "coin"};
constexpr const char* kUsualPad[kActions] = {"dpup", "dpdown", "dpleft", "dpright", "x", "a", "b", "y", "rightshoulder", "lefttrigger", "leftshoulder", "righttrigger", "start", "back"};
constexpr const char* kUsualKey[2][kActions] = {{"Up", "Down", "Left", "Right", "Z", "X", "C", "N", "V", "M", "B", "Comma", "1", "5"},
                                                {"W", "S", "A", "D", "G", "H", "J", "Y", "K", "U", "L", "I", "2", "6"}};

struct Input {  // of a pad
  const char* name;
  uint16_t bit;  // 0: a trigger
  int button, axis;
};
constexpr Input kInputs[] = {
    {"a", 0x1000, SDL_GAMEPAD_BUTTON_SOUTH, -1}, {"b", 0x2000, SDL_GAMEPAD_BUTTON_EAST, -1},
    {"x", 0x4000, SDL_GAMEPAD_BUTTON_WEST, -1}, {"y", 0x8000, SDL_GAMEPAD_BUTTON_NORTH, -1},
    {"back", 0x20, SDL_GAMEPAD_BUTTON_BACK, -1}, {"start", 0x10, SDL_GAMEPAD_BUTTON_START, -1},
    {"leftstick", 0x40, SDL_GAMEPAD_BUTTON_LEFT_STICK, -1}, {"rightstick", 0x80, SDL_GAMEPAD_BUTTON_RIGHT_STICK, -1},
    {"leftshoulder", 0x100, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, -1}, {"rightshoulder", 0x200, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, -1},
    {"dpup", 1, SDL_GAMEPAD_BUTTON_DPAD_UP, -1}, {"dpdown", 2, SDL_GAMEPAD_BUTTON_DPAD_DOWN, -1},
    {"dpleft", 4, SDL_GAMEPAD_BUTTON_DPAD_LEFT, -1}, {"dpright", 8, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, -1},
    {"lefttrigger", 0, -1, SDL_GAMEPAD_AXIS_LEFT_TRIGGER}, {"righttrigger", 0, -1, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER},
    // (the runtime's pad reader makes these of the extra ones: sdl_input_driver.cpp)
    {"paddle1", 0x8000, SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1, -1}, {"paddle2", 0x2000, SDL_GAMEPAD_BUTTON_LEFT_PADDLE1, -1},
    {"paddle3", 0x4000, SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2, -1}, {"paddle4", 0x1000, SDL_GAMEPAD_BUTTON_LEFT_PADDLE2, -1}};

struct Key {
  SDL_Scancode code;
  int windows;
  std::string sdl, ours;  // the launcher's word, metalslugxx.ini's
};
const std::vector<Key>& Keys() {
  static const std::vector<Key> keys = [] {
    std::vector<Key> k;
    for (int i = 0; i < 26; ++i) k.push_back({SDL_Scancode(SDL_SCANCODE_A + i), 'A' + i, std::string(1, char('A' + i)), std::string(1, char('A' + i))});
    for (int i = 0; i < 10; ++i) {
      const int digit = (i + 1) % 10;
      k.push_back({SDL_Scancode(SDL_SCANCODE_1 + i), '0' + digit, std::to_string(digit), std::to_string(digit)});
      k.push_back({SDL_Scancode(SDL_SCANCODE_KP_1 + i), 0x60 + digit, "Keypad " + std::to_string(digit), "Numpad" + std::to_string(digit)});
    }
    for (int i = 0; i < 12; ++i) k.push_back({SDL_Scancode(SDL_SCANCODE_F1 + i), 0x70 + i, "F" + std::to_string(i + 1), "F" + std::to_string(i + 1)});
    k.insert(k.end(), {{SDL_SCANCODE_UP, 0x26, "Up", "Up"}, {SDL_SCANCODE_DOWN, 0x28, "Down", "Down"}, {SDL_SCANCODE_LEFT, 0x25, "Left", "Left"},
                       {SDL_SCANCODE_RIGHT, 0x27, "Right", "Right"}, {SDL_SCANCODE_RETURN, 0x0D, "Return", "Return"}, {SDL_SCANCODE_SPACE, 0x20, "Space", "Space"},
                       {SDL_SCANCODE_TAB, 0x09, "Tab", "Tab"}, {SDL_SCANCODE_BACKSPACE, 0x08, "Backspace", "Backspace"}, {SDL_SCANCODE_DELETE, 0x2E, "Delete", "Delete"},
                       {SDL_SCANCODE_INSERT, 0x2D, "Insert", "Insert"}, {SDL_SCANCODE_HOME, 0x24, "Home", "Home"}, {SDL_SCANCODE_END, 0x23, "End", "End"},
                       {SDL_SCANCODE_PAGEUP, 0x21, "PageUp", "PageUp"}, {SDL_SCANCODE_PAGEDOWN, 0x22, "PageDown", "PageDown"}, {SDL_SCANCODE_LSHIFT, 0x10, "Left Shift", "Shift"},
                       {SDL_SCANCODE_LCTRL, 0x11, "Left Ctrl", "Control"}, {SDL_SCANCODE_LALT, 0x12, "Left Alt", "Alt"}, {SDL_SCANCODE_KP_PLUS, 0x6B, "Keypad +", "NumpadPlus"},
                       {SDL_SCANCODE_KP_MINUS, 0x6D, "Keypad -", "NumpadMinus"}, {SDL_SCANCODE_KP_MULTIPLY, 0x6A, "Keypad *", "NumpadStar"}, {SDL_SCANCODE_KP_DIVIDE, 0x6F, "Keypad /", "NumpadSlash"},
                       {SDL_SCANCODE_ESCAPE, 0x1B, "Escape", "Escape"}, {SDL_SCANCODE_COMMA, 0xBC, "Comma", "Comma"}, {SDL_SCANCODE_PERIOD, 0xBE, ".", "Period"}});
    return k;
  }();
  return keys;
}
const Key* KeyOf(SDL_Scancode code) {
  for (const Key& k : Keys()) if (k.code == code) return &k;
  return nullptr;
}

using Map = std::array<const Input*, kActions>;  // null: none
const Input* InputNamed(const std::string& name) {
  for (const Input& i : kInputs) if (name == i.name) return &i;
  return nullptr;
}
Map UsualPad() {
  Map m;
  for (int a = 0; a < kActions; ++a) m[size_t(a)] = InputNamed(kUsualPad[a]);
  return m;
}
std::mutex g_lock;
Map g_map[2] = {UsualPad(), UsualPad()};
bool g_own[2] = {};  // not the usual ones
bool g_raw = false;
X_INPUT_GAMEPAD g_pad[2] = {};  // as they are on the pad

// "up:dpup,b1:x"
void Each(const std::string& line, const std::function<void(int, const std::string&)>& one) {
  for (size_t at = 0; at < line.size();) {
    const size_t end = std::min(line.find(',', at), line.size()), colon = line.find(':', at);
    if (colon < end)
      for (int a = 0; a < kActions; ++a) if (line.compare(at, colon - at, kNames[a]) == 0) one(a, line.substr(colon + 1, end - colon - 1));
    at = end + 1;
  }
}
std::string PadLine(const Map& m) {
  std::string line;
  for (int a = 0; a < kActions; ++a) line += (a ? "," : "") + std::string(kNames[a]) + ":" + (m[size_t(a)] ? m[size_t(a)]->name : "none");
  return line;
}
bool Held(const X_INPUT_GAMEPAD& g, const Input& i) {
  if (i.bit) return (uint16_t(g.buttons) & i.bit) != 0;
  return (i.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? uint8_t(g.left_trigger) : uint8_t(g.right_trigger)) > 125;
}

// The Xbox button that does each action (the game's Controls page stands at its default: metalslugxx_xbox.cpp)
struct Xbox { uint16_t bit; int trigger; };  // 1 left, 2 right
constexpr Xbox kDoes[kActions] = {{1, 0}, {2, 0}, {4, 0}, {8, 0}, {0x4000, 0}, {0x1000, 0}, {0x2000, 0}, {0x8000, 0},
                                  {0x200, 0}, {0, 1}, {0x100, 0}, {0, 2}, {0x10, 0}, {0x20, 0}};

// Start and Back open our menu when both are held, and nobody presses them at the very same moment. So the game gets either of
// them only when it comes up again, for a moment, and not at all if the other one was held with it. Otherwise the game's own
// pause would be open under our menu, or a Slug called. Guide is never the game's.
constexpr uint16_t kStart = 0x10, kBack = 0x20, kTwo = kStart | kBack, kGuide = 0x400;
struct Alone {
  std::chrono::steady_clock::time_point until[2]{}, seen{};
  uint16_t held = 0;
  bool spent = false;  // both were held, or our menu was open: not the game's any more
};
Alone g_alone[2];
uint16_t StartBack(uint32_t user, uint16_t bits) {  // g_lock is held
  Alone& a = g_alone[user];
  const auto now = std::chrono::steady_clock::now();
  const uint16_t two = bits & kTwo;
  a.seen = now;
  if (two == kTwo || (g_raw && two)) a.spent = true;
  if (g_raw) a.until[0] = a.until[1] = {};
  uint16_t give = 0;
  for (int i = 0; i < 2; ++i) {
    const uint16_t bit = i ? kBack : kStart;
    if ((a.held & bit) && !(two & bit) && !a.spent) a.until[i] = now + std::chrono::milliseconds(100);
    if (!i && now < a.until[i]) give |= bit;  // (Back would be the keyboard's Call the Slug)
  }
  a.held = bits & (kTwo | kGuide);
  if (!two) a.spent = false;
  return uint16_t((bits & ~(kTwo | kGuide)) | give);
}
// Select alone: while it is nothing the player gave it to but Back, which this game never asks for
bool SelectOpens() {
  static const bool chosen = recomp::MenuButtonsFromEnvironment() != recomp::MenuButtons::Chord;
  for (int p = 0; chosen && p < 2; ++p)
    for (int a = 0; a + 1 < kActions; ++a) if (const Input* i = g_map[p][size_t(a)]; i && i->button == SDL_GAMEPAD_BUTTON_BACK) return false;
  return chosen;
}
bool HeldNow(bool chord) {
  std::lock_guard lock(g_lock);
  const auto now = std::chrono::steady_clock::now();
  for (const Alone& a : g_alone)  // (a pad that was pulled out says nothing any more)
    if (now - a.seen < std::chrono::milliseconds(250) && (chord ? (a.held & kGuide) || (a.held & kTwo) == kTwo || ((a.held & kTwo) == 0x20 && SelectOpens()) : a.held != 0)) return true;
  return false;
}
uint16_t OnKeys(uint32_t user, uint16_t buttons) {
  if (user > 1) return buttons;
  std::lock_guard lock(g_lock);
  return StartBack(user, buttons);
}

// What the game gets of a pad (its own menus take key strokes: only Start and Back are looked after there)
void OnPad(uint32_t user, void* state) {
  if (user > 1) return;
  auto& g = *static_cast<X_INPUT_GAMEPAD*>(state);
  std::lock_guard lock(g_lock);
  g_pad[user] = g;
  uint16_t rest = StartBack(user, g.buttons);
  if (g_raw) return;
  if (g_own[user])  // chosen for shooting, say: that has to be held
    for (int i = 0; i < kStartAt; ++i) if (g_map[user][size_t(i)]) rest |= uint16_t(g_pad[user].buttons) & g_map[user][size_t(i)]->bit & kTwo;
  g.buttons = rest;
  if (!g_own[user]) return;
  const X_INPUT_GAMEPAD was = g;
  uint16_t bits = was.buttons;
  uint8_t left = was.left_trigger, right = was.right_trigger;
  const Xbox(&to)[kActions] = kDoes;
  for (int a = 0; a < kActions; ++a) {
    if (const Input* i = g_map[user][size_t(a)]) {
      bits &= uint16_t(~i->bit);
      if (i->axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER) left = 0;
      if (i->axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) right = 0;
    }
    bits &= uint16_t(~to[a].bit);
    if (to[a].trigger == 1) left = 0;
    if (to[a].trigger == 2) right = 0;
  }
  for (int a = 0; a < kActions; ++a) {
    if (!g_map[user][size_t(a)] || !Held(was, *g_map[user][size_t(a)])) continue;
    bits |= to[a].bit;
    if (to[a].trigger == 1) left = 255;
    if (to[a].trigger == 2) right = 255;
  }
  g.buttons = bits;
  g.left_trigger = left;
  g.right_trigger = right;
}

// ---- Set up buttons
recomp::sdl::ButtonSetup g_setup;
std::vector<SDL_Event> g_events;
X_INPUT_GAMEPAD g_seen[2];
bool g_keys[SDL_SCANCODE_COUNT] = {};
int g_wide = 0, g_high = 0;

std::string KeyNow(int player, int action) { return *KeyPlace(player, action); }
recomp::sdl::PanelInput Current(int player, bool gamepad, int action) {
  recomp::sdl::PanelInput in;
  if (gamepad) {
    std::lock_guard lock(g_lock);
    if (const Input* i = g_map[player][size_t(action)]) in.button = i->button, in.axis = i->axis;
  } else {
    const std::string now = KeyNow(player, action);
    for (const Key& k : Keys()) if (k.ours == now) { in.key = k.code; break; }
  }
  return in;
}
}  // namespace

std::string KeyName(int player, int action) { return player && !config().keyboard2_enabled ? "" : KeyNow(player, action); }
void ReadPads(const std::map<std::string, std::string>& options) {
  for (int p = 0; p < 2; ++p) {
    const auto at = options.find(kPadLines[p]);
    if (at == options.end()) continue;
    std::lock_guard lock(g_lock);
    bool said[kActions] = {};
    Each(at->second, [&](int a, const std::string& name) { g_map[p][size_t(a)] = InputNamed(name); said[a] = true; });
    for (int a = 0; a < kActions; ++a)  // (a line from before the game had this action: its usual button, unless that does something else)
      for (int b = 0; b < kActions; ++b) if (!said[a] && a != b && said[b] && g_map[p][size_t(a)] == g_map[p][size_t(b)]) g_map[p][size_t(a)] = nullptr;
    g_own[p] = g_map[p] != UsualPad();
    REXLOG_INFO("pads: player {}: {}", p + 1, PadLine(g_map[p]));
  }
}
using Lines = std::array<std::array<std::string, kActions>, 4>;
static Lines FileButtons();
static Lines g_file;  // the settings file's buttons when they were last read
void StartPads() {
  g_file = FileButtons();
  rex::options::on_pad = &OnPad;
  rex::options::on_keys = &OnKeys;
  rex::cvar::SetFlagByName("guide_button", "true");
}
bool PadsChord() { return HeldNow(true); }
bool PadsSelect() { std::lock_guard lock(g_lock); return SelectOpens(); }
bool PadsStartOrBack() { return HeldNow(false); }
void PadsRaw(bool raw) {
  std::lock_guard lock(g_lock);
  g_raw = raw;
}

static bool g_changed = false;
bool SetupChanged() { return g_changed; }

void SetupButtons() {
  const int ways[4] = {0, 1, 2, 3};
  g_events.clear();
  {
    std::lock_guard lock(g_lock);
    std::memcpy(g_seen, g_pad, sizeof g_seen);
  }
  for (const Key& k : Keys()) g_keys[k.code] = rex::options::away ? false : (GetAsyncKeyState(k.windows) & 0x8000) != 0;
  // (the moves every game has first; the panel's lower row is this game's own)
  struct Move { int action; const char *title, *label; };
  constexpr Move moves[8] = {{4, "Shoot", "SHOOT"}, {5, "Jump", "JUMP"}, {6, "Grenade", "GRENADE"}, {8, "Change weapon  (6 and XX)", "WEAPON"},
                             {10, "Special / Frontal attack  (only in XX)", "SPECIAL"}, {7, "Special action  (only in XX)", "ACTION"},
                             {9, "Throw weapon  (only in XX)", "THROW"}, {11, "Special melee attack  (only in XX)", "MELEE"}};
  auto steps = recomp::sdl::SixButtonSteps({}, {}, ways, {}, 12, 13);
  steps.back().title = "Back", steps.back().label = "BACK";
  for (int i = 0; i < 8; ++i) steps.insert(steps.begin() + 4 + i, {moves[i].action, moves[i].title, moves[i].label, recomp::sdl::PanelPlace::Button, i});
  g_changed = false;
  g_setup.Start(std::move(steps), 2, [](SDL_JoystickID id) { return int(id) - 1; }, Current, recomp::sdl::PanelLayout{4, 2, 1, "Only in Metal Slug XX"});
}
bool SetupOpen() { return g_setup.IsOpen(); }
void SetupMouse(bool click, bool right, float x, float y) {
  SDL_Event e{};
  e.type = click ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_MOTION;
  if (click) e.button.x = x, e.button.y = y, e.button.button = right ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
  else e.motion.x = x, e.motion.y = y;
  g_events.push_back(e);
}

static void Keep(std::map<std::string, std::string>& options, int player, bool gamepad) {
  if (gamepad) {
    std::lock_guard lock(g_lock);
    g_own[player] = g_map[player] != UsualPad();
    options[kPadLines[player]] = PadLine(g_map[player]);  // (the usual ones too: the launcher takes them over)
    REXLOG_INFO("pads: player {}: {}", player + 1, PadLine(g_map[player]));
    return;
  }
  std::string line;
  for (int a = 0; a < kActions; ++a) {
    std::string word = "none";
    for (const Key& k : Keys()) if (k.ours == KeyNow(player, a)) { word = k.sdl; break; }
    line += (a ? "," : "") + std::string(kNames[a]) + ":" + word;
  }
  options[kPadLines[2 + player]] = line;
  REXLOG_INFO("keys: player {}: {}", player + 1, line);
}

// The launcher's settings.ini: [gamepad1], [gamepad2], [keyboard1], [keyboard2], where it says something
static Lines FileButtons() {
  Lines lines;
  const char* given = std::getenv("MSXX_SETTINGS");
  if (!given || !*given) return lines;
#ifdef _WIN32
  const wchar_t* wide = _wgetenv(L"MSXX_SETTINGS");
  std::ifstream file(std::filesystem::path(wide ? wide : L""));
#else
  std::ifstream file(given);
#endif
  std::string line;
  int part = -1;
  const auto bare = [](std::string s) {
    while (!s.empty() && std::isspace(uint8_t(s.back()))) s.pop_back();
    while (!s.empty() && std::isspace(uint8_t(s.front()))) s.erase(0, 1);
    return s;
  };
  while (std::getline(file, line)) {
    line = bare(line);
    if (!line.empty() && line[0] == '[') {
      part = line == "[gamepad1]" ? 0 : line == "[gamepad2]" ? 1 : line == "[keyboard1]" ? 2 : line == "[keyboard2]" ? 3 : -1;
      continue;
    }
    const size_t at = line.find('=');
    if (part < 0 || at == std::string::npos) continue;
    for (int a = 0; a < kActions; ++a) if (bare(line.substr(0, at)) == kNames[a]) lines[size_t(part)][size_t(a)] = bare(line.substr(at + 1));
  }
  return lines;
}
// Only what is another there than last time: what was set in the game meanwhile gets there when the game ends
bool ButtonsAgain(std::map<std::string, std::string>& options) {
  const Lines now = FileButtons(), was = std::exchange(g_file, now);
  bool any = false;
  for (int part = 0; part < 4; ++part) {
    const int player = part & 1;
    const bool pad = part < 2;
    if (now[size_t(part)] == was[size_t(part)]) continue;
    for (int a = 0; a < kActions; ++a) {
      std::string name = now[size_t(part)][size_t(a)];
      if (name == was[size_t(part)][size_t(a)]) continue;
      if (pad) {
        std::lock_guard lock(g_lock);
        g_map[player][size_t(a)] = InputNamed(name.empty() ? kUsualPad[a] : name);
        continue;
      }
      if (name == ",") name = "Comma";
      if (name.rfind("Right ", 0) == 0) name = "Left " + name.substr(6);  // (the game knows no sides)
      std::string ours = name.empty() && !player ? kUsualKey[0][a] : "";
      if (name == "Keypad Enter") ours = "NumpadEnter";
      for (const Key& k : Keys()) if (k.sdl == name) ours = k.ours;
      SetKey(player, a, ours);
    }
    Keep(options, player, pad);
    any = true;
  }
  return any;
}

bool SetupStep(std::map<std::string, std::string>& options) {
  auto* input = static_cast<InputSystem*>(rex::system::kernel_state()->emulator()->input_system());
  for (uint32_t user = 0; input && user < 2; ++user) {
    X_INPUT_STATE s{};
    if (input->GetState(user, &s) != 0) continue;
    X_INPUT_GAMEPAD now;  // (without the keyboard, which is mixed in by GetState)
    {
      std::lock_guard lock(g_lock);
      now = g_pad[user];
    }
    const X_INPUT_GAMEPAD was = std::exchange(g_seen[user], now);
    for (const Input& i : kInputs) {
      if (std::strncmp(i.name, "paddle", 6) == 0 || Held(was, i) == Held(now, i)) continue;
      SDL_Event e{};
      if (i.axis >= 0) {
        e.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
        e.gaxis.which = user + 1, e.gaxis.axis = Uint8(i.axis), e.gaxis.value = Held(now, i) ? 32767 : 0;
      } else {
        e.type = Held(now, i) ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
        e.gbutton.which = user + 1, e.gbutton.button = Uint8(i.button);
      }
      g_events.push_back(e);
    }
    if (!(uint16_t(was.buttons) & kGuide) && (uint16_t(now.buttons) & kGuide)) {  // (leaves the page)
      SDL_Event e{};
      e.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
      e.gbutton.which = user + 1, e.gbutton.button = SDL_GAMEPAD_BUTTON_GUIDE;
      g_events.push_back(e);
    }
    const auto stick = [&](int axis, int a, int b) {
      if (std::abs(a) < 8000 && std::abs(b) < 8000) return;
      SDL_Event e{};
      e.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
      e.gaxis.which = user + 1, e.gaxis.axis = Uint8(axis), e.gaxis.value = Sint16(b);
      g_events.push_back(e);
    };
    stick(SDL_GAMEPAD_AXIS_LEFTX, int16_t(was.thumb_lx), int16_t(now.thumb_lx));
    stick(SDL_GAMEPAD_AXIS_LEFTY, -1 - int16_t(was.thumb_ly), -1 - int16_t(now.thumb_ly));
  }
  for (const Key& k : Keys()) {
    const bool down = !rex::options::away && (GetAsyncKeyState(k.windows) & 0x8000);
    if (std::exchange(g_keys[k.code], down) == down) continue;
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = k.code;
    g_events.push_back(e);
  }
  std::vector<SDL_Event> events;
  events.swap(g_events);
  const recomp::sdl::MenuPlace place{0, 0, float(g_wide), float(g_high), g_wide, g_high, 0};
  for (const SDL_Event& e : events) {
    if (!g_setup.IsOpen()) break;
    if (g_setup.Event(e, nullptr, &place) != recomp::sdl::ButtonSetup::Result::Done) continue;
    const int player = g_setup.Player();
    const bool gamepad = g_setup.Gamepad();
    const auto given = g_setup.Changed();
    if (given.empty()) break;
    g_changed = true;
    bool other = false;
    for (const auto& one : given) {
      if (gamepad) {
        const Input* to = nullptr;
        for (const Input& i : kInputs) if ((one.input.button >= 0 && i.button == one.input.button) || (one.input.axis >= 0 && i.axis == one.input.axis)) to = &i;
        std::lock_guard lock(g_lock);
        for (auto& i : g_map[player]) if (i == to) i = nullptr;  // (a button does one thing)
        g_map[player][size_t(one.action)] = to;
      } else {
        const Key* key = KeyOf(one.input.key);
        const std::string name = key ? key->ours : "";
        for (int p = 0; p < 2 && !name.empty(); ++p)
          for (int a = 0; a < kActions; ++a) if (KeyNow(p, a) == name) SetKey(p, a, ""), other |= p != player;
        SetKey(player, one.action, name);
      }
    }
    Keep(options, player, gamepad);
    if (other) Keep(options, 1 - player, false);
  }
  return g_setup.IsOpen();
}
void SetupDraw(std::vector<uint32_t>& pixels, int width, int height) {
  g_wide = width, g_high = height;
  g_setup.Draw(pixels.data(), width, height, 0);
}
void ResetButtons(std::map<std::string, std::string>& options) {
  for (int p = 0; p < 2; ++p) {
    {
      std::lock_guard lock(g_lock);
      g_map[p] = UsualPad();
    }
    for (int a = 0; a < kActions; ++a) SetKey(p, a, kUsualKey[p][a]);
    Keep(options, p, true);
    Keep(options, p, false);
  }
}
}  // namespace metalslugxx

namespace pads_sdl {
using metalslugxx::kInputs;
SDL_Gamepad* FromId(SDL_JoystickID id) { return id >= 1 && id <= 2 ? reinterpret_cast<SDL_Gamepad*>(uintptr_t(id)) : nullptr; }
bool Button(SDL_Gamepad* pad, SDL_GamepadButton button) {
  for (const auto& i : kInputs) if (i.button == button) return metalslugxx::Held(metalslugxx::g_seen[uintptr_t(pad) - 1], i);
  return false;
}
Sint16 Axis(SDL_Gamepad* pad, SDL_GamepadAxis axis) {
  const auto& g = metalslugxx::g_seen[uintptr_t(pad) - 1];
  switch (axis) {
    case SDL_GAMEPAD_AXIS_LEFTX: return int16_t(g.thumb_lx);
    case SDL_GAMEPAD_AXIS_LEFTY: return Sint16(-1 - int16_t(g.thumb_ly));
    case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: return Sint16(uint8_t(g.left_trigger) << 7);
    case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: return Sint16(uint8_t(g.right_trigger) << 7);
    default: return 0;
  }
}
const bool* Keys(int* count) {
  *count = SDL_SCANCODE_COUNT;
  return metalslugxx::g_keys;
}
const char* KeyName(SDL_Scancode code) {
  const auto* k = metalslugxx::KeyOf(code);
  return k ? k->sdl.c_str() : "";
}
}  // namespace pads_sdl
