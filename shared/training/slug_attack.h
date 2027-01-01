// Score attack in all six games: the run, its table of best scores and the box at its end. The rules are neogecomp's
// (runtime/runngun.cpp, OnBeforeFrame and OnAfterFrame: one player, one credit, the first mission, no cheats); the
// place in the game's own words where a run is over, the table and the box are here. Used by 1, 2 and X
// (slug_training.cpp, slug_nc.cpp) and by 3, 4 and 5 (games345/main.cpp).
//
// Speedrun is the same run against the clock (slug_timer.h) instead of for the score: with the player's own difficulty,
// lives and speed, and continues are allowed and counted. Boss Rush is a Speedrun of the missions' bosses alone.
#pragma once
#ifdef __cplusplus
#include "../slug_boss.h"
#include "../slug_timer.h"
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

namespace port {
class Hud;
}

namespace slugattack {
// In the order of their rows in the menu. (Where only `true` is said, it is a Speedrun)
enum Kind { kScoreRun, kSpeedrun, kBossRush };
// Where a run's kind is an int, kBossRush + 1 is the boss of Mission 1 alone, and so on

// ---- the kit's (runngun.cpp) ----
// The board is made anew for a run (`folder`: the table's, without the launcher). boss: the name of the one alone
void Begin(const std::string &folder, int kind = kScoreRun, const std::string &boss = "");
// A frame of it was played. player1: the system's word (1 playing, 2 at the CONTINUE count, 3 out: also all through the
// ending of 2 and X); mode: the system's (2 a game, 1 the title and the demos); fast: the 200% processor
bool Step(int player1, int mode, bool game, uint32_t score, bool fast);
// The player went away (Reset, quitting, a new game): the score so far counts
void Leave();
// A frame of a Speedrun was played. Does nothing in the others
void Time(uint64_t frame, const slugtimer::Look &look, double rate);
// A frame of a Boss Rush was played, the same way. mission: the one it is in, from 1, of `missions`
void Fights(uint64_t frame, const slugtimer::Look &look, const slugboss::Look &boss, int mission, int missions,
    double rate);
// The difficulty and lives of a Speedrun or Boss Rush, for its box. (1 to 5: from the go-between, SLUG_RUN_LEVEL and SLUG_RUN_LIVES)
void Rules(const std::string &level, const std::string &lives);
void Soldier(const char *name); // The one the select is on
void Say(const std::string &words);
std::string Readout();
// ---- the players' ----
// The table is one for the game, slug_attack_table.h; the go-between says where (SLUG_ATTACK_TABLE) and what the game
// is played as (SLUG_ATTACK_KIND: "area=full shape=16:9 machine=arcade version=turbo")
void Used(bool rapidFire, bool vulcanFix); // On now: every frame, or whenever
bool Asked();                              // The launcher's --start attack, speedrun or bossrush (SLUG_START), and no save
bool AskedTimed();                         // ... one of the last two
int AskedKind();                           // ... which one (-1: none)
bool On();                                 // From the start to the answer at the end: no tools, cheats or autosave
bool Playing();                            // On, and not yet over
bool Over();                               // The box is open
void Drop();                               // A save was loaded: this attempt is gone and counts for nothing
std::string Said();                        // words for the player, once
int Which();                               // The kind of the run that is On, or of the last one
bool Timed();                              // On, and against the clock: a Speedrun or Boss Rush
bool Rush();                               // On, and a Boss Rush
int Only();                                // ... against one boss: his mission, from 1 (0: all)
bool BossBar(bool wanted);                 // The boss health bar is shown: as the player has it, in a Boss Rush always
std::string Clock();                       // The time: always on the screen while it is On
uint32_t ClockColor();                     // White, and amber once it stands for good
const char *NotHere();                     // "NOT IN SCORE ATTACK", or in the others
const char *NoCheats();                    // "CHEATS ARE OFF IN ..."

struct Hold {
    bool others, coins, start, all;
};

// Player 2's Start is held or not, before it is taken away: a Speedrun or Boss Rush says why nothing comes of it
void Second(bool start);

// What the game may not have now: player 2; the coins; Start; anything
Hold Held();

enum { kUp = 1, kDown = 2, kLeft = 4, kRight = 8, kYes = 16 };

enum Answer { kNothing, kAgain, kTitle };

Answer Buttons(uint32_t held); // While Over(): what is held now, every frame
void Draw(port::Hud &hud);
// The difficulty, lives and time of a run are the arcade's (4, 3, 60). The board reads them as it starts, so a game
// that was started with others is started again by the launcher's go-between: with these for a run (78), with the
// player's own afterwards, from the title (79), for a Speedrun (80) or for a Boss Rush (81; 82 on: one
// boss). 0: this board will do
int RestartToBegin(int kind = kScoreRun);
int RestartToTitle();
} // namespace slugattack

extern "C" {
#endif
int slug_attack_on(void);
const char *slug_attack_not_here(void);
void slug_attack_rapid(void); /* Rapid fire is on */
#ifdef __cplusplus
}
#endif
