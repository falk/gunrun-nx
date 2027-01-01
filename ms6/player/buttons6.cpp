#include "buttons6.h"
#include "button_panel.h"
#include "menu_buttons.h"
#include "phone6.h"
#include "launcher/src/bindings.h"
#include <cctype>
#include <cstdio>
#include <fstream>
#include <tuple>

namespace {
constexpr int N = 11, kFirst = 4, kShots = 5;
const recomp::BindAction ACTIONS[N] = {
	{"up", "Up", {SDL_SCANCODE_UP, SDL_SCANCODE_W}, {{SDL_GAMEPAD_BUTTON_DPAD_UP, -1}, {SDL_GAMEPAD_BUTTON_DPAD_UP, -1}}},
	{"down", "Down", {SDL_SCANCODE_DOWN, SDL_SCANCODE_S}, {{SDL_GAMEPAD_BUTTON_DPAD_DOWN, -1}, {SDL_GAMEPAD_BUTTON_DPAD_DOWN, -1}}},
	{"left", "Left", {SDL_SCANCODE_LEFT, SDL_SCANCODE_A}, {{SDL_GAMEPAD_BUTTON_DPAD_LEFT, -1}, {SDL_GAMEPAD_BUTTON_DPAD_LEFT, -1}}},
	{"right", "Right", {SDL_SCANCODE_RIGHT, SDL_SCANCODE_D}, {{SDL_GAMEPAD_BUTTON_DPAD_RIGHT, -1}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, -1}}},
	{"b1", "Shoot", {SDL_SCANCODE_Z, SDL_SCANCODE_G}, {{SDL_GAMEPAD_BUTTON_WEST, -1}, {SDL_GAMEPAD_BUTTON_WEST, -1}}},
	{"b2", "Jump", {SDL_SCANCODE_X, SDL_SCANCODE_H}, {{SDL_GAMEPAD_BUTTON_SOUTH, -1}, {SDL_GAMEPAD_BUTTON_SOUTH, -1}}},
	{"b3", "Grenade", {SDL_SCANCODE_C, SDL_SCANCODE_J}, {{SDL_GAMEPAD_BUTTON_EAST, -1}, {SDL_GAMEPAD_BUTTON_EAST, -1}}},
	{"b4", "Change weapon", {SDL_SCANCODE_V, SDL_SCANCODE_K}, {{SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, -1}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, -1}}},
	{"b5", "Slug attack", {SDL_SCANCODE_B, SDL_SCANCODE_L}, {{SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, -1}, {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, -1}}},
	{"start", "Start", {SDL_SCANCODE_1, SDL_SCANCODE_2}, {{SDL_GAMEPAD_BUTTON_START, -1}, {SDL_GAMEPAD_BUTTON_START, -1}}},
	{"coin", "Coin", {PHONE_OR(SDL_SCANCODE_3, SDL_SCANCODE_5), SDL_SCANCODE_6}, {{}, {}}}};
const recomp::BindTable TABLE = {ACTIONS, N, 2};
// The training tools, by the names of the launcher's Controllers page (6 has both shoulders itself: going back is the left stick's click here, setting the point the left trigger)
constexpr int T = 5;
const recomp::BindAction TOOL[T] = {
	{"point_back", "Go back to the point", {SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_UNKNOWN}, {{SDL_GAMEPAD_BUTTON_LEFT_STICK, -1}, {}}},
	{"point_set", "Set the point", {SDL_SCANCODE_BACKSLASH, SDL_SCANCODE_UNKNOWN}, {{-1, SDL_GAMEPAD_AXIS_LEFT_TRIGGER}, {}}},
	{"point_replay", "Replay", {SDL_SCANCODE_RIGHTBRACKET, SDL_SCANCODE_UNKNOWN}, {{SDL_GAMEPAD_BUTTON_RIGHT_STICK, -1}, {}}},
	{"fast_forward", "Fast forward", {SDL_SCANCODE_TAB, SDL_SCANCODE_UNKNOWN}, {{-1, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER}, {}}},
	{"rewind", "Rewind", {SDL_SCANCODE_R, SDL_SCANCODE_UNKNOWN}, {{-1, SDL_GAMEPAD_AXIS_LEFT_TRIGGER}, {}}}};
const recomp::BindTable TOOLS = {TOOL, T, 2}; recomp::Bindings tools = recomp::DefaultBindings(TOOLS);
const recomp::BindAction STATEROWS[] = {recomp::kStateActions[0], recomp::kStateActions[1], recomp::kStateActions[2], recomp::kStateActions[3], recomp::kQuitAction};
const recomp::BindTable STATES = {STATEROWS, 5, 2}; recomp::Bindings states = recomp::DefaultBindings(STATES);
const recomp::BindTable HOTS = {recomp::kHotActions, recomp::kHotActionCount, 2}; recomp::Bindings hots = recomp::DefaultBindings(HOTS);
recomp::Bindings now = recomp::DefaultBindings(TABLE); recomp::PadChoices choices; std::string file;
SDL_Gamepad *seat[recomp::kBindMaxPlayers]; recomp::sdl::ButtonSetup setup; Uint64 asked;

using Line = std::tuple<std::string, std::string, std::string>;	// section, key, value; every other line of the file stays
void write(const std::vector<Line> &set) {
	if (file.empty() || set.empty()) return;
	const auto trim = [](const std::string &t) { const size_t a = t.find_first_not_of(" \t\r"), b = t.find_last_not_of(" \t\r"); return a == std::string::npos ? std::string() : t.substr(a, b - a + 1); };
	std::vector<std::string> lines; { std::ifstream in(file); for (std::string l; std::getline(in, l);) lines.push_back(l); }
	for (const auto &[section, key, value] : set) {
		size_t end = 0; bool in = false, found = false, done = false;
		for (size_t i = 0; i < lines.size() && !done; i++) {
			const std::string t = trim(lines[i]);
			if (!t.empty() && t[0] == '[') { in = t == "[" + section + "]"; if (in) end = i + 1, found = true; }
			else if (in && !t.empty()) { end = i + 1; if (trim(t.substr(0, t.find('='))) == key) lines[i] = key + "=" + value, done = true; }
		}
		if (done) continue;
		if (!found) { if (!lines.empty() && !trim(lines.back()).empty()) lines.push_back(""); lines.push_back("[" + section + "]"); end = lines.size(); }
		lines.insert(lines.begin() + end, key + "=" + value);
	}
	const std::string part = file + ".part"; { std::ofstream out(part); for (auto &l : lines) out << l << "\n"; if (!out) return; }
	std::remove(file.c_str()); std::rename(part.c_str(), file.c_str());
}
bool moves(int p, recomp::PadInput i) { for (int a = 0; a < N; a++) if (now.pad[p][a] == i) return true; return false; }
bool keeps(int p, recomp::PadInput i) { for (int a = 0; a < STATES.count; a++) if (states.pad[p][a] == i) return true; return false; }
// The file is every game's: a tool on a button that 6 plays with takes 6's own instead, if that one is free
void spare() { for (int p = 0; p < 2; p++) for (int t = 0; t < T; t++) if (const auto own = TOOL[t].pad[0]; moves(p, tools.pad[p][t]) && !moves(p, own)) tools.pad[p][t] = own; }
void put(std::vector<Line> &set, int p, int a, bool pad) { set.emplace_back(recomp::BindingSection(pad, p), ACTIONS[a].name, pad ? recomp::PadText(now.pad[p][a]) : recomp::KeyText(now.key[p][a])); }
}

void buttons6read(const std::string &settings) {
	file = settings; if (file.empty()) return;
	now = recomp::LoadBindings(file, TABLE); tools = recomp::LoadBindings(file, TOOLS); states = recomp::LoadBindings(file, STATES); hots = recomp::LoadBindings(file, HOTS); choices = recomp::LoadPadChoices(file); spare();
}
void buttons6again() { if (!setup.IsOpen()) buttons6read(std::string(file)); }
void buttons6rumble(int p, int v) { if (seat[p]) SDL_RumbleGamepad(seat[p], (Uint16)v, (Uint16)v, 100); }	// (100 ms: ends by itself if the program stands still)
void buttons6now(const std::vector<SDL_Gamepad *> &pads, const bool *keys, unsigned out[2]) {
	for (auto &s : seat) s = nullptr;
	if (!pads.empty()) recomp::AssignPads(choices, pads.data(), (int)pads.size(), 2, seat);
	for (int p = 0; p < 2; p++) {
		unsigned b = 0; SDL_Gamepad *g = seat[p];
		for (int a = 0; a < N; a++) {
			const SDL_Scancode k = now.key[p][a]; const recomp::PadInput i = now.pad[p][a];
			if ((k != SDL_SCANCODE_UNKNOWN && keys[k]) || (g && ((i.button >= 0 && SDL_GetGamepadButton(g, (SDL_GamepadButton)i.button)) || (i.axis >= 0 && SDL_GetGamepadAxis(g, (SDL_GamepadAxis)i.axis) > recomp::kTriggerPressed)))) b |= 1u << a;
		}
		if (const recomp::PadInput y{SDL_GAMEPAD_BUTTON_NORTH, -1}; g && !moves(p, y) && !keeps(p, y) && SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_NORTH)) b |= 1u << 7;	// (Y changes the weapon too, as it used to, while nothing else is on it)
		if (g) { const int x = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX), y = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTY); b |= (x < -16000 ? 4 : 0) | (x > 16000 ? 8 : 0) | (y < -16000 ? 1 : 0) | (y > 16000 ? 2 : 0); }
		out[p] = b;
	}
}
unsigned buttons6tools(const std::vector<SDL_Gamepad *> &pads, const bool *keys) {	// (a key or button the game itself has is no tool)
	unsigned b = 0;
	for (int p = 0; p < 2; p++) for (int t = 0; t < T; t++) {
		const SDL_Scancode k = tools.key[p][t]; const recomp::PadInput i = tools.pad[p][t]; SDL_Gamepad *g = seat[p]; const bool taken = moves(p, i);
		if (k != SDL_SCANCODE_UNKNOWN && keys[k] && !buttons6uses(k)) b |= 1u << t;
		if (!g || taken || ((i.button == SDL_GAMEPAD_BUTTON_RIGHT_STICK || i.button == SDL_GAMEPAD_BUTTON_LEFT_STICK) && SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_LEFT_STICK) && SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_RIGHT_STICK))) continue;	// (both sticks: a video)
		if ((i.button >= 0 && SDL_GetGamepadButton(g, (SDL_GamepadButton)i.button)) || (i.axis >= 0 && SDL_GetGamepadAxis(g, (SDL_GamepadAxis)i.axis) > recomp::kTriggerPressed)) b |= 1u << t;
	}
	return b;
}
unsigned buttons6off(const std::vector<SDL_Gamepad *> &pads, const bool *keys) {
	const recomp::Bindings all = tools; for (int p = 0; p < 2; p++) for (int t : {3, 4}) if (tools.pad[p][t] == TOOL[t].pad[p]) tools.pad[p][t] = {};
	const unsigned b = buttons6tools(pads, keys); tools = all; return b & 24;
}
unsigned buttons6states(const std::vector<SDL_Gamepad *> &pads, const bool *keys) {	// (as with the tools)
	unsigned b = 0;
	for (int p = 0; p < 2; p++) for (int t = 0; t < STATES.count; t++) {
		const SDL_Scancode k = states.key[p][t]; const recomp::PadInput i = states.pad[p][t]; SDL_Gamepad *g = seat[p];
		if (k != SDL_SCANCODE_UNKNOWN && keys[k] && !buttons6uses(k)) b |= 1u << t;
		if (g && !moves(p, i) && ((i.button >= 0 && SDL_GetGamepadButton(g, (SDL_GamepadButton)i.button)) || (i.axis >= 0 && SDL_GetGamepadAxis(g, (SDL_GamepadAxis)i.axis) > recomp::kTriggerPressed))) b |= 1u << t;
	}
	return b;
}
int buttons6hot(SDL_Scancode key) {
	if (key == SDL_SCANCODE_UNKNOWN || buttons6uses(key)) return -1;
	for (int p = 0; p < 2; p++) for (int t = 0; t < T; t++) if (tools.key[p][t] == key) return -1;
	return recomp::HotOfKey(hots, HOTS, key);
}
bool buttons6bound(SDL_Scancode key) {
	for (int p = 0; p < 2; p++) { for (int t = 0; t < T; t++) if (tools.key[p][t] == key) return true; for (int t = 0; t < STATES.count; t++) if (states.key[p][t] == key) return true; }
	return buttons6uses(key);
}
bool buttons6uses(SDL_Scancode key) { for (auto &p : {now.key[0], now.key[1]}) for (int a = 0; a < N; a++) if (p[a] == key) return true; return false; }
bool buttons6select(SDL_JoystickID id, bool free) {
	static const bool chosen = recomp::MenuButtonsFromEnvironment() != recomp::MenuButtons::Chord; const recomp::PadInput back{SDL_GAMEPAD_BUTTON_BACK, -1};
	for (int p = 0; p < 2; p++) if (id ? seat[p] && SDL_GetGamepadID(seat[p]) == id : !p) {
		for (int a = 0; a < N; a++) if (now.pad[p][a] == back && (a != N - 1 || !free)) return false;
		for (int t = 0; t < T; t++) if (tools.pad[p][t] == back) return false;
		return chosen && !keeps(p, back);
	}
	return false;
}
bool buttons6nocoin() { for (int p = 0; p < 2; p++) if (seat[p] && now.pad[p][N - 1] == recomp::PadInput{}) return true; return false; }
void buttons6setup(bool free, bool onlyCoin) {
	std::vector<std::string> names, labels = {"SHOOT", "JUMP", "GRENADE", "WEAPON", "SLUG"}; std::vector<int> buttons;
	for (int a = kFirst; a < kFirst + kShots; a++) names.push_back(ACTIONS[a].title), buttons.push_back(a);
	const int ways[4] = {0, 1, 2, 3}; const recomp::Bindings b = now;
	setup.Start(recomp::sdl::SixButtonSteps(names, labels, ways, buttons, 9, free && !onlyCoin ? -1 : 10), 2,
		[](SDL_JoystickID id) { for (int p = 0; p < 2; p++) if (seat[p] && SDL_GetGamepadID(seat[p]) == id) return p; return -1; },
		[b](int p, bool pad, int a) { return pad ? recomp::sdl::PanelInput{b.pad[p][a].button, b.pad[p][a].axis, SDL_SCANCODE_UNKNOWN} : recomp::sdl::PanelInput{-1, -1, b.key[p][a]}; },
		recomp::sdl::PanelLayout{4, 2, 1, "Only in Metal Slug 6"}, onlyCoin ? 10 : -1);
}
bool buttons6open() { return setup.IsOpen(); }
const char *buttons6event(const SDL_Event &event, int width, int height, float scale) {
	SDL_Event e = event;
	if (e.type == SDL_EVENT_MOUSE_MOTION) e.motion.x *= scale, e.motion.y *= scale;
	if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) e.button.x *= scale, e.button.y *= scale;
	const recomp::sdl::MenuPlace place{0, 0, (float)width, (float)height, width, height, 0};
	const auto r = setup.Event(e, nullptr, &place);
	if (r != recomp::sdl::ButtonSetup::Result::Done) return setup.IsOpen() ? nullptr : "Your buttons are as they were.";
	const int player = setup.Player(); const bool pad = setup.Gamepad();
	const auto changed = recomp::sdl::ApplyButtonSetup(now, TABLE, player, pad, setup.Changed());
	std::vector<Line> set; for (const auto &[p, a] : changed) put(set, p, a, pad);
	spare(); write(set); return changed.empty() ? "Your buttons are as they were." : "Your buttons are set.";
}
void buttons6draw(uint32_t *pixels, int width, int height) { setup.Draw(pixels, width, height, 0); }
const char *buttons6reset() {
	const Uint64 t = SDL_GetTicks() + 1;
	if (!asked || t - asked > 5000) { asked = t; return "Press it again to put both players' buttons back."; }
	asked = 0; now = recomp::DefaultBindings(TABLE); spare(); std::vector<Line> set;
	for (int p = 0; p < 2; p++) for (int a = 0; a < N; a++) put(set, p, a, false), put(set, p, a, true);
	write(set); return "Both players' buttons are back as they first were.";
}
