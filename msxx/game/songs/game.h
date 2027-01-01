// What the shared player (slug-src's lib/neogecomp/port/soundtrack.cpp) asks about a game: its songs
#pragma once
#include <cstdint>
#include <vector>

namespace neogecomp {
struct Song {
  uint16_t number;
  const char* name;
  const char* title;
  bool once = false;
};
struct Game {
  std::vector<Song> songs;
};
const Game& ThisGame();
}  // namespace neogecomp
