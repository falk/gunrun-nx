#include "music6.h"
#include "slug_songs.h"
#include "slug_music.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
struct Named { uint32_t sector; neogecomp::Song song; };
// The game's music files in the order of its own list, by where each begins on the cartridge
constexpr uint16_t kFirst = 0x20;
const Named kSongs[] = {
	{0x0001, {0x20, "select", "Soldier select"}},
	{0x0194, {0x21, "mission_1_1", "Mission 1, first part"}},
	{0x05F3, {0x22, "mission_1_2", "Mission 1, second part"}},
	{0x09B0, {0x23, "mission_2", "Mission 2"}},
	{0x0D8E, {0x24, "mission_3", "Mission 3"}},
	{0x1230, {0x25, "mission_4_1", "Mission 4, first part"}},
	{0x1624, {0x26, "mission_4_2", "Mission 4, second part"}},
	{0x1B08, {0x27, "mission_5", "Mission 5"}},
	{0x1F21, {0x28, "boss_1", "Boss 1"}},
	{0x27F8, {0x29, "boss_2", "Boss 2"}},
	{0x30ED, {0x2A, "boss_3", "Boss 3"}},
	{0x38E6, {0x2B, "last_boss", "Last boss"}},
	{0x41D0, {0x2C, "staff_roll", "Staff roll", true}},
	{0x4E7C, {0x2D, "ending_1", "Ending 1", true}},
	{0x517E, {0x2E, "ending_2", "Ending 2", true}},
	{0x5360, {0x2F, "game_over", "Game over", true}},
	{0x543B, {0x30, "mission_complete", "Mission complete", true}},
	{0x549C, {0x31, "all_over", "The end"}},
};
constexpr int kCount = sizeof kSongs / sizeof *kSongs, kRate = 44100;
// Its music stream: what it does (0 nothing, 1 and 2 getting ready, 3 plays, 4 and 5 over), its volume in tenths of a
// decibel, the file it reads and where that begins
constexpr unsigned kState = 0x25C041, kVolume = 0x25C080, kOpen = 0x36648C, kSector = 0x36649C;

neogecomp::Soundtrack tap;
slug::Music music;
std::filesystem::path beside;
int before = -1, stateBefore, percent = 100; bool silent, come; music6::Place loaded{};
} // namespace

namespace neogecomp {
const Game &ThisGame() {
	static const Game game = [] { Game g; for (const Named &n : kSongs) g.songs.push_back(n.song); return g; }();
	return game;
}
} // namespace neogecomp

namespace music6 {
void Folder(const std::string &settingsFile) {
	if (!settingsFile.empty()) beside = port::TextPath(settingsFile).parent_path() / "soundtrack";
	neogecomp::Soundtrack::Config config;
	config.driver = neogecomp::Soundtrack::Driver::Range, config.musicFrom = kFirst, config.musicBelow = kFirst + kCount, config.stopCmd = 3;
	tap.FindMusic({0}, config);
}

void Step(const unsigned char *ram, int choice, unsigned frame) {
	if (!tap.Configured()) return;
	uint32_t sector; int16_t volume; memcpy(&sector, ram + kSector, 4), memcpy(&volume, ram + kVolume, 2);
	const int state = ram[kState]; int song = -1;
	if (static const bool log = getenv("MS6_MUSIC") != nullptr; log) {	// checks
		static uint32_t was; static int wasState; static bool wasSilent;
		if (sector != was || state != wasState || silent != wasSilent) fprintf(stderr, "MUSIC picture %u: file %x state %d open %d volume %d silent %d\n", frame, sector, state, ram[kOpen], volume, silent);
		was = sector, wasState = state, wasSilent = silent;
	}
	if (state && ram[kOpen]) for (const Named &n : kSongs) if (n.sector == sector) song = n.song.number;
	// a new song, or the same one from its beginning
	const bool ready = song >= 0 && state < 3, starts = song >= 0 && state >= 3 && (song != before || stateBefore < 3 || come);
	if (starts || ready || before < 0) music.Follow(tap, choice, beside);	// (a changed setting: from the next song on)
	if (starts) {
		tap.Request((uint8_t)song, frame);
		if (come && loaded.song == song && tap.state.song == song) tap.state.frames = loaded.frames;
	} else if (song != before && tap.state.song >= 0) tap.Request(3, frame);	// (stop)
	if (starts || !ready) come = false;
	tap.state.level = (uint32_t)(neogecomp::Soundtrack::kFull * (volume <= -990 ? 0 : std::pow(10.0, std::min<int>(volume, 0) / 200.0)) * percent / 100);
	silent = song >= 0 && (ready ? tap.Replaced((uint16_t)song) : tap.state.song == song);
	before = song, stateBefore = state;
}

void Volume(int now) { percent = now; }
bool Silent() { return silent; }
void Mix(int16_t *samples, size_t count) { music.Add(tap, samples, count, kRate); }
Place Now() { return {{'S', 'O', 'N', 'G'}, tap.state.song, tap.state.frames}; }
void Loaded(const Place &place) { loaded = place, come = true; }
} // namespace music6
