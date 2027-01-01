// SPDX-License-Identifier: GPL-3.0-only
// (what it is: ms6menu.h)
#include "ms6menu.h"

#include "i18n.h"
#include "menu.h"
#include "menu_layout.h"
#include "slug_phone.h"
#include "slug_tabs.h"
#include "state_slots.h"

#include <fstream>
#include <vector>

namespace ms6menu {
namespace {

struct Row {
	const char *key;
	int first;
	const char *tab;
	const char *title;
	const char *words;
	std::vector<std::string> choices;
};

// In the order of Setting
const Row kRows[] = {
	{"difficulty", 0, recomp::layout::kGame, "Difficulty", "Takes effect with your next new game.",
			{"4 (normal)", "1 (easiest)", "2", "3", "5", "6", "7", "8 (hardest)"}},
	{"lives", 0, recomp::layout::kGame, "Lives",
			"How many lives each credit gives. Takes effect with your next new game.",
			{"3 (normal)", "1", "2", "4", "5", "6", "7", "8", "9"}},
	{"fps60", 1, slug::kPicture, "60fps",
			"Draws an extra picture between every two of the game's own, so everything moves more smoothly. The game "
			"itself doesn't change. Turn it off if the game slows down.",
			{"Off", "On"}},
	{"volume", 0, slug::kAudio, "Volume", "How loud the game is. Changes right away.",
			{"100%", "90%", "80%", "70%", "60%", "50%", "40%", "30%", "20%", "10%", "Muted"}},
	{"invincible", 0, recomp::layout::kCheats, "Invincibility", "Nothing can hurt you.", {}},
	{"infinite_ammo", 0, recomp::layout::kCheats, "Infinite ammo", "Special weapons never run out.", {}},
	{"infinite_health", 0, recomp::layout::kCheats, "Infinite vehicle armor",
			"Your vehicle never breaks down. Its armor fills back up after every hit.", {}},
	{"infinite_lives", 0, recomp::layout::kCheats, "Infinite lives", "You never run out of lives.", {}},
	{"infinite_bombs", 0, recomp::layout::kCheats, "Infinite grenades", "Grenades never run out.", {}},
	{"infinite_time", 0, recomp::layout::kCheats, "Infinite time", "The clock never runs down.", {}},
};
static_assert(std::size(kRows) == kSettings);

struct Values {
	int now[kSettings];

	Values() {
		for (int i = 0; i < kSettings; i++)
			now[i] = kRows[i].first;
	}
};

Values values;
recomp::Menu menu;
recomp::MenuRepeat repeat;
bool configured = false;
bool fresh = false;

int choices_of(int setting) {
	return kRows[setting].choices.empty() ? 2 : static_cast<int>(kRows[setting].choices.size());
}

void configure(std::string (*slot_file)(int)) {
	recomp::i18n::SetLanguage(recomp::i18n::Resolve("", recomp::i18n::FromEnvironment()));
	recomp::MenuConfig config;
	for (const Row &row : kRows)
		config.features.push_back({row.tab, row.title, row.words, row.choices});
	config.value = [](size_t at) { return values.now[at]; };
	config.setValue = [](size_t at, int choice) { set(static_cast<Setting>(at), choice); };
	config.defaultValue = [](size_t at) { return kRows[at].first; };
	config.confirmName = "Enter or A";
	config.closeName = "Esc";
	config.tabsName = "Q/E or LB/RB";
	config.backName = "Backspace or B";
	config.slots = 99;
	config.slotInfo = [slot_file](int slot) { return recomp::slots::Read(slot_file(slot)); };
	recomp::layout::Rows rows;
	rows.actions = {recomp::MenuRow(recomp::MenuRow::Action, kCoin, recomp::layout::kInsertCoin,
			"Puts a coin in slot 1.")};
	rows.resetDescription = "Goes back to the title.";
	recomp::layout::Tabbed(config, rows);
	slug::Tabs(config);
	slug::Tidy(config);
	slug::Phone(config);
	menu.Configure(config);
}

Answer answer(const recomp::Menu::Chosen &chosen) {
	using Kind = recomp::Menu::Chosen::Kind;
	switch (chosen.kind) {
	case Kind::Save:
		return kSave;
	case Kind::Load:
		return kLoad;
	case Kind::Quit:
		return kQuit;
	case Kind::Reset:
		return kReset;
	case Kind::Action:
		return static_cast<Answer>(chosen.id);
	case Kind::ResetOptions:
		values = Values();
		return kNothing;
	default:
		return menu.IsOpen() ? kNothing : kClosed;
	}
}

}  // namespace

int value(Setting setting) {
	return values.now[setting];
}

void set(Setting setting, int choice) {
	if (choice >= 0 && choice < choices_of(setting))
		values.now[setting] = choice;
}

void read(const std::string &file) {
	std::ifstream in(file);
	for (std::string line; std::getline(in, line);) {
		const size_t equals = line.find('=');
		if (equals == std::string::npos)
			continue;
		for (int i = 0; i < kSettings; i++)
			if (line.substr(0, equals) == kRows[i].key)
				set(static_cast<Setting>(i), atoi(line.c_str() + equals + 1));
	}
}

void write(const std::string &file) {
	std::ofstream out(file, std::ios::trunc);
	for (int i = 0; i < kSettings; i++)
		out << kRows[i].key << "=" << values.now[i] << "\n";
}

void open(int slot, std::string (*slot_file)(int)) {
	if (!configured)
		configure(slot_file);
	configured = true;
	menu.SetSlot(slot);
	menu.Open();
	menu.ForgetSlots();
	repeat = {};
	fresh = true;
}

Answer buttons(unsigned held) {
	const unsigned pressed = repeat.Step(held);
	if (fresh) {  // What was down when the menu opened is not a press
		fresh = false;
		return kNothing;
	}
	return pressed ? answer(menu.Buttons(pressed)) : kNothing;
}

int mouse(int what, float x, float y) {
	return answer(menu.Mouse(static_cast<recomp::MenuMouse>(what), x, y));
}

int slot() {
	return menu.Slot();
}

void note(const char *text) {
	menu.Note(text);
}

void saved() {
	menu.ForgetSlots();
}

void draw(uint32_t *pixels, int width, int height) {
	menu.Draw(pixels, width, height);
}

}  // namespace ms6menu
