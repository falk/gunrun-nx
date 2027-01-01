// What the player of 6 needs on a phone (Android): one finger in the menu, the touch controls that make room for it, the rows that mean nothing
// there, and "go on where you were". Everything for a phone is behind SLUG_PHONE (android.sh). Elsewhere not a word of it is left.
#pragma once
#ifndef SLUG_PHONE
#define PHONE(...)
#define PHONE_OR(there, here) here
#else
#define PHONE(...) __VA_ARGS__
#define PHONE_OR(there, here) there
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "menu.h"
#include "menu_layout.h"
#include "slug_capture_words.h"
#include "slug_finger.h"
#include "slug_tabs.h"
int menu6mouse(int what, float x, float y);
namespace phone6 {
extern bool placeAsked();	// phone6.cpp: Game6Activity.ask
inline bool Asked() { return placeAsked(); }
inline void Start() {
	if (const char *log = getenv("RECOMP_LOG"); log && freopen(log, "w", stderr)) setvbuf(stderr, nullptr, _IOLBF, 0);
	SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");	// (a finger is no mouse as well: it would count twice)
	SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
}
// While it lives the menu is open, and the touch controls are away (GameMenu.java)
struct Menu {
	bool on;
	explicit Menu(bool o) : on(o) { if (on) SDL_SendAndroidMessage(0x8000, 1); }
	~Menu() { if (on) SDL_SendAndroidMessage(0x8000, 0); }
};
// w, h: the menu's own picture. The panel for the buttons knows only the mouse: there a finger becomes one, scale being what it multiplies a mouse's place with
inline bool Finger(SDL_Event &e, int w, int h, bool panel, int &result, float scale) {
	if (e.type != SDL_EVENT_FINGER_DOWN && e.type != SDL_EVENT_FINGER_MOTION && e.type != SDL_EVENT_FINGER_UP) return false;
	const SDL_TouchFingerEvent f = e.tfinger;
	const float x = f.x * w, y = f.y * h;
	if (!panel) {
		const int what = f.type == SDL_EVENT_FINGER_DOWN ? SLUG_FINGER_DOWN : f.type == SDL_EVENT_FINGER_UP ? SLUG_FINGER_UP : SLUG_FINGER_MOVES;
		result = slug_finger(what, (long long)f.fingerID, x, y, (float)h, menu6mouse);
		return true;
	}
	SDL_Event m;
	SDL_zero(m);
	if (f.type == SDL_EVENT_FINGER_DOWN) {
		m.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
		m.button.button = SDL_BUTTON_LEFT; m.button.down = true; m.button.clicks = 1; m.button.x = x / scale; m.button.y = y / scale;
	} else {
		m.type = SDL_EVENT_MOUSE_MOTION;
		m.motion.x = x / scale; m.motion.y = y / scale;
	}
	m.common.timestamp = f.timestamp;
	e = m;
	return true;
}
inline bool Not(const std::string &title) {	// (the app always fills the screen, Android stops it when another one is in front, and OpenGL draws the shaders)
	for (const char *one : {"Full screen", "V-Sync", "Graphics driver", "Pause when you switch away", "Mute in the background", "Esc closes the game", SLUG_CAP_FOLDER})
		if (title == one) return true;
	return false;
}
inline void Rows(recomp::MenuConfig &mc) {
	for (auto &f : mc.features) if (Not(f.title)) f.category = slug::kAbsent;
	for (auto &c : mc.commands) if (Not(c.title)) c.category = slug::kAbsent;
	const auto out = [](const recomp::MenuRow &r) { return r.kind != recomp::MenuRow::Page && Not(r.title); };
	for (auto &tab : mc.tabs) tab.rows.erase(std::remove_if(tab.rows.begin(), tab.rows.end(), out), tab.rows.end());
}
}
#endif
