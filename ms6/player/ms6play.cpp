// Metal Slug 6 recomp: our own small front end (SDL3 + the libretro core + ms6_game.dll).
// The game and the BIOS are read at run time from the player's mslug6.zip; nothing of them is in this program.
#ifndef SLUG_PHONE	// (there the app calls main: SDL_main)
#define SDL_MAIN_HANDLED
#endif
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_opengl.h>
#ifdef _WIN32
#include <windows.h>
#define LIB_CORE "flycast_libretro.dll"
#define LIB_GAME "ms6_game.dll"
#elif defined(SLUG_PHONE)
#include "win_linux.h"
#define LIB_CORE "libms6core.so"	// (bare names: Android finds them in the app)
#define LIB_GAME "libms6_game.so"
#elif defined(__APPLE__)
#include "win_linux.h"
#define LIB_CORE "flycast_libretro.dylib"
#define LIB_GAME "libms6_game.dylib"
#else
#include "win_linux.h"
#define LIB_CORE "flycast_libretro.so"
#define LIB_GAME "libms6_game.so"
#endif
#ifdef SLUG_PHONE	// (OpenGL ES 3.0)
#define GLSL "#version 300 es\nprecision highp float; precision highp int; precision highp sampler2D;"
#define FINE 0
#elif defined(__APPLE__)
#define GLSL "#version 150"	// (the oldest a core profile takes there)
#define FINE SDL_WINDOW_HIGH_PIXEL_DENSITY	// (a Retina screen's own pixels, not half of them made larger)
#else
#define GLSL "#version 130"
#define FINE 0
#endif
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include "libretro.h"
#include <array>
#include "menu6.h"
#include "over6.h"
#include "wait6.h"
#include "slug_crt.h"
#include "buttons6.h"
#include "launcher/src/bindings.h"
#include "rewind6.h"
#include "slug_capture.h"
#include "slug_capture_words.h"
#include "slug_run_facts.h"
#include <zlib.h>
#include <future>
#include <filesystem>
#include <ctime>
#include "shade6.h"
#include "state_slots.h"
#include "slug_attack.h"
#include "slug_boss_late.h"
#include "slug_debug.h"
#include "hud.h"
#include "slug_winsize.h"
#include "slug_fast_sound.h"
#include "music6.h"
#include "phone6.h"
#ifdef SLUG_PHONE
#include <EGL/egl.h>
#endif

static const char *USAGE =
	"ms6play --roms FOLDER [--wide [--area full|original]] [--fullscreen] [--save FOLDER] [--no-vsync] [--log]\n"
	"--area full (default): players walk and shoot to the wide edges; original: same picture, original limits\n"
	"checks only (hidden window, dummy audio): --frames N [--shot F:path.png]... [--input from-to:key,...;...]\n"
	"                                          [--wav path] [--mute] [--window-shot path.png] [--nopace]\n"
	"                                          [--seq from-to/step:folder] [--ram F:path]... [--ta F]\n"
	"--settings FILE: the launcher's settings.ini, [features], by the names of the other games' menus\n"
	"--load N: go on from that slot (0 the place left over a restart, 100 the autosave)\n"
	"keys: F5 save state, F9 load state, F6/F7 slot, P pause, O frame advance, Tab fast forward (if on), F2 test menu, F3 service, F12 screenshot\n"
	"keys: arrows, Z shoot, X jump, C grenade, V change weapon, B slug attack, 1 start, 5 coin, F11 full screen, Esc menu\n"
	"player 2: W A S D, G shoot, H jump, J grenade, K change weapon, L slug attack, 2 start, 6 coin; or the second gamepad\n";

static retro_hw_render_callback hw{};
static unsigned fbo, color, depth, frameNo, lastW = 640, lastH = 480;
static bool haveFrame, hidden, showLog, avChanged, quit;
static std::string sysdir, savedir;
static retro_system_av_info av{};
static SDL_Window *window;
static SDL_AudioStream *stream;
static std::vector<int16_t> pending, wav;
static bool keepWav;
static unsigned long long audioFrames;
static unsigned buttons[2];	// per player: libretro joypad bits of this frame
static std::vector<SDL_Gamepad *> pads;

#define GLF(ret, name, ...) typedef ret (APIENTRY *T_##name)(__VA_ARGS__); static T_##name p_##name;
GLF(void, glGenFramebuffers, GLsizei, GLuint *) GLF(void, glBindFramebuffer, GLenum, GLuint)
GLF(void, glFramebufferTexture2D, GLenum, GLenum, GLenum, GLuint, GLint) GLF(void, glFramebufferRenderbuffer, GLenum, GLenum, GLenum, GLuint)
GLF(void, glGenRenderbuffers, GLsizei, GLuint *) GLF(void, glBindRenderbuffer, GLenum, GLuint) GLF(void, glRenderbufferStorage, GLenum, GLenum, GLsizei, GLsizei)
GLF(GLboolean, glIsEnabled, GLenum)
GLF(void, glBlitFramebuffer, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum)
GLF(void, glClear, GLbitfield) GLF(void, glClearColor, GLfloat, GLfloat, GLfloat, GLfloat) GLF(void, glDisable, GLenum) GLF(void, glEnable, GLenum) GLF(void, glScissor, GLint, GLint, GLsizei, GLsizei)
GLF(void, glColorMask, GLboolean, GLboolean, GLboolean, GLboolean) GLF(void, glReadPixels, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *)
GLF(void, glPixelStorei, GLenum, GLint) GLF(void, glGenTextures, GLsizei, GLuint *) GLF(void, glBindTexture, GLenum, GLuint)
GLF(void, glTexImage2D, GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)

static void loadGl() {
#define L(n) p_##n = (T_##n)SDL_GL_GetProcAddress(#n)
	L(glGenFramebuffers); L(glBindFramebuffer); L(glFramebufferTexture2D); L(glFramebufferRenderbuffer); L(glGenRenderbuffers);
	L(glBindRenderbuffer); L(glRenderbufferStorage); L(glBlitFramebuffer); L(glIsEnabled); L(glClear); L(glClearColor); L(glDisable); L(glEnable); L(glScissor); L(glColorMask);
	L(glReadPixels); L(glPixelStorei); L(glGenTextures); L(glBindTexture); L(glTexImage2D);
}
static void fail(const std::string &msg) {
	fprintf(stderr, "%s\n", msg.c_str());
	if (!hidden) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Metal Slug 6", msg.c_str(), nullptr);
#ifdef SLUG_PHONE
	fflush(nullptr); _Exit(1);	// (its threads may still run)
#endif
	exit(1);
}
static uintptr_t getFbo() { return fbo; }
static unsigned halfFbo, halfColor, halfW, halfH, halfHold; static bool halfReady; static unsigned halfShown, halfDropped; static double halfWork, halfLate;
static void keepHalf() {	// called by the core with the halfway picture in fbo
	if (!halfFbo) {
		p_glGenTextures(1, &halfColor); p_glBindTexture(GL_TEXTURE_2D, halfColor); p_glTexImage2D(GL_TEXTURE_2D, 0, 0x8058, 2048, 2048, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		p_glGenFramebuffers(1, &halfFbo); p_glBindFramebuffer(0x8D40, halfFbo); p_glFramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, halfColor, 0);
	}
	const bool cut = p_glIsEnabled(GL_SCISSOR_TEST); p_glDisable(GL_SCISSOR_TEST);
	p_glBindFramebuffer(0x8CA8, fbo); p_glBindFramebuffer(0x8CA9, halfFbo);
	p_glBlitFramebuffer(0, 0, 2048, 2048, 0, 0, 2048, 2048, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	if (cut) p_glEnable(GL_SCISSOR_TEST);
	halfReady = true; halfW = lastW; halfH = lastH;
}
static retro_proc_address_t getProc(const char *s) { return (retro_proc_address_t)SDL_GL_GetProcAddress(s); }
static void logCb(enum retro_log_level level, const char *fmt, ...) {
	if (!showLog && level < RETRO_LOG_ERROR) return;
	va_list a; va_start(a, fmt); vfprintf(stderr, fmt, a); va_end(a);
}
static bool env(unsigned cmd, void *data) {
	switch (cmd) {
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char **)data = sysdir.c_str(); return true;
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char **)data = savedir.c_str(); return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: return true;
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((retro_log_callback *)data)->log = logCb; return true;
	case RETRO_ENVIRONMENT_SET_HW_RENDER: {
		retro_hw_render_callback *cb = (retro_hw_render_callback *)data;
#ifdef SLUG_PHONE
		if (cb->context_type != RETRO_HW_CONTEXT_OPENGLES2 && cb->context_type != RETRO_HW_CONTEXT_OPENGLES3) return false;	// (the core says 2 for 3 as well: glsm.c)
#else
		if (cb->context_type != RETRO_HW_CONTEXT_OPENGL && cb->context_type != RETRO_HW_CONTEXT_OPENGL_CORE) return false;
#endif
		cb->get_current_framebuffer = getFbo; cb->get_proc_address = getProc; hw = *cb; return true;
	}
	case RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER: *(unsigned *)data = PHONE_OR(RETRO_HW_CONTEXT_OPENGLES3, RETRO_HW_CONTEXT_OPENGL); return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		retro_variable *v = (retro_variable *)data;
		static const struct { const char *k, *v; } o[] = {
			{"reicast_internal_resolution", "640x480"}, {"reicast_threaded_rendering", "disabled"}, {"reicast_hle_bios", "disabled"},
			{"reicast_enable_dsp", "enabled"}, {"reicast_allow_service_buttons", "enabled"}, {"reicast_alpha_sorting", "per-triangle (normal)"}};
		if (!strcmp(v->key, "reicast_alpha_sorting") && getenv("MS6_SORT")) { v->value = getenv("MS6_SORT"); return true; }	// checks
		for (auto &e : o) if (!strcmp(v->key, e.k)) { v->value = e.v; return true; }
		v->value = nullptr; return false;
	}
	case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool *)data = false; return true;
	case RETRO_ENVIRONMENT_GET_CAN_DUPE: *(bool *)data = true; return true;
	case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: av = *(retro_system_av_info *)data; avChanged = true; return true;
	case RETRO_ENVIRONMENT_SET_GEOMETRY: av.geometry = *(retro_game_geometry *)data; return true;
	case RETRO_ENVIRONMENT_SHUTDOWN: quit = true; return true;
	default: return false;
	}
}
static void video(const void *data, unsigned w, unsigned h, size_t) {
	if (data == RETRO_HW_FRAME_BUFFER_VALID) { lastW = w; lastH = h; haveFrame = true; }
}
static void audio1(int16_t l, int16_t r) { pending.push_back(l); pending.push_back(r); }
static size_t audioN(const int16_t *d, size_t n) { pending.insert(pending.end(), d, d + 2 * n); return n; }
static void poll() {}
static int16_t input(unsigned port, unsigned device, unsigned, unsigned id) {
	if (port > 1 || (device & 0xff) != RETRO_DEVICE_JOYPAD) return 0;
	if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return (int16_t)buttons[port];
	return id < 16 && (buttons[port] & (1u << id));
}

// Game buttons: BTN1 shoot = B, BTN2 jump = A, BTN3 grenade = Y, BTN4 slug attack = X, BTN5 weapon = R
enum { B_TEST = 14, B_SERVICE = 15, B_B = 0, B_Y = 1, B_SEL = 2, B_START = 3, B_UP = 4, B_DOWN = 5, B_LEFT = 6, B_RIGHT = 7, B_A = 8, B_X = 9, B_R = 11 };
struct Key { const char *name; SDL_Scancode code; int bit; int player = 0; };
static const Key KEYS[] = {
	{"up", SDL_SCANCODE_UP, B_UP}, {"down", SDL_SCANCODE_DOWN, B_DOWN}, {"left", SDL_SCANCODE_LEFT, B_LEFT}, {"right", SDL_SCANCODE_RIGHT, B_RIGHT},
	{"z", SDL_SCANCODE_Z, B_B}, {"x", SDL_SCANCODE_X, B_A}, {"c", SDL_SCANCODE_C, B_Y}, {"v", SDL_SCANCODE_V, B_R}, {"b", SDL_SCANCODE_B, B_X},
	{"1", SDL_SCANCODE_1, B_START}, {"5", SDL_SCANCODE_5, B_SEL},
	{"w", SDL_SCANCODE_W, B_UP, 1}, {"s", SDL_SCANCODE_S, B_DOWN, 1}, {"a", SDL_SCANCODE_A, B_LEFT, 1}, {"d", SDL_SCANCODE_D, B_RIGHT, 1},
	{"g", SDL_SCANCODE_G, B_B, 1}, {"h", SDL_SCANCODE_H, B_A, 1}, {"j", SDL_SCANCODE_J, B_Y, 1}, {"k", SDL_SCANCODE_K, B_R, 1}, {"l", SDL_SCANCODE_L, B_X, 1},
	{"2", SDL_SCANCODE_2, B_START, 1}, {"6", SDL_SCANCODE_6, B_SEL, 1}};
struct PadMap { SDL_GamepadButton b; int bit; };
static const PadMap PAD[] = {
	{SDL_GAMEPAD_BUTTON_DPAD_UP, B_UP}, {SDL_GAMEPAD_BUTTON_DPAD_DOWN, B_DOWN}, {SDL_GAMEPAD_BUTTON_DPAD_LEFT, B_LEFT},
	{SDL_GAMEPAD_BUTTON_DPAD_RIGHT, B_RIGHT}, {SDL_GAMEPAD_BUTTON_WEST, B_B}, {SDL_GAMEPAD_BUTTON_SOUTH, B_A},
	{SDL_GAMEPAD_BUTTON_EAST, B_Y}, {SDL_GAMEPAD_BUTTON_NORTH, B_R}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, B_X},
	{SDL_GAMEPAD_BUTTON_START, B_START}, {SDL_GAMEPAD_BUTTON_BACK, B_SEL}};

struct Range { unsigned from, to; unsigned bits[2]; };
static std::vector<Range> parseInput(const std::string &s) {	// "100-110:5;200-300:right,z"
	std::vector<Range> out;
	size_t p = 0;
	while (p < s.size()) {
		size_t e = s.find(';', p); if (e == std::string::npos) e = s.size();
		std::string item = s.substr(p, e - p); p = e + 1;
		unsigned a, b; int n = 0;
		if (sscanf(item.c_str(), "%u-%u:%n", &a, &b, &n) != 2 || !n) continue;
		unsigned bits[2] = {}; std::string keys = item.substr(n) + ",";
		for (size_t q = 0, c; (c = keys.find(',', q)) != std::string::npos; q = c + 1)
			for (auto &k : KEYS) if (keys.substr(q, c - q) == k.name) bits[k.player] |= 1u << k.bit;
		out.push_back({a, b, {bits[0], bits[1]}});
	}
	return out;
}
static int pointAsk; static unsigned toolsHeld;	// (buttons6tools)
static bool menuAsked;
static bool pairDone, pairKept;	// (answered already, until one of them is let go; kept from the game until both are)
static bool pair(const SDL_Event &e) {
	static std::map<SDL_JoystickID, int> held;
	if (e.type == SDL_EVENT_GAMEPAD_REMOVED) { held.erase(e.gdevice.which); pairDone = pairKept = false; return false; }
	if (e.type != SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.type != SDL_EVENT_GAMEPAD_BUTTON_UP) return false;
	const int bit = e.gbutton.button == SDL_GAMEPAD_BUTTON_START ? 1 : e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK ? 2 : 0; if (!bit) return false;
	int &h = held[e.gbutton.which];
	if (e.type == SDL_EVENT_GAMEPAD_BUTTON_UP) { h &= ~bit; pairDone = false; if (!h) pairKept = false; return false; }
	h |= bit; if (pairDone || (h != 3 && !(bit == 2 && buttons6select(e.gbutton.which, !set6(S_COINS))))) return false;
	return pairDone = pairKept = true;
}
// checks only (hidden runs): MS6_PAD=letters, one each 8 looks: a pretended gamepad's s b Start and Select down, S B up, x X both at once, P the panel for the buttons, p stopped, 1..8 west south east north, the shoulders and the triggers for as long, . nothing (and what the game gets, as it changes)
static const char *const padTest = getenv("MS6_PAD"); static bool padStop;
static void padStep(bool inMenu) {
	static SDL_Joystick *joy; static int looks; static size_t at;
	if (!joy) {
		SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1"); SDL_InitSubSystem(SDL_INIT_GAMEPAD);
		SDL_VirtualJoystickDesc d; SDL_INIT_INTERFACE(&d); d.type = SDL_JOYSTICK_TYPE_GAMEPAD; d.naxes = SDL_GAMEPAD_AXIS_COUNT; d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT; d.name = "test";
		joy = SDL_OpenJoystick(SDL_AttachVirtualJoystick(&d)); if (!joy) { printf("PAD none: %s\n", SDL_GetError()); return; }
	}
	if (++looks % 8 || at >= strlen(padTest)) return;
	if (at) printf("PAD %zu %c menu %d panel %d\n", at, padTest[at - 1], (int)inMenu, (int)buttons6open()), fflush(stdout);
	const char c = padTest[at++]; const auto set = [&](int b, bool on) { SDL_SetJoystickVirtualButton(joy, b, on); };
	if (strchr("sSxX", c)) set(SDL_GAMEPAD_BUTTON_START, c == 's' || c == 'x');
	if (strchr("bBxX", c)) set(SDL_GAMEPAD_BUTTON_BACK, c == 'b' || c == 'x');
	for (int i = 0; i < 6; i++) { static const int b[] = {SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER}; set(b[i], c == '1' + i); }
	SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, c == '7' ? 32767 : -32768); SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, c == '8' ? 32767 : -32768);
	if (c == 'P' && inMenu) buttons6setup(!set6(S_COINS)); if (c == 'p') padStop = true;
}
static void readInput() {	// buttons6.h's order into the game's
	static const int BIT[] = {B_UP, B_DOWN, B_LEFT, B_RIGHT, B_B, B_A, B_Y, B_R, B_X, B_START, B_SEL};
	const bool *ks = SDL_GetKeyboardState(nullptr); unsigned now[2]; buttons6now(pads, ks, now);
	const bool alt = SDL_GetModState() & SDL_KMOD_ALT;
	for (int p = 0; p < 2; p++) { buttons[p] = 0; for (int a = 0; a < 11 && !alt; a++) if (now[p] & 1u << a) buttons[p] |= 1u << BIT[a]; }
	if (padTest) { static unsigned was[2]; for (int p = 0; p < 2; p++) if (buttons[p] != was[p]) printf("HOLDS %d %05x\n", p + 1, was[p] = buttons[p]), fflush(stdout); }
	for (int k = 1; k < SDL_SCANCODE_COUNT; k++) if (ks[k]) { const int hot = buttons6hot((SDL_Scancode)k); if (hot == recomp::kHotTest) buttons[0] |= 1u << B_TEST; if (hot == recomp::kHotService) buttons[0] |= 1u << B_SERVICE; }
	{ const unsigned t = buttons6tools(pads, ks), fresh = t & ~toolsHeld; toolsHeld = t; if (set6(S_REWIND) && t & 16) pointAsk = 0; else if (set6(S_POINT) && fresh & 7) pointAsk = fresh & 2 ? 1 : fresh & 1 ? 2 : 3; }
	if (pairKept) for (unsigned &b : buttons) b &= ~(1u << B_START | 1u << B_SEL);	// (the menu was closed with them)
}
// The game's own test menu's settings: where the menu keeps them (8CE93444..47), and the copy the game takes from there when it starts up
static int asked = getenv("SLUG_START") ? atoi(getenv("SLUG_START")) - 1 : -1;	// (Pick a mission, once; Start there takes the menu's)
static const int askedFrom = getenv("SLUG_FROM") ? atoi(getenv("SLUG_FROM")) : 0;	// (and where in it, by S_WHERE's numbers)
static int stageOf(int mission) {
	static const unsigned char first[] = {0, 4, 9, 14, 18}, last[] = {3, 7, 13, 17, 23}; const int w = slugattack::On() ? 0 : asked >= 0 ? askedFrom : set6(S_WHERE), a = first[mission], z = last[mission];
	const int at = !w ? a : w == 5 ? z : std::min(a + w, z - 1); return at == 6 ? 5 : at;
}
static void missionList(unsigned out[10][2], bool own = false) {	// (as the game has it, but for the places asked for)
	static const unsigned all[10][2] = {{0x8c30aaa0}, {0x8c30abe4}, {0x8c30acf4}, {0x8c30ae84}, {0x8c30afd0, 4}, {0x8c30b1a4}, {0x8c30b24c}, {0x8c30b2b4}, {0x8c30b31c}, {0x8c30b384}};
	static const unsigned char first[] = {0, 4, 9, 14, 18}; memcpy(out, all, sizeof all); if (own) return;
	// only the mission a game begins with: a last boss come to straight from the boss before counts as beaten at once, by the game
	const int m = asked >= 0 && asked < 5 ? asked : set6(S_START); out[m][0] += 0x34 * (stageOf(m) - first[m]);	// (a mission's stages, 0x34 bytes each, one behind the other)
}
static void gameSettings(unsigned char *ram) {
	static const int level[] = {3, 0, 1, 2, 4, 5, 6, 7}, lives[] = {3, 1, 2, 4, 5, 6, 7, 8, 9};	// (the usual one comes first in the rows)
	const struct { int row, v; unsigned menu, now; } o[] = {{S_LIVES, lives[set6(S_LIVES)], 0xE93444, 0x2EF834}, {S_CONTINUE, !set6(S_CONTINUE), 0xE93445, 0x2EF835},
			{S_DIFFICULTY, level[set6(S_DIFFICULTY)], 0xE93446, 0x2EF836}, {S_TIME, set6(S_TIME), 0xE93447, 0x386910}, {S_BLOOD, !set6(S_BLOOD), 0xE93449, 0x2EF838}, {S_DEMO, !set6(S_DEMO), 0x386911, 0x386911},
			{S_LANG, set6(S_LANG) ? 3 : 0, 0x386913, 0x38693F}};
	const bool arcade = slugattack::On() && !slugattack::Timed();	// (a Speedrun has the player's own)
	for (auto &i : o) if (!arcade || i.row == S_LANG || i.row == S_COINS) ram[i.menu] = ram[i.now] = (unsigned char)i.v;	// (our rows always count, chosen or as they first are; the test menu keeps what we have no row for)
	if (slugattack::Timed()) return;	// (from Mission 1)
	if (arcade) {	// (a run has the arcade's own: 3 lives, level 4, 60, from Mission 1; the operator's settings are left as they are)
		for (auto &i : o) if (i.row != S_DEMO && i.row != S_COINS && i.row != S_LANG) ram[i.now] = i.row == S_LIVES || i.row == S_DIFFICULTY ? 3 : 0;
		return;
	}
	// Start at mission: the game's list of missions (8 bytes each, then the ending) moved up, so that a new game begins there and goes on in order
	static const unsigned list[] = {0x8c30aaa0, 0x8c30abe4, 0x8c30acf4, 0x8c30ae84, 0x8c30afd0, 0x8c30b1a4};
	const int k = asked >= 0 && asked < 5 ? asked : set6(S_START); bool good = true; for (int i = 0; i < 6; i++) good = good && !memcmp(ram + 0x237a50 + 8 * i, &list[i], 4);
	if (good && (k || stageOf(0))) { unsigned out[10][2]; missionList(out); memcpy(ram + 0x237a50, out[k], 8 * (10 - k)); }
}
// Easy ends after the 4th mission, and Hard finds its ending after the 5th, by the game's own count of missions done. Begun at a later one, the count is put right once that mission has loaded, and the list back: from there on
// everything is as if the ones before had been played. Back at the title the list is moved up again for the next game. (8C333F88: 1 Easy, 2 Hard; 8C3BCCB8: the object that runs the
// missions, its count at +6)
static void easyMission(unsigned char *ram) {
	static unsigned go[10][2], own[10][2]; static int back = -1; if (back < 0) missionList(go), missionList(own, true); const bool playing = ram[0x333f90] == 3;
	unsigned first; memcpy(&first, ram + 0x237a50, 4);
	if (back >= 0 && !playing && first == own[0][0]) { memcpy(ram + 0x237a50, go[back], 8 * (10 - back)); back = -1; return; }
	if (!playing || (ram[0x333f88] != 1 && ram[0x333f88] != 2)) return;
	unsigned fn, at; unsigned short now; memcpy(&fn, ram + 0x3bccc0, 4); memcpy(&at, ram + 0x3bcd68, 4); memcpy(&now, ram + 0x3fb922, 2);
	if (fn < 0x8c069000 || fn >= 0x8c06c000 || at != 0x8c3d3cf0 || ram[0x3d3cf6]) return;
	// (begun at a later part: a stage names the next one by its place in the mission, so the list goes back for that too, and the stage's own place, +7, is put right)
	for (int k = 0; k < 5; k++) if ((k || go[0][0] != own[0][0]) && first == go[k][0] && now == stageOf(k)) { ram[0x3d3cf6] = ram[0x3fb93a] = (unsigned char)k; ram[0x3d3cf7] = (unsigned char)((go[k][0] - own[k][0]) / 0x34); memcpy(ram + 0x237a50, own, sizeof own); back = k; return; }
}
// Boss Rush: every mission begins at its last stage, the boss's. As each has loaded, its line in the list and its place in the mission are put right, as in easyMission. Against one boss: the game begins
// there, and its count of missions is put right too
static void rushMission(unsigned char *ram) {
	static const unsigned char first[] = {0, 4, 9, 14, 18}, boss[] = {3, 7, 13, 17, 23}; static bool moved; unsigned own[10][2], end; missionList(own, true); unsigned char *const list = ram + 0x237a50; const int one = slugattack::Only();
	if (!slugattack::Rush()) { if (moved) memcpy(list, own, sizeof own); moved = false; return; }
	memcpy(&end, list + 40, 4); if (end != own[5][0]) return;	// (not there yet: the board has just started)
	if (ram[0x333f90] != 3) { for (int k = 0; k < 5; k++) { const int m = one ? one - 1 : k; const unsigned at[] = {own[m][0] + 0x34 * (boss[m] - first[m]), own[m][1]}; memcpy(list + 8 * k, at, 8); } moved = true; return; }
	unsigned fn, at, line; memcpy(&fn, ram + 0x3bccc0, 4); memcpy(&at, ram + 0x3bcd68, 4); const int k = one ? one - 1 : ram[0x3d3cf6], l = one ? 0 : k;
	if (fn < 0x8c069000 || fn >= 0x8c06c000 || at != 0x8c3d3cf0 || k > 4 || (ram[0x3fb922] | ram[0x3fb923] << 8) != boss[k]) return;
	memcpy(&line, list + 8 * l, 4); if (line == own[l][0]) return;
	ram[0x3fb93d] &= 0xfe;	// (bit 0: this mission is won. After Mission 4's boss the game leaves it on for the next one, which would be over at once)
	ram[0x3d3cf7] = (unsigned char)(boss[k] - first[k]); memcpy(list + 8 * l, own[l], one ? 40 : 4); if (one) ram[0x3d3cf6] = ram[0x3fb93a] = (unsigned char)k;
}
// Rapid fire: held, the button goes down for two pictures and up for two, on foot and in a Slug: every weapon fires once a press
static void rapidFire(const unsigned char *ram) {
	static unsigned since[2]; static bool down[2];
	for (int p = 0; p < 2; p++) {
		if (!(buttons[p] & 1u << B_B)) { down[p] = false; continue; }
		if (!down[p] || frameNo < since[p]) down[p] = true, since[p] = frameNo;
		const unsigned o = 0x3bce20 + p * 0xb4; unsigned fn, d; memcpy(&fn, ram + o + 8, 4); memcpy(&d, ram + o + 0xb0, 4);
		if (fn < 0x8c080000 || fn >= 0x8c085000 || d >> 24 != 0x8c) continue;	// (his own steps, 8C084800 on: in a Slug)
		if ((frameNo - since[p]) % 4 >= 2) buttons[p] &= ~(1u << B_B);
	}
}
static bool justLoaded, justMenu;
// Score attack: what the game itself says of player 1 after a picture (1 playing, 2 at the CONTINUE count, 3 out), of a game going on, and the score
static void attackStep(const unsigned char *ram) {
#if __has_include("slug_attack_table.h")
	static const char *const who[] = {"", "Marco", "Tarma", "Fio", "Eri", "Clark", "Ralf"}; if (const int w = ram[0x333f9c]; w >= 1 && w <= 6) slugattack::Soldier(who[w]);
	slugattack::Used(set6(S_RAPID), false);
#endif
	unsigned score; for (int k = score = 0; k < 4; k++) score = score * 100 + (ram[0x3869be + 3 - k] >> 4) * 10 + (ram[0x3869be + 3 - k] & 15);
	const int s = ram[0x3d3b0d], player = s == 2 ? 1 : s == 3 ? 2 : 3; const bool game = ram[0x3d3b10] == 1; const int mode = game ? 2 : 1;	// (2 playing, 3 at CONTINUE?, 5 over; the block is empty at the title and in the demos)
	slugattack::Step(player, mode, game, score, false);
}
static void attackBegin(const std::string &where, int kind) {	// (a Speedrun or Boss Rush: with the player's own difficulty and lives)
	static const char *const level[] = {"4", "1", "2", "3", "5", "6", "7", "8"}, *const lives[] = {"3", "1", "2", "4", "5", "6", "7", "8", "9"};
	const auto bosses = slugboss::BossNames(slugboss::kSix); const size_t one = std::max(kind - slugattack::kBossRush, 0);	// (his mission)
	slugattack::Begin(where, kind, one && one <= bosses.size() ? bosses[one - 1] : ""); slugattack::Rules(level[set6(S_DIFFICULTY)], lives[set6(S_LIVES)]);
}
// The clock of a Speedrun (slug_timer.h): what this picture is. The words: attackStep's, the autosave's and easyMission's
static slugtimer::Look runLook(const unsigned char *ram) {
	const auto rd = [&](unsigned a) { unsigned v; memcpy(&v, ram + a, 4); return v; }; slugtimer::Look look;
	if (ram[0x333f90] != 3 || ram[0x3d3b10] != 1) return look;
	look.plays = ram[0x3d3b0d] == 2; look.asked = ram[0x3d3b0d] > 2;	// (all his lives lost, whether the count is there already or not)
	const unsigned stage = rd(0x3FB920) >> 16, state = ram[0x3fb93d], o = 0x3bce20;	// (the state, a byte 3 to 5 have too: bit 1 the player may act)
	look.lands = stage < 4 && state & 2 && look.plays && ram[o + 36] & 0x80;	// (bit 7: his feet are on the ground; he can be steered before that, once he lets go of the parachute)
	if (stage == 23) for (unsigned b = 0x3bc9e8; b < 0x3d3a00; b += 0xb4) look.beaten |= rd(b + 8) == 0x8c110238;	// (the step the last boss takes with the last hit, and only then; nothing can hurt it after that)
	return look;
}
// Boss health bar (slug_boss_late.h)
static slugboss::Look bossNow;
static void bossStep(const unsigned char *ram, bool fresh) {
	static slugboss::LateFight fight; if (fresh) fight.Lost();
	if (!slugattack::BossBar(set6(S_BOSS)) || ram[0x333f90] != 3 || ram[0x3d3b10] != 1) { bossNow = {}; fight.Lost(); return; }
	bossNow = fight.Step(slugboss::kSix, ram[0x3fb922] | ram[0x3fb923] << 8, 512, runLook(ram).beaten, [ram](int i, uint32_t &step, int &left) {
		const unsigned o = 0x3bc9e8 + i * 0xb4; if (o >= 0x3d3a00 || ram[o + 3] != 0x8c) return;
		memcpy(&step, ram + o + 8, 4); left = (short)(ram[o + 140] | ram[o + 141] << 8);
	});
}
// 8C333F90: 0 the title and what comes before it, 1 mode select, 2 the wall breaks, 3 soldier select (and the game after it); 8C386908: credits
static bool driving; static unsigned driveFrom;
static bool toTitle; static const bool titleFirst = getenv("SLUG_TITLE") && *getenv("SLUG_TITLE") == '1';
static void toSelect(const unsigned char *ram) {
	if (toTitle) {
		static bool none; const unsigned n = frameNo - driveFrom; if (n < 5) none = false; const bool sign = (ram[0x405602] == 'C' && ram[0x405642] == 'R' && ram[0x405682] == 'E') || (ram[0x405682] == 'F' && ram[0x4056c2] == 'R' && ram[0x405702] == 'E');	// (CREDIT or FREE PLAY)
		if (!sign) none = true;
		buttons[0] = buttons[1] = 0; if (n > 3000 || (none && sign && n > 30)) { driving = toTitle = false; if (showLog || hidden) fprintf(stderr, "TITLE at picture %u after %u%s\n", frameNo, n, n > 3000 ? " (gave up)" : ""); }
		return;
	}
	static bool title; const unsigned n = frameNo - driveFrom, c = n % 40; const int at = ram[0x333f90]; if (n < 5) title = false;
	buttons[0] = buttons[1] = 0;
	if (n > 30 && at == 0) title = true;	// (after a reset the memory is the old game's for a while)
	if (n > 6000 || (title && at == 3)) { driving = false; if (showLog || hidden) fprintf(stderr, "SELECT at picture %u after %u%s\n", frameNo, n, title && at == 3 ? "" : " (gave up)"); return; }
	if (!title) return;
	if (at == 0) { if (c < 5 && !ram[0x386908] && ram[0x405dee] != 1) buttons[0] = 1u << B_SEL; else if (c >= 20 && c < 25) buttons[0] = 1u << B_START; }
	else if (at == 1) {	// (8C333F8C: the cursor, 2 Hard, where it starts, 1 Easy)
		const bool there = ram[0x333f8c] == (set6(S_MODE) && !slugattack::On() && !slugattack::Asked() ? 1 : 2);
		if (c < 3 && !there) buttons[0] = 1u << B_LEFT; else if (c >= 20 && c < 25 && there) buttons[0] = 1u << B_B;
	}
}
static void freePlay(unsigned char *ram, bool ready, int run) {	// run: one is recorded (1) or played back (2); ready: past the first start's kept state, which must hold the game as it is
	static int was, held; if (run != was || justLoaded) held = ram[0xeb9d18]; was = run;
	int v = -1; if (slugattack::Timed() ? false : slugattack::On() || slugattack::Asked()) v = 0; else if (run) v = held; else if (ready) v = !set6(S_COINS) || toTitle;	// (on the way to the title always free play: the game leaves out its logos then)
	if (v >= 0) ram[0xeb9d18] = ram[0xeb9d90] = ram[0x405dee] = (unsigned char)v;
}
static unsigned runFrom = 300;	// (what is in memory before is of the game left)
static int tool(int row) { return slugattack::On() ? 0 : set6(row); }	// (no tools or cheats in a run)
// The weapons by the game's own numbers (the table at 8C2388D2, 20 bytes each), in the First weapon row's order
static const unsigned char WEAPON6[] = {0, 2, 3, 4, 5, 6, 12, 13, 14, 15, 18, 19};
// First weapon: at the start of a life (a new game, a continue, one life fewer) the weapon is put into the first of the two places, with the rounds its own pick-up gives (Easy: twice as many)
static void firstWeapon(unsigned char *ram, bool fresh) {
	static struct { unsigned char lives, in, due, over; unsigned since; } was[2];
	for (int p = 0; p < 2; p++) {
		auto &w = was[p]; const unsigned char lives = ram[0x3d3b07 + p * 0x100], in = ram[0x3d3b10 + p * 0x100] == 1 && ram[0x3d3b0d + p * 0x100] == 2 ? 1 : 0; const unsigned o = 0x3bce20 + p * 0xb4; unsigned fn, d; memcpy(&fn, ram + o + 8, 4); memcpy(&d, ram + o + 0xb0, 4);
		if (fresh) { w = {lives, in, 0, 0, 0}; continue; }
		if (!in) w.over |= ram[0x3d3b10 + p * 0x100] != 1 || ram[0x3d3b0d + p * 0x100] > 2;	// (out of lives or out of the game, and not only between two stages)
		if (in && ((!w.in && w.over) || lives < w.lives)) w.due = 1, w.since = frameNo, w.over = 0;
		if (!in) w.due = 0;
		w.lives = lives; w.in = in;
		const int id = WEAPON6[std::clamp(set6(S_FIRST), 0, (int)sizeof WEAPON6 - 1)]; if (!w.due || !id || d >> 24 != 0x8c || fn >> 16 != 0x8c08 || frameNo - w.since < 2) continue;
		if ((fn & 0xffff) < 0x200) continue;	// (8C0800D4: still dropping in)
		unsigned char *a = ram + (d & 0xffffff); const unsigned char *t = ram + 0x2388d2 + id * 20; short n; memcpy(&n, t + (a[0] == 3 ? 10 : a[0] == 4 ? 14 : 4), 2); if (ram[0x333f88] == 1 && n > 0) n *= 2;
		a[0x5e] = 1; a[0x60] = id; memcpy(a + 0x64, &n, 2); memcpy(a + 0x58, &n, 2); a[0x53] = id; a[0x52] = t[2]; w.due = 0;
		// ... and the soldier's pictures for this kind of weapon, as the game chooses them when he takes one (8C07D3DC): without them he stood still with a laser
		a[0x3a] = 0; a[0x39] = ram[0x30c441 + ram[0x30c424 + id] * 4 + ram[0x30c420 + a[0x36]]];
	}
}
// Infinite vehicle armor: the ridden Slug's block (8C3FC2C0, 52 bytes a player: +20 armor, +2C the kind of Slug); the full armor is in the kinds' table (8C23BEC8, 16 bytes each, +A)
static void armorFull(unsigned char *ram, bool fresh) {
	(void)fresh;
	for (int p = 0; p < 2; p++) {
		unsigned char *s = ram + 0x3fc2c0 + p * 0x34; short now, full; memcpy(&now, s + 0x20, 2); if (!(s[0] | s[1]) || s[0x2c] > 25) continue;
		memcpy(&full, ram + 0x23bec8 + s[0x2c] * 16 + 10, 2); if (now > 0 && now < full) memcpy(s + 0x20, &full, 2);
	}
}
// Hit boxes: the game's own viewer tells them (switches at 8C386938, all 0 as it ships: 20 what hits, 40 what can be hit and the Slugs'), the core notes them, drawn by the
// other games' code in their colors
static HMODULE core6();
static void boxes(unsigned char *ram) {
	const bool on = tool(S_BOXES);
	static int *const wanted = (int *)(void *)GetProcAddress(core6(), "ms6_box_on"), *const count = (int *)(void *)GetProcAddress(core6(), "ms6_box_count");
	if (wanted) *wanted = on; if (count) *count = 0;
	unsigned v; memcpy(&v, ram + 0x386938, 4); if (!on && !(v & 0x60)) return;	// (a save made with them on brings the switches along)
	v = on ? v | 0x60 : v & ~0x60u; memcpy(ram + 0x386938, &v, 4);
}
static void drawBoxes(const SDL_FRect &at, int w, int h, int ww, int wh) {	// the picture's place in the window, its dots
	struct Box { int kind, x0, y0, x1, y1; }; static const Box *const list = (const Box *)(void *)GetProcAddress(core6(), "ms6_box"); static const int *const count = (const int *)(void *)GetProcAddress(core6(), "ms6_box_count");
	if (!list || !count || !tool(S_BOXES) || w < 1 || h < 1) return;
	static const uint32_t COLOR[] = {0x00ffff, 0x2020ff, 0xff40ff, 0x0090ff, 0x40ff40, 0xffff20, 0xff6030, 0xff40a0, 0xffffff}; static const int OWN[] = {0, 1, 2, 5, 3}, ORDER[] = {2, 4, 0, 3, 1};	// (hit_boxes.h)
	const float one = h / 480.f, side = (w / one - 640) / 2;
	for (int kind : ORDER) {
		const int c = set6(S_BOX_PLAYER + kind); if (c > 8) continue; const uint32_t rgb = COLOR[c == 0 ? OWN[kind] : c <= OWN[kind] ? c - 1 : c];
		for (int i = 0; i < *count; i++) { const Box &b = list[i]; if (b.kind != kind) continue;
			const auto x = [&](int v) { return (at.x + std::clamp((v + side) * one / w, 0.f, 1.f) * at.w) / ww; }; const auto y = [&](int v) { return (at.y + std::clamp(v * one / h, 0.f, 1.f) * at.h) / wh; };
			if (x(b.x1) > x(b.x0) && y(b.y1) > y(b.y0)) over6mark(x(b.x0), y(b.y0), x(b.x1), y(b.y1), 0x50000000u | rgb, 0xf0000000u | rgb); }
	}
}
// Cheats: before each picture, for both players. A player's object leads to its data (+B0): the time nothing hits him after a new life +18 (counts down; items can be picked up meanwhile, at 1 the P1 mark is not drawn), weapon now +53, its rounds +58,
// the two carried +60/+64 and +68/+6C. Grenades: 3D3B0F, 3D3C0F. All are put back when they fall, never raised. Lives left: 3D3B07, 3D3C07; the clock: 3FB939 (two digits); a fast count down is no clock running and goes on.
static void cheats(unsigned char *ram, bool fresh) {	// fresh: a save was just loaded, nothing before it counts
	static struct { unsigned at, weapon[3], left[3], bombs, lives; } was[2]; static unsigned clock, clockAt; if (fresh) memset(was, 0, sizeof was), clock = 0;
	if (ram[0x3fb939] < clock && set6(S_CLOCK)) { if (frameNo - clockAt > 60 && clock - ram[0x3fb939] <= 7) ram[0x3fb939] = clock; clockAt = frameNo; }
	if (ram[0x3fb939] != clock) clock = ram[0x3fb939], clockAt = frameNo;
	if (set6(S_ARMOR)) armorFull(ram, fresh);
	for (int p = 0; p < 2; p++) {
		const unsigned o = 0x3bce20 + p * 0xb4; unsigned fn, d; memcpy(&fn, ram + o + 8, 4); memcpy(&d, ram + o + 0xb0, 4);
		if (d >> 24 != 0x8c || fn >> 16 != 0x8c08) { was[p].at = 0; continue; }
		unsigned char &lives = ram[0x3d3b07 + p * 0x100]; if (set6(S_INFLIVES) && lives < std::max(was[p].lives, 1u)) lives = std::max(was[p].lives, 1u); was[p].lives = lives;	// (1: with none left the game ends in the same step he dies)
		unsigned char *a = ram + (d & 0xffffff); auto &w = was[p]; const bool same = w.at == d; w.at = d;
		short safe; memcpy(&safe, a + 0x18, 2); if (set6(S_INVINCIBLE) && safe < 1) safe = 1, memcpy(a + 0x18, &safe, 2);	// (not the box he is hit in: he picks things up with it too)
		static const int W[] = {0x53, 0x60, 0x68}, N[] = {0x58, 0x64, 0x6c};
		for (int i = 0; i < 3; i++) {
			unsigned short n; memcpy(&n, a + N[i], 2);
			if (set6(S_AMMO) && same && w.weapon[i] == a[W[i]] && n < w.left[i] && w.left[i] != 0xffff) { n = (unsigned short)w.left[i]; memcpy(a + N[i], &n, 2); }
			w.weapon[i] = a[W[i]]; w.left[i] = n;
		}
		unsigned char &bombs = ram[0x3d3b0f + p * 0x100]; if (set6(S_BOMBS) && same && bombs < w.bombs) bombs = ram[0x3d3f45 + p * 0xf0] = w.bombs; w.bombs = bombs;	// (the player's own data holds the real number, the other is the copy on screen)
	}
}
static int coinFor, testFor;
static bool paused, focused = true, resetAsked, shotAsked; static int steps, slot = 1, stateAsk;	// stateAsk: 1 save, 2 load
static std::string say; static Uint64 sayUntil;
static void tell(const std::string &t, int ms = 1500) { say = t; sayUntil = SDL_GetTicks() + ms; if (showLog || hidden) fprintf(stderr, "SAY %u %s\n", frameNo, t.c_str()); }
// A save holds the game's whole memory, and with it the limits of its play area: only the same area takes it back
struct StateHead { char id[4]; unsigned version, mode, size; };
static unsigned stateMode;
static HMODULE coreDll; static HMODULE core6() { return coreDll; }
static const char *const shared = getenv("SLUG_SAVES");
static std::string slotDir() { static const char *const m[] = {"4x3", "original", "full"}; return shared ? shared : savedir + "/states-" + m[stateMode]; }	// (each area its own)
static std::string slotFile(int n) { return slotDir() + (shared ? "/mslug6-" + std::to_string(n) + ".slot" : "/slot" + std::to_string(n) + ".state"); }
static const std::vector<uint32_t> &readPicture();
static unsigned char *ramNow() { return (unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(coreDll, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM); }
static std::string whereNow() {	// "Mission 2" while a player is in the game
	const unsigned char *ram = ramNow(); static const int first[] = {0, 4, 9, 14, 18}; unsigned v; memcpy(&v, ram + 0x3FB920, 4); int m = 0; while (m < 4 && (int)(v >> 16) >= first[m + 1]) m++;
	return ram[0x3d3b10] == 1 || ram[0x3d3c10] == 1 ? "Mission " + std::to_string(m + 1) : "";
}
static int serviceFor; static bool cameFromSave; static bool started = true; static int loadWaits = -1;	// started: the game's program has begun; loadWaits: the save to load then
static bool saveState(int n) {
	if (!started) return false;
	auto size = (decltype(&::retro_serialize_size))(void *)GetProcAddress(coreDll, "retro_serialize_size");
	auto put = (decltype(&::retro_serialize))(void *)GetProcAddress(coreDll, "retro_serialize");
	std::vector<unsigned char> b(size()); if (!put(b.data(), b.size())) return false;
	size_t used = b.size(); while (used && !b[used - 1]) used--;	// (the room asked for is far more than is used)
	if (music6::Now().song >= 0) used = std::min(used + 4096, b.size());	// (its last values may be zeros: the song stays behind them)
	const StateHead h = {{'M', 'S', '6', 'S'}, 1, stateMode, (unsigned)b.size()};
	CreateDirectoryA(slotDir().c_str(), nullptr);
	const std::string to = slotFile(n), part = to + ".part";
	FILE *f = fopen(part.c_str(), "wb"); if (!f) return false;
	const bool ok = fwrite(&h, sizeof h, 1, f) == 1 && fwrite(b.data(), 1, used, f) == used
		&& (music6::Now().song < 0 || fwrite(&(const music6::Place &)music6::Now(), sizeof(music6::Place), 1, f) == 1);	// (behind it, where the core never looks)
	if (fclose(f) || !ok) { DeleteFileA(part.c_str()); return false; }
	if (!MoveFileExA(part.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) return false;
	if (shared) recomp::slots::Write(to, whereNow(), haveFrame ? readPicture().data() : nullptr, lastW, lastH, lastW, recomp::slots::Pixels::Abgr, stateMode ? (float)lastW / lastH : 4.f / 3);
	return true;
}
static const char *loadState(int n) {	// null: loaded; else why not
	FILE *f = fopen(slotFile(n).c_str(), "rb"); if (!f) return "EMPTY SLOT";
	StateHead h; const char *why = nullptr; std::vector<unsigned char> b;
	if (fread(&h, sizeof h, 1, f) != 1 || memcmp(h.id, "MS6S", 4) || h.version != 1 || h.size > 256u << 20) why = "NOT A SAVE";
	else if ((h.mode == 2) != (stateMode == 2)) why = "OTHER PLAY AREA";
	else { b.resize(h.size); if (!fread(b.data(), 1, b.size(), f)) why = "NOT A SAVE"; }
	music6::Place song{{}, -1}; if (!why && !fseek(f, -(long)sizeof song, SEEK_END) && (fread(&song, sizeof song, 1, f) != 1 || memcmp(song.id, "SONG", 4))) song.song = -1;
	if (!why && song.song >= 0) { const long at = ftell(f) - (long)sizeof h - (long)sizeof song; for (size_t i = 0; at >= 0 && i < sizeof song && at + i < b.size(); i++) b[at + i] = 0; }	// (not the core's)
	fclose(f); if (why) return why;
	if (!started) { loadWaits = n; if (n) tell("LOADS AS SOON AS THE GAME HAS STARTED"); return nullptr; }
	driving = toTitle = false; cameFromSave = true;
	auto get = (decltype(&::retro_unserialize))(void *)GetProcAddress(coreDll, "retro_unserialize");
	if (!get(b.data(), b.size())) return "NOT A SAVE";
	music6::Loaded(song);
	if (!stateMode && h.mode) for (unsigned a : {0x0CCABCu, 0x0CCD80u}) { const unsigned was = 0x443AC000, ten = 0x44300000, own = 0x44200000; if (!memcmp(ramNow() + a, &was, 4) || !memcmp(ramNow() + a, &ten, 4)) memcpy(ramNow() + a, &own, 4); }
	if (slugattack::On()) slugattack::Drop();
	return nullptr;
}
// Practice point: any moment kept in memory, to come back to at once
static Uint64 resumeAt;	// (the countdown after the menu)
static std::vector<std::array<unsigned, 2>> attempt, lastTry; static size_t replayAt = ~(size_t)0; static bool pointThere;	// (what was pressed since the point; ~0: nobody replays)
static const char *practicePoint(bool set) {
	static std::vector<unsigned char> kept; static music6::Place song;
	if (!set) { if (kept.empty()) return "NO PRACTICE POINT YET"; return ((decltype(&::retro_unserialize))(void *)GetProcAddress(coreDll, "retro_unserialize"))(kept.data(), kept.size()) ? cameFromSave = true, music6::Loaded(song), "" : "NOT A SAVE"; }
	if (!started) return "WAIT UNTIL THE GAME HAS STARTED";
	std::vector<unsigned char> b(((decltype(&::retro_serialize_size))(void *)GetProcAddress(coreDll, "retro_serialize_size"))());
	if (!((decltype(&::retro_serialize))(void *)GetProcAddress(coreDll, "retro_serialize"))(b.data(), b.size())) return "NOT SAVED";
	kept = b; song = music6::Now(); attempt.clear(); pointThere = true; return "PRACTICE POINT SET HERE";
}
// Fast forward (Training): held now; how many times as fast (0: as fast as it goes)
static bool fastHeld() { return tool(S_FAST) && !hidden && (toolsHeld & 8); }
// Rewind (Training, rewind6.h)
struct Back { music6::Place song; size_t run, tries; unsigned point; };	// (the steps of a recorded run, those since the practice point, which point)
static Rewind6<Back> back6; static unsigned backHeld, wentBack, pointNo; static bool backTest;
static bool rewinds() { return tool(S_REWIND) && (backTest || ((!hidden || padTest) && toolsHeld & 16)); }
static int fastTimes() { constexpr int times[] = {0, 2, 3, 4, 6, 8}; return times[std::clamp(set6(S_FASTSPEED), 0, 5)]; }
static slugsound::FastSound fastSound; static std::vector<int16_t> fastPlayed;	// (slug_fast_sound.h)
// ---- Runs (launcher/shared/slug_capture12.cpp's, for this board): where the game was and every step's buttons since. The same buttons from the same place give the same game.
namespace runs {
constexpr int kBlock = 60, kKeeps = 6; constexpr double kRate = 59.8266;
constexpr char kMagic[8] = {'M', 'S', '6', 'R', 'U', 'N', '1', 0};
constexpr int kKept[] = {S_AMMO, S_INVINCIBLE, S_ARMOR, S_INFLIVES, S_BOMBS, S_CLOCK, S_FIRST, S_START, S_WHERE, S_MODE};	// (what of the settings changes the game as it goes on)
struct Step { unsigned b[2]; };	// (b[0] bit 31: a step the game shows for two sixtieths)
struct Run { std::string facts; std::vector<int> set; std::vector<unsigned char> state; std::vector<Step> steps; std::vector<uint64_t> blocks; uint64_t end = 0; };
enum { kNone, kRecords, kPlays };
static int doing, wanted, slotNow, held, hint, scripted; static bool changed, differs;	// (changed: the settings file is to be written)
static static Run run; static size_t at, skipTo; static std::vector<unsigned> clockAt;	// (sixtieths before each step)
static std::vector<unsigned char> home; struct Moment { size_t at; std::vector<unsigned char> state; }; static std::vector<Moment> moments;
static std::future<std::vector<unsigned char>> packing;	// (the place it began, packed while the player plays on)
static bool playing() { return doing == kPlays; }
static bool skipping() { return doing == kPlays && at < skipTo; }
static std::vector<int> settings() { std::vector<int> v; for (int s : kKept) v.push_back(set6(s)); return v; }
static bool cheating() { for (int i = 0; i < 7; i++) if (run.set[i]) return true; return false; }
static std::string clock(unsigned sixtieths) { return slugrun::Clock(sixtieths / kRate); }
static uint64_t hash() {	// the players, the enemies, the camera and the score (3B0000 to 3FFFFF)
	const unsigned char *ram = ramNow(); uint64_t h = 0xCBF29CE484222325ull;
	for (size_t i = 0x3b0000; i < 0x400000; i += 8) { uint64_t k; memcpy(&k, ram + i, 8); h = (h ^ k) * 0x100000001B3ull; h ^= h >> 32; }
	return h;
}
static slugrun::Facts now() { slugrun::Facts f; f.game = "mslug6"; f.full = stateMode == 2; f.width = !stateMode ? 320 : set6(S_SHAPE) == 1 ? 360 : 400; return f; }
static std::string file(int slot) { return std::string(cap_folder()) + "/Metal Slug 6 run " + std::to_string(slot) + ".slugrun"; }
static FILE *open(const std::string &name, const wchar_t *how) { return _wfopen(std::filesystem::path(std::u8string(name.begin(), name.end())).c_str(), how); }
static bool there(int slot) { FILE *f = open(file(slot), L"rb"); if (f) fclose(f); return f != nullptr; }
static bool keep(std::vector<unsigned char> &to) {
	to.resize(((decltype(&::retro_serialize_size))(void *)GetProcAddress(coreDll, "retro_serialize_size"))());
	if (!((decltype(&::retro_serialize))(void *)GetProcAddress(coreDll, "retro_serialize"))(to.data(), to.size())) return false;
	size_t n = to.size(); while (n && !to[n - 1]) n--; to.resize(n); to.shrink_to_fit(); return true;	// (the room asked for is far more than is used)
}
static bool put(const std::vector<unsigned char> &from) {
	std::vector<unsigned char> b(std::max(from.size(), (size_t)((decltype(&::retro_serialize_size))(void *)GetProcAddress(coreDll, "retro_serialize_size"))())); memcpy(b.data(), from.data(), from.size());
	return ((decltype(&::retro_unserialize))(void *)GetProcAddress(coreDll, "retro_unserialize"))(b.data(), b.size());
}
static std::vector<unsigned char> pack(const void *from, size_t size) { uLongf n = compressBound((uLong)size); std::vector<unsigned char> to(n); if (compress2(to.data(), &n, (const Bytef *)from, (uLong)size, 1) != Z_OK) n = 0; to.resize(n); return to; }
static bool write(const std::string &name) {
	const std::vector<unsigned char> state = packing.get(); std::string body; const auto add = [&](const void *p, uint64_t bytes) { body.append((const char *)&bytes, 8); body.append((const char *)p, bytes); };
	add(run.facts.data(), run.facts.size()); add(run.set.data(), run.set.size() * 4); add(run.steps.data(), run.steps.size() * sizeof(Step)); add(run.blocks.data(), run.blocks.size() * 8); add(&run.end, 8);
	const std::vector<unsigned char> rest = pack(body.data(), body.size()); if (state.empty() || rest.empty()) return false;
	const int64_t when = time(nullptr); unsigned sixtieths = 0; for (const Step &s : run.steps) sixtieths += s.b[0] >> 31 ? 2 : 1;
	const uint64_t head[] = {sixtieths, body.size(), rest.size(), run.state.size(), state.size()};
	const std::string part = name + ".new"; FILE *f = open(part, L"wb"); if (!f) return false;
	const bool ok = fwrite(kMagic, 8, 1, f) == 1 && fwrite(&when, 8, 1, f) == 1 && fwrite(head, sizeof head, 1, f) == 1 && fwrite(rest.data(), 1, rest.size(), f) == rest.size() && fwrite(state.data(), 1, state.size(), f) == state.size();
	const auto wide = [](const std::string &n) { return std::filesystem::path(std::u8string(n.begin(), n.end())); };
	if (fclose(f) || !ok) { _wremove(wide(part).c_str()); return false; }
	return MoveFileExW(wide(part).c_str(), wide(name).c_str(), MOVEFILE_REPLACE_EXISTING);
}
static bool read(const std::string &name, Run &r) {
	FILE *f = open(name, L"rb"); if (!f) return false; char magic[8]; int64_t when; uint64_t head[5];
	bool ok = fread(magic, 8, 1, f) == 1 && !memcmp(magic, kMagic, 8) && fread(&when, 8, 1, f) == 1 && fread(head, sizeof head, 1, f) == 1;
	for (int i = 1; i < 5; i++) ok = ok && head[i] && head[i] < 256u << 20;
	std::vector<unsigned char> rest, state; std::string body;
	if (ok) { rest.resize(head[2]); state.resize(head[4]); ok = fread(rest.data(), 1, rest.size(), f) == rest.size() && fread(state.data(), 1, state.size(), f) == state.size(); }
	fclose(f); if (!ok) return false;
	uLongf n = (uLongf)head[1]; body.resize(n); if (uncompress((Bytef *)body.data(), &n, rest.data(), (uLong)rest.size()) != Z_OK || n != head[1]) return false;
	n = (uLongf)head[3]; r.state.resize(n); if (uncompress(r.state.data(), &n, state.data(), (uLong)state.size()) != Z_OK || n != head[3]) return false;
	size_t p = 0; const auto take = [&](auto &to, size_t each) { uint64_t bytes; if (body.size() - p < 8) return false; memcpy(&bytes, &body[p], 8); p += 8; if (bytes > body.size() - p || bytes % each) return false; to.resize(bytes / each); memcpy(to.data(), body.data() + p, bytes); p += bytes; return true; };
	std::vector<uint64_t> end; if (!take(r.facts, 1) || !take(r.set, 4) || !take(r.steps, sizeof(Step)) || !take(r.blocks, 8) || !take(end, 8) || end.size() != 1) return false;
	r.end = end[0]; return !r.steps.empty() && r.set.size() == std::size(kKept);
}
static std::vector<std::string> labels() {
	std::vector<std::string> all;
	for (int n = 1; n <= SLUG_CAP_SLOTS; n++) {
		FILE *f = open(file(n), L"rb"); if (!f) { all.push_back(std::to_string(n) + "  (empty)"); continue; }
		char magic[8], stamp[24] = ""; int64_t when; uint64_t sixtieths; const bool ok = fread(magic, 8, 1, f) == 1 && !memcmp(magic, kMagic, 8) && fread(&when, 8, 1, f) == 1 && fread(&sixtieths, 8, 1, f) == 1; fclose(f);
		if (!ok) { all.push_back(std::to_string(n) + "  (not a run)"); continue; }
		const time_t t = when; if (const tm *l = localtime(&t)) strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M", l);
		all.push_back(std::to_string(n) + "  " + clock((unsigned)sixtieths) + "  " + stamp);
	}
	return all;
}
static void release() { for (int s : kKept) set6hold(s, -1); }
static bool begin() {	// true: the game goes on from here as if it was just loaded, as it will when the run is played
	if (!cap_writable()) { tell(SLUG_CAP_NO_RUN); return false; }
	slotNow = 0; for (int n = 1; n <= SLUG_CAP_SLOTS && !slotNow; n++) if (!there(n)) slotNow = n;
	if (!slotNow) { tell(SLUG_CAP_FULL_WORDS); return false; }
	run = {}; run.facts = now().Text(); run.set = settings(); if (!keep(run.state) || !put(run.state)) { run = {}; tell("NOT SAVED"); return false; }
	packing = std::async(std::launch::async, [] { SetThreadPriority(GetCurrentThread(), -1); return pack(run.state.data(), run.state.size()); });
	doing = kRecords; at = 0; tell("RECORDING A RUN"); return true;
}
static void save(const char *why = nullptr) {
	if (doing != kRecords) return; doing = kNone;
	if (run.steps.empty()) { packing.get(); run = {}; return tell("NO RUN: NOTHING WAS PLAYED"); }
	run.end = hash(); const bool ok = write(file(slotNow)); if (showLog || hidden) fprintf(stderr, "RUN %d: %zu steps %s\n", slotNow, run.steps.size(), ok ? "saved" : "NOT saved");
	if (ok) set6put(S_RUN, slotNow - 1), changed = true, tell(why ? why : "RUN " + std::to_string(slotNow) + " SAVED"); else tell(SLUG_CAP_NO_RUN); run = {};	// (Play a run plays the newest)
}
static bool stop(bool back) {	// back: the player's own game again; else it goes on from here. true: another game than a moment ago
	if (doing != kPlays) return false; doing = kNone; skipTo = 0; release(); if (back) put(home);
	home = {}; moments.clear(); run = {}; clockAt.clear(); return true;
}
static bool play() {
	const int which = set6(S_RUN) + 1; Run next; if (!there(which)) { tell("THERE'S NO RUN " + std::to_string(which)); return false; }
	if (!read(file(which), next)) { tell("THIS FILE ISN'T A WHOLE RUN"); return false; }
	if (const std::string why = slugrun::Refusal(slugrun::Read(next.facts), now()); !why.empty()) { tell(why); return false; }
	std::vector<unsigned char> before; if (!keep(before)) return false; if (!put(next.state)) { put(before); tell("THIS RUN IS FROM ANOTHER VERSION OF THE GAME"); return true; }
	run = std::move(next); home = std::move(before); moments.clear(); for (size_t i = 0; i < std::size(kKept); i++) set6hold(kKept[i], run.set[i]);
	clockAt.assign(1, 0); for (const Step &s : run.steps) clockAt.push_back(clockAt.back() + (s.b[0] >> 31 ? 2 : 1));
	slotNow = which; at = skipTo = 0; differs = false; hint = 0; held = ~0; doing = kPlays; tell("RUN " + std::to_string(which)); return true;
}
static size_t step() { return doing == kRecords ? at + 1 : 0; }	// (0: none is recorded)
static void rewound(size_t to) {	// the game is a moment ago again: so is the run. One that began later is over
	if (doing != kRecords) return; if (!to || to - 1 > run.steps.size()) return save();
	at = to - 1; run.steps.resize(at); run.blocks.resize(at / kBlock);
}
static void lost() { save(); stop(false); }	// (another game is about to take this one's place)
static size_t stepAt(double sixtieths) { return std::upper_bound(clockAt.begin(), clockAt.end(), (unsigned)std::max(sixtieths, 0.)) - clockAt.begin() - 1; }
// Before a step, with the player's buttons as read. true: another game than a moment ago (a state was put back)
static bool turn(bool ready) {
	bool other = false; if (scripted & 8) wanted = kRecords; if (scripted & 16) wanted = kPlays;
	if (doing == kRecords && settings() != run.set) save("A SETTING CHANGED: THE RUN ENDS HERE");
	if (wanted && slugattack::On()) wanted = kNone, tell(slugattack::NotHere());
	if (wanted && doing == kNone && !ready) wanted = kNone, tell("WAIT UNTIL THE GAME HAS STARTED");
	if (wanted) {
		const int ask = wanted, was = doing; wanted = kNone;
		if (was == kPlays) stop(true), tell("BACK TO YOUR GAME"), other = true;
		else if (was == kRecords) { save(); if (ask == kPlays) other = play(); }
		else other = ask == kRecords ? begin() : play();
	}
	if (doing != kPlays) { scripted = 0; return other; }
	const int down = (buttons[0] >> B_LEFT & 1) | (buttons[0] >> B_RIGHT & 1) << 1 | (buttons[0] >> B_START & 1) << 2 | (scripted & 64 ? 1 : 0) | (scripted & 32 ? 2 : 0) | (scripted & 128 ? 4 : 0), fresh = down & ~held; held = scripted ? 0 : down; scripted = 0;
	if (fresh & 4) { stop(false); buttons[0] = buttons[1] = 0; tell("YOURS FROM HERE"); return other; }	// (what was set for the run ends with it)
	if (fresh & 2) skipTo = stepAt(clockAt[std::max(at, skipTo)] + 10 * kRate);
	if (fresh & 1) {
		const size_t to = stepAt(clockAt[at] - 10 * kRate); while (!moments.empty() && moments.back().at > to) moments.pop_back();
		if (moments.empty() || cheating()) put(run.state), at = 0, moments.clear(); else put(moments.back().state), at = moments.back().at;	// (the cheats remember the step before: only right from the start)
		skipTo = to; other = true;
	}
	if (at >= run.steps.size()) {
		const bool exact = hash() == run.end && !differs; if (showLog || hidden) fprintf(stderr, "RUN %d: over after %zu steps, %s\n", slotNow, at, exact ? "exactly as recorded" : "NOT as recorded");
		stop(true); buttons[0] = buttons[1] = 0; tell(exact ? "THE RUN IS OVER" : "THE RUN IS OVER (NOT AS RECORDED)"); return true;
	}
	if (at && !cheating() && (moments.empty() || clockAt[at] >= clockAt[moments.back().at] + 10 * kRate)) { if (moments.size() >= kKeeps) moments.erase(moments.begin()); moments.push_back({at, {}}); keep(moments.back().state); }
	return other;
}
static void give() { if (doing == kPlays) buttons[0] = run.steps[at].b[0] & 0x7fffffff, buttons[1] = run.steps[at].b[1]; }	// (the buttons as the game had them, rapid fire and all)
static void note(unsigned samples) {	// after a step
	if (doing == kNone) return; if (doing == kRecords) run.steps.push_back({{buttons[0] | (samples > 1100 ? 0x80000000u : 0), buttons[1]}}); at++;
	if (at % kBlock) return; const uint64_t h = hash(); if (doing == kRecords) return run.blocks.push_back(h);
	if (!differs && at / kBlock <= run.blocks.size() && h != run.blocks[at / kBlock - 1]) differs = true, tell("NOT AS RECORDED FROM " + clock(clockAt[at - kBlock]));
}
static void sign() {
	const float y = cap_recording() ? 0.16f : 0.09f;
	if (doing == kRecords) { static size_t n; static unsigned t; if (n > run.steps.size()) n = t = 0; for (; n < run.steps.size(); n++) t += run.steps[n].b[0] >> 31 ? 2 : 1; over6text(0.985f, y, 1, ("RUN " + clock(t)).c_str(), 0xff40d0ffu); }
	if (doing == kPlays) { over6text(0.985f, y, 1, ("RUN " + clock(clockAt[at]) + " / " + clock(clockAt.back())).c_str(), 0xff40d0ffu); if (hint < 300) hint++, over6line("LEFT, RIGHT: 10 SECONDS   START: TAKE OVER"); }
}
}
static int waiting();
static bool onCrt() { static const bool on = slug_crt_on(); return on; }
// The game's window sometimes stayed behind the launcher, or ended up there while it loaded (a new window for HDR and shaders, a screen that
// switches). So, from the first picture until it has been in front with the loading done: GunRun is asked for the right to come to the front
// (game_process.cpp), which it has and this program doesn't, and only being there counts. A player who goes to another program is left there
static void askForFront() {
#ifdef _WIN32
	static bool done, was; static int asked, again; static Uint64 next; static HWND first;	// first: what was in front as the window came
	static HANDLE ask, given;
	if (done || hidden || !window || SDL_GetTicks() < next) return;
	next = SDL_GetTicks() + 500;
	if (!asked) if (const char *name = getenv("SLUG_FRONT")) ask = OpenEventA(EVENT_MODIFY_STATE, FALSE, (std::string(name) + "ask").c_str()), given = OpenEventA(SYNCHRONIZE, FALSE, (std::string(name) + "given").c_str());
	const HWND own = (HWND)SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr), front = GetForegroundWindow();
	if (front == own) { was = true; done = waiting() < 0; return; }
	if (!first) first = front;
	if (was) was = false, again++;	// it was there and lost it: once more, not again and again
	bool elsewhere = again > 1;
	if (front && front != first) {
		DWORD id = 0, size = MAX_PATH; char name[MAX_PATH] = ""; GetWindowThreadProcessId(front, &id);
		if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id)) { if (!QueryFullProcessImageNameA(p, 0, name, &size)) *name = 0; CloseHandle(p); }
		const char *file = strrchr(name, '\\'); if (id != GetCurrentProcessId() && (!file || _stricmp(file + 1, "GunRun.exe"))) elsewhere = true;
	}
	if (elsewhere || ++asked > 10) { done = true; return; }
	const bool may = ask && given && SetEvent(ask) && WaitForSingleObject(given, 100) == WAIT_OBJECT_0;
	SetForegroundWindow(own);
	if (GetForegroundWindow() != own) { SDL_SetHint(SDL_HINT_FORCE_RAISEWINDOW, "1"); SDL_RaiseWindow(window); SDL_SetHint(SDL_HINT_FORCE_RAISEWINDOW, "0"); }
	fprintf(stderr, "window: asked for the front (%s), %s\n", may ? "GunRun gave the right" : "no answer from GunRun", GetForegroundWindow() == own ? "got it" : "not there yet");
#endif
}
static Uint64 pressedAt, readAt; static double pressMs = -1;	// (a press waiting to be shown, ns; the last reading of the buttons; ms from one to its picture)
static unsigned fastOffHeld = ~0u;
static void fastOff() {	// Fast forward's button while it is off in the menu: says so, once a press. Not at the title, in demos and runs
	const unsigned now = started ? buttons6off(pads, SDL_GetKeyboardState(nullptr)) & ((set6(S_FAST) ? 0 : 8) | (set6(S_REWIND) ? 0 : 16)) : 0, fresh = now & ~fastOffHeld; fastOffHeld = now;
	if (fresh && !slugattack::On() && !runs::playing() && !paused && ramNow()[0x3d3b10] == 1 && ramNow()[0x3d3b0d]) tell(fresh & 16 ? "REWIND IS OFF. TURN IT ON UNDER TRAINING." : "FAST FORWARD IS OFF. TURN IT ON UNDER TRAINING.");
}
static unsigned statesHeld = ~0u;	// (what is down as the game starts or the menu closes is no press)
static void stateDo(unsigned press) {	// Save state 1, Load state 2, the slot before 4, after 8: F5, F9, F6, F7 or the player's own
	if (press & 16) quit = true;
	else if (press & 3) { if (slugattack::Timed()) tell(slugattack::NotHere()); else stateAsk = press & 1 ? 1 : 2; }
	else if (press & 12) slot = press & 4 ? slot > 1 ? slot - 1 : 99 : slot < 99 ? slot + 1 : 1, tell("SLOT " + std::to_string(slot));
}
static bool makersAsked = false;	// the Debug menu hotkey
static void events() {
	askForFront();
	SDL_Event e; if (padTest) { padStep(false); if (padStop) padStop = false, paused = !paused; }
	while (SDL_PollEvent(&e)) {
		if (pair(e)) menuAsked = true;
		if (!pressedAt && ((e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && buttons6uses(e.key.scancode)) || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)) pressedAt = e.common.timestamp;
		if (e.type == SDL_EVENT_QUIT) quit = true;
		else if (e.type == SDL_EVENT_KEY_DOWN && buttons6hot(e.key.scancode) == recomp::kHotStep) { if (slugattack::Timed()) tell(slugattack::NotHere()); else if (paused) steps++; }	// (only while it stands. Held: picture after picture)
		else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
			static const bool leaves = getenv("RECOMP_ESC_QUITS") && *getenv("RECOMP_ESC_QUITS") == '1';	// (GunRun --esc-quits)
			if (e.key.scancode == SDL_SCANCODE_ESCAPE && (leaves || set6(S_ESC))) quit = true;
			else if (e.key.scancode == SDL_SCANCODE_ESCAPE || e.key.scancode == SDL_SCANCODE_F1) menuAsked = true;
			if (!onCrt() && (e.key.scancode == SDL_SCANCODE_F11 || (e.key.scancode == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT))))
				SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
			switch (buttons6hot(e.key.scancode)) {
			case recomp::kHotPause: if (slugattack::Timed()) tell(slugattack::NotHere()); else paused = !paused; break;
			case recomp::kHotDebug: makersAsked = true; break;
			case recomp::kHotRecord: runs::wanted = e.key.mod & SDL_KMOD_SHIFT ? runs::kPlays : runs::kRecords; break;
			case recomp::kHotShot:
				if (e.key.mod & SDL_KMOD_ALT) { if (e.key.mod & SDL_KMOD_SHIFT) cap_last(); else cap_video(); }
				else if (!(e.key.mod & (SDL_KMOD_SHIFT | SDL_KMOD_CTRL))) shotAsked = true;
				break;
			default: break;
			}
		}
		else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_GUIDE) menuAsked = true;
		else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && (e.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_STICK || e.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_STICK)) {
			SDL_Gamepad *g = SDL_GetGamepadFromID(e.gbutton.which); if (g && SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_LEFT_STICK) && SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_RIGHT_STICK)) cap_video();
		}
		else if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) focused = false;
		else if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED) focused = true, buttons6again();
		else if (e.type == SDL_EVENT_GAMEPAD_ADDED) { if (SDL_Gamepad *g = SDL_OpenGamepad(e.gdevice.which)) pads.push_back(g); }
		else if (e.type == SDL_EVENT_GAMEPAD_REMOVED) {
			for (size_t i = 0; i < pads.size(); i++)
				if (SDL_GetGamepadID(pads[i]) == e.gdevice.which) { SDL_CloseGamepad(pads[i]); pads.erase(pads.begin() + i); break; }
		}
	}
	{ unsigned none[2]; const bool *ks = SDL_GetKeyboardState(nullptr); buttons6now(pads, ks, none); const unsigned t = buttons6states(pads, ks); static const Uint64 began = SDL_GetTicks(); if (SDL_GetTicks() - began > 500) stateDo(t & ~statesHeld); statesHeld = t; fastOff(); }	// (a key held since before the start is heard of a little later)
}

// Checks only (hidden runs): MS6_HITS=from[,x,until[,first]] prints what can be hit and where each player shot starts and ends (320-wide
// screen x); from picture "first" on (default from) all enemies are held at x and at the player's height until picture "until"
struct Seen { unsigned fn; float x0, x, lo, hi; unsigned since; float y0, y; };
static std::map<unsigned, Seen> shotsSeen, targetsSeen;
static void hitCheck(unsigned char *ram) {
	auto rd = [&](unsigned a) { unsigned v; memcpy(&v, ram + (a & 0xffffff), 4); return v; };
	static unsigned from = 0, until = 0, first = 0; static int px = 0; static bool init;
	if (!init) { init = true; sscanf(getenv("MS6_HITS"), "%u,%d,%u,%u", &from, &px, &until, &first); if (!first) first = from; }
	if (frameNo < from) return;
	const int cam = (int)rd(0x3F56B0);
	static unsigned score; unsigned sc = 0; for (int k = 3; k >= 0; k--) sc = sc * 100 + (ram[0x3869BE + k] >> 4) * 10 + (ram[0x3869BE + k] & 15);
	if (sc != score) { printf("HIT %u SCORE %u +%d\n", frameNo, sc, (int)(sc - score)), fflush(stdout); score = sc; }
	auto sx = [&](unsigned o) { return ((int)rd(rd(o + 136) + 20) - cam) / 65536.f; };
	auto sy = [&](unsigned o) { return ((int)rd(rd(o + 136) + 24) - (int)rd(0x3F56B4)) / 65536.f; };
	auto ok = [&](unsigned o) { return o >> 24 == 0x8c && rd(o + 136) >> 24 == 0x8c; };
	std::map<unsigned, Seen> now;
	auto put = [&](std::map<unsigned, Seen> &old, unsigned o) {
		const float x = sx(o); Seen v = {rd(o + 8), x, x, x, x, frameNo, sy(o), sy(o)};
		auto i = old.find(o); if (i != old.end() && i->second.since + 1 < frameNo) { v = i->second; v.x = x; v.lo = std::min(v.lo, x); v.hi = std::max(v.hi, x); }
		v.y = sy(o);
		if (i != old.end()) v.since = i->second.since;
		now[o] = v;
	};
	for (unsigned o = 0x8c3bc9e8; o < 0x8c3d3a00; o += 0xb4) {	// object pool
		const unsigned fn = rd(o + 8), name = rd(o);
		if (name >> 24 != 0x8c || !((fn >= 0x8c08c900 && fn < 0x8c09e000) || (fn >= 0x8c0a8f00 && fn < 0x8c0a9400) || (fn >= 0x8c0ab500 && fn < 0x8c0ac800)) || !ok(o)) continue;
		put(shotsSeen, o);
	}
	for (auto &i : shotsSeen) if (!now.count(i.first))
		printf("HIT %u shot %X fn %X from %u x %.0f..%.0f end %.0f y %.0f..%.0f life %u\n", frameNo, i.first, i.second.fn, i.second.since, i.second.x0, i.second.x > i.second.x0 ? i.second.hi : i.second.lo, i.second.x, i.second.y0, i.second.y, frameNo - i.second.since);
	shotsSeen = now; now.clear();
	for (unsigned t : {0x3fc470u, 0x3fc6c4u})
		for (unsigned i = 0, n = rd(t + 592) & 0xffff; i < n && i < 64; i++) {
			const unsigned o = rd(t + 336 + 4 * i);
			if (ok(o) && o != 0x8c3bce20 && o != 0x8c3bced4) put(targetsSeen, o);
		}
	for (auto &i : now) if (!targetsSeen.count(i.first)) printf("HIT %u target %X fn %X appears x %.0f\n", frameNo, i.first, i.second.fn, i.second.x);
	for (auto &i : targetsSeen) if (!now.count(i.first)) printf("HIT %u target %X fn %X>%X gone x %.0f\n", frameNo, i.first, i.second.fn, rd(i.first + 8), i.second.x);
	targetsSeen = now;
	if (!until || frameNo < first || frameNo > until) return;
	static std::map<unsigned, unsigned> heldAll;	// every enemy that can be hit is held there, so nothing stands in between
	for (auto i = heldAll.begin(); i != heldAll.end();) {
		if (now.count(i->first)) { ++i; continue; }
		printf("HIT %u HURT %X fn %X>%X\n", frameNo, i->first, i->second, rd(i->first + 8));
		i = heldAll.erase(i);
	}
	const int v = cam + px * 65536, y = (int)rd(rd(0x3BCE20 + 136) + 24) + (getenv("MS6_HITSY") ? atoi(getenv("MS6_HITSY")) : 0) * 65536;	// (MS6_HITSY: that much above him)
	for (auto &i : now) {
		if (i.second.fn >= 0x8c153000 && i.second.fn < 0x8c154000) continue;	// birds
		const unsigned fn = rd(i.first + 8), was = heldAll.count(i.first) ? heldAll[i.first] : fn;
		if (fn != was) printf("HIT %u STATE %X fn %X>%X%s\n", frameNo, i.first, was, fn, fn >> 12 >= 0x8c0dc && fn >> 12 <= 0x8c0dd && was >> 12 != 0x8c0dc && was >> 12 != 0x8c0dd ? " DYING" : "");
		heldAll[i.first] = fn;
		const unsigned pos = rd(i.first + 136) & 0xffffff;
		for (unsigned k : {0u, 20u}) memcpy(ram + pos + k, &v, 4);
		for (unsigned k : {4u, 24u}) memcpy(ram + pos + k, &y, 4);
	}
}

// Checks only (hidden runs): MS6_OBJ=from: one line for each object's life (function first and last, screen x and y at both ends), and a line when a player gets in or out
struct Life { unsigned name, f0, f, st; int x0, y0, x, y; unsigned since; };
static void objLog(unsigned char *ram) {
	auto rd = [&](unsigned a) { unsigned v; memcpy(&v, ram + (a & 0xffffff), 4); return v; };
	static const unsigned from = atoi(getenv("MS6_OBJ")); if (frameNo < from) return;
	static std::map<unsigned, Life> live; static bool in[2];
	const int cx = (int)rd(0x3F56B0) >> 16, cy = (int)rd(0x3F56B4) >> 16; const unsigned st = rd(0x3FB920) >> 16;
	for (unsigned o = 0x8c3bc9e8; o < 0x8c3d3a00; o += 0xb4) {
		const unsigned name = rd(o), fn = rd(o + 8), p = rd(o + 136); auto i = live.find(o);
		const bool ok = name >> 24 == 0x8c && fn >> 24 == 0x8c && p >> 24 == 0x8c;
		const int x = ok ? ((int)rd(p + 20) >> 16) - cx : 0, y = ok ? ((int)rd(p + 24) >> 16) - cy : 0;
		if (i != live.end() && (!ok || i->second.name != name)) {
			const Life &l = i->second; char n[28] = {}; strncpy(n, (const char *)ram + (l.name & 0xffffff), 27); for (char &c : n) if (c == ' ') c = '_';
			printf("O %u st %u %s %06X>%06X x %d..%d y %d..%d life %u\n", frameNo, l.st, n[0] ? n : "-", l.f0 & 0xffffff, l.f & 0xffffff, l.x0, l.x, l.y0, l.y, frameNo - l.since);
			live.erase(i); i = live.end();
		}
		if (!ok) continue;
		if (i == live.end()) live[o] = {name, fn, fn, st, x, y, x, y, frameNo}; else { i->second.f = fn; i->second.x = x; i->second.y = y; }
	}
	for (int k = 0; k < 2; k++) {	// riding: the player's function is one of the Slug riders' (8C084800..8C084FFF, seen in all rides)
		const unsigned o = k ? 0x8c3bced4 : 0x8c3bce20, fn = rd(o + 8), p = rd(o + 136); const bool r = fn >= 0x8c084800 && fn < 0x8c085000;
		if (r != in[k] && p >> 24 == 0x8c) { in[k] = r; printf("O %u st %u P%d %s fn %06X x %d y %d\n", frameNo, st, k + 1, r ? "IN" : "OUT", fn & 0xffffff, ((int)rd(p + 20) >> 16) - cx, ((int)rd(p + 24) >> 16) - cy); }
	}
}
// Checks only (hidden runs): MS6_LIFE=from: every thing with 40 hit points or more: a line whenever it is new, loses some, takes another step at the end, or goes
static void lifeTest(const unsigned char *ram) {
	static slugboss::Look shown; if (shown.fight != bossNow.fight || shown.full != bossNow.full) printf("BAR %u %s %d of %d\n", frameNo, bossNow.fight ? "on" : "off", bossNow.health, bossNow.full); shown = bossNow;
	auto rd = [&](unsigned a) { unsigned v; memcpy(&v, ram + (a & 0xffffff), 4); return v; };
	struct Was { unsigned name; short life; }; static std::map<unsigned, Was> was; if (frameNo < (unsigned)atoi(getenv("MS6_LIFE"))) return;
	for (unsigned o = 0x8c3bc9e8; o < 0x8c3d3a00; o += 0xb4) {
		const unsigned name = rd(o); const short life = (short)rd(o + 140); const auto w = was.find(o); const bool known = w != was.end() && w->second.name == name;
		if (name >> 24 != 0x8c || (!known && life < 40)) { if (w != was.end()) { printf("LIFE %u %06X gone at %d\n", frameNo, o & 0xffffff, w->second.life); was.erase(w); } continue; }
		if (known && w->second.life == life) continue;
		printf("LIFE %u st %u %06X %.20s step %06X life %d flags %02X parent %06X cam %d\n", frameNo, rd(0x3FB920) >> 16, o & 0xffffff, (const char *)ram + (name & 0xffffff), rd(o + 8) & 0xffffff, life, ram[(o & 0xffffff) + 37], rd(o + 4) & 0xffffff, (int)rd(0x3F56B0) >> 16);
		was[o] = {name, life};
	}
}
// Checks only (hidden runs): MS6_ITEM=from: once an item lies in the strip Full width adds, the player is put on it; printed: the item, the score before and after
static void itemTest(unsigned char *ram) {
	auto rd = [&](unsigned a) { unsigned v; memcpy(&v, ram + (a & 0xffffff), 4); return v; };
	static const unsigned from = atoi(getenv("MS6_ITEM")); static unsigned it, step, since; if (frameNo < from) return;
	const unsigned p = rd(0x3BCE20 + 136); const int cx = (int)rd(0x3F56B0) >> 16; if (p >> 24 != 0x8c) return;
	auto place = [&](unsigned q) { return ((int)rd(q + 20) >> 16) - cx; };
	if (it) {
		const bool gone = rd(it) >> 24 != 0x8c || strncmp((char *)ram + (rd(it) & 0xffffff), "Item_Task", 9) || rd(it + 8) != step;
		if (gone || frameNo - since > 120) { printf("ITEM %u %s after %u, player x %d, score %08X\n", frameNo, gone ? "taken or gone" : "still there", frameNo - since, place(p), rd(0x3869be)); it = 0; since = frameNo; }
		return;
	}
	if (frameNo - since < 60) return;
	for (unsigned o = 0x8c3bc9e8; o < 0x8c3d3a00; o += 0xb4) {
		const unsigned name = rd(o), q = rd(o + 136); if (name >> 24 != 0x8c || q >> 24 != 0x8c || strncmp((char *)ram + (name & 0xffffff), "Item_Task", 9)) continue;
		const int x = place(q); if (!(x > -40 && x < -8) && !(x > 328 && x < 360)) continue;
		it = o; step = rd(o + 8); since = frameNo; printf("ITEM %u at x %d y %d step %06X, player x %d, score %08X\n", frameNo, x, (int)rd(q + 24) >> 16, step & 0xffffff, place(p), rd(0x3869be));
		for (unsigned k : {0u, 4u, 20u, 24u}) { const unsigned v = rd(q + 20 + k % 20); memcpy(ram + (p & 0xffffff) + k, &v, 4); } return;
	}
}
// Checks only (hidden runs): MS6_RIDE=from: player 1 is put above a Slug's own "IN" sign, rides to the left edge, fires, gets out, gets in again, then the same at the right
static void rideTest(unsigned char *ram) {
	auto rd = [&](unsigned a) { unsigned v; memcpy(&v, ram + (a & 0xffffff), 4); return v; };
	static const unsigned from = atoi(getenv("MS6_RIDE")); static unsigned at, n; static int leg; if (n > 6) n = 0; if (frameNo < from) return;
	const unsigned p = rd(0x3BCE20 + 136), fn = rd(0x3BCE20 + 8) & 0xffffff; if (p >> 24 != 0x8c) return;
	const int cx = (int)rd(0x3F56B0) >> 16; const bool riding = fn >= 0x84800 && fn < 0x85000;
	const int x = ((int)rd(p + 20) >> 16) - cx, y = ((int)rd(p + 24) >> 16) - ((int)rd(0x3F56B4) >> 16);
	auto say = [&](const char *w) { printf("RIDE %u leg %d %s x %d y %d fn %06X cam %d st %u\n", frameNo, leg, w, x, y, fn, cx, rd(0x3FB920) >> 16); };
	static bool was; if (riding != was) { say(riding ? "in" : "out"); if (!riding) leg++; was = riding; at = frameNo; n = 0; }
	const unsigned t = frameNo - at; unsigned &b = buttons[0]; b = 0;
	if (!riding) {
		if (t < 60) return;	// (stands there a while first: does the floor hold)
		if (t == 60 && leg) say("stood");
		if (t % 60 < 4) b |= 1u << B_A;
		for (unsigned o = 0x8c3bc9e8; o < 0x8c3d3a00 && t % 60 == 14; o += 0xb4) {
			const unsigned name = rd(o), q = rd(o + 136); if (name >> 24 != 0x8c || q >> 24 != 0x8c || strncmp((char *)ram + (name & 0xffffff), "VIEW_IN_TASK", 12)) continue;
			const unsigned X = rd(q + 20), Y = rd(q + 24) + 0x100000; if ((int)X >> 16 < cx - 60 || (int)X >> 16 > cx + 380) continue;
			n++; if (n <= 3) printf("RIDE %u sign x %d y %d\n", frameNo, ((int)X >> 16) - cx, ((int)Y >> 16) - ((int)rd(0x3F56B4) >> 16));
			for (unsigned k : {0u, 20u}) memcpy(ram + (p & 0xffffff) + k, &X, 4); for (unsigned k : {4u, 24u}) memcpy(ram + (p & 0xffffff) + k, &Y, 4); break;
		}
		if (!n && t % 480 > 60) b |= 1u << B_RIGHT; if (!n && t % 12 < 5) b |= 1u << B_B; if (!n && t % 900 > 700) b |= 1u << B_UP; if (!n && t % 90 < 14) b |= 1u << B_A;	// none on the screen: on to the right
		return;
	}
	if (const char *f = getenv("MS6_RIDEFIRE")) {	// (only the gun: held, or tapped every so many pictures)
		const unsigned beat = atoi(f); if (t == 120 || t == 420) say("gun"); if (t >= 120 && t < 420 && (!beat || (t - 120) % beat < 2)) b |= 1u << B_B; return;
	}
	const int dir = leg / 2 % 2 ? B_LEFT : B_RIGHT;	// (getting out and standing count one leg each) right first, then left, and so on
	if (t < 420) b |= 1u << dir;
	if (t == 420) say("edge");
	if (t > 430 && t < 640) { if (t % 8 < 4) b |= 1u << B_B; if (t % 70 < 5) b |= 1u << B_Y; }	// gun and cannon
	if (t >= 660 && t < 700) { b |= 1u << B_DOWN; if (t > 672 && t < 684) b |= 1u << B_A; }
	if (t == 700) { say("still in"); }
	if (t > 699) { leg++; at = frameNo; }
}
// Checks only (hidden runs): MS6_STEPS=from: how things move, by kind (name and first function): every 12 pictures in a row in which a thing moved three
// times or more in one direction are one window; printed: windows, how many of the 12 pictures moved (counts for 3..12), windows moving exactly every second picture,
// and those where all steps are equal. Level positions; the camera is a kind of its own. Ends with the run.
struct Steps { unsigned n = 0, h[13] = {}, alt = 0, even = 0; };
struct Track { unsigned name, f0; int x, y; short dx[12], dy[12]; unsigned k; };
static std::map<std::string, Steps> stepsOf;
static void stepLog(unsigned char *ram, bool last) {
	auto rd = [&](unsigned a) { unsigned v; memcpy(&v, ram + (a & 0xffffff), 4); return v; };
	static const unsigned from = atoi(getenv("MS6_STEPS")); static std::map<unsigned, Track> tr; if (frameNo < from) return;
	auto feed = [&](unsigned o, unsigned name, unsigned f0, const std::string &kind, int x, int y) {	// 16.16
		auto i = tr.find(o);
		if (i == tr.end() || i->second.name != name) { Track t = {name, f0, x, y}; tr[o] = t; return; }
		Track &t = i->second; const int ax = (x - t.x) >> 12, ay = (y - t.y) >> 12; t.x = x; t.y = y;	// (sixteenths)
		if (abs(ax) > 40 * 16 || abs(ay) > 40 * 16) { t.k = 0; return; }	// a jump
		t.dx[t.k] = ax; t.dy[t.k] = ay;
		if (++t.k < 12) return;
		t.k = 0; int n = 0, pos = 0, neg = 0, alt = 0; bool even = true;
		for (int j = 0; j < 12; j++) {
			const bool m = t.dx[j] || t.dy[j]; n += m; pos += t.dx[j] > 0 || (!t.dx[j] && t.dy[j] > 0); neg += t.dx[j] < 0 || (!t.dx[j] && t.dy[j] < 0);
			if (j) { const bool q = t.dx[j - 1] || t.dy[j - 1]; alt += m != q; even = even && t.dx[j] == t.dx[j - 1]; }
		}
		if (n < 3 || (pos && neg)) return;
		Steps &s = stepsOf[kind + " " + std::to_string(f0 >> 8 & 0xffff)]; s.n++; s.h[n]++; s.alt += alt == 11; s.even += even;
		if (n <= 5 && s.n <= 6) { printf("SLOWSTEP %u %s %u:", frameNo, kind.c_str(), f0 >> 8 & 0xffff); for (int q = 0; q < 12; q++) printf(" %d,%d", t.dx[q], t.dy[q]); printf("\n"); }	// (sixteenths)
	};
	const unsigned st = rd(0x3FB920) >> 16;
	feed(1, 1 + st, 0, "CAMERA", (int)rd(0x3F56B0), (int)rd(0x3F56B4));
	static std::map<unsigned, bool> now; now.clear(); now[1] = true;
	for (unsigned o = 0x8c3bc9e8; o < 0x8c3d3a00; o += 0xb4) {
		const unsigned name = rd(o), fn = rd(o + 8), p = rd(o + 136); if (name >> 24 != 0x8c || fn >> 24 != 0x8c || p >> 24 != 0x8c) continue;
		now[o] = true; char n[28] = {}; strncpy(n, (const char *)ram + (name & 0xffffff), 27); for (char &c : n) if (c == ' ') c = '_';
		auto i = tr.find(o); const bool player = o == 0x8c3bce20 || o == 0x8c3bced4, same = i != tr.end() && i->second.name == name;
		feed(o, name, same ? i->second.f0 : fn, player ? "PLAYER" : n[0] ? n : "-", (int)rd(p + 20), (int)rd(p + 24));
	}
	for (auto i = tr.begin(); i != tr.end();) if (!now.count(i->first)) i = tr.erase(i); else ++i;
	if (last) for (auto &i : stepsOf) { printf("STEP %s n %u alt %u even %u h", i.first.c_str(), i.second.n, i.second.alt, i.second.even); for (int k = 3; k < 13; k++) printf(" %u", i.second.h[k]); printf("\n"); }
}
static bool savePng(const std::string &path, int w, int h, std::vector<unsigned char> &px, bool flip) {
	if (flip)
		for (int y = 0; y < h / 2; y++)
			for (int x = 0; x < w * 3; x++) std::swap(px[y * w * 3 + x], px[(h - 1 - y) * w * 3 + x]);
#if defined(__linux__) || defined(__APPLE__)	// check.sh: MS6_SUMS=file: "name whole middle", the picture's sums (middle: the 4:3 part), to compare with Windows whatever the PNG's packing
	if (static FILE *sums = getenv("MS6_SUMS") ? fopen(getenv("MS6_SUMS"), "w") : nullptr; sums) {
		const int four = std::min(w, h * 4 / 3), left = (w - four) / 2; uLong middle = crc32(0, nullptr, 0);
		for (int y = 0; y < h; y++) middle = crc32(middle, &px[(size_t)(y * w + left) * 3], four * 3);
		fprintf(sums, "%s %08lx %08lx\n", path.substr(path.rfind('/') + 1).c_str(), crc32(crc32(0, nullptr, 0), px.data(), (uInt)px.size()), middle); fflush(sums);
	}
#endif
	SDL_Surface *s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGB24, px.data(), w * 3);
	bool ok = s && SDL_SavePNG(s, path.c_str());
	SDL_DestroySurface(s);
	return ok;
}
static void shot(unsigned from, int w, int h, const std::string &path, bool flip) {
	std::vector<unsigned char> px(w * h * 3);
	p_glBindFramebuffer(0x8CA8 /*READ*/, from);
	p_glPixelStorei(GL_PACK_ALIGNMENT, 1);
	p_glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
	if (!savePng(path, w, h, px, flip)) fprintf(stderr, "cannot write %s: %s\n", path.c_str(), SDL_GetError());
}
// The picture, centred, at 4:3 (or the core's wide aspect), black around it
struct Words { std::string t; int x, y, s; }; static std::vector<Words> words;	// (for a window the shaders draw: into a layer of its size)
static int across = 1;	// (columns of the window for one of a 4:3 picture: more than one on a CRT)
static std::vector<uint32_t> *onto; static int ontoW, ontoH;
static void text(const std::string &t, int x, int y, int s) {	// small capitals out of filled boxes, over the picture (window pixels, y up)
	static const unsigned short L[] = {31599, 11415, 29671, 29647, 23497, 31183, 31215, 29257, 31727, 31695, /* 0-9, then A-Z, the apostrophe and the full stop, 3 x 5 */
			11245, 27566, 14627, 27502, 31207, 31204, 14699, 23533, 29847, 4714, 23469, 18727, 24557, 27501, 11114, 27556, 11121, 27565, 14478, 29842, 23407, 23402, 23549, 23213, 23186, 29351, 9216, 2};
	const auto box = [](int x, int y, int w, int h, uint32_t c) {
		if (onto) { for (int j = std::max(0, y); j < y + h && j < ontoH; j++) for (int i = std::max(0, x); i < x + w && i < ontoW; i++) (*onto)[(size_t)(ontoH - 1 - j) * ontoW + i] = c; return; }
		p_glClearColor((c & 255) / 255.f, (c >> 8 & 255) / 255.f, (c >> 16 & 255) / 255.f, 1); p_glScissor(x * across, y, w * across, h); p_glClear(GL_COLOR_BUFFER_BIT);
	};
	if (!onto) p_glEnable(GL_SCISSOR_TEST);
	box(x - 2 * s, y - 2 * s, ((int)t.size() * 4 + 3) * s, 9 * s, 0xff000000u);
	for (size_t i = 0; i < t.size(); i++) {
		const int c = t[i] >= '0' && t[i] <= '9' ? t[i] - '0' : t[i] >= 'A' && t[i] <= 'Z' ? t[i] - 'A' + 10 : t[i] == '\'' ? 36 : t[i] == '.' ? 37 : -1;
		for (int b = 0; c >= 0 && b < 15; b++) if (L[c] >> (14 - b) & 1) box(x + ((int)i * 4 + b % 3) * s, y + (4 - b / 3) * s, s, s, 0xff33bfffu);
	}
	if (!onto) { p_glDisable(GL_SCISSOR_TEST); p_glClearColor(0, 0, 0, 1); }
}
#ifdef SLUG_PHONE
// An app has one window: the old one goes first. Meanwhile, and as long as Vulkan has the window (HDR), the game's OpenGL stays where it is, without
// one: it draws into pictures of its own anyway.
static SDL_Window *remakeWindow(bool plain) {
	static SDL_GLContext c; static EGLDisplay d; static EGLSurface none = EGL_NO_SURFACE; static bool had;
	if (SDL_GLContext now = SDL_GL_GetCurrentContext()) c = now;
	if (!had) {
		had = true; d = eglGetCurrentDisplay();
		SDL_GL_LoadLibrary(nullptr);	// (held: without a window SDL would end OpenGL, and the game's with it)
		EGLint id = 0, kinds = 0, n = 0; EGLConfig like = nullptr;
		eglQueryContext(d, (EGLContext)c, EGL_CONFIG_ID, &id);
		const EGLint same[] = {EGL_CONFIG_ID, id, EGL_NONE}, small[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
		if (eglChooseConfig(d, same, &like, 1, &n) && n && eglGetConfigAttrib(d, like, EGL_SURFACE_TYPE, &kinds) && kinds & EGL_PBUFFER_BIT) none = eglCreatePbufferSurface(d, like, small);
	}
	const std::string title = SDL_GetWindowTitle(window); const SDL_WindowFlags f = SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN;
	const auto make = [&](bool gl) {
		const SDL_PropertiesID p = SDL_CreateProperties();
		SDL_SetStringProperty(p, SDL_PROP_WINDOW_CREATE_TITLE_STRING, title.c_str());
		SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, 1280); SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, 720);
		SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, (Sint64)(f | SDL_WINDOW_RESIZABLE | FINE | (gl ? SDL_WINDOW_OPENGL : 0)));
		SDL_SetBooleanProperty(p, SDL_PROP_WINDOW_CREATE_EXTERNAL_GRAPHICS_CONTEXT_BOOLEAN, !gl);	// (else SDL takes the game's OpenGL away whenever the app is left)
		window = SDL_CreateWindowWithProperties(p); SDL_DestroyProperties(p);
		if (!window) fail(std::string("Window: ") + SDL_GetError());
	};
	SDL_DestroyWindow(window);
	if (!eglMakeCurrent(d, none, none, (EGLContext)c)) { fprintf(stderr, "OpenGL can't be without a window here: %x\n", eglGetError()); plain = false; }	// (HDR says then that it couldn't be had)
	make(!plain);
	if (!plain && !SDL_GL_MakeCurrent(window, c)) fail(std::string("OpenGL: ") + SDL_GetError());
	return window;
}
#else
// Another window where this one is. plain: nothing has drawn to it, for HDR; the game's OpenGL then lives in a small hidden one
static SDL_Window *remakeWindow(bool plain) {
	static SDL_Window *aside; SDL_GLContext c = SDL_GL_GetCurrentContext();
	if (!aside) aside = SDL_CreateWindow("", 16, 16, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
	if (!aside || !SDL_GL_MakeCurrent(aside, c)) return window;
	int x, y, w, h; SDL_GetWindowPosition(window, &x, &y); SDL_GetWindowSize(window, &w, &h); const SDL_WindowFlags f = SDL_GetWindowFlags(window);
	SDL_Window *n = SDL_CreateWindow(SDL_GetWindowTitle(window), w, h, (plain ? 0 : SDL_WINDOW_OPENGL) | SDL_WINDOW_RESIZABLE | FINE | (f & (SDL_WINDOW_HIDDEN | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED)));
	if (!n) fail(std::string("Window: ") + SDL_GetError());
	if (!(f & SDL_WINDOW_FULLSCREEN)) SDL_SetWindowPosition(n, x, y);
	SDL_DestroyWindow(window); window = n;
	if (!plain && !SDL_GL_MakeCurrent(window, c)) fail(std::string("OpenGL: ") + SDL_GetError());
	SDL_SyncWindow(window);
	return window;
}
#endif
// Controller rumble: only what Metal Slug XX has, with its values (msxx/rumble.md): one for every shot of the weapon in hand, one when the player dies. Both motors
// the same, strongest at once, weaker by the same step every sixtieth of a second, off after its time; a new one takes the place of the old. Weapon numbers 0 to 19 are
// the same in 6 and XX. Nothing in Slugs, demos, menus and pauses. The game's memory is only read.
static struct { int v, less, left; unsigned rounds, weapon, fn; } shake[2];
static void rumbleStop() { for (auto &s : shake) s.left = 0; for (int p = 0; p < 2; p++) buttons6rumble(p, 0); }
static void rumble(const unsigned char *ram, int sixtieths, bool fresh) {
	static const struct { int first, less, frames; } SHOT[20] = {{0, 0, 0}, {29696, 1024, 20}, {19456, 1024, 16}, {24576, 1024, 20}, {24576, 1024, 16}, {14592, 768, 20}, {27392, 768, 20}, {29696, 1024, 20},
		{29696, 1024, 20}, {29696, 1024, 20}, {17152, 768, 20}, {27136, 1024, 20}, {27136, 1024, 20}, {29696, 1024, 20}, {29696, 1024, 20}, {29696, 1024, 20}, {14592, 768, 20}, {0, 0, 0}, {19712, 768, 20}, {0, 0, 0}};
	auto rd = [&](unsigned a) { unsigned v; memcpy(&v, ram + (a & 0xffffff), 4); return v; };
	for (int p = 0; p < 2; p++) {
		auto &s = shake[p]; const unsigned d = 0x3d3ef0 + p * 0xf0, fn = rd(0x3bce20 + p * 0xb4 + 8) & 0xffffff, weapon = ram[d + 0x53], rounds = rd(d + 0x58) & 0xffff;
		const bool plays = ram[0x3d3b10 + p * 0x100] == 1 && fn >> 16 == 8, slug = fn >= 0x084800 && fn < 0x085000, dead = fn >> 12 == 0x8a, was = s.fn >> 12 == 0x8a;
		if (s.left > 0) { s.left -= sixtieths; s.v -= s.less * sixtieths; if (s.left <= 0 || s.v < 0) s.left = s.v = 0; }
		int first = 0;
		if (plays && !fresh) {
			if (dead && !was) first = 30208, s.less = 512, s.left = 20;
			else if (!dead && !slug && weapon == s.weapon && weapon < 20 && s.rounds != 0xffff && rounds < s.rounds && s.rounds - rounds < 5 && SHOT[weapon].first)
				first = SHOT[weapon].first, s.less = SHOT[weapon].less, s.left = SHOT[weapon].frames;
			if (first) s.v = first;
		}
		if (first && getenv("MS6_RUMBLELOG")) printf("RUMBLE %u player %d %s %u: %d, %d less, %d\n", frameNo, p + 1, dead ? "dead" : "weapon", weapon, first, s.less, s.left);
		s.weapon = weapon; s.rounds = rounds; s.fn = fn;
		static int sent[2]; const int v = s.left > 0 && plays ? s.v : 0;
		if (v || sent[p]) buttons6rumble(p, v);
		sent[p] = v;
	}
}
// Checks only (hidden runs). MS6_SPAWN=from: every object the stage's own script places (name "*(eidP + eid)"): made, at which camera and level place; gone, where.
// MS6_HP=from: which number in a target (object, its data) only ever falls. MS6_WEAK=offset,from,to[,value]: in every target with a hurt box that 16-bit number is held at most value (1)
static void spawnLog(unsigned char *ram) {
	auto rd = [&](unsigned a) { unsigned v; memcpy(&v, ram + (a & 0xffffff), 4); return v; };
	static const unsigned from = atoi(getenv("MS6_SPAWN")); if (frameNo < from) return;
	struct One { unsigned eid, group, since, fn; int x, y; }; static std::map<unsigned, One> live;
	const int cx = (int)rd(0x3F56B0) >> 16, cy = (int)rd(0x3F56B4) >> 16; const unsigned st = rd(0x3FB920) >> 16;
	for (unsigned o = 0x8c3bc9e8; o < 0x8c3d3a00; o += 0xb4) {
		const unsigned name = rd(o), p = rd(o + 136); const bool ok = name == 0x8c246e48 && p >> 24 == 0x8c && rd(o + 8) >> 24 == 0x8c; auto i = live.find(o);
		const int x = ok ? (int)rd(p + 20) >> 16 : 0, y = ok ? (int)rd(p + 24) >> 16 : 0; const unsigned eid = rd(o + 4) & 0xffff;
		if (i != live.end() && (!ok || i->second.eid != eid)) { const One &l = i->second; printf("GONE %u st %u eid %u group %u at %d %d cam %d %d last fn %06X life %u\n", frameNo, st, l.eid, l.group, l.x, l.y, cx, cy, l.fn & 0xffffff, frameNo - l.since); live.erase(i); i = live.end(); }
		if (!ok) continue;
		if (i == live.end()) { live[o] = {eid, ram[(o & 0xffffff) + 165], frameNo, rd(o + 8), x, y}; printf("MADE %u st %u eid %u group %u at %d %d cam %d %d\n", frameNo, st, eid, ram[(o & 0xffffff) + 165], x, y, cx, cy); }
		else i->second.x = x, i->second.y = y, i->second.fn = rd(o + 8);
	}
}
static void targetsOf(unsigned char *ram, std::vector<unsigned> &out) {
	auto rd = [&](unsigned a) { unsigned v; memcpy(&v, ram + (a & 0xffffff), 4); return v; };
	for (unsigned t : {0x3fc470u, 0x3fc6c4u}) for (unsigned i = 0, n = rd(t + 592) & 0xffff; i < n && i < 64; i++) { const unsigned o = rd(t + 336 + 4 * i); if (o >= 0x8c3bc9e8 && o < 0x8c3d3a00 && o != 0x8c3bce20 && o != 0x8c3bced4) out.push_back(o); }
}
static void hpLog(unsigned char *ram, bool last) {
	auto rd = [&](unsigned a) { unsigned v; memcpy(&v, ram + (a & 0xffffff), 4); return v; };
	static const unsigned from = atoi(getenv("MS6_HP")); if (frameNo < from) return;
	struct T { unsigned name, data, since; std::vector<unsigned short> was; std::map<int, int> down, up; }; static std::map<unsigned, T> live;
	std::vector<unsigned> now; targetsOf(ram, now);
	auto tell = [&](unsigned o, const T &t) { if (frameNo - t.since < 120) return; std::string s; for (auto &d : t.down) if (d.second >= 3 && !t.up.count(d.first)) s += " +" + std::to_string(d.first) + ":" + std::to_string(d.second) + ">" + std::to_string(t.was[d.first / 2]); if (!s.empty()) printf("HP %u %06X %s%s\n", frameNo, o & 0xffffff, (const char *)ram + (t.name & 0xffffff), s.substr(0, 300).c_str()); };
	for (auto i = live.begin(); i != live.end();) if (rd(i->first) != i->second.name || rd(i->first + 0xb0) != i->second.data) { tell(i->first, i->second); i = live.erase(i); } else ++i;
	for (unsigned o : now) if (!live.count(o)) live[o] = {rd(o), rd(o + 0xb0), frameNo, {}, {}, {}};
	for (auto &l : live) {	// object 0..0xB2, then its data 0x100..0x2FE
		std::vector<unsigned short> v(0x180); memcpy(v.data(), ram + (l.first & 0xffffff), 0xb4); if (l.second.data >> 24 == 0x8c) memcpy(v.data() + 0x80, ram + (l.second.data & 0xffffff), 0x200);
		if (!l.second.was.empty()) for (int i = 0; i < 0x180; i++) { const int d = (short)(v[i] - l.second.was[i]); if (d < 0 && d > -400) l.second.down[i * 2]++; else if (d) l.second.up[i * 2]++; }
		l.second.was = v;
	}
	if (last) for (auto &l : live) tell(l.first, l.second);
}
static void weaken(unsigned char *ram) {
	auto rd = [&](unsigned a) { unsigned v; memcpy(&v, ram + (a & 0xffffff), 4); return v; };
	static unsigned at, from, to, v; static const int n = sscanf(getenv("MS6_WEAK"), "%u,%u,%u,%u", &at, &from, &to, &v); if (n < 4) v = 1; if (frameNo < from || frameNo > to) return;
	std::vector<unsigned> now; targetsOf(ram, now);
	for (unsigned o : now) { const unsigned d = rd(o + 0xb0), a = at < 0x100 ? o + at : d + at - 0x100; if (a >> 24 != 0x8c) continue; short h; memcpy(&h, ram + (a & 0xffffff), 2); if (h > (int)v) { h = (short)v; memcpy(ram + (a & 0xffffff), &h, 2); } }
}
// MS6_LOAD=from (counting core, run/load.sh): one line per picture: steps the game made, how full its processor was, how long the picture stood, and, of the
// things that moved evenly on the three pictures before, how many went as far as before / twice as far / otherwise. Long pictures: where the time went
static void loadLog(HMODULE core, unsigned char *ram, unsigned samples, double work) {
	static const unsigned long long *idle = (const unsigned long long *)(void *)GetProcAddress(core, "ms6_idle"); static unsigned long long was; static unsigned short step;
	static void (*const top)(char *, int, int) = (void (*)(char *, int, int))(void *)GetProcAddress(core, "ms6_top");
	auto rd = [&](unsigned a) { unsigned v; memcpy(&v, ram + (a & 0xffffff), 4); return v; };
	const unsigned short now = [&] { unsigned short v; memcpy(&v, ram + 0x386946, 2); return v; }();
	const unsigned st = rd(0x3FB920) >> 16, cam = rd(0x3F56B0) >> 16; const int n = (int)(samples / 737.13 + 0.5);
	const double full = idle ? 100 - (*idle - was) / (samples / 44100.0 * 2e8) * 100 : -1; if (idle) was = *idle;
	struct M { unsigned name; int x, y, dx, dy, even; }; static std::map<unsigned, M> m; int same = 0, twice = 0, other = 0;
	for (unsigned o = 0x8c3bc9e8; o < 0x8c3d3a00; o += 0xb4) {
		const unsigned name = rd(o), p = rd(o + 136); auto i = m.find(o); if (p >> 24 != 0x8c || name >> 24 != 0x8c) { if (i != m.end()) m.erase(i); continue; }
		const int x = (int)rd(p + 20), y = (int)rd(p + 24);
		if (i == m.end() || i->second.name != name) { m[o] = {name, x, y, 0, 0, 0}; continue; }
		M &a = i->second; const int dx = x - a.x, dy = y - a.y; const bool eq = abs(dx - a.dx) < 0x800 && abs(dy - a.dy) < 0x800;
		if (a.even >= 3 && abs(a.dx) + abs(a.dy) > 0x4000) { if (eq) same++; else if (abs(dx - 2 * a.dx) < 0x1000 && abs(dy - 2 * a.dy) < 0x1000) twice++; else other++; }
		a.even = eq ? a.even + 1 : 0; a.x = x; a.y = y; a.dx = dx; a.dy = dy;
	}
	char where[200] = ""; if (top) top(where, sizeof where, n != 1);
	printf("L %u %u %u %d %.1f %.1f %u %d/%d/%d clock %02X%s\n", frameNo, st, cam, (unsigned short)(now - step), full, work * 1000, samples, same, twice, other, ram[0x3fb939], where); step = now;
}
// Checks only (hidden runs): MS6_BOARD=from: whoever stands still outside while "IN" signs are up is put above one, so that a bot goes on where the game waits for that
static void boardTest(unsigned char *ram) {
	auto rd = [&](unsigned a) { unsigned v; memcpy(&v, ram + (a & 0xffffff), 4); return v; };
	static const unsigned from = atoi(getenv("MS6_BOARD")); if (frameNo < from) return;
	const unsigned t = frameNo % 240; int k = 0;
	if (rd(0x3FB920) >> 16 == 20) {	// the shaft: the drills go down only when told to
		static int low = 1 << 30; static unsigned moved; const int y = (int)rd(0x3F56B4);	// (blocked: by turns to the left, down, to the right, down, and a jump)
		if (y < low - 0x40000) low = y, moved = frameNo;
		const unsigned held = frameNo - moved, turn = held > 100 ? held / 90 % 4 : 1;
		for (int pl = 0; pl < 2; pl++) buttons[pl] = 1u << (turn == 0 ? B_LEFT : turn == 2 ? B_RIGHT : B_DOWN) | (frameNo % 12 < 6 ? 1u << B_B : 0) | (turn % 2 == 0 && frameNo % 90 < 6 ? 1u << B_A : 0) | (frameNo % 200 < 6 ? 1u << B_Y : 0);
		return;
	}
	if (rd(0x3FB920) >> 16 == 23) {	// the climb: on along a branch without jumping, round at its end
		static int last[2], way[2] = {1, 1}; static unsigned since[2], turned[2];
		for (int pl = 0; pl < 2; pl++) {
			const unsigned p = rd(0x3BCE20 + pl * 0xb4 + 136); if (p >> 24 != 0x8c) continue;
			const int x = (int)rd(p + 20) >> 16; if (abs(x - last[pl]) > 6) last[pl] = x, since[pl] = frameNo;
			if (frameNo - since[pl] > 60) way[pl] = -way[pl], since[pl] = turned[pl] = frameNo;
			const unsigned walked = frameNo - turned[pl];	// (a jump right after the turn and on the ground now and then: up to the next branch)
			buttons[pl] = 1u << (way[pl] > 0 ? B_RIGHT : B_LEFT) | (getenv("MS6_FLY") && frameNo % 300 < 220 ? 1u << B_UP : 0) | (frameNo % 12 < 6 ? 1u << B_B : 0) | (frameNo % 200 < 6 ? 1u << B_Y : 0) | (walked < 8 || (((int)rd(p + 24) >> 16) < 60 && walked % 50 < 8) ? 1u << B_A : 0);
		}
		return;
	}
	for (int pl = 0; pl < 2; pl++) {
		const unsigned o = 0x3BCE20 + pl * 0xb4, p = rd(o + 136), fn = rd(o + 8) & 0xffffff; if (p >> 24 != 0x8c || (fn >= 0x84800 && fn < 0x85000)) continue;
		if (t < 4) buttons[pl] = 1u << B_A; else if (t < 60) buttons[pl] = 0;
		if (t != 14) continue;
		int nth = 0;
		for (unsigned s = 0x8c3bc9e8; s < 0x8c3d3a00; s += 0xb4) {
			const unsigned name = rd(s), q = rd(s + 136); if (name >> 24 != 0x8c || q >> 24 != 0x8c || strncmp((char *)ram + (name & 0xffffff), "VIEW_IN_TASK", 12) || nth++ != k) continue;
			const unsigned X = rd(q + 20), Y = rd(q + 24) + 0x100000; printf("BOARD %u player %d st %u\n", frameNo, pl + 1, rd(0x3FB920) >> 16);
			for (unsigned c : {0u, 20u}) memcpy(ram + (p & 0xffffff) + c, &X, 4); for (unsigned c : {4u, 24u}) memcpy(ram + (p & 0xffffff) + c, &Y, 4); k++; break;
		}
	}
}
// The picture's place in the window, from the top
static SDL_FRect placeOf(bool wide, int ww, int wh) {
	if (onCrt()) { int x, y, w, h; slug_crt_place(ww, wh, 480, &x, &y, &w, &h); return {(float)x, (float)y, (float)w, (float)h}; }
	const double aspect = wide ? (double)lastW / lastH : 4.0 / 3.0;
	int w = ww, h = (int)(ww / aspect + 0.5);
	if (h > wh) { h = wh; w = (int)(wh * aspect + 0.5); }
	if (set6(S_STRETCH)) { w = ww; h = wh; }
	else if (set6(S_INTEGER) && (int)lastW <= ww && (int)lastH <= wh) { const int k = std::min(ww / (int)lastW, wh / (int)lastH); w = k * lastW; h = k * lastH; }
	return {(float)((ww - w) / 2), (float)(wh - (wh - h) / 2 - h), (float)w, (float)h};
}
// The game's own picture, first row at the top, red in the low byte
static unsigned look();	// where the picture to show is
static const std::vector<uint32_t> &readPicture() {
	static std::vector<uint32_t> up, px; up.resize((size_t)lastW * lastH); px.resize(up.size());
	p_glBindFramebuffer(0x8CA8, look()); p_glPixelStorei(GL_PACK_ALIGNMENT, 4); p_glReadPixels(0, 0, lastW, lastH, GL_RGBA, GL_UNSIGNED_BYTE, up.data());
	for (unsigned y = 0; y < lastH; y++) { uint32_t *to = &px[(size_t)y * lastW]; memcpy(to, &up[(size_t)(hw.bottom_left_origin ? lastH - 1 - y : y) * lastW], lastW * 4); for (unsigned x = 0; x < lastW; x++) to[x] |= 0xff000000u; }
	return px;
}
static bool savePng(const std::string &path, const std::vector<uint32_t> &px, int w, int h) {
	std::vector<unsigned char> b((size_t)w * h * 3); for (size_t i = 0; i < (size_t)w * h; i++) b[i * 3] = px[i], b[i * 3 + 1] = px[i] >> 8, b[i * 3 + 2] = px[i] >> 16;
	return savePng(path, w, h, b, false);
}
// The readouts' layer (over6.cpp) over the window, blended. Flycast keeps account of the GL state it set itself: everything touched is put back
GLF(GLuint, glCreateShader, GLenum) GLF(void, glShaderSource, GLuint, GLsizei, const char *const *, const GLint *) GLF(void, glCompileShader, GLuint) GLF(GLuint, glCreateProgram, void) GLF(void, glAttachShader, GLuint, GLuint)
GLF(void, glLinkProgram, GLuint) GLF(void, glUseProgram, GLuint) GLF(void, glActiveTexture, GLenum) GLF(void, glBlendFuncSeparate, GLenum, GLenum, GLenum, GLenum) GLF(void, glDrawArrays, GLenum, GLint, GLsizei)
GLF(void, glViewport, GLint, GLint, GLsizei, GLsizei) GLF(void, glGetIntegerv, GLenum, GLint *) GLF(void, glGetBooleanv, GLenum, GLboolean *) GLF(void, glGenVertexArrays, GLsizei, GLuint *) GLF(void, glBindVertexArray, GLuint)
GLF(void, glTexParameteri, GLenum, GLenum, GLint) GLF(void, glBindSampler, GLuint, GLuint)
static void layOver(const std::vector<uint32_t> &px, int w, int h, bool changed, int ww, int wh) {
	static unsigned program, tex, array;
	if (!program) {
		L(glCreateShader); L(glShaderSource); L(glCompileShader); L(glCreateProgram); L(glAttachShader); L(glLinkProgram); L(glUseProgram); L(glActiveTexture); L(glBlendFuncSeparate); L(glDrawArrays); L(glViewport); L(glGetIntegerv);
		L(glGetBooleanv); L(glGenVertexArrays); L(glBindVertexArray); L(glTexParameteri); L(glBindSampler);
		static const char *const V = GLSL "\nout vec2 at; void main() { at = vec2(gl_VertexID & 1, gl_VertexID >> 1); gl_Position = vec4(at.x * 2.0 - 1.0, 1.0 - at.y * 2.0, 0.0, 1.0); }";
		static const char *const F = GLSL "\nin vec2 at; out vec4 c; uniform sampler2D t; void main() { c = texture(t, at); }";
		program = p_glCreateProgram();
		for (auto &s : {std::pair(0x8B31u, V), std::pair(0x8B30u, F)}) { const unsigned o = p_glCreateShader(s.first); p_glShaderSource(o, 1, &s.second, nullptr); p_glCompileShader(o); p_glAttachShader(program, o); }
		p_glLinkProgram(program); p_glGenTextures(1, &tex); p_glGenVertexArrays(1, &array); changed = true;
	}
	GLint was[12]; static const GLenum ASK[] = {0x8B8D, 0x84E0, 0x85B5, 0x80C9, 0x80C8, 0x80CB, 0x80CA, 0x8CA6}; for (int i = 0; i < 8; i++) p_glGetIntegerv(ASK[i], &was[i]);
	GLint view[4]; p_glGetIntegerv(0x0BA2, view); GLboolean mask[4]; p_glGetBooleanv(0x0C23, mask);
	static const GLenum ON[] = {0x0BE2, 0x0B71, 0x0B90, 0x0B44, 0x0C11}; bool on[5]; for (int i = 0; i < 5; i++) on[i] = p_glIsEnabled(ON[i]), p_glDisable(ON[i]);
	p_glActiveTexture(0x84C0); GLint had, sampler; p_glGetIntegerv(0x8069, &had); p_glGetIntegerv(0x8919, &sampler);
	p_glBindTexture(GL_TEXTURE_2D, tex); if (p_glBindSampler) p_glBindSampler(0, 0);
	if (changed) {
		p_glPixelStorei(GL_UNPACK_ALIGNMENT, 4); p_glTexImage2D(GL_TEXTURE_2D, 0, 0x8058, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
		p_glTexParameteri(GL_TEXTURE_2D, 0x2801, GL_LINEAR); p_glTexParameteri(GL_TEXTURE_2D, 0x2800, GL_LINEAR);
	}
	p_glBindFramebuffer(0x8CA9, 0); p_glViewport(0, 0, ww, wh); p_glColorMask(1, 1, 1, 1); p_glEnable(0x0BE2); p_glBlendFuncSeparate(0x0302, 0x0303, 1, 0x0303);
	p_glUseProgram(program); p_glBindVertexArray(array); p_glDrawArrays(5 /*TRIANGLE_STRIP*/, 0, 4);
	p_glBindVertexArray(was[2]); p_glUseProgram(was[0]); p_glBlendFuncSeparate(was[3], was[4], was[5], was[6]); p_glBindTexture(GL_TEXTURE_2D, had); if (p_glBindSampler) p_glBindSampler(0, sampler); p_glActiveTexture(was[1]);
	p_glColorMask(mask[0], mask[1], mask[2], mask[3]); p_glViewport(view[0], view[1], view[2], view[3]); p_glBindFramebuffer(0x8CA9, was[7]);
	for (int i = 0; i < 5; i++) if (on[i]) p_glEnable(ON[i]); else p_glDisable(ON[i]);
}
GLF(void, glGetFramebufferAttachmentParameteriv, GLenum, GLenum, GLenum, GLint *)
static unsigned look() {
	if (set6(S_BRIGHT)) return fbo;
	static unsigned program, array, to, tex;
	GLint was[13]; static const GLenum ASK[] = {0x8B8D, 0x84E0, 0x85B5, 0x80C9, 0x80C8, 0x80CB, 0x80CA, 0x8CA6, 0x8CAA}; for (int i = 0; i < 9; i++) { L(glGetIntegerv); p_glGetIntegerv(ASK[i], &was[i]); }
	if (!program) {
		L(glCreateShader); L(glShaderSource); L(glCompileShader); L(glCreateProgram); L(glAttachShader); L(glLinkProgram); L(glUseProgram); L(glActiveTexture); L(glDrawArrays); L(glViewport);
		L(glGetBooleanv); L(glGenVertexArrays); L(glBindVertexArray); L(glTexParameteri); L(glBindSampler); L(glGetFramebufferAttachmentParameteriv);
#ifdef SLUG_PHONE	// (ES has no int * float)
		static const char *const V = GLSL "\nvoid main() { gl_Position = vec4(float(gl_VertexID & 1) * 2.0 - 1.0, 1.0 - float(gl_VertexID >> 1) * 2.0, 0.0, 1.0); }";
#else
		static const char *const V = GLSL "\nvoid main() { gl_Position = vec4((gl_VertexID & 1) * 2.0 - 1.0, 1.0 - (gl_VertexID >> 1) * 2.0, 0.0, 1.0); }";
#endif
		static const char *const F = GLSL "\nout vec4 c; uniform sampler2D t; void main() { vec3 p = texelFetch(t, ivec2(gl_FragCoord.xy), 0).rgb * (255.0 / 192.0); c = vec4(p - 0.25 * max(max(p.r, max(p.g, p.b)) - 1.0, 0.0), 1.0); }";
		program = p_glCreateProgram();
		for (auto &s : {std::pair(0x8B31u, V), std::pair(0x8B30u, F)}) { const unsigned o = p_glCreateShader(s.first); p_glShaderSource(o, 1, &s.second, nullptr); p_glCompileShader(o); p_glAttachShader(program, o); }
		p_glLinkProgram(program); p_glGenVertexArrays(1, &array);
	}
	GLint view[4]; p_glGetIntegerv(0x0BA2, view); GLboolean mask[4]; p_glGetBooleanv(0x0C23, mask);
	static const GLenum ON[] = {0x0BE2, 0x0B71, 0x0B90, 0x0B44, 0x0C11}; bool on[5]; for (int i = 0; i < 5; i++) on[i] = p_glIsEnabled(ON[i]), p_glDisable(ON[i]);
	p_glActiveTexture(0x84C0); GLint had, sampler, from; p_glGetIntegerv(0x8069, &had); p_glGetIntegerv(0x8919, &sampler); if (p_glBindSampler) p_glBindSampler(0, 0);
	if (!to) {
		p_glGenTextures(1, &tex); p_glBindTexture(GL_TEXTURE_2D, tex); p_glTexImage2D(GL_TEXTURE_2D, 0, 0x8058, 2048, 2048, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		p_glGenFramebuffers(1, &to); p_glBindFramebuffer(0x8CA9, to); p_glFramebufferTexture2D(0x8CA9, 0x8CE0, GL_TEXTURE_2D, tex, 0);
	}
	p_glBindFramebuffer(0x8CA8, fbo); p_glGetFramebufferAttachmentParameteriv(0x8CA8, 0x8CE0, 0x8CD1, &from);	// (the game's own or the halfway one)
	p_glBindTexture(GL_TEXTURE_2D, from); p_glTexParameteri(GL_TEXTURE_2D, 0x2801, GL_NEAREST); p_glTexParameteri(GL_TEXTURE_2D, 0x2800, GL_NEAREST);
	p_glBindFramebuffer(0x8CA9, to); p_glViewport(0, 0, lastW, lastH); p_glColorMask(1, 1, 1, 1);
	p_glUseProgram(program); p_glBindVertexArray(array); p_glDrawArrays(5 /*TRIANGLE_STRIP*/, 0, 4);
	p_glBindVertexArray(was[2]); p_glUseProgram(was[0]); p_glBindTexture(GL_TEXTURE_2D, had); if (p_glBindSampler) p_glBindSampler(0, sampler); p_glActiveTexture(was[1]);
	p_glColorMask(mask[0], mask[1], mask[2], mask[3]); p_glViewport(view[0], view[1], view[2], view[3]); p_glBindFramebuffer(0x8CA9, was[7]); p_glBindFramebuffer(0x8CA8, was[8]);
	for (int i = 0; i < 5; i++) if (on[i]) p_glEnable(ON[i]); else p_glDisable(ON[i]);
	return to;
}
// A texture drawn into the window (to = 0) or a frame buffer. Never glBlitFramebuffer: where the driver forces antialiasing on, a copy to the window that
// changes the size is an error, and the window stays black. from: its first w x h of tw x th, rows from the bottom if up. x, y, dw, dh: from the bottom
GLF(int, glGetUniformLocation, GLuint, const char *) GLF(void, glUniform4f, GLint, GLfloat, GLfloat, GLfloat, GLfloat)
static void drawInto(unsigned to, int ww, int wh, unsigned from, float w, float h, float tw, float th, bool up, int x, int y, int dw, int dh, bool nearest) {
	static unsigned program, array; static int size, turn;
	if (!program) {
		L(glCreateShader); L(glShaderSource); L(glCompileShader); L(glCreateProgram); L(glAttachShader); L(glLinkProgram); L(glUseProgram); L(glActiveTexture); L(glDrawArrays); L(glViewport); L(glGetIntegerv);
		L(glGetBooleanv); L(glGenVertexArrays); L(glBindVertexArray); L(glTexParameteri); L(glBindSampler); L(glGetUniformLocation); L(glUniform4f);
		static const char *const V = GLSL "\nout vec2 at; void main() { at = vec2(gl_VertexID & 1, gl_VertexID >> 1); gl_Position = vec4(at * 2.0 - 1.0, 0.0, 1.0); }";
		static const char *const F = GLSL "\nin vec2 at; out vec4 c; uniform sampler2D t; uniform vec4 size, turn; void main() { vec2 p = vec2(at.x, mix(at.y, 1.0 - at.y, turn.x)) * size.xy; "
			"c = vec4(texture(t, clamp(p, vec2(0.5), size.xy - 0.5) / size.zw).rgb, 1.0); }";
		program = p_glCreateProgram();
		for (auto &s : {std::pair(0x8B31u, V), std::pair(0x8B30u, F)}) { const unsigned o = p_glCreateShader(s.first); p_glShaderSource(o, 1, &s.second, nullptr); p_glCompileShader(o); p_glAttachShader(program, o); }
		p_glLinkProgram(program); p_glGenVertexArrays(1, &array); size = p_glGetUniformLocation(program, "size"); turn = p_glGetUniformLocation(program, "turn");
	}
	GLint was[7]; static const GLenum ASK[] = {0x8B8D, 0x84E0, 0x85B5, 0x8CA6}; for (int i = 0; i < 4; i++) p_glGetIntegerv(ASK[i], &was[i]);
	GLint view[4]; p_glGetIntegerv(0x0BA2, view); GLboolean mask[4]; p_glGetBooleanv(0x0C23, mask);
	static const GLenum ON[] = {0x0BE2, 0x0B71, 0x0B90, 0x0B44, 0x0C11}; bool on[5]; for (int i = 0; i < 5; i++) on[i] = p_glIsEnabled(ON[i]), p_glDisable(ON[i]);
	p_glActiveTexture(0x84C0); GLint had, sampler; p_glGetIntegerv(0x8069, &had); p_glGetIntegerv(0x8919, &sampler); if (p_glBindSampler) p_glBindSampler(0, 0);
	p_glBindTexture(GL_TEXTURE_2D, from); p_glTexParameteri(GL_TEXTURE_2D, 0x2801, nearest ? GL_NEAREST : GL_LINEAR); p_glTexParameteri(GL_TEXTURE_2D, 0x2800, nearest ? GL_NEAREST : GL_LINEAR);
	p_glBindFramebuffer(0x8CA9, to); p_glColorMask(1, 1, 1, 1); p_glClearColor(0, 0, 0, 1); p_glClear(GL_COLOR_BUFFER_BIT); p_glViewport(x, y, dw, dh);
	p_glUseProgram(program); p_glUniform4f(size, w, h, tw, th); p_glUniform4f(turn, !up, 0, 0, 0); p_glBindVertexArray(array); p_glDrawArrays(5 /*TRIANGLE_STRIP*/, 0, 4);
	p_glBindVertexArray(was[2]); p_glUseProgram(was[0]); p_glBindTexture(GL_TEXTURE_2D, had); if (p_glBindSampler) p_glBindSampler(0, sampler); p_glActiveTexture(was[1]);
	p_glColorMask(mask[0], mask[1], mask[2], mask[3]); p_glViewport(view[0], view[1], view[2], view[3]); p_glBindFramebuffer(0x8CA9, was[3]);
	for (int i = 0; i < 5; i++) if (on[i]) p_glEnable(ON[i]); else p_glDisable(ON[i]);
}
// The game's picture into the window, or 1/k of it turned over (the menu counts from the top) into to
static void drawPicture(bool wide, int ww, int wh, unsigned to = 0, int tw = 0, int th = 0) {
	const SDL_FRect at = placeOf(wide, ww, wh); int w = (int)at.w, h = (int)at.h, x = (int)at.x, y = wh - (int)at.y - h;
	const bool nearest = (set6(S_INTEGER) || onCrt()) && w % (int)lastW == 0; bool up = hw.bottom_left_origin; GLint from; L(glGetFramebufferAttachmentParameteriv);
	p_glBindFramebuffer(0x8CA8, look()); p_glGetFramebufferAttachmentParameteriv(0x8CA8, 0x8CE0, 0x8CD1, &from);
	if (to) x = x * tw / ww, w = w * tw / ww, y = (int)at.y * th / wh, h = h * th / wh, ww = tw, wh = th, up = !up;
	drawInto(to, ww, wh, from, (float)lastW, (float)lastH, 2048, 2048, up, x, y, w, h, nearest);
}
// The same into a window's own layer (the shaders draw it), over what is there
static void layInto(std::vector<uint32_t> &to, int ww, int wh, const std::vector<uint32_t> &px, int w, int h) {
	to.resize((size_t)ww * wh);
	for (int y = 0; y < wh; y++) for (int x = 0; x < ww; x++) {
		const uint32_t c = px[(size_t)(y * h / wh) * w + x * w / ww], a = c >> 24; if (!a) continue;
		uint32_t &d = to[(size_t)y * ww + x]; const uint32_t keep = (d >> 24) * (255 - a) / 255, all = a + keep;
		const auto mix = [&](int s) { return ((c >> s & 255) * a + (d >> s & 255) * keep) / all; }; d = all << 24 | mix(16) << 16 | mix(8) << 8 | mix(0);
	}
}
// The readouts of this moment
static double playedFor;	// (game time run so far)
constexpr int kGameFrames = 4;	// (60ths from the reading of a press to the end of the picture that first shows it: measured, run/probe1.sh)
static void readouts(bool wide, int ww, int wh) {
	over6begin(ww / across, wh, set6(S_OPACITY)); drawBoxes(placeOf(wide, ww, wh), (int)lastW, (int)lastH, ww, wh);
	if (set6(S_FPS)) {
		static Uint64 since = SDL_GetTicksNS(); static int n; static double fps, from = playedFor, speed = 1; const Uint64 t = SDL_GetTicksNS();
		if (n++, t - since >= 500000000) { const double s = (t - since) / 1e9; fps = n / s; speed = (playedFor - from) / s; since = t; n = 0; from = playedFor; }
		char b[48]; if (set6(S_FPS) == 2) snprintf(b, sizeof b, "%.0f FPS  SPEED %d%%", fps, speed > 0.98 && speed < 1.02 ? 100 : (int)(speed * 100 + 0.5)); else snprintf(b, sizeof b, "%.0f FPS", fps);
		over6text(0.985f, 0.015f, 1, b);
	}
	slugboss::DrawBar(bossNow, over6mark, [](float x, float y, const char *words) { over6text(x, y, 0, words); });
	if (const std::string clock = slugattack::Clock(); !clock.empty()) over6text(0.985f, slugtimer::kPlace, 1, clock, slugattack::ClockColor());
	if (cap_recording()) { const int t = cap_seconds(); char b[24]; snprintf(b, sizeof b, "REC %d:%02d", t / 60, t % 60); over6text(0.985f, 0.09f, 1, b, 0xff4040ffu); }
	runs::sign();
	if (set6(S_LAGREAD) && !(runs::playing() && runs::hint < 300)) {
		char b[96]; const double each = 1000 / 59.8266;
		if (pressMs < 0) snprintf(b, sizeof b, "INPUT LAG  GAME %d FRAMES  PROGRAM ? (PRESS A BUTTON)", kGameFrames); else snprintf(b, sizeof b, "INPUT LAG %.0f MS  GAME %d FRAMES  PROGRAM %.0f MS", (kGameFrames - 2) * each + pressMs, kGameFrames, pressMs);
		over6line(b);
	}
	if (tool(S_INPUTS)) { static const int BIT[] = {B_UP, B_DOWN, B_LEFT, B_RIGHT, B_B, B_A, B_Y, B_R, B_X}; unsigned v = 0; for (int i = 0; i < 9; i++) if (buttons[0] & 1u << BIT[i]) v |= 1u << i; over6inputs(v); }
}
static unsigned shownAt, shownWork; static bool shownHalf;	// (for MS6_SHOWN)
static void shownLine(int kind) {	// picture, 1 halfway / 0 own, ms, window, shader on, halfway made, halfway pause left, late ones so far, work in microseconds
	static FILE *f = getenv("MS6_SHOWN") ? fopen(getenv("MS6_SHOWN"), "w") : nullptr; if (!f) return;
	int w, h; SDL_GetWindowSizeInPixels(window, &w, &h); fprintf(f, "%u %d %.3f %d %d %d %d %u %u %u\n", shownAt, kind, SDL_GetPerformanceCounter() * 1000.0 / SDL_GetPerformanceFrequency(), w, h, (int)shade6on(), (int)shownHalf, halfHold, halfDropped, shownWork);
}
static bool firstStart;
static int waiting() {	// how far, in percent, while the game is driven to its title or to Pick a mission or makes its first start; else -1
	if (!driving && started) return -1;
	const int all = !driving ? 71 : (toTitle ? 393 : 515) + (firstStart ? 68 : 0);	// (pictures it takes)
	return std::min(99, (int)(frameNo - (driving ? driveFrom : 0)) * 100 / all);
}
// CRT output (shared/slug_crt.h): the window fills a screen that has the board's 480 lines and 59.8266 pictures a second. crtRate is what that screen
// really does, measured; the pictures follow it only if that is near the board's (another screen would make the game faster or slower)
constexpr double kCrtRate = 59.8266;
static double crtRate; static bool byCrt() { return crtRate > 58 && crtRate < 62; }
GLF(void, glFinish, void)
// macOS shows nothing new if another frame buffer than the window's is bound at that moment (the menu stayed invisible): so bind it, and put back what was
static void showWindow() {
#ifdef __APPLE__
	L(glGetIntegerv); GLint was; p_glGetIntegerv(0x8CA6, &was); p_glBindFramebuffer(0x8CA9, 0); SDL_GL_SwapWindow(window); p_glBindFramebuffer(0x8CA9, was);
#else
	SDL_GL_SwapWindow(window);
#endif
}
static void swapWindow() {
	showWindow(); if (!crtRate) return;
	L(glFinish); p_glFinish();	// (back when the picture is on the screen, not when it is in the driver's hands)
	if (static const double fake = hidden && getenv("MS6_SCREEN") ? atof(getenv("MS6_SCREEN")) : 0; fake) {	// checks: a screen of so many pictures a second
		static double from = SDL_GetTicksNS() / 1e9; const double t = SDL_GetTicksNS() / 1e9 - from; SDL_DelayPrecise((Uint64)((std::floor(t * fake + 1) / fake - t) * 1e9));
	}
}
static void crtMeasure() {
	if (!onCrt()) return;
	SDL_GL_SetSwapInterval(1); crtRate = 1; std::vector<double> each; Uint64 last = 0;
	for (int i = -5; i < 40; i++) { p_glClearColor(0, 0, 0, 1); p_glClear(GL_COLOR_BUFFER_BIT); swapWindow(); const Uint64 t = SDL_GetTicksNS(); if (i >= 0) each.push_back((t - last) / 1e9); last = t; }
	std::sort(each.begin(), each.end()); double sum = 0; for (int i = 10; i < 30; i++) sum += each[i];	// (the middle half: a busy computer misses some)
	crtRate = std::max(1.0, 20 / std::max(1e-6, sum)); if (hidden && !getenv("MS6_SCREEN")) crtRate = 1;
	fprintf(stderr, "CRT: %.3f pictures a second measured, the game has %.4f: %s\n", crtRate, kCrtRate, byCrt() ? "it follows the screen" : "it keeps its own time");
}
// The player went to another window: the desktop gets its own mode back, and the game waits in the task bar. false: no CRT any more
static bool crtAway() {
	SDL_MinimizeWindow(window); slug_crt_away(); const Uint64 since = SDL_GetTicks();
	do SDL_Delay(30), SDL_PumpEvents(); while (!SDL_HasEvent(SDL_EVENT_QUIT) && !(hidden ? SDL_GetTicks() > since + 1000 : SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS));
	focused = true; if (SDL_HasEvent(SDL_EVENT_QUIT)) return true;
	if (!slug_crt_back()) return false;
	if (!hidden) SDL_RestoreWindow(window), SDL_SetWindowFullscreen(window, true), SDL_SyncWindow(window);
	crtMeasure(); return true;
}
// V-Sync: not while going as fast as it can, and not on a screen slower than the game, which would slow the game down
static bool mayWait = true;
static void followVsync(bool quick) {
	static bool was, enough; static SDL_Window *in; static unsigned look;
	if (crtRate) enough = crtRate > 58; else if (look++ % 60 == 0) { const SDL_DisplayMode *m = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window)); enough = !m || m->refresh_rate <= 0 || m->refresh_rate >= 59; }
	const bool on = mayWait && set6(S_VSYNC) && enough && !quick, shaded = shade6on();
	shade6vsync(on);
	if (shaded) in = nullptr; else if (in != window || was != on) SDL_GL_SetSwapInterval(on), was = on, in = window;
}
static void present(bool wide, const std::string &windowShot) {
	PHONE(if (!focused) return;)	// (Android may have taken the picture's surface away)
	int ww, wh; SDL_GetWindowSizeInPixels(window, &ww, &wh);
	if (onCrt()) across = std::max(1, ww * 3 / (wh * 4));
	const bool shaded = shade6on(); static std::vector<uint32_t> layer; static std::string laid; std::string now;
	if (!shaded) drawPicture(wide, ww, wh);
	const auto text = [&](const std::string &t, int x, int y, int s) { if (shaded) words.push_back({t, x, y, s}), now += t + "/"; else ::text(t, x, y, s); };
	words.clear();
	if (std::string run = slugattack::Readout(); !run.empty()) { std::string t; for (char c : run) if (c != ',') t += c; text(t, 8, 8, std::max(1, wh / 360)); }
	const int wait = waiting(); static bool waits; int ow = ww, oh = wh; bool oc; static unsigned drawn; const std::vector<uint32_t> *over;
	if (wait >= 0) over = &wait6pixels(ow = ww / across, wh, wait, firstStart, oc); else readouts(wide, ww, wh), over = over6pixels(ow, oh, oc);
	if (waits != (wait >= 0)) waits = !waits, oc = true;
	if (oc) drawn++; if (over) now += "over" + std::to_string(drawn);
	if (wait < 0 && SDL_GetTicks() < sayUntil) text(say, 12, 12, 3);
	if (shaded) {
		const SDL_FRect at = placeOf(wide, ww, wh); bool moved; const std::vector<uint32_t> *b = shade6border(at, ww, wh, moved); now += std::to_string(ww) + "x" + std::to_string(wh);
		if (moved || now != laid) {
			laid = now; layer.clear(); if (b) layer = *b;
			if (!words.empty()) { layer.resize((size_t)ww * wh); onto = &layer; ontoW = ww; ontoH = wh; for (auto &w : words) ::text(w.t, w.x, w.y, w.s); onto = nullptr; }
			if (over) layInto(layer, ww, wh, *over, ow, oh);
		}
		shade6keep(!windowShot.empty());
		shade6show(readPicture().data(), lastW, lastH, at, true, layer.empty() ? nullptr : &layer, ww, wh);
		if (!windowShot.empty()) { std::vector<uint32_t> out; int w, h; if (shade6last(out, w, h)) savePng(windowShot, out, w, h); }
		if (const std::string p = shade6problem(); !p.empty()) tell("NO SHADER");
		return;
	}
	if (over) layOver(*over, ow, oh, oc, ww, wh);
	if (const std::string p = shade6problem(); !p.empty()) tell("NO SHADER");
	if (!windowShot.empty()) shot(0, ww, wh, windowShot, true);
	swapWindow();
}

static void fly(unsigned char *ram) {
	auto rd = [&](unsigned a) { unsigned v; memcpy(&v, ram + (a & 0xffffff), 4); return v; };
	static unsigned in, since; const unsigned st = rd(0x3FB920) >> 16; static bool up; if (st != in) in = st, since = shownAt, up = false; if (st == 22 && !up) { since = shownAt; up = (int)rd(0x3F56B4) >> 16 >= 100; } unsigned at, w; int x, y, n = 0; bool any = false; int tx = 0, ty = 0;
	for (const char *p = getenv("MS6_FLY"); p && sscanf(p, "%u/%u:%d:%d%n", &w, &at, &x, &y, &n) == 4; p += n + (p[n] == ',')) { if (w == st && shownAt - since >= at) any = true, tx = x, ty = y; if (!p[n]) break; }
	if (!any || ty < 0) return;	// (a height under 0: let go)
	for (unsigned o : {0x3BCE20u, 0x3BCED4u}) {
		const unsigned p = rd(o + 136); if (p >> 24 != 0x8c || !rd(o + 8)) continue;
		int px = (int)rd(p + 20) >> 16, py = (int)rd(p + 24) >> 16; px += std::clamp(tx - px, -20, 20); py += std::clamp(ty - py, -20, 20);
		const int v[2] = {px << 16, py << 16}; memcpy(ram + (p & 0xffffff), v, 8); memcpy(ram + (p + 20 & 0xffffff), v, 8);
	}
}
static void judge() {
	static char to[300]; static int least = 0; static const bool on = getenv("MS6_JUDGE") && sscanf(getenv("MS6_JUDGE"), "%299[^,],%d", to, &least) == 2; if (!on) return;
	static std::vector<uint32_t> was, half, now; static int kept, steps; static unsigned last, before; static size_t W;
	if (halfReady) { std::swap(fbo, halfFbo); half = readPicture(); std::swap(fbo, halfFbo); }
	now = readPicture(); const int w = lastW, h = lastH;
	if (halfReady && was.size() == now.size() && W == lastW && before == shownAt - 1) {
		auto diff = [&](const std::vector<uint32_t> &a, int x, int y, int u, int v, int stop) { int d = 0; for (int j = 0; j < 16; j += 2) { for (int i = 0; i < 16; i += 2) { const uint32_t p = half[(size_t)(y + j) * w + x + i], q = a[(size_t)(v + j) * w + u + i]; for (int s = 0; s < 24; s += 8) d += abs((int)(p >> s & 255) - (int)(q >> s & 255)); } if (d > stop) break; } return d; };
		int n = 0, worst = 0, wx = 0, wy = 0; std::string at;
		for (int y = 0; y + 16 <= h; y += 16) for (int x = 0; x + 16 <= w; x += 16) {
			int best = std::min(diff(now, x, y, x, y, 1 << 30), diff(was, x, y, x, y, 1 << 30));
			for (int r = 1; r <= 24 && best > 192 * 22; r++) for (int k = -r; k <= r; k++) for (auto [a, b] : {std::pair(k, -r), std::pair(k, r), std::pair(-r, k), std::pair(r, k)}) {
				const int u = x + a, v = y + b; if (u < 0 || v < 0 || u + 16 > w || v + 16 > h) continue;
				best = std::min(best, diff(now, x, y, u, v, best)); best = std::min(best, diff(was, x, y, u, v, best));
			}
			if (best > 192 * 22) { n++; if (at.size() < 60) at += " " + std::to_string(x) + "," + std::to_string(y); if (best > worst) worst = best, wx = x, wy = y; }
		}
		steps++;
		if (n) printf("JUDGE %u blocks %d worst %d at %d,%d all%s\n", shownAt, n, worst / 192, wx, wy, at.c_str());
		if (n >= least && kept < 60 && shownAt > last + 15) {
			last = shownAt; kept++; const std::string p = std::string(to) + "/" + std::to_string(shownAt);
			savePng(p + "a.png", was, w, h); savePng(p + "b.png", half, w, h); savePng(p + "c.png", now, w, h);
		}
	}
	was = now; W = lastW; before = shownAt;
}
// The menu over the picture; the game stands still. Returns what the player asked for (M_CLOSED: play on; 100: start again in another picture)
static int menuLoop(bool wide, const std::string &settings, const std::string &shotTo, const std::string &keys) {
	static unsigned tex, mfbo; if (!tex) { p_glGenTextures(1, &tex); p_glGenFramebuffers(1, &mfbo); }
	const bool box = slugattack::Over(); static const bool nothing[SDL_SCANCODE_COUNT] = {};
	int result = M_NONE; unsigned tick = 0; menu6run(slugattack::On()); if (!box) menu6open(slot); if (!box && slug_crt_asks()) slug_crt_ask(); menu6pad(!pads.empty()); if (!hidden) SDL_ShowCursor();
	PHONE(phone6::Menu told(!box);)	// (the score attack's box is answered with the touch controls)
	const int shape = set6(S_SHAPE), area = set6(S_AREA), lang = set6(S_LANG); size_t key = 0; bool asking = false; int full = set6(S_FULL);
	while (result == M_NONE) {
		int ww, wh; SDL_GetWindowSizeInPixels(window, &ww, &wh);
		const bool shaded = shade6on(); const int k = shaded ? 1 : std::max(1, wh / 540), w = std::max(64, ww / k / across), h = std::max(64, wh / k);
		SDL_Event e; if (padTest) padStep(true); bool panel = buttons6open();	// (what closes the panel is no press in the menu)
		while (result == M_NONE && SDL_PollEvent(&e)) {
			PHONE(if (phone6::Finger(e, w, h, buttons6open(), result, SDL_GetWindowPixelDensity(window) / k)) { if (result != M_NONE || !buttons6open()) continue; })
			const bool both = pair(e);
			if (both && !buttons6open() && !asking && !box) { result = M_CLOSED; break; }
			if (e.type == SDL_EVENT_QUIT) result = M_QUIT;
			else if (buttons6open() && e.type != SDL_EVENT_GAMEPAD_ADDED && e.type != SDL_EVENT_GAMEPAD_REMOVED && e.type != SDL_EVENT_WINDOW_FOCUS_LOST && e.type != SDL_EVENT_WINDOW_FOCUS_GAINED) {
				if (const char *said = buttons6event(e, w, h, SDL_GetWindowPixelDensity(window) / k)) menu6note(said, false), panel = true, pairDone = pairKept = true;
			}
			else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && (e.key.scancode == SDL_SCANCODE_ESCAPE || e.key.scancode == SDL_SCANCODE_F1)) { if (!asking) result = M_CLOSED; }
			else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F11) { if (!onCrt()) set6put(S_FULL, !set6(S_FULL)); }
			else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_GUIDE) { if (!asking) result = M_CLOSED; }
			else if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) focused = false;
			else if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED) focused = true, buttons6again();
			else if (e.type == SDL_EVENT_GAMEPAD_ADDED) { if (SDL_Gamepad *g = SDL_OpenGamepad(e.gdevice.which)) pads.push_back(g); }
			else if (e.type == SDL_EVENT_GAMEPAD_REMOVED) { for (size_t i = 0; i < pads.size(); i++) if (SDL_GetGamepadID(pads[i]) == e.gdevice.which) { SDL_CloseGamepad(pads[i]); pads.erase(pads.begin() + i); break; } }
			else if (e.type == SDL_EVENT_MOUSE_MOTION || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_WHEEL) {
				float mx, my; SDL_GetMouseState(&mx, &my); const float d = SDL_GetWindowPixelDensity(window) / k;
				const int what = e.type == SDL_EVENT_MOUSE_MOTION ? 0 : e.type == SDL_EVENT_MOUSE_WHEEL ? (e.wheel.y > 0 ? 3 : 4) : e.button.button == SDL_BUTTON_LEFT ? 1 : e.button.button == SDL_BUTTON_RIGHT ? 2 : -1;
				if (what >= 0) result = menu6mouse(what, mx * d / across, my * d);
			}
			if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) menu6pad(false);
			if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) menu6pad(true);
		}
		PHONE(if (!focused && result == M_NONE) { SDL_Delay(20); continue; })
		unsigned b = 0;	// up 1, down 2, left 4, right 8, choose 16, back 32, tab before 64, after 128, default 256
		if (!hidden) {
			const bool *ks = SDL_GetKeyboardState(nullptr);
			static const struct { SDL_Scancode c; unsigned b; } K[] = {{SDL_SCANCODE_UP, 1}, {SDL_SCANCODE_DOWN, 2}, {SDL_SCANCODE_LEFT, 4}, {SDL_SCANCODE_RIGHT, 8}, {SDL_SCANCODE_RETURN, 16},
					{SDL_SCANCODE_KP_ENTER, 16}, {SDL_SCANCODE_SPACE, 16}, {SDL_SCANCODE_BACKSPACE, 32}, {SDL_SCANCODE_Q, 64}, {SDL_SCANCODE_E, 128}, {SDL_SCANCODE_DELETE, 256}};
			for (auto &i : K) if (ks[i.c]) b |= i.b;
			static const struct { SDL_GamepadButton c; unsigned b; } P[] = {{SDL_GAMEPAD_BUTTON_DPAD_UP, 1}, {SDL_GAMEPAD_BUTTON_DPAD_DOWN, 2}, {SDL_GAMEPAD_BUTTON_DPAD_LEFT, 4}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 8},
					{SDL_GAMEPAD_BUTTON_SOUTH, 16}, {SDL_GAMEPAD_BUTTON_EAST, 32}, {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 64}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, 128}, {SDL_GAMEPAD_BUTTON_WEST, 256}};
			for (SDL_Gamepad *g : pads) {
				for (auto &i : P) if (SDL_GetGamepadButton(g, i.c)) b |= i.b;
				const int x = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX), y = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTY);
				if (y < -16000) b |= 1; if (y > 16000) b |= 2; if (x < -16000) b |= 4; if (x > 16000) b |= 8;
			}
		} else if (tick && tick % 2 == 0 && key < keys.size()) {	// checks: up down left right, o choose, b back, q and e the tabs
			static const char N[] = "udlrobqe"; const char *at = strchr(N, keys[key++]); if (at && *at) b = 1u << (at - N);
		}
		if (result == M_NONE && onCrt() && !focused && !hidden && !crtAway()) result = 100;
		if (box) {	// (Score attack's box: only its own two answers and closing the window)
			unsigned hit = 0; unsigned in[2]; buttons6now(pads, hidden ? nothing : SDL_GetKeyboardState(nullptr), in); hit = (in[0] & 15) | (in[0] & (48 | 512) ? 16 : 0);
			if (result != M_QUIT) result = M_NONE;
			const auto a = slugattack::Buttons((b & 31) | hit); if (result == M_NONE && a != slugattack::kNothing) result = a != slugattack::kAgain ? M_RESET : slugattack::Rush() ? M_BOSSRUSH + slugattack::Only() : slugattack::Timed() ? M_SPEEDRUN : M_ATTACK;
		}
		else if (result == M_NONE) result = panel || buttons6open() ? menu6rest(b) : menu6held(b);
		if (result == M_BUTTONS) { unsigned none[2]; buttons6now(pads, SDL_GetKeyboardState(nullptr), none); buttons6setup(!set6(S_COINS)); result = M_NONE; }
		if (static int coins = set6(S_COINS); coins != set6(S_COINS)) {	// (Free play switched off: the coins need a button)
			coins = set6(S_COINS); unsigned none[2]; buttons6now(pads, SDL_GetKeyboardState(nullptr), none); if (coins && result == M_NONE && !buttons6open() && buttons6nocoin()) buttons6setup(false, true);
		}
		if (result == M_VIDEO) cap_video(), result = M_CLOSED;
		if (result == M_LAST) cap_last(), result = M_CLOSED;
		if (result == M_RUN || result == M_PLAY) runs::wanted = result == M_RUN ? runs::kRecords : runs::kPlays, result = M_CLOSED;
		if (result == M_SHOT) shotAsked = true, result = M_CLOSED;
		if (result == M_FOLDER) { if (!hidden) SDL_OpenURL(cap_folder()); result = M_NONE; }
		if (result == M_BUTTONS_RESET) { menu6note(buttons6reset(), false); result = M_NONE; }
		if (result == M_SAVE) { slot = menu6slot(); menu6note(saveState(slot) ? "Saved." : !started ? "The game is still starting. Try again in a moment." : "This couldn't be saved.", true); result = M_NONE; }
		if (result == M_LOAD) {
			slot = menu6slot(); const char *why = loadState(slot);
			if (why) { menu6note(!strcmp(why, "EMPTY SLOT") ? "There's no save in this slot." : "This save couldn't be loaded.", false); result = M_NONE; } else result = M_CLOSED;
		}
		if (result == M_NONE && slug_crt_restart(1)) result = 100;
		const int said = menu6answer(); const bool moved = set6(S_SHAPE) != shape || set6(S_AREA) != area;
		if (said == 2) { set6put(S_SHAPE, shape); set6put(S_AREA, area); set6put(S_LANG, lang); asking = false; }
		else if (said == 1) result = set6(S_LANG) != lang ? M_LANG : M_CLOSED;
		else if (set6(S_LANG) != lang && !asking && result == M_NONE) { menu6ask(true); asking = true; }
		else if (moved && !asking && result == M_NONE) { menu6ask(); asking = true; }
		if (set6(S_FULL) != full) { full = set6(S_FULL); if (!hidden) SDL_SetWindowFullscreen(window, full); }
		if (const std::string p = shade6problem(); !p.empty()) menu6note(p.c_str(), false);
		if (shaded) {	// the shaders draw the window: the picture as they show it, the menu into it
			const SDL_FRect at = placeOf(wide, ww, wh); static std::vector<uint32_t> px, under; const std::vector<uint32_t> &game = readPicture(); bool c;
			const int aw = (int)at.w, ah = (int)at.h; px.assign((size_t)w * h, 0xff000000u);
			if (const auto *b = shade6border(at, ww, wh, c); b) for (size_t i = 0; i < px.size() && i < b->size(); i++) if ((*b)[i] >> 24 >= 128) px[i] = (*b)[i] | 0xff000000u;
			if (!shade6under(game.data(), lastW, lastH, aw, ah, under)) { under.resize((size_t)aw * ah); for (int y = 0; y < ah; y++) for (int x = 0; x < aw; x++) under[(size_t)y * aw + x] = game[(size_t)(y * (int)lastH / ah) * lastW + x * (int)lastW / aw]; }
			for (int y = 0; y < ah && y + (int)at.y < h; y++) memcpy(&px[(size_t)(y + (int)at.y) * w + (int)at.x], &under[(size_t)y * aw], aw * 4);
			shade6behind(px.data(), w, h, game.data(), lastW, lastH, at);
			if (box) { port::Hud hud{px.data(), w, h}; slugattack::Draw(hud); } else if (buttons6open()) buttons6draw(px.data(), w, h); else menu6draw(px.data(), w, h);
			if (shade6on()) shade6show(px.data(), w, h, {0, 0, (float)ww, (float)wh}, false, nullptr, ww, wh);
			if (hidden && !padTest && key >= keys.size() && tick > 2 * keys.size() + 12) { if (!shotTo.empty()) savePng(shotTo, px, w, h); if (result == M_NONE) result = M_CLOSED; }
			if (!hidden) SDL_Delay(6);
			tick++; continue;
		}
		// the picture as it stands, smaller by k; the menu into it; back to the window
		p_glBindTexture(GL_TEXTURE_2D, tex);
		p_glTexImage2D(GL_TEXTURE_2D, 0, 0x8058, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		p_glBindFramebuffer(0x8D40, mfbo); p_glFramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, tex, 0);
		drawPicture(wide, ww, wh, mfbo, w, h);
		std::vector<uint32_t> px((size_t)w * h); p_glBindFramebuffer(0x8CA8, mfbo); p_glPixelStorei(GL_PACK_ALIGNMENT, 4);
		p_glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
		for (auto &c : px) c |= 0xff000000u;
		if (box) { port::Hud hud{px.data(), w, h}; slugattack::Draw(hud); } else if (buttons6open()) buttons6draw(px.data(), w, h); else menu6draw(px.data(), w, h);
		p_glPixelStorei(GL_UNPACK_ALIGNMENT, 4); p_glTexImage2D(GL_TEXTURE_2D, 0, 0x8058, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
		drawInto(0, ww, wh, tex, (float)w, (float)h, (float)w, (float)h, false, 0, 0, ww, wh, true);
		if (box && hidden && tick == 40 && !shotTo.empty()) shot(0, ww, wh, shotTo, true);
		static const bool crtThere = getenv("SLUG_CRT_NOW") != nullptr;	// (checks: its question stays until it is answered)
		if (hidden && !padTest && key >= keys.size() && tick > 2 * keys.size() + 4 && !(crtThere && menu6asks() && tick != 2 * keys.size() + 5)) { if (!shotTo.empty() && (!crtThere || tick == 2 * keys.size() + 5)) shot(0, ww, wh, shotTo, true); if (result == M_NONE && !(crtThere && menu6asks())) result = M_CLOSED; }
		swapWindow();
		if (!hidden || (crtThere && menu6asks())) SDL_Delay(14);
		tick++;
	}
	p_glBindFramebuffer(0x8D40, fbo);
	slot = menu6slot();
	if (!settings.empty() && result != M_QUIT) set6write(settings);
	if (!hidden) SDL_HideCursor();
	return result != M_QUIT && (set6(S_SHAPE) != shape || set6(S_AREA) != area) ? 100 : result;
}

static void writeWav(const std::string &path, int rate) {
	FILE *f = fopen(path.c_str(), "wb"); if (!f) return;
	const unsigned bytes = (unsigned)(wav.size() * 2);
	auto u32 = [&](unsigned v) { fwrite(&v, 4, 1, f); };
	auto u16 = [&](unsigned short v) { fwrite(&v, 2, 1, f); };
	fputs("RIFF", f); u32(36 + bytes); fputs("WAVEfmt ", f); u32(16); u16(1); u16(2); u32(rate); u32(rate * 4); u16(4); u16(16);
	fputs("data", f); u32(bytes); fwrite(wav.data(), 2, wav.size(), f); fclose(f);
}

#ifdef _WIN32
static std::string slashes(std::string s) { for (char &c : s) if (c == '\\') c = '/'; return s; }
#else
static std::string slashes(std::string s) { return s; }	// (a name may hold one here)
#endif

static Slot6 slotInfo(int n) {
	WIN32_FILE_ATTRIBUTE_DATA d; if (!GetFileAttributesExA(slotFile(n).c_str(), GetFileExInfoStandard, &d)) return {false, ""};
	SYSTEMTIME u, t; FileTimeToSystemTime(&d.ftLastWriteTime, &u); SystemTimeToTzSpecificLocalTime(nullptr, &u, &t);
	static const char *const M[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
	char b[32]; snprintf(b, sizeof b, "%s %d %02d:%02d", M[(t.wMonth + 11) % 12], t.wDay, t.wHour, t.wMinute); return {true, b};
}
// The Debug page (slug_debug.h): the makers' own switches, the word at 386938, and the byte that lets their menu open. With every row off nothing is written, but once what an
// earlier step, or a save, had on.
struct Makers6 { unsigned char *ram; uint32_t featureWords[slugdebug::kOpened + 1]; };
static Makers6 makers6; static slugdebug::Opener opener6;
static bool inMission6(const unsigned char *ram) { return ram[0x333f90] == 3; }
static void debug6(unsigned char *ram) {
	constexpr unsigned kWord = 0x386938, kInfo = 0x1, kGround = 0x18, kKill = 0x100;
	makers6.ram = ram; const slugdebug::Facts &f = *slugdebug::FactsOf('6'); uint32_t &written = makers6.featureWords[slugdebug::kWritten], word; memcpy(&word, ram + kWord, 4);
	static unsigned was, last; static bool menu, inside; static unsigned char lastMay;
	if (!inside && (word != last || ram[f.mayOpen] != lastMay)) was = kInfo | kGround | kKill, menu = true;	// (a save loaded, or the game rewound: what it had on)
	unsigned want = 0; bool open = false;
	if (runs::doing == runs::kNone) want = (tool(S_DEBUGINFO) ? kInfo : 0) | (tool(S_DEBUGGROUND) ? kGround : 0) | (tool(S_DEBUGKILL) ? kKill : 0), open = tool(S_DEBUGMENU);
	if (open && ram[f.open]) makers6.featureWords[slugdebug::kOpened] = 1;
	if (menu && ram[f.paused] && ram[f.mayOpen]) open = true;	// (nobody is left in the makers' pause, which only its own menu ends)
	const unsigned off = menu && !open ? ~0u : was & ~want, next = (word & ~off) | want;	// (with the makers' menu go the switches set in it)
	if (next != word) memcpy(ram + kWord, &next, 4);
	if (open || menu) ram[f.mayOpen] = open;
	static int wipe; if (next & kInfo) wipe = 0; else if (word & kInfo) wipe = 8;	// (the info's text stays in the text layer: cleared, as in the others; a step under way may still draw it)
	if (wipe && inMission6(ram)) { wipe--; slugdebug::Wipe(f, (uint16_t *)(ram + 0x405248), slugdebug::kWipeInfo); const uint32_t fresh = 1; memcpy(ram + 0x405c48, &fresh, 4); }
	was = want; menu = open; last = next; lastMay = ram[f.mayOpen]; inside = ram[f.open]; written = open ? written | slugdebug::kMenu : 0;
}
#ifdef SLUG_PHONE
// The place the player leaves when Android takes the app away (it may never come back) or he quits: the next start offers it
static void keepPlace(bool atEnd = false) {
	static bool played; const unsigned char *ram = coreDll && started && !driving ? ramNow() : nullptr; if (!ram || slugattack::On() || runs::playing()) return;
	if (ram[0x333f90] == 3 && ram[0x3d3b10] == 1) played = true, saveState(0);
	else if (played && atEnd) DeleteFileA(slotFile(0).c_str());	// (that game is over)
}
static bool SDLCALL phoneAway(void *, SDL_Event *e) { if (e->type == SDL_EVENT_WILL_ENTER_BACKGROUND) keepPlace(); return true; }	// (called while events are read, between two pictures)
#endif
int main(int argc, char **argv) {
	PHONE(phone6::Start();)
	SetProcessDPIAware(); slot6info = slotInfo; run6labels = runs::labels;
	std::string roms, save, wavPath, windowShot, script;
	std::string area = "full", settingsFile;
	unsigned menuAt = 0; std::string menuKeys, menuShot; struct Visit { unsigned at; std::string keys, shot; }; std::vector<Visit> visits; bool again = false; int loadSlot = -1; std::map<unsigned, int> asks;	// checks: --state F:save|load, at picture F
	bool wide = false, ten = false, fullscreen = false, mute = false, vsync = true, pace = true;
	unsigned frames = 0;
	std::map<unsigned, std::string> shots, rams;
	unsigned taFrame = 0;
	for (int i = 1; i < argc; i++) {
		const std::string a = argv[i];
		auto next = [&]() -> std::string { if (++i >= argc) { fprintf(stderr, "%s", USAGE); exit(1); } return argv[i]; };
		if (a == "--list-training") { menu6list(); return 0; }	// (for the launcher)
		if (a == "--roms") roms = next();
		else if (a == "--save") save = next();
		else if (a == "--wide") wide = true;
		else if (a == "--wide10") wide = ten = true;	// 16:10
		else if (a == "--area") { area = next(); if (area != "full" && area != "original") { fprintf(stderr, "%s", USAGE); return 1; } }
		else if (a == "--fullscreen") fullscreen = true;
		else if (a == "--no-vsync") vsync = false;
		else if (a == "--log") showLog = true;
		else if (a == "--frames") { frames = atoi(next().c_str()); hidden = true; }
		else if (a == "--shot") { std::string s = next(); size_t c = s.find(':'); if (c != std::string::npos) shots[atoi(s.c_str())] = s.substr(c + 1); }
		else if (a == "--ram") { std::string s = next(); size_t c = s.find(':'); if (c != std::string::npos) rams[atoi(s.c_str())] = s.substr(c + 1); }
		else if (a == "--ta") taFrame = atoi(next().c_str());
		else if (a == "--seq") {
			std::string s = next(); unsigned x, y, st; int n = 0; char name[32];
			if (sscanf(s.c_str(), "%u-%u/%u:%n", &x, &y, &st, &n) == 3 && n && st)
				for (unsigned f = x; f <= y; f += st) { snprintf(name, sizeof(name), "/f%05u.png", f); shots[f] = s.substr(n) + name; }
		}
		else if (a == "--window-shot") windowShot = next();
		else if (a == "--input") script = next();
		else if (a == "--wav") wavPath = next();
		else if (a == "--settings") settingsFile = slashes(next());
		else if (a == "--load") loadSlot = atoi(next().c_str());
		else if (a == "--menu") { std::string s = next(); size_t c = s.find(':'), d = s.find(':', c + 1); visits.push_back({(unsigned)atoi(s.c_str()), s.substr(c + 1, d - c - 1), s.substr(d + 1)}); }	// checks: F:keys:picture
		else if (a == "--state") { std::string s = next(); asks[atoi(s.c_str())] = s.find("record") != std::string::npos ? 7 : s.find("watch") != std::string::npos ? 8 : s.find("left") != std::string::npos ? 9 : s.find("right") != std::string::npos ? 10 : s.find("takeover") != std::string::npos ? 11 : s.find("bars") != std::string::npos ? 12 : s.find("lamp") != std::string::npos ? 13 : s.find("testkey") != std::string::npos ? 14 : s.find("service") != std::string::npos ? 15 : s.find("point") != std::string::npos ? 4 : s.find("back") != std::string::npos ? 5 : s.find("replay") != std::string::npos ? 6 : s.find("reset") != std::string::npos ? 3 : s.find("load") != std::string::npos ? 2 : 1; }
		else if (a == "--mute") mute = true;
		else if (a == "--nopace") pace = false;
		else { fprintf(stderr, "%s", USAGE); return a == "--help" ? 0 : 1; }
	}
#if defined(__linux__) || defined(__APPLE__)
	if (getenv("MS6_VISIBLE") && !getenv("SLUG_QUIET")) hidden = false;	// check.sh: a run of --frames pictures as it is played, in a window with sound
#endif
#ifdef __APPLE__
	const std::string exeDir = programFolder();
#else
	const std::string exeDir = PHONE_OR("", slashes(SDL_GetBasePath() ? SDL_GetBasePath() : "./"));
#endif
	if (roms.empty()) roms = exeDir + "roms";
	roms = slashes(roms);
	const std::string zip = roms + "/mslug6.zip";
	if (GetFileAttributesA(zip.c_str()) == INVALID_FILE_ATTRIBUTES)
		fail("Game not found: " + zip + "\nPut your own mslug6.zip (with bios0.ic23) in that folder, or use --roms FOLDER.");
	if (save.empty()) save = exeDir + "save";
	save = slashes(save);
	if (settingsFile.empty() && !hidden) settingsFile = save + "/settings.ini";	// (the menu's own, when no launcher gives one; not there: all as it always was)
	if (!settingsFile.empty()) set6read(settingsFile), buttons6read(settingsFile), music6::Folder(settingsFile);
	if (onCrt()) { wide = false; for (const auto &i : {std::pair(S_SHAPE, 2), std::pair(S_AREA, 1), std::pair(S_STRETCH, 0), std::pair(S_INTEGER, 0), std::pair(S_FPS60, 0), std::pair(S_FULL, 1), std::pair(S_VSYNC, 1)}) set6hold(i.first, i.second); }	// (the player's own stay in the file)
	if (wide) { set6put(S_SHAPE, ten ? 1 : 0); set6put(S_AREA, area == "full" ? 0 : 1); }	// (said on the command line)
	else if (set6given(S_SHAPE)) { wide = set6(S_SHAPE) != 2; if (set6given(S_AREA)) area = set6(S_AREA) ? "original" : "full"; }
	if (fullscreen) set6put(S_FULL, 1); else fullscreen = set6(S_FULL);
	cap_init((save + "/Recordings").c_str(), "mslug6", 1); if (hidden && !pace) cap_wait(1);
	stateMode = !wide ? 0 : area == "full" ? 2 : 1;
	sysdir = savedir = save;
	CreateDirectoryA(save.c_str(), nullptr);
	CreateDirectoryA((save + "/dc").c_str(), nullptr);

	// The core reads these; set before it is loaded
	_putenv_s("VNBA_GAME_MODULE_PATH", (exeDir + LIB_GAME).c_str());
	_putenv_s("VNBA_BOOT_SNAPSHOT", (save + "/ms6_boot.state").c_str());	// made on this PC at the first start
	ten = wide && set6(S_SHAPE) == 1;
	if (wide) _putenv_s("VNBA_WS_MODE", "on");
	_putenv_s("MS6_WIDTH", ten ? "768" : "854");
	_putenv_s("MS6_AREA", area.c_str());	// only matters with --wide
	if (frames) _putenv_s("VNBA_FIXED_RTC", "1");

	if (hidden) SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");	// checks never make a sound
	SDL_SetMainReady();
	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO)) fail(std::string("SDL: ") + SDL_GetError());
	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
	SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	if (const char *v = getenv("MS6_SAMPLES")) SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1), SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, atoi(v));	// checks
#ifdef SLUG_PHONE
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
	SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8); SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8); SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8); SDL_AddEventWatch(phoneAway, nullptr);
#elif defined(__APPLE__)	// (macOS has OpenGL 2.1, or 3.2 and later only as a core profile: it then gives its newest, 4.1)
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
	int firstW = wide && !ten ? 1281 : 1280, firstH = ten ? 800 : wide ? 720 : 960;
	if (!hidden && !onCrt()) slug_winsize_start(), slug_winsize_read(&firstW, &firstH);
	int crtX = 0, crtY = 0; if (onCrt()) slug_crt_screen(&crtX, &crtY, &firstW, &firstH);
	constexpr const char *TITLE = "Metal Slug 6 (recomp)";
	window = SDL_CreateWindow(TITLE, firstW, firstH,
			SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | FINE | SDL_WINDOW_HIDDEN | (fullscreen && !hidden && !onCrt() ? SDL_WINDOW_FULLSCREEN : 0));	// (shown below, once it is the one that stays)
	if (!window || !SDL_GL_CreateContext(window)) fail(std::string("Window/OpenGL: ") + SDL_GetError());
	if (onCrt() && !hidden) SDL_SetWindowPosition(window, crtX, crtY), SDL_SetWindowFullscreen(window, true);
	SDL_GL_SetSwapInterval(0); mayWait = vsync && !hidden;
	if (!hidden) SDL_HideCursor();
	loadGl();
	{	// (for the short log every normal start leaves)
	if (const auto ask = (const unsigned char *(*)(unsigned))SDL_GL_GetProcAddress("glGetString")) {
		const char *by = SDL_GetCurrentVideoDriver(); const unsigned char *card = ask(0x1F01); // GL_RENDERER
		const unsigned char *version = ask(0x1F02); GLint samples = 0; L(glGetIntegerv); p_glGetIntegerv(0x80A9, &samples); // GL_VERSION, GL_SAMPLES
		int w, h; SDL_GetWindowSizeInPixels(window, &w, &h);
		fprintf(stderr, "screen: by %s, OpenGL %s, %s, %dx%d, antialiasing %d\n", by ? by : "?", card ? (const char *)card : "?", version ? (const char *)version : "?", w, h, samples);
	}
	}
	if (const char *v = hidden ? getenv("MS6_WINDOW") : nullptr) { int w, h; if (sscanf(v, "%dx%d", &w, &h) == 2) SDL_SetWindowSize(window, w, h), SDL_SyncWindow(window); }
	shade6read(onCrt() ? std::string() : settingsFile, window, false, remakeWindow);	// (HDR and Vulkan take another window: before anything is seen)
	if (!hidden) SDL_ShowWindow(window), SDL_SyncWindow(window);

	crtMeasure();
	const bool firstBoot = GetFileAttributesA((save + "/ms6_boot.state").c_str()) == INVALID_FILE_ATTRIBUTES;
	firstStart = firstBoot;
	if (!hidden) {	// (before the core is loaded: no black window, and no launcher left standing on a Steam Deck)
		int ww, wh; SDL_GetWindowSizeInPixels(window, &ww, &wh); bool changed; const auto &screen = wait6pixels(ww, wh, 0, firstBoot, changed);
		if (shade6on()) shade6show(screen.data(), ww, wh, {0, 0, (float)ww, (float)wh}, false, nullptr, ww, wh);
		else layOver(screen, ww, wh, true, ww, wh), showWindow();
	}

	HMODULE core = LoadLibraryA((exeDir + LIB_CORE).c_str());
	coreDll = core;
	if (!core) fail("Couldn't load " LIB_CORE ". It should be next to the game's program.");
#define SYM(n) auto n = (decltype(&::n))(void *)GetProcAddress(core, #n)
	SYM(retro_set_environment); SYM(retro_set_video_refresh); SYM(retro_set_audio_sample); SYM(retro_set_audio_sample_batch);
	SYM(retro_set_input_poll); SYM(retro_set_input_state); SYM(retro_init); SYM(retro_load_game); SYM(retro_run);
	SYM(retro_get_system_av_info); SYM(retro_unload_game); SYM(retro_deinit); SYM(retro_reset);
	retro_set_environment(env); retro_set_video_refresh(video); retro_set_audio_sample(audio1); retro_set_audio_sample_batch(audioN);
	retro_set_input_poll(poll); retro_set_input_state(input);
	retro_init();
	started = !firstBoot;
	if (firstBoot)
		SDL_SetWindowTitle(window, "Getting Metal Slug 6 ready. This takes about half a minute the first time.");
	retro_game_info game{zip.c_str(), nullptr, 0, nullptr};
	if (!retro_load_game(&game)) fail("The game did not load. Is mslug6.zip complete? (run with --log for details)");
	retro_get_system_av_info(&av);
	p_glGenTextures(1, &color); p_glBindTexture(GL_TEXTURE_2D, color); p_glTexImage2D(GL_TEXTURE_2D, 0, 0x8058, 2048, 2048, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
	p_glGenFramebuffers(1, &fbo); p_glBindFramebuffer(0x8D40, fbo); p_glFramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, color, 0);
	p_glGenRenderbuffers(1, &depth); p_glBindRenderbuffer(0x8D41, depth); p_glRenderbufferStorage(0x8D41, 0x88F0, 2048, 2048);
	p_glFramebufferRenderbuffer(0x8D40, 0x821A, 0x8D41, depth);
	if (hw.context_reset) hw.context_reset();

	const int rate = (int)(av.timing.sample_rate + 0.5);
	const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, rate};
	if (!mute) {
		stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
		if (!stream) fprintf(stderr, "no sound: %s\n", SDL_GetError());
	}
	keepWav = !wavPath.empty();
	const std::vector<Range> ranges = parseInput(script);
	const int target = rate * 4 * 60 / 1000;	// keep about 60 ms of sound queued
	if (stream) {
		std::vector<char> silence(target);
		SDL_PutAudioStreamData(stream, silence.data(), target);
		SDL_ResumeAudioStreamDevice(stream);
	}

	// Pacing: the core hands out one picture at a time with exactly the sound that belongs to it,
	// so the sound it produced is the board's own clock. A picture is due when that much time has passed.
	const Uint64 freq = SDL_GetPerformanceFrequency();
	Uint64 start = SDL_GetPerformanceCounter(), last = start;
	const Uint64 began = start;
	double due = 0;	// seconds of game time since start
	bool rushed = false; unsigned pressedBefore[2] = {}, earlies = 0;	// (early frame)
	double workOf = 0.012, waited = 0; unsigned lateHold = 120, lastSamples = 0, waits = 0, missed = 0;	// (late button reading)
	double workSum = 0, workMax = 0; unsigned late = 0, resync = 0, underrun = 0, over = 0;
	int qMin = 1 << 30, qMax = 0;
	if (slugattack::Asked() && loadSlot < 0) attackBegin(shared ? shared : save, slugattack::AskedKind());
	if (const char *s = getenv("SLUG_START"); s && *s && loadSlot < 0) driving = true, driveFrom = 1; else if (titleFirst && loadSlot < 0 && !slugattack::Asked()) driving = toTitle = true, driveFrom = 1;
	for (frameNo = 1; !quit && (!frames || frameNo <= frames); frameNo++) {
		events();
		if (!visits.empty() && frameNo == visits[0].at) menuAt = frameNo, menuKeys = visits[0].keys, menuShot = visits[0].shot, visits.erase(visits.begin());
		if (haveFrame && frameNo > 10 && slug_crt_asks()) menuAsked = true;	// (while it loads, too: nobody should look at a bad picture for long)
		if (menuAsked || (menuAt && frameNo == menuAt) || slugattack::Over()) {
			menuAsked = false; menuAt = 0; rumbleStop();
			if (stream) SDL_PauseAudioStreamDevice(stream);
			const int chose = haveFrame ? menuLoop(wide, settingsFile, menuShot, menuKeys) : (int)M_CLOSED;
			switch (chose) {
			case M_QUIT: quit = true; break;
			case M_BEGIN: slugattack::Leave(); asked = -1; resetAsked = driving = true; toTitle = false; driveFrom = frameNo; break;
			case M_LANG: slugattack::Leave(); resetAsked = true; driving = toTitle = titleFirst; driveFrom = frameNo; break;
			case M_RESET: slugattack::Leave(); resetAsked = true; driving = toTitle = titleFirst; driveFrom = frameNo; break;
			case M_COIN: if (!slugattack::On() || slugattack::Timed()) coinFor = 8; break;
			case M_TEST: if (!slugattack::On()) testFor = 8, tell("GUNRUN'S SETTINGS OVERRIDE THIS MENU", 5000); break;
			case M_MAKERS: makersAsked = true; break;
			case M_ADVANCE: if (slugattack::On()) tell(slugattack::NotHere()); else paused = true; break;
			case M_ATTACK: case M_SPEEDRUN: case M_BOSSRUSH: case M_BOSSRUSH + 1: case M_BOSSRUSH + 2: case M_BOSSRUSH + 3: case M_BOSSRUSH + 4: case M_BOSSRUSH + 5: if (slugattack::On()) slugattack::Leave(); attackBegin(shared ? shared : save, chose >= M_BOSSRUSH ? slugattack::kBossRush + chose - M_BOSSRUSH : chose == M_SPEEDRUN ? slugattack::kSpeedrun : slugattack::kScoreRun); runFrom = frameNo + 300; resetAsked = true; driving = true; toTitle = false; driveFrom = frameNo; break;
			case 100: runs::save(); runs::stop(true); if (!onCrt() || waiting() < 0) saveState(0); again = quit = true; break;	// (the place here is kept for when the player switches back)
			}
			if (!quit && slug_crt_restart(0)) { runs::save(); runs::stop(true); if (waiting() < 0) saveState(0); again = quit = true; }
			if (stream) SDL_ResumeAudioStreamDevice(stream);
			statesHeld = ~0u; fastOffHeld = ~0u, justMenu = true; if (set6(S_COUNTDOWN) && !hidden) resumeAt = SDL_GetTicks() + set6(S_COUNTDOWN) * 1000;
			if (quit) break;
		}
		if (resumeAt) {
			const Uint64 t = SDL_GetTicks(); if (quit || t >= resumeAt) resumeAt = 0; else { say = "RESUMING IN " + std::to_string((resumeAt - t + 999) / 1000); sayUntil = t + 100; present(wide, std::string()); SDL_Delay(10); frameNo--; continue; }
		}
		const bool away = !focused && !hidden && waiting() < 0;	// (loading goes on without the focus)
		if (stream) { static float was = 1; const float now = driving || runs::skipping() || backHeld || (away && set6(S_MUTE)) || (fastHeld() && !set6(S_FASTSOUND)) ? 0 : (10 - set6(S_VOLUME)) / 10.f; if (now != was) SDL_SetAudioStreamGain(stream, was = now); }
		if ((paused && !steps) || away) rumbleStop();
		static unsigned leaves = hidden && getenv("MS6_CRT_AWAY") ? atoi(getenv("MS6_CRT_AWAY")) : 0;	// checks: the player leaves at this picture, for a second
		if (onCrt() && (away || (leaves && frameNo == leaves))) {
			leaves = 0; if (stream) SDL_PauseAudioStreamDevice(stream);
			if (!crtAway()) { runs::save(); runs::stop(true); saveState(0); again = quit = true; }
			if (stream) SDL_ResumeAudioStreamDevice(stream);
			frameNo--; continue;
		}
		if ((paused && !steps) || ((set6(S_PAUSE) == 0) && away)) {	// (stops between two pictures; the clock goes on where it was: see "stalled")
			if (stateAsk != 2) {
				if (stateAsk == 1) { tell(saveState(slot) ? "SAVED " + std::to_string(slot) : "NOT SAVED"); stateAsk = 0; }
				if (haveFrame) present(wide, std::string());
				SDL_Delay(15); frameNo--; continue;
			}
		}
		// Rewind: while held, a moment further back every other sixtieth. The step after it shows it; the picture stays till the next
		{
			static const char *const test = hidden ? getenv("MS6_BACK") : nullptr; unsigned from = 0, to = 0; if (test) sscanf(test, "%u-%u", &from, &to), backTest = frameNo >= from && frameNo < to;	// checks: "from-to"
			const bool may = tool(S_REWIND) && started && !driving && !runs::playing() && !paused && !resetAsked && !stateAsk;
			static Uint64 nextBack;
			if (may && rewinds() && back6.Begun()) {
				const Uint64 t = SDL_GetTicksNS();
				if (!hidden && backHeld && t < nextBack) { readInput(); if (haveFrame) present(wide, std::string()); SDL_DelayPrecise(std::min<Uint64>(nextBack - t, 4000000)); frameNo--; continue; }
				nextBack = t + 33400000;
				const Back *b = back6.Back(!backHeld, [](const void *p, size_t n) { return ((decltype(&::retro_unserialize))(void *)GetProcAddress(coreDll, "retro_unserialize"))(p, n); });
				if (b) {
					wentBack += backHeld > 0; runs::rewound(b->run); music6::Loaded(b->song);
					if (b->point == pointNo && b->tries <= attempt.size()) attempt.resize(b->tries); else pointThere = false, attempt.clear();
					replayAt = ~(size_t)0;
				}
				backHeld++; justLoaded = cameFromSave = true; pointAsk = 0;
				char words[40]; snprintf(words, sizeof words, "REWIND  -%.1f s", wentBack / 10.); say = words; sayUntil = SDL_GetTicks() + 200;
				if (hidden) fprintf(stderr, "BACK %u moment %u of %zu, %zu KB\n", frameNo, wentBack, back6.Moments(), back6.Bytes() >> 10);
			} else if (backHeld) {
				backHeld = wentBack = 0; constexpr int waits6[] = {0, 1, 3, 5}; const int n = waits6[std::clamp(set6(S_REWINDWAIT), 0, 3)];
				if (stream) SDL_ClearAudioStream(stream);
				if (n && !hidden) { resumeAt = SDL_GetTicks() + n * 1000; frameNo--; continue; }
			}
			if (!tool(S_REWIND) || resetAsked || stateAsk == 2 || runs::playing()) { if (back6.Begun()) back6.Forget(); }
			else if (may && !backHeld && frameNo % 6 == 0) {
				static const size_t size = ((decltype(&::retro_serialize_size))(void *)GetProcAddress(coreDll, "retro_serialize_size"))(); const Uint64 t = SDL_GetPerformanceCounter();
				back6.Take(size, {music6::Now(), runs::step(), attempt.size(), pointNo}, [](void *p, size_t n) { return ((decltype(&::retro_serialize))(void *)GetProcAddress(coreDll, "retro_serialize"))(p, n); });
				if (hidden && frameNo % 600 == 0) fprintf(stderr, "MOMENTS %u: %zu, %zu KB, the last took %.1f ms\n", frameNo, back6.Moments(), back6.Bytes() >> 10, (SDL_GetPerformanceCounter() - t) * 1000. / freq);
			}
		}
		if (steps) steps--;
		if (asks.count(frameNo)) { if (asks[frameNo] == 3) resetAsked = true; else if (asks[frameNo] > 6 && asks[frameNo] < 12) { static const int what[] = {8, 16, 64, 32, 128}; runs::scripted = what[asks[frameNo] - 7]; } else if (asks[frameNo] == 14) testFor = 18; else if (asks[frameNo] == 15) serviceFor = 18; else if (asks[frameNo] == 13) set6put(S_BRIGHT, !set6(S_BRIGHT)); else if (asks[frameNo] == 12) set6put(S_BARS, !set6(S_BARS)); else if (asks[frameNo] > 3) pointAsk = asks[frameNo] - 3; else stateAsk = asks[frameNo]; }
		PHONE(const bool place = phone6::Asked(); if (place) stateAsk = 2;)	// (go on where the player was: slot 0)
		if (resetAsked || stateAsk == 2 || pointAsk > 1) runs::lost();
		static unsigned setFrom = 2, setTo = 60;
		// (a first start: only once the kept start is written, as the game's program begins; it must hold the game as it is, or every later start would begin with these)
		static bool bootKept = !firstBoot; if (!bootKept) { bootKept = GetFileAttributesA((save + "/ms6_boot.state").c_str()) != INVALID_FILE_ATTRIBUTES || frameNo > 6000; started = bootKept; if (started) SDL_SetWindowTitle(window, TITLE); setFrom = frameNo + (bootKept ? 0 : 1); setTo = frameNo + 60; if (started && hidden) fprintf(stderr, "STARTED at picture %u\n", frameNo); }	// (6000: it could not be written)
		const bool waited6 = started && loadWaits >= 0; if (waited6) { const int n = loadWaits; loadWaits = -1; runs::lost(); const char *why = loadState(n); if (n) tell(why ? why : "LOADED " + std::to_string(n)); else DeleteFileA(slotFile(0).c_str()); setTo = 0; }
	// (at power-on and after a reset only; a loaded save keeps its own)
		if (resetAsked) setFrom = frameNo + 1, setTo = frameNo + 1200;
		if (stateAsk == 2 || loadSlot >= 0) setTo = 0;
		rushMission(ramNow());
		if (!slugattack::On()) easyMission((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM));
		if (frameNo >= setFrom && frameNo <= setTo && !runs::playing()) gameSettings((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM));
		if (started && frameNo > setTo && runs::doing == runs::kNone && !slugattack::On())	// (the blood's color right away and in loaded saves too; not in a recorded run: with the other color the game goes on a little differently)
			((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM))[0x2EF838] = !set6(S_BLOOD);
		if (frameNo == 2 && loadSlot >= 0) { const char *why = loadState(loadSlot); if (why && loadSlot) tell(why); if (!loadSlot && loadWaits < 0) DeleteFileA(slotFile(0).c_str()); }
		if (pointAsk && slugattack::On()) tell(slugattack::NotHere()), pointAsk = 0;
		if (pointAsk) {	// 1 set, 2 back, 3 replay
			if (pointAsk > 1 && attempt.size() > 2) lastTry = attempt;
			const bool showIt = pointAsk == 3 && pointThere && !lastTry.empty(); const char *w = pointAsk == 3 && pointThere && !showIt ? "NOTHING TO REPLAY YET" : practicePoint(pointAsk == 1);
			if (*w) tell(w); else { justLoaded = pointThere = true; attempt.clear(); pointNo++; replayAt = showIt ? 0 : ~(size_t)0; if (showIt) tell("REPLAY"); }
			if (pointAsk == 1) pointNo++, replayAt = ~(size_t)0; pointAsk = 0;
		}
		if (stateAsk == 1) tell(saveState(slot) ? "SAVED " + std::to_string(slot) : started ? "NOT SAVED" : "WAIT UNTIL THE GAME HAS STARTED");
		if (stateAsk == 2) { const char *why = loadState(PHONE(place ? 0 :) slot); if (why || loadWaits < 0) tell(why ? why : PHONE(place ? "LOADED" :) "LOADED " + std::to_string(slot)); }
		if (resetAsked) retro_reset(), makers6 = {};
		if (resetAsked || stateAsk == 2 || waited6) pointThere = false, attempt.clear(), replayAt = ~(size_t)0;	// (another game: the point stays, the tries are over)
		if (resetAsked || stateAsk == 2 || waited6 || frameNo == 2 || justMenu) justLoaded = true;
		justMenu = false;
		stateAsk = 0; resetAsked = false;
		const bool quick = driving || runs::skipping() || fastHeld() || backHeld;
		rushed = false;
		if (set6(S_EARLY) && !set6(S_RAPID) && !hidden && pace && !quick && !driving && lateHold == 0 && lastSamples && frameNo > 60) {
			const Uint64 from = start + (Uint64)(due * freq), upTo = start + (Uint64)((due + (double)lastSamples / rate - workOf - 0.0025) * freq); Uint64 t = SDL_GetPerformanceCounter();
			if (t < from && from - t < freq / 15) SDL_DelayPrecise((Uint64)((from - t) * 1e9 / freq));
			const unsigned had[2] = {pressedBefore[0], pressedBefore[1]};
			for (t = SDL_GetPerformanceCounter(); t < upTo && upTo - t < freq / 15 && !quit && !menuAsked; t = SDL_GetPerformanceCounter()) {
				events(); readInput(); if (buttons[0] != had[0] || buttons[1] != had[1]) { rushed = true; break; }
				SDL_DelayPrecise(500000);
			}
			if (rushed) { SDL_DelayPrecise(2000000); events(); earlies++; }	// (what is meant together lands a moment apart)
		}
		// Late button reading: the wait for this picture's moment comes before the buttons are read instead of after the game's work: as long as the work of late took,
		// and a margin, still fits. Still one reading a picture. A picture that was late, a loading time or fast forward: no wait for two seconds.
		if (set6(S_LATE) && !rushed && pace && !quick && lateHold == 0 && lastSamples && frameNo > 60) {
			const Uint64 at = start + (Uint64)((due + (double)lastSamples / rate - workOf - 0.0025) * freq), now = SDL_GetPerformanceCounter();
			if (now < at && at - now < freq / 30) { SDL_DelayPrecise((Uint64)((at - now) * 1e9 / freq)); if (!hidden) events(); waited += (at - now) / (double)freq; waits++; }
		}
		if (lateHold) lateHold--;
		if (!hidden || padTest) readInput(), readAt = SDL_GetTicksNS(), pressedBefore[0] = buttons[0], pressedBefore[1] = buttons[1]; else buttons[0] = buttons[1] = 0;
		if (backHeld) buttons[0] = buttons[1] = 0;	// (what is pressed meanwhile is not the game's)
		if (makers6.ram) {	// (the presses that open the makers' menu, and end their pause after it)
			if (makersAsked) { makersAsked = false; if (slugattack::On()) tell(slugattack::NotHere()); else if (!set6(S_DEBUGMENU)) tell(slugdebug::kOpenOff); else opener6.Ask(); }
			const auto step = opener6.Step(makers6, '6'); if (step != slugdebug::Opener::kAsIs) buttons[0] = step == slugdebug::Opener::kPress ? 1u << B_R | 1u << B_X : 0;
			if (step == slugdebug::Opener::kNotNow) tell(slugdebug::kOpenNot);
		}
		if (coinFor) coinFor--, buttons[0] |= 1u << B_SEL;
		if (serviceFor) serviceFor--, buttons[0] |= 1u << B_SERVICE;
		if (testFor) testFor--, buttons[0] |= 1u << B_TEST;
		for (auto &r : ranges) if (frameNo >= r.from && frameNo <= r.to) { buttons[0] |= r.bits[0]; buttons[1] |= r.bits[1]; }
		if (runs::turn(frameNo > setTo && !driving && started)) justLoaded = true, pointThere = false, attempt.clear(), replayAt = ~(size_t)0;
		if (runs::changed) runs::changed = false, settingsFile.empty() || set6write(settingsFile);
		if (hidden && getenv("MS6_BOARD")) boardTest((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM));
		if (hidden && getenv("MS6_RIDE")) rideTest((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM));
		if (hidden && getenv("MS6_ITEM")) itemTest((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM));
		if (hidden && getenv("MS6_LIFE")) lifeTest((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM));
		if (static const unsigned late = hidden && getenv("MS6_RAPID") ? atoi(getenv("MS6_RAPID")) : ~0u; set6(S_RAPID) || frameNo >= late) rapidFire((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM));
		if (slugattack::On()) for (unsigned &b : buttons) b &= ~(1u << B_TEST | 1u << B_SERVICE);	// (the test menu could change the run's settings; the service switch gives credits)
		if (static bool was; slugattack::Timed()) { const bool now = buttons[1] >> B_START & 1; if (now && !was && !slugattack::Over()) tell(slugattack::Rush() ? "A BOSS RUSH IS FOR ONE PLAYER" : "A SPEEDRUN IS FOR ONE PLAYER"); was = now; }
		if (slugattack::On()) buttons[1] = 0;	// (from the start on: he could join while player 1 chooses)
		if (const slugattack::Hold no = slugattack::Held(); no.others) {	// (one player and one credit)
			buttons[1] = 0; if (no.coins) buttons[0] &= ~(1u << B_SEL); if (no.start) buttons[0] &= ~(1u << B_START); if (no.all) buttons[0] = 0;
		}
		static bool drove; if (drove && !driving) start = SDL_GetPerformanceCounter() - (Uint64)(due * freq); drove = driving;	// (a save loaded on the way)
		if (driving) { toSelect((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM)); if (!driving) drove = false, start = SDL_GetPerformanceCounter() - (Uint64)(due * freq); }
		if (pointThere && !driving) {
			if (replayAt < lastTry.size()) { buttons[0] = lastTry[replayAt][0]; buttons[1] = lastTry[replayAt][1]; if (++replayAt == lastTry.size()) replayAt = ~(size_t)0, tell("YOUR TURN"); }
			if (attempt.size() < 200000) attempt.push_back({buttons[0], buttons[1]});
		}
		freePlay((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM), bootKept && frameNo >= setFrom, runs::doing);
		runs::give();
		static bool cheated; const bool cheat = tool(S_INVINCIBLE) || tool(S_AMMO) || tool(S_BOMBS) || tool(S_INFLIVES) || tool(S_CLOCK) || tool(S_ARMOR);
		if (!slugattack::On()) firstWeapon((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM), justLoaded);
		boxes((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM));
		debug6((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM));
		if (cheat || cheated) cheats((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM), justLoaded);
		cheated = cheat; const bool freshRam = justLoaded; justLoaded = false;
		const Uint64 t0 = SDL_GetPerformanceCounter();
		pending.clear();
		if (taFrame) SetEnvironmentVariableA("MS6_TA_NOW", frameNo >= taFrame && frameNo < taFrame + 2 ? "1" : "0");
		{ static int *const bars = (int *)(void *)GetProcAddress(core, "ms6_bars"); if (bars) *bars = set6(S_BARS); }	// Arcade black bars: the picture only
		{ static int *const calm = (int *)(void *)GetProcAddress(core, "ms6_calm"); if (calm) *calm = set6(S_FLASHES); }	// Screen flashes Off: the picture only
		{ static int *const none = (int *)(void *)GetProcAddress(core, "ms6_no_credits"); if (none) *none = set6(S_CREDITS); }	// Show credits Off: the picture only
		if (hidden) { static const bool once = [&] { for (auto &q : {std::pair("MS6_CPU", "ms6_slice"), std::pair("MS6_REND", "ms6_render_part")}) if (const char *v = getenv(q.first)) if (int *g = (int *)(void *)GetProcAddress(core, q.second)) *g = *g * atoi(v) / 100, printf("%s %s percent\n", q.second, v); return true; }(); (void)once; }	// checks: speeds of the emulated board
		{
			static void (*const half)(int, void (*)()) = (void (*)(int, void (*)()))(void *)GetProcAddress(core, "ms6_half");
			halfReady = false; if (halfHold) halfHold--;
			if (half) half(set6(S_FPS60) && !quick && (pace ? halfHold == 0 : hidden), keepHalf);
		}
		retro_run();
		{
			static const unsigned at[] = {0xE93444, 0xE93445, 0xE93446, 0xE93447, 0x386911, 0x386913}; static unsigned char before[6]; bool other = false; const unsigned char *ram = ramNow();
			for (int i = 0; i < 6; i++) other |= ram[at[i]] != before[i], before[i] = ram[at[i]];
			if (other && !freshRam && started && frameNo > setTo && !runs::playing() && !slugattack::On()) { setFrom = frameNo + 1, setTo = frameNo + 1200; if (hidden) fprintf(stderr, "SETTINGS again at picture %u\n", frameNo); }
		}
		bossStep(ramNow(), justLoaded);
		if (static uint64_t sixtieths; slugattack::Timed()) {	// (the board's: a step that takes two counts as two)
			sixtieths += std::clamp((int)(pending.size() / 2 / 737.13 + 0.5), 1, 4); if (frameNo > runFrom) {
				const auto look = runLook(ramNow()); const int stage = ramNow()[0x3fb922]; slugattack::Time(sixtieths, look, 44100 / 737.13);
				slugattack::Fights(sixtieths, look, bossNow, stage < 4 ? 1 : stage < 9 ? 2 : stage < 14 ? 3 : stage < 18 ? 4 : 5, 5, 44100 / 737.13);
			}
		}
		if (slugattack::Playing() && frameNo > runFrom) attackStep((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM));
		if (hidden) if (static const char *slow = getenv("MS6_SLOW"); slow && frameNo > 400) SDL_DelayPrecise((Uint64)(atof(slow) * 1e6));	// checks: a slower machine, so many ms more for each step
		const double work = (SDL_GetPerformanceCounter() - t0) / (double)freq;
		if (set6(S_RUMBLE) && !away) rumble((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM), std::clamp((int)(pending.size() / 2 / 737.13 + 0.5), 1, 4), freshRam);
		shownAt = frameNo; shownWork = (unsigned)(work * 1e6); shownHalf = halfReady;
		if (frameNo > 600) { workSum += work; if (work > workMax) workMax = work; }
		const unsigned samples = (unsigned)pending.size() / 2;
		{	// how loud its music and its effects are
			static int *const both[] = {(int *)(void *)GetProcAddress(core, "ms6_music_level"), (int *)(void *)GetProcAddress(core, "ms6_effects_level")};
			const int now[] = {100 - 10 * set6(S_MUSICVOL), 100 - 10 * set6(S_FXVOL)}; for (int i = 0; i < 2; i++) if (both[i]) *both[i] = now[i];
			music6::Volume(now[0]);
		}
		music6::Step(ramNow(), set6(S_MUSIC), frameNo); { static int *const none = (int *)(void *)GetProcAddress(core, "ms6_no_music"); if (none) *none = music6::Silent(); }
		music6::Mix(pending.data(), samples);	// The player's own music (volume, fast forward and videos have it from here)
		runs::note(samples);
		if (frameNo > 600 && samples && work > samples / 44100.0) { over++; if (showLog) fprintf(stderr, "SLOW picture %u: %.1f ms of work for %.1f ms of game\n", frameNo, work * 1000, samples / 44.1); }
		audioFrames += samples;
		workOf = work > workOf ? work : workOf + (work - workOf) * 0.01; lastSamples = samples;	// (up at once, down slowly)
		if (work > 0.014 || quick) lateHold = 120;
		if (keepWav) wav.insert(wav.end(), pending.begin(), pending.end());
		std::vector<int16_t> *heard = &pending;
		if (const bool on = set6(S_FASTSOUND) && !slugattack::On(); samples && (on || fastSound.Used())) {	// Sound while fast forwarding
			fastPlayed = pending; fastPlayed.resize(std::max<size_t>(pending.size(), 8192 * 2)); const bool fast = fastHeld() && !driving && !runs::skipping();
			const size_t n = fastSound.Step(on, fast ? slugsound::Now::Fast : slugsound::Now::Plays, true, frameNo, false, fastPlayed.data(), samples, fastPlayed.size() / 2, rate, stream ? SDL_GetAudioStreamQueued(stream) / 4 : -1, rate * 80 / 1000, fastTimes() ? fastTimes() : 6);
			fastPlayed.resize(n * 2); heard = &fastPlayed;
		}
		if (stream && samples) {
			const int queued = SDL_GetAudioStreamQueued(stream);
			if (frameNo > 600) { if (queued < qMin) qMin = queued; if (queued > qMax) qMax = queued; underrun += queued == 0; }
			// nudge playback speed (at most 0.5 %) so the queue stays near its target
			const float most = byCrt() ? 0.02f : 0.005f;	// (a CRT may be a little off)
			float ratio = 1.0f + most * (float)(queued - target) / target;
			ratio = ratio < 1 - most ? 1 - most : ratio > 1 + most ? 1 + most : ratio;
			SDL_SetAudioStreamFrequencyRatio(stream, ratio);
			if (queued < target * 4 && !driving) SDL_PutAudioStreamData(stream, heard->data(), (int)heard->size() * 2);
		}
		// checks only: MS6_PEEK/MS6_POKE="ramoffset[=value],..." (hex), poke applied after each picture while hidden
		if (hidden && (getenv("MS6_PEEK") || getenv("MS6_POKE"))) {
			auto gd = (decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data");
			unsigned char *ram = (unsigned char *)gd(RETRO_MEMORY_SYSTEM_RAM);
			for (const char *p = getenv("MS6_PEEK"); p && shots.count(frameNo); p = strchr(p, ',') ? strchr(p, ',') + 1 : nullptr) {
				const unsigned a = strtoul(p, nullptr, 16); unsigned v; float f; memcpy(&v, ram + a, 4); memcpy(&f, &v, 4);
				fprintf(stderr, "PEEK %u %06X = %08X (%g)\n", frameNo, a, v, f);
			}
			for (const char *p = getenv("MS6_POKE"); p && frameNo > 600; p = strchr(p, ',') ? strchr(p, ',') + 1 : nullptr) {
				char *e; const unsigned a = strtoul(p, &e, 16); const bool byte = *e == ':'; const unsigned v = strtoul(e + 1 + byte, &e, 16); unsigned lo = 0, hi = ~0u; if (*e == '@') sscanf(e + 1, "%u-%u", &lo, &hi);
				if (frameNo >= lo && frameNo <= hi) memcpy(ram + a, &v, byte ? 1 : 4);	// ":=" one byte, "@from-to" pictures
			}
		}
		if (hidden && getenv("MS6_TRACE")) {	// "from-to/step": camera and players (screen x, screen y, update function)
			unsigned x = 0, y = 0, st = 1; sscanf(getenv("MS6_TRACE"), "%u-%u/%u", &x, &y, &st);
			if (frameNo >= x && frameNo <= y && (frameNo - x) % st == 0) {
				unsigned char *ram = (unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM);
				auto rd = [&](unsigned a) { unsigned v; memcpy(&v, ram + (a & 0xffffff), 4); return v; };
				const int cx = (int)rd(0x3F56B0) >> 16, cy = (int)rd(0x3F56B4) >> 16;
				printf("T %u cam %d %d end %d", frameNo, cx, cy, (short)(rd(0x3FB900) & 0xffff));
				for (unsigned o : {0x3BCE20u, 0x3BCED4u}) { const unsigned p = rd(o + 136); if (p >> 24 == 0x8c && rd(o + 8)) printf(" | %d %d %06X", ((int)rd(p + 20) >> 16) - cx, ((int)rd(p + 24) >> 16) - cy, rd(o + 8) & 0xffffff); else printf(" | -"); }
				printf(" | st %d", (int)(rd(0x3FB920) >> 16));
				printf("\n");
			}
		}
		if (hidden && getenv("MS6_LOAD") && (int)frameNo >= atoi(getenv("MS6_LOAD"))) loadLog(core, (unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM), samples, work);
		if (hidden && (getenv("MS6_SPAWN") || getenv("MS6_HP") || getenv("MS6_WEAK"))) {
			unsigned char *ram = (unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM);
			if (getenv("MS6_SPAWN")) spawnLog(ram); if (getenv("MS6_HP")) hpLog(ram, frameNo == frames); if (getenv("MS6_WEAK")) weaken(ram);
		}
		if (hidden && getenv("MS6_HITS")) hitCheck((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM));
		if (hidden && getenv("MS6_STEPS")) stepLog((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM), frameNo == frames);
		if (hidden && getenv("MS6_OBJ")) objLog((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM));
		if (hidden && rams.count(frameNo)) {
			auto gd = (decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data");
			auto gs = (decltype(&::retro_get_memory_size))(void *)GetProcAddress(core, "retro_get_memory_size");
			if (FILE *f = fopen(rams[frameNo].c_str(), "wb")) { fwrite(gd(RETRO_MEMORY_SYSTEM_RAM), 1, gs(RETRO_MEMORY_SYSTEM_RAM), f); fclose(f); }
		}
		if (shots.count(frameNo) && haveFrame) shot(look(), lastW, lastH, shots[frameNo], hw.bottom_left_origin);
		// videos, the last seconds and screenshots: the game's own picture, from the top down
		if (haveFrame && (shotAsked || !cap_idle())) {
			const std::vector<uint32_t> &px = readPicture();
			if (shotAsked) cap_shot(px.data(), lastW, lastH, lastW), shotAsked = false;
			if (!cap_idle()) {	// (a picture the game shows for two sixtieths counts as two)
				static double owed; owed += samples * 59.8266 / 44100; const int shownFor = std::max(1, (int)(owed + 0.5)); owed = std::clamp(owed - shownFor, -1.0, 1.0);
				cap_frame(px.data(), lastW, lastH, lastW, pending.data(), samples, shownFor, 0);
			}
		}
		cap_keep(set6(S_KEEP));
		if (const char *w = cap_note()) tell(w);
		if (hidden) { const int ask = cap_script(frameNo); if (ask & 1) cap_video(); if (ask & 2) cap_last(); if (ask & 4) shotAsked = true; if (ask) runs::scripted = ask; }
		if (set6(S_AUTOSAVE) == 0 && !slugattack::On() && !runs::playing() && !makers6.featureWords[slugdebug::kOpened]) {	// at the start of each mission: the first picture of a new one with a player in it
			static int had = -1; static unsigned seen;
			const unsigned char *ram = (const unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM);
			auto rd = [&](unsigned a) { unsigned v; memcpy(&v, ram + (a & 0xffffff), 4); return v; };
			auto in = [&](unsigned o) { return rd(o + 136) >> 24 == 0x8c && rd(o + 8) >> 16 == 0x8c08; };
			const int st = (int)(rd(0x3FB920) >> 16); static const int first[] = {0, 4, 9, 14, 18};	// stages 1 to 3 follow 0, and so on
			int m = 0; while (m < 4 && st >= first[m + 1]) m++;
			seen = ram[0x333f90] == 3 && (in(0x3BCE20) || in(0x3BCED4)) ? seen + 1 : 0;
			if (cameFromSave && (ram[0x3d3b10] == 1 || ram[0x3d3c10] == 1)) had = m;	// (a player is in: past the soldier select)
			cameFromSave = false; if (ram[0x333f90] == 0) had = -1;
			static int now5 = -1, before = -1; if (st != now5) before = now5, now5 = st;
			if ((st == first[m] || (st == 19 && before == 18)) && m != had && seen == 60) { had = m; if (saveState(100)) tell("AUTOSAVED"); }
		}
		if (driving) {	// (black meanwhile)
			start -= (Uint64)((double)samples / rate * freq); haveFrame = lastW && frameNo % 8 == 0;	// (also where the game makes no picture: the bar goes on)
			if (haveFrame && !shots.count(frameNo)) { p_glBindFramebuffer(0x8D40, fbo); p_glDisable(0x0C11); p_glClearColor(0, 0, 0, 1); p_glClear(0x4000); p_glBindFramebuffer(0x8D40, 0); }
		}
		else if (const int times = fastTimes(); times && fastHeld() && !runs::skipping()) start -= (Uint64)((double)samples / rate * freq * (times - 1) / times), haveFrame = haveFrame && frameNo % (times > 4 ? 4 : times > 2 ? 2 : 1) == 0;	// (about as many pictures shown as ever)
		else if (runs::skipping() || fastHeld()) start -= (Uint64)((double)samples / rate * freq), haveFrame = haveFrame && frameNo % 4 == 0;	// (as fast as it goes, every fourth picture shown)
		due += (double)samples / rate; playedFor += (double)samples / rate;
		if (pace) {
			const bool screen = byCrt() && !quick;	// (on a CRT its refresh ends the wait: only until shortly after the last one before that)
			const Uint64 at = start + (Uint64)(due * freq - (screen ? 0.75 / crtRate * freq : 0)), now = SDL_GetPerformanceCounter();
			if (now > at + (screen ? freq / 100 : freq / 1000)) { if (frameNo > 600) missed++; lateHold = 120; }
			if (rushed && now < at) ;	// (Early frame: at once)
			else if (now < at) SDL_DelayPrecise((Uint64)((at - now) * 1e9 / freq));
			else if (now - at > freq / 10) { start += now - at; resync++; }	// stalled (window moved, loading): do not race to catch up
			else if (now - at > freq / 120) late++;
		}
		if (hidden && getenv("MS6_FLY")) fly((unsigned char *)((decltype(&::retro_get_memory_data))(void *)GetProcAddress(core, "retro_get_memory_data"))(RETRO_MEMORY_SYSTEM_RAM));
		if (hidden && haveFrame) judge();
		if (halfReady && getenv("MS6_HALFSHOTS")) {	// checks: "folder,from,to": every halfway picture and the game's own after it
			static char to[300]; static unsigned a, b; static const int n = sscanf(getenv("MS6_HALFSHOTS"), "%299[^,],%u,%u", to, &a, &b);
			if (n == 3 && frameNo >= a && frameNo <= b) std::swap(fbo, halfFbo), shot(look(), lastW, lastH, std::string(to) + "/" + std::to_string(frameNo) + "h.png", hw.bottom_left_origin), std::swap(fbo, halfFbo), shot(look(), lastW, lastH, std::string(to) + "/" + std::to_string(frameNo) + "o.png", hw.bottom_left_origin);
		}
		followVsync(!pace || driving || runs::skipping() || (tool(S_FAST) && (toolsHeld & 8)));
		// The halfway picture takes the place of the game's own, which follows one sixtieth later. The next step's work begins only then, so on a slower
		// machine the halfway one comes late: it is shown all the same, as long as a third of its time is left. The game's own stays on its moment.
		if (halfReady && haveFrame && pace && halfW == lastW && halfH == lastH && samples / (double)rate > 0.025) {
			const Uint64 at = start + (Uint64)(due * freq), now = SDL_GetPerformanceCounter(), then = at + (Uint64)(samples / (double)rate / 2 * freq);
			const bool drop = now + freq / 180 > then; static double drops; drops += (drop - drops) * 0.02; halfWork += (work - halfWork) * 0.02; halfLate += (std::max(0.0, ((double)now - (double)at) / freq) - halfLate) * 0.02;
			if (drop) {
				halfDropped++;
				if (drops > 0.4) drops = 0, halfHold = 3600, tell("60FPS IS TOO MUCH HERE");	// (nearly every one for a second: two minutes without, instead of to and fro)
			}
			else {
				std::swap(fbo, halfFbo); std::swap(color, halfColor); present(wide, std::string()); std::swap(fbo, halfFbo); std::swap(color, halfColor); halfShown++; if (hidden) shownLine(1);
				if (const Uint64 t = SDL_GetPerformanceCounter(); t < then) SDL_DelayPrecise((Uint64)((then - t) * 1e9 / freq));
			}
		}
		if (haveFrame) { present(wide, frames && frameNo == frames ? windowShot : std::string()); if (hidden) shownLine(0); }
		if (haveFrame && pace && byCrt() && !quick) {	// the game's clock goes with the screen's: a picture came a little early or late, but never a whole refresh
			const double off = ((double)SDL_GetPerformanceCounter() - (start + due * freq)) / freq * crtRate; start += (Sint64)((off - std::round(off)) / crtRate * freq);
		}
		if (pressedAt && pressedAt < readAt) { if (haveFrame) { const double ms = (SDL_GetTicksNS() - pressedAt) / 1e6; if (ms < 500) pressMs = pressMs < 0 ? ms : pressMs + (ms - pressMs) * 0.2; } pressedAt = 0; }
		last = SDL_GetPerformanceCounter();
	}
	const double wall = (last - began) / (double)freq;
	if (keepWav) writeWav(wavPath, rate);
	if (halfShown + halfDropped) fprintf(stderr, "60fps: %u extra pictures shown, %u left out; at the end %.1f ms of work for each, %.1f ms late\n", halfShown, halfDropped, halfWork * 1000, halfLate * 1000);
	if (frames) {
		const unsigned n = frameNo > 601 ? frameNo - 601 : 0;
		fprintf(stderr, "RUN pictures %u, core fps %.4f, rate %d, game time %.3f s, wall %.3f s, late %u, resync %u (%s)\n",
				frameNo - 1, av.timing.fps, rate, due, wall, late, resync, pace ? "paced" : "not paced");
		if (n) fprintf(stderr, "WORK after picture 600: mean %.2f ms, max %.2f ms, slower than the game itself %u of %u\n", workSum / n * 1000, workMax * 1000, over, n);
		fprintf(stderr, "60FPS %s: %u halfway pictures shown, %u times dropped\n", set6(S_FPS60) ? "on" : "off", halfShown, halfDropped);
		fprintf(stderr, "LATE READING %s: waited in %u pictures, %.2f ms each; pictures not in time (over 1 ms) %u\n", set6(S_LATE) ? "on" : "off", waits, waits ? waited / waits * 1000 : 0., missed);
		if (stream && n) fprintf(stderr, "AUDIO queue %.0f..%.0f ms, empty %u times\n", qMin * 1000.0 / (rate * 4), qMax * 1000.0 / (rate * 4), underrun);
	}
	fflush(nullptr);
	runs::save();
	PHONE(if (!again) keepPlace(true);)
	slugattack::Leave();	// (quitting a run: the score so far counts)
	retro_unload_game();	// writes the game's settings memory
	retro_deinit();
	cap_end();
	fflush(nullptr);
#ifdef SLUG_PHONE
	return again ? 77 : 0;	// (77: the app starts it again. The activity ends the process)
#endif
	if (again && getenv("SLUG_RESTART")) TerminateProcess(GetCurrentProcess(), 77);	// the launcher starts it again
	if (again && !hidden) {	// by itself: the same call without the picture's options, which the settings file now says
#ifdef _WIN32
		std::string line = "\"" + exeDir + "ms6play.exe\" --roms \"" + roms + "\" --save \"" + save + "\" --settings \"" + settingsFile + "\" --load 0";
		if (!vsync) line += " --no-vsync"; if (mute) line += " --mute";
		STARTUPINFOA si = {sizeof si}; PROCESS_INFORMATION pi; if (CreateProcessA(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) AllowSetForegroundWindow(pi.dwProcessId);
#else
#ifdef __APPLE__
		const std::string self = programFile();
#else
		const std::string self = exeDir + "ms6play";
#endif
		std::vector<std::string> list = {self, "--roms", roms, "--save", save, "--settings", settingsFile, "--load", "0"};
		if (!vsync) list.push_back("--no-vsync"); if (mute) list.push_back("--mute");
		std::vector<char *> call; for (std::string &one : list) call.push_back(one.data()); call.push_back(nullptr);
		execv(call[0], call.data());	// (only comes back if it could not start)
#endif
	}
	TerminateProcess(GetCurrentProcess(), 0);
}
