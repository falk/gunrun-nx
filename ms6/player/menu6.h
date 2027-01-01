// The in-game menu of 3, 4 and 5 (recomp-common/menu.cpp, the launcher's look) for 6: same tabs, names and words. Settings by the names of the
// launcher's settings.ini; a number is the place in a row's choices.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
enum Set6 { S_PRESET, S_SHAPE, S_AREA, S_STRETCH, S_BARS, S_BRIGHT, S_FULL, S_INTEGER, S_FPS, S_LAGREAD, S_OPACITY, S_VOLUME, S_MUSICVOL, S_FXVOL, S_MUTE, S_MUSIC, S_DIFFICULTY, S_LIVES, S_CONTINUE, S_TIME, S_COINS, S_BLOOD, S_DEMO, S_CREDITS, S_LANG,
	S_FASTSPEED, S_FASTSOUND,
	S_FLASHES, S_BOSS,
	S_COUNTDOWN, S_RAPID, S_LATE, S_EARLY, S_PAUSE, S_AUTOSAVE, S_ESC, S_INPUTS, S_BOXES, S_BOX_PLAYER, S_BOX_HARM, S_BOX_ENEMY, S_BOX_SHOT, S_BOX_ITEM, S_POINT, S_REWIND, S_REWINDWAIT, S_FAST, S_START, S_WHERE, S_FIRST, S_AMMO, S_INVINCIBLE, S_ARMOR, S_INFLIVES, S_BOMBS, S_CLOCK, S_KEEP, S_RUN, S_SHADER, S_FPS60, S_RUMBLE, S_MODE, S_VSYNC, S_DEBUGINFO, S_DEBUGGROUND, S_DEBUGKILL, S_DEBUGMENU, S_COUNT };
enum { M_NONE, M_CLOSED, M_SAVE, M_LOAD, M_RESET, M_QUIT, M_COIN, M_TEST, M_ADVANCE, M_BUTTONS, M_BUTTONS_RESET, M_VIDEO, M_LAST, M_SHOT, M_RUN, M_PLAY, M_FOLDER, M_ATTACK, M_BEGIN, M_LANG, M_SPEEDRUN, M_MAKERS, M_BOSSRUSH };	// (M_BOSSRUSH + 1 on: against the boss of Mission 1, 2 ... alone)
int set6(int which);			// now
bool set6given(int which);		// chosen by the player (else the game's own stays)
void set6put(int which, int value);
int set6default(int which);
void set6hold(int which, int value);	// a recorded run plays: this value counts, the player's own stays in the file (-1: his again)
void set6read(const std::string &file);
bool set6write(const std::string &file);	// only our lines in [features]; everything else in the file stays
struct Slot6 { bool used; std::string when; };
extern Slot6 (*slot6info)(int slot);
extern std::vector<std::string> (*run6labels)();	// the runs, one line each
void menu6list();	// the rows of Training and Cheats for the launcher, to stdout
void menu6run(bool on);	// (Score attack is on)
void menu6open(int slot);
bool menu6isOpen();
int menu6rest(unsigned held);	// the same while the buttons' panel has them
int menu6held(unsigned held);	// once a sixtieth, what is down (recomp::kMenu... bits); returns M_...
int menu6mouse(int what, float x, float y);
void menu6ask(bool language = false);	// the play area's question, or the language's
int menu6answer();		// once: 1 continue, 2 cancel
int menu6slot();
void menu6note(const char *text, bool saved);
void menu6pad(bool pad);
bool menu6fine();	// one of the shader pages is open: the picture beside it
bool menu6asks();	// a question stands over it
void menu6draw(uint32_t *pixels, int width, int height);
