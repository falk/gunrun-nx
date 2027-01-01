#include "menu6.h"
#include "buttons6.h"
#include <SDL3/SDL.h>
#include "menu.h"
#include "menu_layout.h"
#include "slug_popup.h"
#include "slug_boss_late.h"
#include "slug_debug.h"
#include "slug_tabs.h"
#include "slug_names.h"
#include "slug_fast_sound.h"
#include "slug_training_list.h"
#include "slug_operator.h"
#include "shade6.h"
#include "slug_crt.h"
#include "slug_capture_words.h"
#include "slug_attack.h"
#include "phone6.h"
#ifdef SLUG_PHONE
#include "i18n.h"
#include "state_slots.h"
#endif
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <vector>

namespace recomp { void MenuUsesPad(bool pad, bool select); }
#if __has_include("slug_attack_table.h")	// (the Score attack with the locked rows)
#define MODE_LOCK
namespace recomp { extern int (*MenuLock)(const std::string &page, const std::string &title); }
#endif
namespace {
struct Row { const char *key; int first; const char *tab, *title, *words; std::vector<std::string> choices; };
#define WEAPONS6 "The game's", "Shotgun", "Rocket Launcher", "Flame Shot", "Heavy Machine Gun", "Laser Gun", "Enemy Chaser", "Iron Lizard", "Drop Shot", "Super Grenade", "Two Machine Guns", "Zantetsu Sword"	// (their numbers: parity.inc)
#define NEXT " Takes effect the next time you start the game."
std::vector<Row> ROWS = {
	{nullptr, 2, slug::kPicture, "Preset", SLUG_PRESET60_WORDS, {SLUG_PRESET60_NAMES}},
	{"shape", 2, slug::kPicture, "Screen shape", "The shape of the picture. 4:3 always uses the original play area. The game restarts right away and picks up where you were.", {"16:9", "16:10", "4:3"}},
	{"area", 0, slug::kPicture, "Play area", "Full width lets you walk and shoot across the whole picture. Your saves won't carry over to the other play area, but they'll be there when you switch back. "
			"Changing it restarts the game, and you'll be asked first.", {"Full width", "Original"}},
	{"picture", 0, slug::kPicture, SLUG_SIZE, SLUG_SIZE_WORDS " Changes right away.", {"Off", "On"}},
	{"black_bars", 0, slug::kPicture, "Arcade black bars", "The arcade game leaves a thin black bar at the top and bottom of the picture. Off shows the level there instead. On keeps the bars, like in the arcade. Changes right away.", {"Off", "On"}},
	{"brighter_picture", 0, slug::kPicture, "Brighter picture", "Matches the brightness of the Neo Geo games. Off shows the picture as dark as Metal Slug 6 originally is.", {"On", "Off"}},
	{"fullscreen", 0, slug::kPicture, "Full screen", "Off shows the game in a window. Changes right away.", {}},
	{"integer_scale", 0, slug::kPicture, SLUG_SIZE_WHOLE, SLUG_SIZE_WORDS, {}},
	{"fps_counter", 0, slug::kPicture, "FPS counter", "Shows the frames per second in the top right corner. The game itself shows 30 while you play and 60 in its menus, and 60fps doubles that 30. If it's lower, your computer can't keep up. The game speed next to it says 100% when the game runs at full speed.", {"Off", "On", "On, with game speed"}},
	{"input_lag", 0, slug::kPicture, "Input lag readout", "Shows the input lag at the bottom of the picture: the total, how many frames the game takes to react, and how long this program takes. Your screen adds a little on top of that.", {"Off", "On"}},
	{"overlay_opacity", 0, slug::kPicture, "Overlay opacity", "How solid the readouts and other extras look over the picture. Faint lets more of the picture through, and High contrast is the most solid. It doesn't affect the game's own graphics or this menu.", {"Soft", "Faint", "High contrast"}},
	{"volume", 0, slug::kAudio, "Volume", "How loud the game is. Changes right away.", {"100%", "90%", "80%", "70%", "60%", "50%", "40%", "30%", "20%", "10%", "Muted"}},
	{"music_volume", 0, slug::kAudio, "Music volume", "How loud the music is. Changes right away.", {"100%", "90%", "80%", "70%", "60%", "50%", "40%", "30%", "20%", "10%", "Muted"}},
	{"effects_volume", 0, slug::kAudio, "Effects volume", "How loud the sound effects and voices are. Changes right away.", {"100%", "90%", "80%", "70%", "60%", "50%", "40%", "30%", "20%", "10%", "Muted"}},
	{"mute_unfocused", 0, slug::kAudio, "Mute in the background", "No sound while you're in another window. Only matters if Pause when you switch away is off.", {"Off", "On"}},
	{"custom_soundtrack", 0, slug::kAudio, "Custom soundtrack", "Plays your own music instead of the game's, from the game's soundtrack folder. Give a file the name of the song it replaces (songs.txt in the folder lists them), or put in any music and it plays one file after another. Ogg, MP3, FLAC and WAV. If you change this while you play, it starts with the next song.", {"On", "On, shuffled", "Off"}},
	{"difficulty", 0, recomp::layout::kGame, "Difficulty", "Takes effect the next time you start the game.", {"4 (normal)", "1 (easiest)", "2", "3", "5", "6", "7", "8 (hardest)"}},
	{"lives", 0, recomp::layout::kGame, "Lives", "How many lives each credit gives. Takes effect with your next new game.", {"3 (normal)", "1", "2", "4", "5", "6", "7", "8", "9"}},
	{"continues", 0, recomp::layout::kGame, "Continues", "Off means a Game Over is really the end." NEXT, {"On", "Off"}},
	{"play_time", 0, recomp::layout::kGame, "Time limit", "How much time the clock gives you. The machines were set to 60." NEXT, {"60 (normal)", "70", "80", "90"}},
	{"coins", 1, recomp::layout::kGame, "Free play", "On needs no coins. Off is like the real machine, so put a coin in first. On a gamepad, choose a button for Coin under Controls.", {"On", "Off"}},
	{"blood", 0, recomp::layout::kGame, "Blood", "The color of the blood. White is how the arcade machine came. Changes right away.", {"Red", "White"}},
	{"demo_sound", 0, recomp::layout::kGame, "Demo sound", "Sound while the title screen and demos play on their own." NEXT, {"On", "Off"}},
	{"show_credits", 0, recomp::layout::kGame, "Show credits", "The number of coins at the bottom of the screen. With Free play on, you don't need it. Changes right away.", {"On", "Off"}},
	{"game_language", 0, recomp::layout::kGame, "Game language", "The language of the text inside the game. Metal Slug 6 only has English and Japanese. Changing it restarts the game from its title, and you'll be asked first.", {"English", "Japanese"}},
	{"fast_forward_speed", 0, recomp::layout::kTraining, SLUG_FAST_SPEED, SLUG_FAST_SPEED_WORDS, {"As fast as it goes", "2x", "3x", "4x", "6x", "8x"}},
	{"fast_forward_sound", 0, recomp::layout::kTraining, SLUG_FAST_SOUND, SLUG_FAST_SOUND_WORDS, {}},
	{"screen_flashes", 0, slug::kPicture, "Screen flashes", "The white flashes that fill the screen, for example when you choose your soldier. Turn them off if they bother your eyes. Smaller flashes, like the ones on enemies you hit, stay.", {"On", "Off"}},
	{"boss_health", 0, slug::kPicture, "Boss health bar", "Shows how much health a boss has left, at the top of the screen.", {"Off", "On"}},
	{"resume_countdown", 0, recomp::layout::kGame, "Countdown after the menu", "Gives you a countdown to get ready when you close the menu.", {"Off", "1 second", "2 seconds", "3 seconds", "4 seconds", "5 seconds"}},
	{"rapid_fire", 0, slug::kControls, "Rapid fire", "Hold the shoot button to keep firing.", {"Off", "On"}},
	{"late_reading", 0, slug::kControls, SLUG_LATER, "Reads your buttons as late as it can before each picture, which cuts some of the input lag (also called late reading). It takes almost no "
                                                             "extra power. The game itself plays exactly the same. Turns 60fps off.", {"Off", "On"}},
	{"early_frame", 0, slug::kControls, SLUG_EARLY, "Cuts some of the input lag (also called early frame). The next frame starts the moment you press or let go of a button, instead of up to a frame later. The game's speed stays the same. It does nothing while Rapid fire is on. Turns 60fps off.", {"Off", "On"}},
	{"pause_unfocused", 1, slug::kSystem, "Pause when you switch away", "Stops the game and its sound while you're in another window. It goes on when you come back.", {"On", "Off"}},
	{"autosave", 1, slug::kSystem, "Autosave", "Saves by itself at the start of each mission. It never touches your own saves. Load it from the launcher's Saves page.", {"On", "Off"}},
	{"esc_quits", 0, slug::kSystem, "Esc closes the game", "Esc closes the game right away instead of opening the menu, like in MAME. F1 still opens the menu.", {"Off", "On"}},
	{"input_display", 0, recomp::layout::kTraining, "Input display", "Shows the stick and the buttons you're pressing in the corner of the picture.", {}},
	{"hit_boxes", 0, "Hit boxes", "Show hit boxes", "Draws boxes over the picture that show what can hit what, using the game's own numbers. You can change the color of each kind below, or hide it.", {}},
	{"hit_box_ship", 0, "Hit boxes", "Player", "Where you and your vehicle can be hit.", {"Yellow", "Red", "Pink", "Orange", "Green", "Cyan", "Blue", "Purple", "White", "Hidden"}},
	{"hit_box_bullet", 0, "Hit boxes", "Enemy attacks", "Enemy shots, explosions and blades, while they can hurt you.", {"Red", "Yellow", "Pink", "Orange", "Green", "Cyan", "Blue", "Purple", "White", "Hidden"}},
	{"hit_box_body", 0, "Hit boxes", "Enemies", "Enemies and anything else you can shoot.", {"Pink", "Yellow", "Red", "Orange", "Green", "Cyan", "Blue", "Purple", "White", "Hidden"}},
	{"hit_box_shot", 0, "Hit boxes", "Player attacks", "Your shots, grenades, explosions and knife.", {"Cyan", "Yellow", "Red", "Pink", "Orange", "Green", "Blue", "Purple", "White", "Hidden"}},
	{"hit_box_pickup", 0, "Hit boxes", "Pickups", "Where you can pick an item up.", {"Orange", "Yellow", "Red", "Pink", "Green", "Cyan", "Blue", "Purple", "White", "Hidden"}},
	{"practice_point", 0, recomp::layout::kTraining, "Practice point", "Marks a moment you can go back to as often as you like. Set it with the \\ key or the left trigger. Go back with Backspace or by clicking the left stick. Replay (the ] key, or click the right stick) shows your last try and hands you the controls when it ends.", {}},
	{"rewind", 0, recomp::layout::kTraining, "Rewind", "Hold R or the left trigger to run the game backwards, up to 90 seconds. Let go and you play on from there. If the practice point is on too, the left trigger rewinds and the \\ key sets the point.", {}},
	{"rewind_countdown", 0, recomp::layout::kTraining, "Countdown after rewind", "Gives you a countdown to get ready when you let go of rewind. Off goes straight back to the game.", {"Off", "1 second", "3 seconds", "5 seconds"}},
	{"fast_forward", 0, recomp::layout::kTraining, "Fast forward", "Hold Tab or the right trigger to speed through a part you want to skip.", {}},
	{"start_mission", 0, recomp::layout::kTraining, SLUG_MISSION, SLUG_MISSION_WORDS, {SLUG_MISSION_OFF, "Mission 2", "Mission 3", "Mission 4", "Mission 5"}},
	{"start_point", 0, recomp::layout::kTraining, SLUG_PART, "Pick where your first mission starts. That can be the beginning, one of its later parts, or its boss. The missions after it start at the beginning. To go there right now, use Start there.", {"Beginning", "Part 2", "Part 3", "Part 4", "Part 5", "Boss"}},
	{"start_weapon", 0, recomp::layout::kCheats, "First weapon", "The weapon you have at the start of every life.", {WEAPONS6}},
	{"infinite_ammo", 0, recomp::layout::kCheats, "Infinite ammo", "Special weapons never run out.", {}},
	{"invincible", 0, recomp::layout::kCheats, "Invincibility", "Nothing can hurt you.", {}},
	{"infinite_health", 0, recomp::layout::kCheats, "Infinite vehicle armor", "Your vehicle never breaks down. Its armor fills back up after every hit.", {}},
	{"infinite_lives", 0, recomp::layout::kCheats, "Infinite lives", "You never run out of lives.", {}},
	{"infinite_bombs", 0, recomp::layout::kCheats, "Infinite grenades", "Grenades never run out.", {}},
	{"infinite_time", 0, recomp::layout::kCheats, "Infinite time", "The clock never runs down.", {}},
	{"keep_last", 0, recomp::layout::kTabCapture, SLUG_CAP_KEEP, SLUG_CAP_KEEP_WORDS, {}},
	{"capture_run", 0, recomp::layout::kTabCapture, SLUG_CAP_SLOT, SLUG_CAP_SLOT_WORDS, {"1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17", "18", "19", "20"}},
	{nullptr, 0, recomp::layout::kDisplay, "Shader", "", {}},	// (shade6.cpp)
	{"fps60", 0, slug::kPicture, "60fps", "Draws an extra picture between every two of the game's own, so everything moves more smoothly. The game itself "
                                                      "doesn't change. It adds 1/60 of a second of input lag, and you may see glitches. Turns the options under Less input lag off.", {"Off", "On"}},
	{"rumble", 0, slug::kControls, "Controller rumble", "Shakes your controller when you fire and when you get hit.", {"Off", "On"}},
	{"mode", 0, recomp::layout::kGame, "Mode", "The mode Pick a mission starts in. Easy gives you a Heavy Machine Gun that never runs out, and other weapons come with twice the ammo. Some enemies also attack less. Easy ends after Mission 4, unless you pick Mission 5. When you start the game yourself, you still choose on its own screen.", {"Hard", "Easy"}},
	{"vsync", 0, slug::kPicture, "V-Sync", "Stops the picture from tearing by waiting for your screen. It adds a little input lag and needs a screen of 60 Hz or more. Changes right away.", {"Off", "On"}},
	{}, {}, {}, {},	// (the Debug page: debugRows)
};
// (the Debug page's four rows have the other games' words: slug_debug.h)
bool debugRows = [] { static const std::vector<recomp::FeatureInfo> d = slugdebug::Rows('6'); for (size_t i = 0; i < d.size(); i++) { Row &r = ROWS[S_DEBUGINFO + i]; r.key = d[i].name.c_str(); r.tab = slugdebug::kPage; r.title = d[i].title.c_str(); r.words = d[i].description.c_str(); } return true; }();
int makersCommand = -1;
int now[S_COUNT], held6[S_COUNT]; bool holds[S_COUNT]; bool given[S_COUNT], ready;
recomp::Menu menu; recomp::MenuRepeat again; bool fresh;

int preset() { return slug_preset60_of(now[S_SHAPE], now[S_AREA], now[S_SHAPE] == 2, now[S_STRETCH], now[S_FPS60]); }	// (6 has one speed: the Arcade one in 4:3)
recomp::MenuConfig mc;
// Score attack: what could change a run stands still in the menu and shows what the run really has. The player's own choices stay as they are in now[] and in the file.
// Shape and preset too: in 6 they start the game again. -1: free
bool running;
int run6(int i) {
	if (!running) return -1;
	if (slugattack::Timed()) switch (i) { case S_DIFFICULTY: case S_LIVES: case S_TIME: case S_CONTINUE: case S_BLOOD: return set6(i); }	// (a Speedrun: the player's own)
	switch (i) {
	case S_DIFFICULTY: case S_LIVES: case S_TIME: case S_START: case S_POINT: case S_REWIND: case S_FAST: case S_INVINCIBLE: case S_AMMO: case S_BOMBS: case S_INFLIVES: case S_CLOCK: case S_MODE: case S_WHERE: case S_FIRST: case S_ARMOR: case S_BOXES: case S_DEBUGINFO: case S_DEBUGGROUND: case S_DEBUGKILL: case S_DEBUGMENU: return 0;	// (the arcade's 4, 3 and 60, Hard; no tools)
	case S_CONTINUE: case S_BLOOD: return 1;	// (Off, White)
	case S_PRESET: case S_SHAPE: case S_AREA: case S_COINS: return set6(i);
	}
	return -1;
}
#ifdef MODE_LOCK
int (*lockOthers)(const std::string &, const std::string &);
int lock6(const std::string &page, const std::string &title) { return running && title == "Mode" ? 0 : lockOthers ? lockOthers(page, title) : -1; }	// (6's own row: Hard)
#endif
void configure() {
#ifdef MODE_LOCK
	if (recomp::MenuLock != lock6) lockOthers = recomp::MenuLock, recomp::MenuLock = lock6;
#endif
	mc = {};
	PHONE(recomp::i18n::SetLanguage(recomp::i18n::Resolve("", recomp::i18n::FromEnvironment()));)
	for (const Row &r : ROWS) mc.features.push_back({r.tab, r.title, r.words, r.choices});
	mc.features[S_SHADER].description = shade6words(); mc.features[S_SHADER].choices = shade6names();
	mc.value = [](size_t i) { const int r = run6((int)i); return r >= 0 ? r : set6((int)i); };
	mc.setValue = [](size_t i, int v) { if (run6((int)i) < 0) set6put((int)i, v); };
	mc.defaultValue = [](size_t i) { return set6default((int)i); };
	mc.offered = [](size_t i, int choice) { return !(i == S_PRESET && choice == 4); };	// (Custom is what other choices make)
	mc.confirmName = "Enter or A"; mc.closeName = "Esc"; mc.tabsName = "Q/E or LB/RB"; mc.backName = "Backspace or B";
	mc.slots = 99;
	mc.slotInfo = [](int slot) { recomp::MenuSlotInfo i; if (slot6info) { const Slot6 s = slot6info(slot); i.used = s.used; i.when = s.when; } return i; };
	mc.commands.push_back({slug::kControls, "Set up buttons", "Shows a picture of the controls. Press the button you want for each one as it lights up, then try them out. Start keeps them. The launcher's Controllers page has the same buttons."});
	mc.commands.push_back({slug::kControls, "Reset buttons", "Puts every key and gamepad button back to the default, for both players. Press it twice."});
	mc.commands.push_back({recomp::layout::kTabCapture, SLUG_CAP_VIDEO, SLUG_CAP_VIDEO_WORDS});
	mc.commands.push_back({recomp::layout::kTabCapture, SLUG_CAP_LAST, SLUG_CAP_LAST_WORDS});
	mc.commands.push_back({recomp::layout::kTabCapture, SLUG_CAP_SHOT, SLUG_CAP_SHOT_WORDS});
	mc.commands.push_back({recomp::layout::kTabCapture, SLUG_CAP_RUN, "Remembers every button you press, so the game can play the same run back exactly. Choose this again to stop. Loading a save, a reset, going back to a practice point or changing a cheat also ends it. Key: F8."});
	mc.commands.push_back({recomp::layout::kTabCapture, SLUG_CAP_PLAY, SLUG_CAP_PLAY_WORDS});
	mc.commands.push_back({recomp::layout::kTabCapture, SLUG_CAP_FOLDER, SLUG_CAP_FOLDER_WORDS});
	mc.commands.push_back({recomp::layout::kTraining, "Frame advance", "Lets you study the game one picture at a time. This pauses it. Then O goes on to the next picture, and P plays on, unless you changed those hotkeys."});
	mc.commands.push_back({recomp::layout::kTraining, SLUG_START, SLUG_START_WORDS});
	mc.commands.push_back({recomp::layout::kGame, "Score attack", "Get the highest score you can on one credit. For one player, from Mission 1, with the arcade's difficulty and 3 lives. "
			"No continues or cheats. Your best scores are kept. This leaves the game you're in."});
	mc.commands.push_back({recomp::layout::kGame, SLUG_RUN_TITLE, SLUG_RUN_WORDS});
	mc.commands.push_back({SLUG_RUSH_TITLE, SLUG_RUSH_ALL, SLUG_RUSH_WORDS});
	for (const std::string &boss : slugboss::BossNames(slugboss::kSix)) mc.commands.push_back({SLUG_RUSH_TITLE, boss, SLUG_RUSH_ONE_WORDS});
	makersCommand = (int)mc.commands.size(); mc.commands.push_back({slugdebug::kPage, slugdebug::kOpen, slugdebug::kOpenWords});
	for (auto &c : mc.commands) if (const size_t at = c.description.find("three times"); at != std::string::npos) c.description.replace(at, 11, "twice");	// (this board's pixels are smaller)
	recomp::layout::Rows rows;
	rows.actions = {recomp::MenuRow(recomp::MenuRow::Action, M_COIN, recomp::layout::kInsertCoin, "A coin into slot 1."),
			recomp::MenuRow(recomp::MenuRow::Action, M_TEST, recomp::layout::kTestMenu, "GunRun's settings override the ones in here, like Difficulty and Lives. Opens the game's own test menu, with its settings, tests and play records.")};
	rows.resetDescription = "Restarts the game, as if you'd turned the machine off and on.";
	shade6pages(mc);
	mc.pages.push_back({SLUG_RUSH_TITLE, recomp::layout::kGame, SLUG_RUSH_PAGE_WORDS, false});
	mc.pages.push_back({"Hit boxes", recomp::layout::kTraining, "Boxes over the picture that show what can hit what. You can turn each kind on or off and change its color.", false});
	mc.pages.push_back({slugdebug::kPage, recomp::layout::kTraining, slugdebug::kPageWords, false});
	recomp::layout::Tabbed(mc, rows);
	slug::Tabs(mc);
	slug::Tidy(mc);
	shade6rows(mc, menu, S_SHADER);
	shade6refresh(mc, true);
	PHONE(phone6::Rows(mc);)
	menu.Configure(mc); menu.SetCompact(slug_crt_on());	// (on a CRT large letters and no thin lines)
}
int answer(const recomp::Menu::Chosen &c) {
	using K = recomp::Menu::Chosen::Kind;
	if (c.kind == K::Command && shade6command(c.id)) return M_NONE;
	switch (c.kind) {
	case K::Save: return M_SAVE; case K::Load: return M_LOAD; case K::Quit: return M_QUIT; case K::Reset: return M_RESET; case K::Action: return c.id;
	case K::Command: return c.id == makersCommand ? (int)M_MAKERS : c.id < 2 ? M_BUTTONS + c.id : c.id < 8 ? M_VIDEO + c.id - 2 : c.id == 8 ? M_ADVANCE : c.id == 9 ? M_BEGIN : c.id == 10 ? M_ATTACK : c.id == 11 ? M_SPEEDRUN : M_BOSSRUSH + c.id - 12;
	case K::ResetOptions: for (int i = 1; i < S_COUNT; i++) if (run6(i) < 0) set6put(i, set6default(i)); shade6reset(); return M_NONE;
	default: return menu.IsOpen() ? M_NONE : M_CLOSED;
	}
}
int first(int w) { static const bool launcher = PHONE(true ||) getenv("SLUG_RESTART"); return launcher && (w == S_SHAPE || w == S_PRESET || w == S_AREA || w == S_PAUSE || w == S_AUTOSAVE || w == S_COINS) ? 0 : ROWS[w].first; }	// (by the launcher: Modern; alone: as it always was)
struct Init { Init() { for (int i = 0; i < S_COUNT; i++) now[i] = first(i); if (PHONE(true ||) getenv("SLUG_RESTART")) given[S_SHAPE] = given[S_AREA] = given[S_COINS] = given[S_LANG] = true; } } init;
}

Slot6 (*slot6info)(int) = nullptr;
int set6(int w) { return w == S_PRESET ? preset() : holds[w] ? held6[w] : now[w]; }
void set6hold(int w, int v) { holds[w] = v >= 0; held6[w] = v; }
std::vector<std::string> (*run6labels)() = nullptr;
bool set6given(int w) { return given[w]; }
int set6default(int w) { return first(w); }
// the wide shape that fits the screen (as the launcher's style_shape)
static int screen6() { const SDL_DisplayMode *m = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay()); return m && m->w * 100 <= m->h * 168 ? 1 : 0; }
void set6put(int w, int v) {
	if (w == S_PRESET) { if (v > 3) return; if (v == 3) set6put(S_SHAPE, 2); else if (now[S_SHAPE] == 2) set6put(S_SHAPE, screen6()); if (v < 3) set6put(S_AREA, v == 2); set6put(S_STRETCH, 0); set6put(S_FPS60, v == 1); return; }
	now[w] = v; given[w] = true;
	// 60fps or the input lag option, never both, as in the other games (lag/src/slug_either.h): the one turned on turns the other off, in the file too
	const auto off = [](int o) { if (now[o]) now[o] = 0, given[o] = true; };
	if (v && w == S_FPS60) off(S_LATE), off(S_EARLY); if (v && (w == S_LATE || w == S_EARLY)) off(S_FPS60);
	if (v && w == S_STRETCH) off(S_INTEGER); if (v && w == S_INTEGER) off(S_STRETCH);
}
static std::string trim(std::string t) { std::string o; for (char c : t) if (c != ' ' && c != '\t' && c != '\r' && c != '\n') o += c; return o; }
void set6read(const std::string &file) {
	std::ifstream f(file); bool in = false;
	for (std::string l; std::getline(f, l);) {
		l = trim(l); if (!l.empty() && l[0] == '[') { in = l == "[features]"; continue; }
		const size_t q = l.find('='); if (!in || q == std::string::npos) continue;
		for (int i = 1; i < S_COUNT; i++) if (ROWS[i].key && l.substr(0, q) == ROWS[i].key) {
			const std::string w = l.substr(q + 1); const int v = w == "true" ? 1 : w == "false" ? 0 : atoi(w.c_str()), n = ROWS[i].choices.empty() ? 2 : (int)ROWS[i].choices.size();
			if (v >= 0 && v < n) now[i] = v, given[i] = true;
		}
	}
	if (now[S_FPS60] && (now[S_LATE] || now[S_EARLY])) now[S_FPS60] = 0, given[S_FPS60] = true;	// (both on in the file: 60fps is off, as in the others)
	if (now[S_STRETCH] && now[S_INTEGER]) now[S_INTEGER] = 0, given[S_INTEGER] = true;
}
bool set6write(const std::string &file) {
	std::vector<std::string> out; bool in = false, seen = false, had = false, done[S_COUNT] = {};
	auto rest = [&] { for (int i = 1; i < S_COUNT; i++) if (ROWS[i].key && given[i] && !done[i]) out.push_back(std::string(ROWS[i].key) + " = " + std::to_string(now[i])), done[i] = true; };
	{ std::ifstream f(file);
	for (std::string l; std::getline(f, l);) {
		had = true; if (!l.empty() && l.back() == '\r') l.pop_back();
		const std::string t = trim(l);
		if (!t.empty() && t[0] == '[') { if (in) rest(); in = t == "[features]"; seen |= in; }
		else if (const size_t q = t.find('='); in && q != std::string::npos)
			for (int i = 1; i < S_COUNT; i++) if (ROWS[i].key && given[i] && t.substr(0, q) == ROWS[i].key) l = std::string(ROWS[i].key) + " = " + std::to_string(now[i]), done[i] = true;
		out.push_back(l);
	} }
	if (!seen) out.push_back("[features]"), in = true;
	if (in) rest();
	(void)had;
	const std::string part = file + ".part";
	{ std::ofstream f(part, std::ios::binary); for (auto &l : out) f << l << "\n"; if (!f) return false; }
	std::remove(file.c_str());
	return std::rename(part.c_str(), file.c_str()) == 0;
}
void menu6list() {
	std::vector<recomp::FeatureInfo> all;
	for (const Row &r : ROWS) if (r.key) all.push_back({r.key, r.tab, r.title, r.words, 0, r.choices});
	fputs(recomp::FeatureListText(slug::TrainingRows(all)).c_str(), stdout);
}
void menu6run(bool on) { running = on; }
void menu6open(int slot) { if (!ready) configure(), ready = true; else shade6refresh(mc, true); if (run6labels) mc.features[S_RUN].choices = run6labels(); menu.Configure(mc); menu.SetSlot(slot); menu.Open(); menu.ForgetSlots(); again = {}; fresh = true; }
bool menu6isOpen() { return menu.IsOpen(); }
int menu6held(unsigned held) { const unsigned p = again.Step(held); if (fresh) { fresh = false; return M_NONE; } return p ? answer(menu.Buttons(p)) : M_NONE; }
int menu6rest(unsigned held) { again.Step(held); fresh = false; return M_NONE; }
int menu6mouse(int what, float x, float y) { return answer(menu.Mouse((recomp::MenuMouse)what, x, y)); }
void menu6ask(bool language) { if (!menu.IsOpen()) menu.Open(); if (language) recomp::SlugAsk(SLUG_LANGUAGE_TITLE, SLUG_LANGUAGE_ASK); else recomp::SlugAsk("CHANGE PLAY AREA?", "Your saves won't carry over to the other play area, and the game will restart. Your place here is kept for when you switch back."); }
int menu6answer() { return recomp::SlugAnswer(); }
bool menu6asks() { return recomp::SlugAsking(); }
int menu6slot() { return menu.Slot(); }
void menu6note(const char *t, bool saved) { menu.Note(t); if (saved) menu.ForgetSlots(); }
void menu6pad(bool pad) { recomp::MenuUsesPad(pad, buttons6select(0, !set6(S_COINS))); }
bool menu6fine() { const std::string p = recomp::SlugPage(); return p == "Shader list" || p == "Choose a shader" || p == "Shader settings"; }
void menu6draw(uint32_t *px, int w, int h) { if (shade6stale()) shade6refresh(mc, false), menu.Configure(mc); shade6draw(menu, px, w, h); }
