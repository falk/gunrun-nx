// Score attack in all six games: the run, its table of best scores and the box at its end. The rules are neogecomp's
// (runtime/runngun.cpp, OnBeforeFrame and OnAfterFrame: one player, one credit, the first mission, no cheats); the place
// in the game's own words where a run is over, the table and the box are here. Used by 1, 2 and X (slug_training.cpp,
// slug_nc.cpp) and by 3, 4 and 5 (main345.cpp).
#pragma once
#ifdef __cplusplus
#include "slug_boss.h"
#include "slug_timer.h"
#include <cstdint>
#include <string>
#define SLUG_RUN_TITLE "Speedrun"
#define SLUG_RUN_WORDS                                                                                                 \
    "Play the whole game against the clock. For one player, from Mission 1. The time starts when you land and stops "  \
    "with the last hit on the last boss. No saves, rewind, fast forward, cheats or training. This leaves the game "    \
    "you're in."
#define SLUG_RUSH_TITLE "Boss Rush"
#define SLUG_RUSH_WORDS                                                                                                \
    "Fight the boss of every mission against the clock, one after the other. For one player, from the boss of "        \
    "Mission 1. The time only runs during the fights. No saves, rewind, fast forward, cheats or training. This "       \
    "leaves the game you're in."
#define SLUG_RUSH_ALL "All bosses"
#define SLUG_RUSH_ONE_WORDS                                                                                            \
    "Fight this boss alone against the clock. For one player. The time only runs during the fight. No saves, rewind, " \
    "fast forward, cheats or training. This leaves the game you're in."
#define SLUG_RUSH_PAGE_WORDS "Fight the boss of every mission against the clock, or just one of them."
namespace port { class Hud; }
namespace slugattack {
enum Kind { kScoreRun, kSpeedrun, kBossRush };
// Where a run's kind is an int, kBossRush + 1 is the boss of Mission 1 alone, and so on

// ---- the kit's (runngun.cpp) ----
void Begin(const std::string &folder, int kind = kScoreRun, const std::string &boss = ""); // the board is made anew for a run (`folder`: the table's, without the launcher). boss: the name of the one alone
// A frame of it was played. player1: the system's word (1 playing, 2 at the CONTINUE count, 3 out: also all through the
// ending of 2 and X); mode: the system's (2 a game, 1 the title and the demos); fast: the 200% processor
bool Step(int player1, int mode, bool game, uint32_t score, bool fast);
void Leave();                                   // the player went away (Reset, quitting, a new game): the score so far counts
void Time(uint64_t frame, const slugtimer::Look &look, double rate); // a frame of a Speedrun was played (nothing in the others)
void Fights(uint64_t frame, const slugtimer::Look &look, const slugboss::Look &boss, int mission, int missions, double rate); // ... of a Boss Rush. mission: from 1
void Rules(const std::string &level, const std::string &lives); // of a Speedrun, for its box
void Soldier(const char *name);                  // the one the select is on
void Say(const std::string &words);
std::string Readout();
// ---- the players' ----
// The table is one for the game, slug_attack_table.h; the go-between says where (SLUG_ATTACK_TABLE) and what the game is played as
// (SLUG_ATTACK_KIND: "area=full shape=16:9 machine=arcade version=turbo")
void Used(bool rapidFire, bool vulcanFix);      // on now: every frame, or whenever
bool Asked();                                   // the launcher's --start attack (SLUG_START), and no save to be loaded
bool Timed();                                   // on, and a Speedrun or Boss Rush
bool Rush();                                    // on, and a Boss Rush
int Only();                                     // ... against one boss: his mission, from 1 (0: all)
int Which();                                    // the kind of the run that is on, or of the last one
bool BossBar(bool wanted);                      // the boss health bar is shown: as the player has it, in a Boss Rush always
std::string Clock();                            // its time, always on the screen
uint32_t ClockColor();                          // white while it runs, amber once it stands
bool On();                                      // from the start to the answer at the end: no tools, cheats or autosave
bool Playing();                                 // on, and not yet over
bool Over();                                    // the box is open
void Drop();                                    // a save was loaded: this attempt is gone and counts for nothing
std::string Said();                             // words for the player, once
struct Hold { bool others, start, all; };
Hold Held();                                    // what the game may not have now: player 2 and the coins; Start; anything
enum { kUp = 1, kDown = 2, kLeft = 4, kRight = 8, kYes = 16 };
enum Answer { kNothing, kAgain, kTitle };
Answer Buttons(uint32_t held);                  // while Over(): what is held now, every frame
void Draw(port::Hud &hud);
// The difficulty, lives and time of a run are the arcade's (4, 3, 60). The board reads them as it starts, so a game that
// was started with others is started again by the launcher's go-between: with these for a run (78), with the player's own
// afterwards, from the title (79). 0: this board will do
int RestartToBegin();
int RestartToTitle();
}
extern "C" {
#endif
int slug_attack_on(void);
void slug_attack_rapid(void); /* (Rapid fire is on) */
#ifdef __cplusplus
}
#endif
