// The player's own music in place of the game's: the other games' player (slug_music.h: the folder, songs.txt and the
// files' names are the same). The game goes on playing its own song; while a file plays for it, that one is not heard.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace music6 {
void Folder(const std::string &settingsFile);          // the soundtrack folder is beside the settings
void Step(const unsigned char *ram, int choice, unsigned frame); // after each picture: what the game plays now
bool Silent();                                         // the game's own song is not to be heard
void Mix(int16_t *samples, size_t count);              // `count` samples, left and right in turn, 44100 a second
struct Place { char id[4]; int32_t song; uint32_t frames; }; // at the end of a save, while a file plays
void Volume(int percent);	// of the player's own music
Place Now();
void Loaded(const Place &place);                       // (song -1: a save without it)
} // namespace music6
