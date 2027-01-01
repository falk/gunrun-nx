// SPDX-License-Identifier: GPL-3.0-only
// GunRun for Android: the in-game menu of the other games (shared/look/recomp-common/menu.cpp) for Metal Slug 6, with
// what the small player of ms6android.cpp has. The PC's player has a longer one of its own (player/menu6.cpp); the rows
// that are in both have the same words there.
#pragma once
#include <cstdint>
#include <string>

namespace ms6menu {

// Kept by name in the saves' folder. Each value is the place of the choice in its row, 0 what it is at first
enum Setting {
	kDifficulty,
	kLives,
	kSmooth,
	kVolume,
	kInvincible,
	kAmmunition,
	kArmor,
	kEndlessLives,
	kGrenades,
	kNoClock,
	kSettings
};

enum Answer { kNothing, kClosed, kSave, kLoad, kReset, kQuit, kCoin };

// What recomp::Menu::Buttons takes
enum Held : unsigned {
	kUp = 1,
	kDown = 2,
	kLeft = 4,
	kRight = 8,
	kConfirm = 16,
	kBack = 32,
	kTabBefore = 64,
	kTabAfter = 128,
	kDefault = 256
};

int value(Setting setting);
void set(Setting setting, int choice);
void read(const std::string &file);
void write(const std::string &file);

void open(int slot, std::string (*slot_file)(int));
Answer buttons(unsigned held);
int mouse(int what, float x, float y);  // An Answer, for slug_finger
int slot();
void note(const char *text);
void saved();
void draw(uint32_t *pixels, int width, int height);

}  // namespace ms6menu
