// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: a small player for Metal Slug 6. It loads the same core and game library as player/ms6play.cpp
// and shows the picture with OpenGL ES 3: in 16:9, with the sound, the keys of the touch controls, a gamepad, 60 fps
// and the menu of the other games (ms6menu.cpp).
//
//     --roms FOLDER   holds mslug6.zip (with awbios.zip beside it)
//     --save FOLDER   the board's memory, and the start that is kept after the first one
//
// Checks on a PC: --frames N, --keys "FROM-TO name,...", --shot FRAME:FILE.ppm, --ask FRAME:WHAT, --paced 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_opengles2.h>
#include <GLES3/gl3.h>

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <map>
#include <string>
#include <sys/stat.h>
#include <utility>
#include <vector>
#include <zlib.h>

#include "libretro.h"
#include "ms6menu.h"
#include "slug_finger.h"
#include "state_slots.h"

namespace {

constexpr int kLargest = 2048;  // The side of the texture the core draws into
constexpr int kQueuedMilliseconds = 60;

std::string save_folder;
retro_hw_render_callback render = {};
retro_system_av_info video_info = {};
GLuint picture = 0;
GLuint picture_target = 0;
GLuint half_picture = 0;
GLuint half_target = 0;
bool half_ready = false;  // The core made a picture halfway to this one
unsigned half_width = 0;
unsigned half_height = 0;
unsigned picture_width = 0;
unsigned picture_height = 0;
bool picture_ready = false;
bool leave = false;
bool paused = false;
bool away = false;
unsigned buttons = 0;
std::vector<int16_t> sound;
SDL_Gamepad *gamepad = nullptr;

// What the app and checks ask for: 1 to 3 save there, 10 loads the game as it was left, 11 to 13 a save,
// 20 and 21 turn 60 fps off and on, 99 ends the game. From 100 on it is a setting, taken at once (take_setting)
std::atomic<int> asked{0};
constexpr int kLoad = 10;
constexpr int kSmooth = 20;
constexpr int kQuit = 99;
constexpr int kTraining = 100;    // + the sum of what is on, by the numbers of Training
constexpr int kDifficulty = 200;  // + 1 to 8
constexpr int kLives = 300;       // + 1 to 9
enum Training { kInvincible = 1, kAmmunition = 2, kGrenades = 4, kEndlessLives = 8, kNoClock = 16, kArmor = 32 };
std::atomic<int> training{0};
std::atomic<int> difficulty{4};  // The arcade's own
std::atomic<int> lives{3};
bool started = false;  // The game's own program runs: it can be saved and loaded
bool played = false;   // A game was in progress since the start
bool smooth = false;   // 60 fps: the game makes 30 pictures a second, and the core draws one halfway between two
unsigned coin_steps = 0;    // Steps for which the menu's Insert coin holds the button
unsigned smooth_rests = 0;  // Pictures to go without, where the phone was too slow for it

struct Key {
	const char *name;
	SDL_Scancode code;
	SDL_GamepadButton pad;
	unsigned button;
};

// The board's buttons: shoot B, jump A, grenade Y, Slug attack X, change of weapon R (player/ms6play.cpp)
const Key kKeys[] = {
	{"up", SDL_SCANCODE_UP, SDL_GAMEPAD_BUTTON_DPAD_UP, RETRO_DEVICE_ID_JOYPAD_UP},
	{"down", SDL_SCANCODE_DOWN, SDL_GAMEPAD_BUTTON_DPAD_DOWN, RETRO_DEVICE_ID_JOYPAD_DOWN},
	{"left", SDL_SCANCODE_LEFT, SDL_GAMEPAD_BUTTON_DPAD_LEFT, RETRO_DEVICE_ID_JOYPAD_LEFT},
	{"right", SDL_SCANCODE_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, RETRO_DEVICE_ID_JOYPAD_RIGHT},
	{"shoot", SDL_SCANCODE_Z, SDL_GAMEPAD_BUTTON_WEST, RETRO_DEVICE_ID_JOYPAD_B},
	{"jump", SDL_SCANCODE_X, SDL_GAMEPAD_BUTTON_SOUTH, RETRO_DEVICE_ID_JOYPAD_A},
	{"grenade", SDL_SCANCODE_C, SDL_GAMEPAD_BUTTON_EAST, RETRO_DEVICE_ID_JOYPAD_Y},
	{"weapon", SDL_SCANCODE_V, SDL_GAMEPAD_BUTTON_NORTH, RETRO_DEVICE_ID_JOYPAD_R},
	{"slug", SDL_SCANCODE_B, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, RETRO_DEVICE_ID_JOYPAD_X},
	{"start", SDL_SCANCODE_1, SDL_GAMEPAD_BUTTON_START, RETRO_DEVICE_ID_JOYPAD_START},
	{"coin", SDL_SCANCODE_3, SDL_GAMEPAD_BUTTON_BACK, RETRO_DEVICE_ID_JOYPAD_SELECT},
};

[[noreturn]] void fail(const std::string &why) {
	fprintf(stderr, "%s\n", why.c_str());
	fflush(stderr);
#ifdef __ANDROID__
	SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Metal Slug 6", why.c_str(), nullptr);
#endif
	_Exit(1);
}

void write_log(retro_log_level level, const char *format, ...) {
	if (level < RETRO_LOG_WARN && !getenv("MS6_LOG"))
		return;
	static int lines = 0;
	if (++lines > 400)  // The core names every byte the game reads of the BIOS
		return;
	va_list values;
	va_start(values, format);
	vfprintf(stderr, format, values);
	va_end(values);
}

uintptr_t current_target() {
	return picture_target;
}

retro_proc_address_t find_function(const char *name) {
	return reinterpret_cast<retro_proc_address_t>(SDL_GL_GetProcAddress(name));
}

bool answer_option(retro_variable *option) {
	static const std::map<std::string, const char *> options = {
		{"reicast_internal_resolution", "640x480"},
		{"reicast_threaded_rendering", "disabled"},
		{"reicast_hle_bios", "disabled"},
		{"reicast_enable_dsp", "enabled"},
		{"reicast_allow_service_buttons", "enabled"},
		{"reicast_alpha_sorting", "per-triangle (normal)"},
	};
	const auto found = options.find(option->key);
	option->value = found == options.end() ? nullptr : found->second;
	return option->value != nullptr;
}

bool environment(unsigned command, void *data) {
	switch (command) {
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
		*static_cast<const char **>(data) = save_folder.c_str();
		return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
		return true;
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		static_cast<retro_log_callback *>(data)->log = write_log;
		return true;
	case RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER:
		*static_cast<unsigned *>(data) = RETRO_HW_CONTEXT_OPENGLES3;
		return true;
	case RETRO_ENVIRONMENT_SET_HW_RENDER: {
		auto *asked = static_cast<retro_hw_render_callback *>(data);
		if (asked->context_type != RETRO_HW_CONTEXT_OPENGLES2)  // What it says for ES 3, too (glsm.c)
			return false;
		asked->get_current_framebuffer = current_target;
		asked->get_proc_address = find_function;
		render = *asked;
		return true;
	}
	case RETRO_ENVIRONMENT_GET_VARIABLE:
		return answer_option(static_cast<retro_variable *>(data));
	case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
		*static_cast<bool *>(data) = false;
		return true;
	case RETRO_ENVIRONMENT_GET_CAN_DUPE:
		*static_cast<bool *>(data) = true;
		return true;
	case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
		video_info = *static_cast<retro_system_av_info *>(data);
		return true;
	case RETRO_ENVIRONMENT_SET_GEOMETRY:
		video_info.geometry = *static_cast<retro_game_geometry *>(data);
		return true;
	case RETRO_ENVIRONMENT_SHUTDOWN:
		leave = true;
		return true;
	default:
		return false;
	}
}

void take_picture(const void *data, unsigned width, unsigned height, size_t) {
	if (data != RETRO_HW_FRAME_BUFFER_VALID)
		return;
	picture_width = width;
	picture_height = height;
	picture_ready = true;
}

void take_sample(int16_t left, int16_t right) {
	sound.push_back(left);
	sound.push_back(right);
}

size_t take_samples(const int16_t *data, size_t count) {
	sound.insert(sound.end(), data, data + 2 * count);
	return count;
}

void poll_input() {}

int16_t read_input(unsigned port, unsigned device, unsigned, unsigned button) {
	if (port != 0 || (device & 0xff) != RETRO_DEVICE_JOYPAD)
		return 0;
	if (button == RETRO_DEVICE_ID_JOYPAD_MASK)
		return static_cast<int16_t>(buttons);
	return button < 16 && (buttons >> button & 1);
}

void read_buttons() {
	const bool *keys = SDL_GetKeyboardState(nullptr);
	buttons = 0;
	for (const Key &key : kKeys)
		if (keys[key.code] || (gamepad && SDL_GetGamepadButton(gamepad, key.pad)))
			buttons |= 1u << key.button;
	if (!gamepad)
		return;
	constexpr int kFar = 14000;
	const int across = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX);
	const int down = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTY);
	if (across < -kFar)
		buttons |= 1u << RETRO_DEVICE_ID_JOYPAD_LEFT;
	if (across > kFar)
		buttons |= 1u << RETRO_DEVICE_ID_JOYPAD_RIGHT;
	if (down < -kFar)
		buttons |= 1u << RETRO_DEVICE_ID_JOYPAD_UP;
	if (down > kFar)
		buttons |= 1u << RETRO_DEVICE_ID_JOYPAD_DOWN;
}

std::vector<SDL_TouchFingerEvent> fingers;  // While the menu is open

#ifndef __ANDROID__
void push_mouse(const SDL_Event &event) {  // For checks on a PC: the finger
	SDL_TouchFingerEvent finger = {};
	int width = 1;
	int height = 1;
	const bool moves = event.type == SDL_EVENT_MOUSE_MOTION;
	SDL_GetWindowSize(SDL_GetWindowFromID(moves ? event.motion.windowID : event.button.windowID), &width, &height);
	finger.type = moves ? SDL_EVENT_FINGER_MOTION
			: event.button.down ? SDL_EVENT_FINGER_DOWN
								: SDL_EVENT_FINGER_UP;
	finger.x = (moves ? event.motion.x : event.button.x) / width;
	finger.y = (moves ? event.motion.y : event.button.y) / height;
	fingers.push_back(finger);
}
#endif

void read_events() {
	SDL_Event event;
	while (SDL_PollEvent(&event)) {
		switch (event.type) {
		case SDL_EVENT_QUIT:
			leave = true;
			break;
		case SDL_EVENT_DID_ENTER_BACKGROUND:
		case SDL_EVENT_WINDOW_FOCUS_LOST:
			away = true;
			break;
		case SDL_EVENT_WILL_ENTER_FOREGROUND:
		case SDL_EVENT_WINDOW_FOCUS_GAINED:
			away = false;
			break;
		case SDL_EVENT_KEY_DOWN:
			if (event.key.repeat)
				break;
			if (event.key.scancode == SDL_SCANCODE_ESCAPE || event.key.scancode == SDL_SCANCODE_F1)
				paused = !paused;
			break;
		case SDL_EVENT_FINGER_DOWN:
		case SDL_EVENT_FINGER_MOTION:
		case SDL_EVENT_FINGER_UP:
			if (paused)
				fingers.push_back(event.tfinger);
			break;
#ifndef __ANDROID__
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_MOTION:
		case SDL_EVENT_MOUSE_BUTTON_UP:
			if (paused)
				push_mouse(event);
			break;
#endif
		case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
			if (event.gbutton.button == SDL_GAMEPAD_BUTTON_GUIDE)
				paused = !paused;
			break;
		case SDL_EVENT_GAMEPAD_ADDED:
			if (!gamepad)
				gamepad = SDL_OpenGamepad(event.gdevice.which);
			break;
		case SDL_EVENT_GAMEPAD_REMOVED:
			if (gamepad && SDL_GetGamepadID(gamepad) == event.gdevice.which) {
				SDL_CloseGamepad(gamepad);
				gamepad = nullptr;
			}
			break;
		default:
			break;
		}
	}
}

void make_target() {
	GLuint depth = 0;
	glGenTextures(1, &picture);
	glBindTexture(GL_TEXTURE_2D, picture);
	glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kLargest, kLargest);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glGenRenderbuffers(1, &depth);
	glBindRenderbuffer(GL_RENDERBUFFER, depth);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, kLargest, kLargest);
	glGenFramebuffers(1, &picture_target);
	glBindFramebuffer(GL_FRAMEBUFFER, picture_target);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, picture, 0);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);
	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
		fail("OpenGL ES: the picture's framebuffer is not complete");
	glClearColor(0, 0, 0, 1);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
}

// Called by the core with the halfway picture in picture_target, before it draws the game's own there
void keep_half() {
	if (!picture_width || !picture_height)
		return;
	if (!half_target) {
		GLint bound = 0;
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
		glGenTextures(1, &half_picture);
		glBindTexture(GL_TEXTURE_2D, half_picture);
		glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kLargest, kLargest);
		glBindTexture(GL_TEXTURE_2D, bound);
		glGenFramebuffers(1, &half_target);
		glBindFramebuffer(GL_FRAMEBUFFER, half_target);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, half_picture, 0);
	}
	const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
	glDisable(GL_SCISSOR_TEST);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, picture_target);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, half_target);
	glBlitFramebuffer(0, 0, picture_width, picture_height, 0, 0, picture_width, picture_height, GL_COLOR_BUFFER_BIT,
			GL_NEAREST);
	if (scissor)
		glEnable(GL_SCISSOR_TEST);
	glBindFramebuffer(GL_FRAMEBUFFER, picture_target);
	half_width = picture_width;
	half_height = picture_height;
	half_ready = true;
}

// The core leaves its own state behind and expects to find it again: only what a blit reads is changed, and put back
void show(SDL_Window *window, GLuint source) {
	int width = 0;
	int height = 0;
	SDL_GetWindowSizeInPixels(window, &width, &height);
	const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
	GLfloat clear[4];
	GLboolean mask[4];
	glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
	glGetBooleanv(GL_COLOR_WRITEMASK, mask);
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
	glClearColor(0, 0, 0, 1);
	glClear(GL_COLOR_BUFFER_BIT);
	if (picture_width && picture_height) {
		// Wide pictures are 16:9 and the board's own 4:3, whatever their size in pixels
		const double shape = picture_width > 700 ? 16.0 / 9 : 4.0 / 3;
		const int shown_width = std::min(width, static_cast<int>(height * shape + 0.5));
		const int shown_height = std::min(height, static_cast<int>(width / shape + 0.5));
		const int left = (width - shown_width) / 2;
		const int low = (height - shown_height) / 2;
		const int from = render.bottom_left_origin ? 0 : picture_height;
		const int to = render.bottom_left_origin ? picture_height : 0;
		glBindFramebuffer(GL_READ_FRAMEBUFFER, source);
		glBlitFramebuffer(0, from, picture_width, to, left, low, left + shown_width, low + shown_height,
				GL_COLOR_BUFFER_BIT, GL_LINEAR);
	}
	SDL_GL_SwapWindow(window);
	glClearColor(clear[0], clear[1], clear[2], clear[3]);
	glColorMask(mask[0], mask[1], mask[2], mask[3]);
	if (scissor)
		glEnable(GL_SCISSOR_TEST);
	glBindFramebuffer(GL_FRAMEBUFFER, picture_target);
}

// The core's state that the menu's picture needs changed, put back as it was
struct KeptState {
	GLint texture = 0;
	GLint pack = 0;
	GLint unpack = 0;
	GLint unpack_row = 0;
	GLint pack_buffer = 0;
	GLint unpack_buffer = 0;

	KeptState() {
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
		glGetIntegerv(GL_PACK_ALIGNMENT, &pack);
		glGetIntegerv(GL_UNPACK_ALIGNMENT, &unpack);
		glGetIntegerv(GL_UNPACK_ROW_LENGTH, &unpack_row);
		glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack_buffer);
		glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpack_buffer);
		glPixelStorei(GL_PACK_ALIGNMENT, 4);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
		glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
		glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
	}

	~KeptState() {
		glBindTexture(GL_TEXTURE_2D, texture);
		glPixelStorei(GL_PACK_ALIGNMENT, pack);
		glPixelStorei(GL_UNPACK_ALIGNMENT, unpack);
		glPixelStorei(GL_UNPACK_ROW_LENGTH, unpack_row);
		glBindBuffer(GL_PIXEL_PACK_BUFFER, pack_buffer);
		glBindBuffer(GL_PIXEL_UNPACK_BUFFER, unpack_buffer);
	}
};

// The game's picture, its first line on top, red in the low byte
std::vector<uint32_t> read_picture() {
	std::vector<uint32_t> pixels(static_cast<size_t>(picture_width) * picture_height);
	if (pixels.empty())
		return pixels;
	const KeptState kept;
	glBindFramebuffer(GL_FRAMEBUFFER, picture_target);
	glReadPixels(0, 0, picture_width, picture_height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	if (render.bottom_left_origin)
		for (unsigned y = 0; y < picture_height / 2; y++)
			std::swap_ranges(pixels.begin() + y * picture_width, pixels.begin() + (y + 1) * picture_width,
					pixels.begin() + (picture_height - 1 - y) * picture_width);
	for (uint32_t &pixel : pixels)
		pixel |= 0xff000000u;
	return pixels;
}

// The menu over the game's picture, in the window's own pixels
void show_menu(SDL_Window *window, const std::vector<uint32_t> &game, int width, int height) {
	static GLuint texture = 0;
	static GLuint target = 0;
	static std::vector<uint32_t> pixels;
	pixels.assign(static_cast<size_t>(width) * height, 0xff000000u);
	if (!game.empty()) {
		const double shape = picture_width > 700 ? 16.0 / 9 : 4.0 / 3;
		const int shown_width = std::min(width, static_cast<int>(height * shape + 0.5));
		const int shown_height = std::min(height, static_cast<int>(width / shape + 0.5));
		const int left = (width - shown_width) / 2;
		const int top = (height - shown_height) / 2;
		for (int y = 0; y < shown_height; y++) {
			const uint32_t *from = &game[static_cast<size_t>(y * picture_height / shown_height) * picture_width];
			uint32_t *to = &pixels[static_cast<size_t>(top + y) * width + left];
			for (int x = 0; x < shown_width; x++)
				to[x] = from[x * picture_width / shown_width];
		}
	}
	ms6menu::draw(pixels.data(), width, height);
	const KeptState kept;
	if (!texture) {
		glGenTextures(1, &texture);
		glGenFramebuffers(1, &target);
	}
	glBindTexture(GL_TEXTURE_2D, texture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
	GLboolean mask[4];
	glGetBooleanv(GL_COLOR_WRITEMASK, mask);
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, target);
	glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
	glBlitFramebuffer(0, 0, width, height, 0, height, width, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	SDL_GL_SwapWindow(window);
	glColorMask(mask[0], mask[1], mask[2], mask[3]);
	if (scissor)
		glEnable(GL_SCISSOR_TEST);
	glBindFramebuffer(GL_FRAMEBUFFER, picture_target);
}

void write_picture(const std::string &file, GLuint source) {
	std::vector<unsigned char> pixels(picture_width * picture_height * 4);
	glBindFramebuffer(GL_FRAMEBUFFER, source);
	glReadPixels(0, 0, picture_width, picture_height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	glBindFramebuffer(GL_FRAMEBUFFER, picture_target);
	FILE *out = fopen(file.c_str(), "wb");
	if (!out)
		return;
	fprintf(out, "P6\n%u %u\n255\n", picture_width, picture_height);
	for (unsigned line = 0; line < picture_height; line++) {
		const unsigned y = render.bottom_left_origin ? picture_height - 1 - line : line;
		for (unsigned x = 0; x < picture_width; x++)
			fwrite(&pixels[(y * picture_width + x) * 4], 1, 3, out);
	}
	fclose(out);
}

struct Held {
	unsigned from;
	unsigned to;
	unsigned button;
};

std::vector<Held> read_script(const std::string &text) {
	std::vector<Held> script;
	for (size_t at = 0; at < text.size();) {
		const size_t end = std::min(text.find(',', at), text.size());
		unsigned from = 0;
		unsigned to = 0;
		char name[16] = {};
		if (sscanf(text.substr(at, end - at).c_str(), "%u-%u %15s", &from, &to, name) == 3)
			for (const Key &key : kKeys)
				if (!strcmp(key.name, name))
					script.push_back({from, to, key.button});
		at = end + 1;
	}
	return script;
}

struct Core {
	void *library = nullptr;

	template <typename Function> Function *find(const char *name) const {
		auto *found = reinterpret_cast<Function *>(dlsym(library, name));
		if (!found)
			fail(std::string("The core has no ") + name);
		return found;
	}
};

// The operator's settings GunRun starts with (gameSettings in player/ms6play.cpp): the language is English
void set_language(unsigned char *memory) {
	memory[0x386913] = 0;
	memory[0x38693F] = 0;
}

struct StateHead {
	char id[4];
	uint32_t version;
	uint32_t size;
};
constexpr StateHead kStateHead = {{'M', 'S', '6', 'Z'}, 1, 0};

decltype(retro_serialize_size) *state_size = nullptr;
decltype(retro_serialize) *write_state = nullptr;
decltype(retro_unserialize) *read_state = nullptr;
decltype(retro_get_memory_data) *game_memory = nullptr;

// What each choice of the menu's rows stands for, the arcade's own first
constexpr int kLevels[] = {4, 1, 2, 3, 5, 6, 7, 8};
constexpr int kLivesEach[] = {3, 1, 2, 4, 5, 6, 7, 8, 9};
constexpr std::pair<ms6menu::Setting, int> kTrainingRows[] = {{ms6menu::kInvincible, kInvincible},
		{ms6menu::kAmmunition, kAmmunition}, {ms6menu::kGrenades, kGrenades}, {ms6menu::kEndlessLives, kEndlessLives},
		{ms6menu::kNoClock, kNoClock}, {ms6menu::kArmor, kArmor}};

std::string settings_file() {
	return save_folder + "/settings.ini";
}

void use_settings() {
	difficulty = kLevels[ms6menu::value(ms6menu::kDifficulty)];
	lives = kLivesEach[ms6menu::value(ms6menu::kLives)];
	int on = 0;
	for (const auto &[row, bit] : kTrainingRows)
		on |= ms6menu::value(row) ? bit : 0;
	training = on;
	if (smooth != (ms6menu::value(ms6menu::kSmooth) == 1)) {
		smooth = !smooth;
		smooth_rests = 0;
	}
}

float volume() {
	return 1.0f - 0.1f * ms6menu::value(ms6menu::kVolume);
}

// As the app gave them before the menu was here, and as checks do
void take_setting(int what) {
	const auto place = [](const auto &choices, int wanted) {
		return static_cast<int>(std::find(std::begin(choices), std::end(choices), wanted) - std::begin(choices));
	};
	if (what > kLives)
		ms6menu::set(ms6menu::kLives, place(kLivesEach, what - kLives));
	else if (what > kDifficulty)
		ms6menu::set(ms6menu::kDifficulty, place(kLevels, what - kDifficulty));
	else
		for (const auto &[row, bit] : kTrainingRows)
			ms6menu::set(row, (what - kTraining) & bit ? 1 : 0);
	use_settings();
}

void ask(int what) {
	if (what >= kTraining)
		take_setting(what);
	else
		asked = what;
}

unsigned char *game_ram() {
	return static_cast<unsigned char *>(game_memory(RETRO_MEMORY_SYSTEM_RAM));
}

template <typename Number> Number read_number(const unsigned char *from) {
	Number number;
	memcpy(&number, from, sizeof number);
	return number;
}

template <typename Number> void write_number(unsigned char *to, Number number) {
	memcpy(to, &number, sizeof number);
}

// Where the game's test menu keeps them, and the copy a new game takes them from (gameSettings in player/ms6play.cpp).
// Not while one is played: it goes on as it began, a loaded one too
void apply_rules() {
	unsigned char *memory = game_ram();
	constexpr unsigned kState = 0x333f90;  // 3: from the choice of the soldier on
	if (memory[kState] == 3)
		return;
	memory[0xe93444] = memory[0x2ef834] = static_cast<unsigned char>(lives);
	memory[0xe93446] = memory[0x2ef836] = static_cast<unsigned char>(difficulty - 1);
}

// Training, for player 1. The addresses are those of cheats() in player/ms6play.cpp, but for invincibility: that one
// takes the box away he is hit in, and without it he picks nothing up either. Here the game's own protection of a new
// life does not run out. What falls is put back, never raised
struct Trainer {
	static constexpr unsigned kPlayer = 0x3bce20;         // His object
	static constexpr unsigned kProtected = 0x18;          // In his data: steps to go, 119 at the start of a life
	static constexpr unsigned kLivesLeft = 0x3d3b07;
	static constexpr unsigned kGrenadesShown = 0x3d3b0f;
	static constexpr unsigned kGrenadesOwned = 0x3d3f45;
	static constexpr unsigned kClock = 0x3fb939;
	static constexpr unsigned kSlug = 0x3fc2c0;           // The one he rides
	static constexpr unsigned kSlugKinds = 0x23bec8;
	static constexpr int kWeapons = 3;                    // In hand, and the two he carries

	unsigned data_before = 0;
	unsigned char weapon_before[kWeapons] = {};
	uint16_t rounds_before[kWeapons] = {};
	unsigned char grenades = 0;
	unsigned char lives_left = 0;
	unsigned char clock = 0;
	unsigned clock_age = 0;

	void forget() {
		*this = Trainer();
	}

	void hold_clock(unsigned char *memory, bool held) {
		unsigned char &now = memory[kClock];
		constexpr unsigned kFast = 60;  // A quick count down is no clock running, and goes on
		constexpr int kStep = 7;
		clock_age++;
		if (now < clock && held) {
			if (clock_age > kFast && clock - now <= kStep)
				now = clock;
			clock_age = 0;
		}
		if (now != clock) {
			clock = now;
			clock_age = 0;
		}
	}

	void hold_armor(unsigned char *memory) {
		unsigned char *slug = memory + kSlug;
		constexpr int kLastKind = 25;
		if (!read_number<uint16_t>(slug) || slug[0x2c] > kLastKind)
			return;
		const auto left = read_number<int16_t>(slug + 0x20);
		const auto full = read_number<int16_t>(memory + kSlugKinds + slug[0x2c] * 16 + 10);
		if (left > 0 && left < full)
			write_number(slug + 0x20, full);
	}

	void hold_rounds(unsigned char *data, bool held) {
		constexpr unsigned kWeapon[kWeapons] = {0x53, 0x60, 0x68};
		constexpr unsigned kRounds[kWeapons] = {0x58, 0x64, 0x6c};
		constexpr uint16_t kEndless = 0xffff;
		for (int i = 0; i < kWeapons; i++) {
			const unsigned char weapon = data[kWeapon[i]];
			auto rounds = read_number<uint16_t>(data + kRounds[i]);
			// (Where no weapon is, the last one counts down the score's multiplier instead)
			const bool counts = weapon && weapon == weapon_before[i] && rounds_before[i] != kEndless;
			if (held && counts && rounds < rounds_before[i]) {
				rounds = rounds_before[i];
				write_number(data + kRounds[i], rounds);
			}
			weapon_before[i] = weapon;
			rounds_before[i] = rounds;
		}
	}

	void step() {
		const int on = training;
		unsigned char *memory = game_ram();
		hold_clock(memory, on & kNoClock);
		if (on & kArmor)
			hold_armor(memory);
		const auto routine = read_number<unsigned>(memory + kPlayer + 8);
		const auto data_at = read_number<unsigned>(memory + kPlayer + 0xb0);
		if (data_at >> 24 != 0x8c || routine >> 16 != 0x8c08) {  // He is not there
			data_before = 0;
			return;
		}
		unsigned char *data = memory + (data_at & 0xffffff);
		constexpr uint16_t kLongEnough = 60;
		if (on & kInvincible && read_number<uint16_t>(data + kProtected) < kLongEnough)
			write_number(data + kProtected, kLongEnough);
		// (At least one: with none left the game ends in the same step he dies)
		unsigned char &left = memory[kLivesLeft];
		const unsigned char least = std::max<unsigned char>(lives_left, 1);
		if (on & kEndlessLives && left < least)
			left = least;
		lives_left = left;
		const bool same = data_before == data_at;
		data_before = data_at;
		hold_rounds(data, on & kAmmunition && same);
		unsigned char &shown = memory[kGrenadesShown];
		if (on & kGrenades && same && shown < grenades)
			shown = memory[kGrenadesOwned] = grenades;
		grenades = shown;
	}
};
Trainer trainer;

// With free play the game leaves out its logos. Only on the way to the title: a coin is asked for again after it
void set_free_play(bool on) {
	auto *memory = static_cast<unsigned char *>(game_memory(RETRO_MEMORY_SYSTEM_RAM));
	for (const unsigned at : {0xeb9d18u, 0xeb9d90u, 0x405deeu})
		memory[at] = on;
}

// The title says CREDIT or FREE PLAY at the bottom (toSelect in player/ms6play.cpp)
bool title_shows() {
	const auto *memory = static_cast<const unsigned char *>(game_memory(RETRO_MEMORY_SYSTEM_RAM));
	const bool credit = memory[0x405602] == 'C' && memory[0x405642] == 'R' && memory[0x405682] == 'E';
	const bool free = memory[0x405682] == 'F' && memory[0x4056c2] == 'R' && memory[0x405702] == 'E';
	return credit || free;
}

std::string slot_file(int slot) {
	return save_folder + "/slot" + std::to_string(slot) + ".state";
}

// Player 1 is in a mission (the addresses are those of player/ms6play.cpp)
bool in_game() {
	const auto *memory = static_cast<const unsigned char *>(game_memory(RETRO_MEMORY_SYSTEM_RAM));
	return started && memory[0x333f90] == 3 && memory[0x3d3b10] == 1;
}

bool write_state_file(const std::string &file) {
	std::vector<unsigned char> state(state_size());
	if (!write_state(state.data(), state.size()))
		return false;
	uLongf packed_size = compressBound(state.size());
	std::vector<unsigned char> packed(packed_size);
	if (compress2(packed.data(), &packed_size, state.data(), state.size(), 1) != Z_OK)
		return false;
	StateHead head = kStateHead;
	head.size = static_cast<uint32_t>(state.size());
	const std::string part = file + ".part";
	FILE *out = fopen(part.c_str(), "wb");
	if (!out)
		return false;
	bool written = fwrite(&head, sizeof head, 1, out) == 1;
	written = fwrite(packed.data(), 1, packed_size, out) == packed_size && written;
	written = fclose(out) == 0 && written;
	return written && rename(part.c_str(), file.c_str()) == 0;
}

bool read_state_file(const std::string &file) {
	FILE *in = fopen(file.c_str(), "rb");
	if (!in)
		return false;
	StateHead head = {};
	std::vector<unsigned char> packed;
	bool good = fread(&head, sizeof head, 1, in) == 1;
	good = good && !memcmp(head.id, kStateHead.id, sizeof head.id) && head.version == kStateHead.version;
	good = good && head.size <= 256u << 20;
	if (good) {
		fseek(in, 0, SEEK_END);
		packed.resize(ftell(in) - sizeof head);
		fseek(in, sizeof head, SEEK_SET);
		good = fread(packed.data(), 1, packed.size(), in) == packed.size();
	}
	fclose(in);
	if (!good)
		return false;
	std::vector<unsigned char> state(head.size);
	uLongf size = head.size;
	if (uncompress(state.data(), &size, packed.data(), packed.size()) != Z_OK || size != head.size)
		return false;
	trainer.forget();
	return read_state(state.data(), state.size());
}

bool save_game(int slot) {
	if (!in_game() || !write_state_file(slot_file(slot)))
		return false;
	if (slot) {  // For the menu: when it was, and how it looked
		const std::vector<uint32_t> seen = read_picture();
		recomp::slots::Write(slot_file(slot), "", seen.empty() ? nullptr : seen.data(), picture_width, picture_height,
				picture_width, recomp::slots::Pixels::Abgr);
	}
	return true;
}

bool load_game(int slot) {
	return read_state_file(slot_file(slot));
}

// The game at its title, kept by the first start of each version of the app: the next ones begin there
std::string title_file() {
	const char *build = getenv("MS6_BUILD");
	return save_folder + "/title-" + (build ? build : "0") + ".state";
}

void tell(const char *variable) {
	const char *text = getenv(variable);
	fprintf(stderr, "%s\n", variable);
#ifdef __ANDROID__
	constexpr int kShort = 0;
	if (text)
		SDL_ShowAndroidToast(text, kShort, -1, 0, 0);
#else
	(void)text;
#endif
}

// The game as it is left, to go on with at the next start
void keep_left_game() {
	if (in_game())
		save_game(0);
	else if (played && started)
		remove(slot_file(0).c_str());  // It is over
}

// Called while events are read, between two pictures, before Android stops the app: it may never come back
bool SDLCALL watch_background(void *, SDL_Event *event) {
	if (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND)
		keep_left_game();
	return true;
}

// Whether another game was loaded
bool do_asked() {
	const int what = asked.exchange(0);
	if (what == kQuit)
		leave = true;
	else if (what >= kSmooth) {
		ms6menu::set(ms6menu::kSmooth, what > kSmooth);
		use_settings();
	} else if (what >= kLoad) {
		const bool loaded = load_game(what - kLoad);
		tell(loaded ? "MS6_LOADED" : "MS6_NOT_LOADED");
		return loaded;
	} else if (what > 0) {
		tell(save_game(what) ? "MS6_SAVED" : "MS6_NOT_SAVED");
	}
	return false;
}

// The touch controls make room for the menu (GameScreen.java)
void tell_menu(bool open) {
#ifdef __ANDROID__
	SDL_SendAndroidMessage(0x8000, open);
#else
	(void)open;
#endif
}

unsigned read_menu_buttons() {
	constexpr std::pair<SDL_Scancode, unsigned> keys[] = {{SDL_SCANCODE_UP, ms6menu::kUp},
			{SDL_SCANCODE_DOWN, ms6menu::kDown}, {SDL_SCANCODE_LEFT, ms6menu::kLeft},
			{SDL_SCANCODE_RIGHT, ms6menu::kRight}, {SDL_SCANCODE_RETURN, ms6menu::kConfirm},
			{SDL_SCANCODE_BACKSPACE, ms6menu::kBack}, {SDL_SCANCODE_Q, ms6menu::kTabBefore},
			{SDL_SCANCODE_E, ms6menu::kTabAfter}, {SDL_SCANCODE_DELETE, ms6menu::kDefault}};
	constexpr std::pair<SDL_GamepadButton, unsigned> pad[] = {{SDL_GAMEPAD_BUTTON_DPAD_UP, ms6menu::kUp},
			{SDL_GAMEPAD_BUTTON_DPAD_DOWN, ms6menu::kDown}, {SDL_GAMEPAD_BUTTON_DPAD_LEFT, ms6menu::kLeft},
			{SDL_GAMEPAD_BUTTON_DPAD_RIGHT, ms6menu::kRight}, {SDL_GAMEPAD_BUTTON_SOUTH, ms6menu::kConfirm},
			{SDL_GAMEPAD_BUTTON_EAST, ms6menu::kBack}, {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, ms6menu::kTabBefore},
			{SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, ms6menu::kTabAfter}, {SDL_GAMEPAD_BUTTON_WEST, ms6menu::kDefault}};
	unsigned held = 0;
	const bool *down = SDL_GetKeyboardState(nullptr);
	for (const auto &[key, button] : keys)
		held |= down[key] ? button : 0;
	for (const auto &[key, button] : pad)
		held |= gamepad && SDL_GetGamepadButton(gamepad, key) ? button : 0;
	return held;
}

// The game stands still behind the menu. Returns whether another game was loaded
bool run_menu(SDL_Window *window) {
	static int slot = 1;
	const std::vector<uint32_t> game = read_picture();
	bool loaded = false;
	int width = 0;
	int height = 0;
	fingers.clear();
	ms6menu::open(slot, slot_file);
	tell_menu(true);
	while (paused && !leave) {
		read_events();
		if (away) {  // Android has taken the window's surface away
			SDL_Delay(20);
			continue;
		}
		SDL_GetWindowSizeInPixels(window, &width, &height);
		int answer = ms6menu::buttons(read_menu_buttons());
		for (const SDL_TouchFingerEvent &finger : fingers) {
			if (answer)
				break;
			const int event = finger.type == SDL_EVENT_FINGER_DOWN ? SLUG_FINGER_DOWN
					: finger.type == SDL_EVENT_FINGER_UP           ? SLUG_FINGER_UP
																   : SLUG_FINGER_MOVES;
			answer = slug_finger(event, static_cast<long long>(finger.fingerID), finger.x * width, finger.y * height,
					static_cast<float>(height), ms6menu::mouse);
		}
		fingers.clear();
		slot = ms6menu::slot();
		switch (answer) {
		case ms6menu::kClosed:
			paused = false;
			break;
		case ms6menu::kSave:
			ms6menu::note(save_game(slot) ? "Saved." : "You can only save during a mission.");
			ms6menu::saved();
			break;
		case ms6menu::kLoad:
			loaded = load_game(slot);
			paused = !loaded;
			if (!loaded)
				ms6menu::note("There's no save in this slot.");
			break;
		case ms6menu::kReset:
			keep_left_game();
			loaded = read_state_file(title_file());
			paused = !loaded;
			break;
		case ms6menu::kQuit:
			leave = true;
			break;
		case ms6menu::kCoin:
			coin_steps = 8;
			paused = false;
			break;
		default:
			break;
		}
		show_menu(window, game, width, height);
		SDL_Delay(12);
	}
	tell_menu(false);
	use_settings();
	ms6menu::write(settings_file());
	return loaded;
}

}  // namespace

#ifdef __ANDROID__
#include <jni.h>

extern "C" JNIEXPORT void JNICALL Java_local_gunrun_Game6Activity_ask(JNIEnv *, jclass, jint what) {
	ask(what);
}
#endif

int main(int count, char **values) {
	std::string roms;
	std::string script_text;
	std::map<unsigned, std::string> shots;
	std::map<unsigned, int> asks;
	bool paced = false;  // Checks go as fast as they can, else
	unsigned frames = 0;
	for (int i = 1; i + 1 < count; i += 2) {
		const std::string name = values[i];
		const std::string value = values[i + 1];
		if (name == "--roms")
			roms = value;
		else if (name == "--save")
			save_folder = value;
		else if (name == "--frames")
			frames = atoi(value.c_str());
		else if (name == "--keys")
			script_text = value;
		else if (name == "--shot")
			shots[atoi(value.c_str())] = value.substr(value.find(':') + 1);
		else if (name == "--paced")
			paced = value == "1";
		else if (name == "--ask")
			asks[atoi(value.c_str())] = atoi(value.substr(value.find(':') + 1).c_str());
	}
	if (roms.empty() || save_folder.empty())
		fail("--roms FOLDER --save FOLDER");
	if (const char *log = getenv("RECOMP_LOG"))
		if (freopen(log, "w", stderr))
			setvbuf(stderr, nullptr, _IOLBF, 0);
	mkdir(save_folder.c_str(), 0755);
	mkdir((save_folder + "/dc").c_str(), 0755);

	// The core reads these. A library's bare name: Android finds it in the app
	const char *const kGame = "libms6_game.so";
	setenv("VNBA_GAME_MODULE_PATH", kGame, 0);
	setenv("VNBA_BOOT_SNAPSHOT", (save_folder + "/ms6_boot.state").c_str(), 1);
	setenv("VNBA_WS_MODE", "on", 0);
	setenv("MS6_WIDTH", "854", 0);
	setenv("MS6_AREA", "full", 0);

	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD))
		fail(std::string("SDL: ") + SDL_GetError());
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	SDL_Window *window = SDL_CreateWindow("Metal Slug 6", 1280, 720, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
	if (!window || !SDL_GL_CreateContext(window))
		fail(std::string("Window or OpenGL ES 3: ") + SDL_GetError());
	SDL_GL_SetSwapInterval(0);
	fprintf(stderr, "%s, %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));
	glClearColor(0, 0, 0, 1);
	glClear(GL_COLOR_BUFFER_BIT);
	SDL_GL_SwapWindow(window);

	Core core;
	const char *core_file = getenv("MS6_CORE");
	core.library = dlopen(core_file ? core_file : "libms6core.so", RTLD_NOW | RTLD_LOCAL);
	if (!core.library)
		fail(dlerror());
	core.find<decltype(retro_set_environment)>("retro_set_environment")(environment);
	core.find<decltype(retro_set_video_refresh)>("retro_set_video_refresh")(take_picture);
	core.find<decltype(retro_set_audio_sample)>("retro_set_audio_sample")(take_sample);
	core.find<decltype(retro_set_audio_sample_batch)>("retro_set_audio_sample_batch")(take_samples);
	core.find<decltype(retro_set_input_poll)>("retro_set_input_poll")(poll_input);
	core.find<decltype(retro_set_input_state)>("retro_set_input_state")(read_input);
	core.find<decltype(retro_init)>("retro_init")();
	const std::string zip = roms + "/mslug6.zip";
	const retro_game_info game = {zip.c_str(), nullptr, 0, nullptr};
	if (!core.find<decltype(retro_load_game)>("retro_load_game")(&game))
		fail("The core could not load " + zip);
	core.find<decltype(retro_get_system_av_info)>("retro_get_system_av_info")(&video_info);
	make_target();
	if (render.context_reset)
		render.context_reset();
	auto *run = core.find<decltype(retro_run)>("retro_run");
	auto *set_half = core.find<void(int, void (*)())>("ms6_half");
	if (const char *smooth_text = getenv("MS6_60"))
		ms6menu::set(ms6menu::kSmooth, *smooth_text == '1');
	for (const char *name : {"MS6_TRAINING", "MS6_DIFFICULTY", "MS6_LIVES"})  // As ask() takes them
		if (const char *text = getenv(name))
			take_setting(atoi(text));
	ms6menu::read(settings_file());  // Once the menu has kept some, they are the player's
	use_settings();
	state_size = core.find<decltype(retro_serialize_size)>("retro_serialize_size");
	write_state = core.find<decltype(retro_serialize)>("retro_serialize");
	read_state = core.find<decltype(retro_unserialize)>("retro_unserialize");
	game_memory = core.find<decltype(retro_get_memory_data)>("retro_get_memory_data");
	SDL_AddEventWatch(watch_background, nullptr);

	const int rate = static_cast<int>(video_info.timing.sample_rate + 0.5);
	const SDL_AudioSpec format = {SDL_AUDIO_S16, 2, rate};
	SDL_AudioStream *stream =
			SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &format, nullptr, nullptr);
	const int wanted = rate * 4 * kQueuedMilliseconds / 1000;
	if (stream) {
		const std::vector<char> silence(wanted);
		SDL_PutAudioStreamData(stream, silence.data(), wanted);
		SDL_SetAudioStreamGain(stream, volume());
		SDL_ResumeAudioStreamDevice(stream);
	} else {
		fprintf(stderr, "no sound: %s\n", SDL_GetError());
	}

	// The core gives each picture with the sound that belongs to it: that sound is the game's clock
	const std::vector<Held> script = read_script(script_text);
	const std::string kept_start = save_folder + "/ms6_boot.state";
	unsigned started_at = 0;
	bool own_settings = true;  // Not in a loaded game, which holds its own
	bool hurries = !getenv("MS6_LOGOS");  // To the title: as fast as it goes, without picture or sound
	bool title_was_away = false;
	const Uint64 began = SDL_GetTicksNS();
	Uint64 due = began;
	Uint64 work = 0;
	unsigned slow = 0;
	unsigned measured = 0;
	unsigned halves_shown = 0;
	unsigned halves_late = 0;
	double late_share = 0;
	const bool real_time = !frames || paced;
	for (unsigned frame = 1; !leave && (!frames || frame <= frames); frame++) {
		read_events();
		if (hurries)
			paused = false;
		if ((paused || away) && !hurries) {  // (the way to the title goes on behind a question of the app)
			if (stream)
				SDL_PauseAudioStreamDevice(stream);
			while (!leave && away) {
				SDL_Delay(20);
				read_events();
			}
			if (paused && !leave && run_menu(window))
				own_settings = false;
			if (stream) {
				SDL_SetAudioStreamGain(stream, volume());
				SDL_ResumeAudioStreamDevice(stream);
			}
			due = SDL_GetTicksNS();
		}
		read_buttons();
		if (coin_steps) {
			coin_steps--;
			buttons |= 1u << RETRO_DEVICE_ID_JOYPAD_SELECT;
		}
		for (const Held &held : script)
			if (frame >= held.from && frame <= held.to)
				buttons |= 1u << held.button;
		if (!started) {  // Not before the first start is kept: it must hold the game as it is
			struct stat found;
			started = stat(kept_start.c_str(), &found) == 0;
			started_at = frame;
		} else if (own_settings && frame - started_at < 1200) {
			set_language(static_cast<unsigned char *>(game_memory(RETRO_MEMORY_SYSTEM_RAM)));
		}
		if (asks.count(frame))
			ask(asks[frame]);
		if (asked == kQuit || (started && frame - started_at >= 3)) {  // Not before the kept start is in place
			if (do_asked()) {
				own_settings = false;
				if (hurries) {
					hurries = false;
					due = SDL_GetTicksNS();
				}
			}
			played = played || in_game();
		}
		if (hurries && started && frame > started_at) {
			const unsigned since = frame - started_at;
			constexpr unsigned kTooLong = 3000;
			if (since == 3 && read_state_file(title_file())) {
				hurries = false;
			} else {
				const bool title = title_shows();
				title_was_away = title_was_away || !title;
				const bool there = since > 30 && title_was_away && title;
				hurries = !there && since < kTooLong;
				set_free_play(hurries);
				if (there)
					write_state_file(title_file());
			}
			if (!hurries) {
				due = SDL_GetTicksNS();
				fprintf(stderr, "title at picture %u, after %.1f s\n", frame, (due - began) / 1e9);
			}
		}
		if (started && frame > started_at) {
			apply_rules();
			trainer.step();
		}
		if (hurries)
			buttons = 0;
		sound.clear();
		picture_ready = false;
		half_ready = false;
		if (smooth_rests)
			smooth_rests--;
		set_half(smooth && !hurries && !smooth_rests, keep_half);
		const Uint64 before = SDL_GetTicksNS();
		run();
		const Uint64 took = SDL_GetTicksNS() - before;
		const Uint64 lasts = sound.size() / 2 * SDL_NS_PER_SECOND / rate;
		if (started && lasts) {
			work += took;
			measured++;
			slow += took > lasts;
			if (measured % 1800 == 0)
				fprintf(stderr, "picture %u: %.1f ms of work each, %u of %u too slow\n", frame,
						work / 1e6 / measured, slow, measured);
		}
		if (stream && !sound.empty() && !hurries) {
			const int queued = SDL_GetAudioStreamQueued(stream);
			// Up to 0.5 % faster or slower, not to be heard, keeps the queue as long as it should be
			const float off = static_cast<float>(queued - wanted) / wanted;
			SDL_SetAudioStreamFrequencyRatio(stream, 1 + 0.005f * std::clamp(off, -1.0f, 1.0f));
			if (queued < wanted * 4)
				SDL_PutAudioStreamData(stream, sound.data(), static_cast<int>(sound.size() * 2));
		}
		if (shots.count(frame) && picture_width)
			write_picture(shots[frame], picture_target);
		if (shots.count(frame) && half_ready)
			write_picture(shots[frame] + ".half", half_target);
		if (real_time && !hurries) {
			due += lasts;
			const Uint64 now = SDL_GetTicksNS();
			if (now < due)
				SDL_DelayPrecise(due - now);
			else if (now - due > SDL_NS_PER_SECOND / 10)
				due = now;  // It stood still for a moment: no race to catch up
		}
		// The halfway picture takes the moment of the game's own, which follows half a step later. (In a step of a
		// sixtieth there is nothing to add)
		constexpr Uint64 kLongStep = SDL_NS_PER_SECOND / 40;
		const bool same_size = half_width == picture_width && half_height == picture_height;
		if (half_ready && picture_ready && !hurries && real_time && same_size && lasts > kLongStep) {
			const Uint64 own = due + lasts / 2;
			const bool late = SDL_GetTicksNS() + SDL_NS_PER_SECOND / 180 > own;
			late_share += (late - late_share) * 0.02;
			if (!late) {
				show(window, half_target);
				halves_shown++;
				const Uint64 now = SDL_GetTicksNS();
				if (now < own)
					SDL_DelayPrecise(own - now);
			} else {
				halves_late++;
				if (late_share > 0.4) {  // Nearly every one for a second: two minutes without, instead of to and fro
					late_share = 0;
					smooth_rests = 3600;
					tell("MS6_TOO_MUCH");
				}
			}
		}
		if (picture_ready && !hurries)
			show(window, picture_target);
	}
	if (measured)
		fprintf(stderr, "%.2f ms of work for each of %u pictures, %u too slow\n", work / 1e6 / measured, measured, slow);
	fprintf(stderr, "60 fps: %u pictures added, %u too late\n", halves_shown, halves_late);
	keep_left_game();
	core.find<decltype(retro_unload_game)>("retro_unload_game")();  // Writes the board's memory
	fflush(nullptr);
#ifdef __ANDROID__
	return 0;  // Game6Activity ends the process
#else
	_Exit(0);
#endif
}
