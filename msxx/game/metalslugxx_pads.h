// The player's own buttons, as the launcher's Controllers page and "Set up buttons" keep them for all the games: up, down, left,
// right, b1 shoot, b2 jump, b3 grenade, and this game's own: b4 special action, b5 change weapon, b6 throw weapon, b7 special /
// frontal attack, b8 special melee attack; start, coin (Back). In options.txt: pad1, pad2 (only when they aren't the usual ones)
// and key1, key2 (only when changed in the game: the launcher takes them over), "up:dpup,b1:x,...", in SDL's words (the comma's
// key is Comma). The game's own Controls page is grey and stands at its default (metalslugxx_xbox.cpp).
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace metalslugxx {
// The place of an Xbox button's action (its usual one: the game's own menus always go by these)
constexpr int kMoveX = 4, kMoveA = 5, kMoveB = 6, kMoveY = 7, kMoveStart = 12;
std::string KeyName(int player, int action);                        // the key as metalslugxx.ini has it; "" = none
constexpr const char* kPadLines[] = {"pad1", "pad2", "key1", "key2"};
void ReadPads(const std::map<std::string, std::string>& options);   // before the game starts
bool ButtonsAgain(std::map<std::string, std::string>& options);  // the window is in front again: what the launcher changed meanwhile counts
bool SetupChanged();  // whether the last "Set up buttons" changed any
void StartPads();                                                   // once the game's memory exists
void PadsRaw(bool raw);                                             // our own menu is open: buttons as they are on the pad
// Start and Back (Select) together, or Guide, as they are on the pad, whatever they were chosen for: opens and closes our menu
bool PadsChord();
bool PadsSelect();                                                  // Select alone does it too
bool PadsStartOrBack();                                             // any of the three is still held
void SetupButtons();
bool SetupOpen();
bool SetupStep(std::map<std::string, std::string>& options);        // at every picture while open; false = it closed (options are up to date)
void SetupMouse(bool click, bool right, float x, float y);          // in the picture's own places
void SetupDraw(std::vector<uint32_t>& pixels, int width, int height);
void ResetButtons(std::map<std::string, std::string>& options);
}  // namespace metalslugxx
