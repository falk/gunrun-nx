// Score attack: one credit, one player, from Mission 1, no cheats. The run, the table and the box are the shared module
// (../attack); this file reads the game for it. The setting score_attack (launcher or menu) asks for a run at the start.
// Speedrun (the setting speedrun): the same run against the clock, with the player's own difficulty, lives and continues.
#pragma once
#include <cstdint>
#include <functional>
#include <string>

#include "../attack/slug_boss.h"

namespace rex::ui { class ImGuiDrawer; }

namespace metalslugxx {
void StartAttack(std::function<void(std::function<void()>)> ui, rex::ui::ImGuiDrawer* drawer);
void EndAttack();                          // the window's thread, at the end
slugboss::Look BossNow();                  // what the health bar shows
void AttackStep(const uint8_t* guest);     // the game's thread, before every picture
void AttackLeft();                         // the game goes back to its main menu: a run that was played is over
bool AttackOn();                           // a run was asked for and is not over: no cheats, full speed, Mission 1
bool AttackTimed();                        // ... and is a Speedrun or Boss Rush
bool AttackRush();                         // ... and is a Boss Rush
int AttackOnly();                          // ... against one boss: his mission, from 1 (0: all)
std::string AttackClock(uint32_t& colour);  // its time, for the window's thread
bool AttackBox();                          // the box at the end is open
void AttackDraw(uint32_t* pixels, int width, int height);
int AttackButtons(uint32_t held);          // 1 up 2 down 4 left 8 right 16 yes; 1 = play again, 2 = back to the title
}  // namespace metalslugxx
