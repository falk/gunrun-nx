// SPDX-License-Identifier: GPL-3.0-only
// What the shared player (lib/neogecomp/port/soundtrack.cpp) asks about a game: its songs. For 6 and XX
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
