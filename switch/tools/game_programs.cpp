// What translate_games.sh translates, taken out of the user's own ROM sets: the 68000 program as the board sees it
// (some are scrambled in the ROM), the BIOS, and the Z80's memory while it runs each of its two programs.
//   game_programs ROMS OUT GAME...      writes OUT/GAME/{program,bios,sm1,m1}.bin
// The files are pieces of the games: they stay on the user's computer.
#include "neogeo.h"
#include "romset.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace {

bool write(const std::filesystem::path& path, const std::uint8_t* data, std::size_t size) {
  std::ofstream out(path, std::ios::binary);
  out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
  return static_cast<bool>(out);
}

// The Z80's 64 KB, if it runs the program expected at that point
bool write_z80(const std::filesystem::path& path, neogecomp::NeoGeo& board, bool board_program) {
  if (board.sound.BoardRom() != board_program) {
    return false;
  }
  std::vector<std::uint8_t> seen(0x10000);
  for (std::size_t at = 0; at < seen.size(); ++at) {
    seen[at] = board.sound.Peek(static_cast<std::uint16_t>(at));
  }
  return write(path, seen.data(), seen.size());
}

bool extract(const std::string& roms, const std::filesystem::path& out, const std::string& id) {
  const char* text = nullptr;
  for (const auto& game : neogecomp::AllGames()) {
    if (id == game.id) {
      text = game.config;
    }
  }
  if (text == nullptr) {
    std::fprintf(stderr, "%s: no such game\n", id.c_str());
    return false;
  }
  neogecomp::GameConfig config;
  neogecomp::ParseGameConfig(text, config);
  auto board = std::make_unique<neogecomp::NeoGeo>();
  std::string error;
  if (!neogecomp::LoadSet(roms, config, *board, error)) {
    std::fprintf(stderr, "%s: %s\n", id.c_str(), error.c_str());
    return false;
  }
  board->Reset();
  std::filesystem::create_directories(out);
  const std::size_t fixed = std::min<std::size_t>(board->program.size(), 0x100000); // (what is banked is not translated)
  bool good = write(out / "program.bin", board->program.data(), fixed) &&
              write(out / "bios.bin", board->bios.data(), board->bios.size());
  board->noPicture = true;
  const auto run_to = [&](std::uint64_t frame) {
    while (board->frame < frame) {
      board->RunFrame();
      board->SoundOut().clear();
    }
  };
  // The board's own sound program runs from power-on until the BIOS hands the Z80 to the game's
  run_to(200);
  good = write_z80(out / "sm1.bin", *board, true) && good;
  run_to(2400);
  good = write_z80(out / "m1.bin", *board, false) && good;
  if (!good) {
    std::fprintf(stderr, "%s: a program was not there, or could not be written\n", id.c_str());
  }
  return good;
}

} // namespace

int main(int argc, char** argv) {
  if (argc < 4) {
    std::fprintf(stderr, "usage: game_programs ROMS OUT GAME...\n");
    return 2;
  }
  bool any = false;
  for (int i = 3; i < argc; ++i) {
    const std::string id = argv[i];
    const bool good = extract(argv[1], std::filesystem::path(argv[2]) / id, id);
    std::printf("%s %s\n", id.c_str(), good ? "ready" : "skipped");
    any = any || good;
  }
  return any ? 0 : 1;
}
