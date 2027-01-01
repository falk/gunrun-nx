// The player's own music in place of the game's, with the other games' player (../../../slug-src/shared/slug_music.h: the
// folder, songs.txt and the files' names are the same). The game goes on playing its own song, so that nothing in it
// goes differently; while a file plays for that song, the game's music is only turned down to nothing.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <mutex>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/options.h>

#include "slug_music.h"
#include "songs/game.h"

REXCVAR_DEFINE_INT32(music_volume, 100, "Audio", "Music volume in percent").range(0, 100);
REXCVAR_DEFINE_INT32(effects_volume, 100, "Audio", "Effects volume in percent").range(0, 100);
REXCVAR_DEFINE_INT32(custom_soundtrack, 0, "Options", "Custom soundtrack: 0 on, 1 on and shuffled, 2 off").range(0, 2);

namespace neogecomp {
const Game& ThisGame() {
  static const Game game = {{
#include "songs/songs.inc"
  }};
  return game;
}
}  // namespace neogecomp

namespace {
constexpr int kSongs = 18, kFirst = 0x20;  // the game's bgm000 to bgm017 are 20 to 31, as numbers go in the other games
constexpr int kRate = 48000, kBlock = 256;
constexpr float kLoud = 2.5f;                 // the engine divides the console's six channels by this for two speakers

std::mutex g_lock;  // the game's thread asks for songs, the sound's thread plays them
neogecomp::Soundtrack g_tap;
slug::Music g_music;
const void* g_stream = nullptr;  // the game has several outputs: the music goes into the first
float g_level = 1;               // the game's own Music volume
bool g_starting = false;         // a song of the player's is about to start: the game's stays turned down

void Follow() {
  if (!g_tap.Configured()) {
    neogecomp::Soundtrack::Config config;
    config.driver = neogecomp::Soundtrack::Driver::Range;
    config.musicFrom = kFirst;
    config.musicBelow = kFirst + kSongs;
    config.stopCmd = 3;
    g_tap.FindMusic({0}, config);
  }
  const auto* settings = SLUG_ENV("MSXX_SETTINGS");  // (the launcher's settings.ini: the folder is beside it, as the other games have it)
  const auto beside = settings ? std::filesystem::path(settings).parent_path() / "soundtrack" : std::filesystem::path("soundtrack");
  g_music.Follow(g_tap, REXCVAR_GET(custom_soundtrack), beside);
}

// 256 samples, left and then right, or null: this output has no music
const float* Block(const void* stream) {
  static float out[kBlock * 2];
  std::lock_guard lock(g_lock);
  static int missed = 0;  // (an output may be closed: then the next one has the music)
  if (stream != g_stream && ++missed < 200 && g_stream) return nullptr;
  g_stream = stream;
  missed = 0;
  int16_t made[kBlock * 2] = {};
  g_music.Add(g_tap, made, kBlock, kRate);
  for (int i = 0; i < kBlock * 2; ++i) out[i % 2 * kBlock + i / 2] = made[i] / 32768.0f * kLoud * g_level;
  return out;
}
}  // namespace

// The Music volume (f1): what the game sets it to counts for the player's song too
extern "C" REX_FUNC(__imp__sub_8256BF28);
static void Turn(PPCContext& ctx, uint8_t* base, double level) {
  const PPCContext was = ctx;
  ctx.f1.f64 = level;
  __imp__sub_8256BF28(ctx, base);
  ctx = was;
}
extern "C" REX_FUNC(sub_8256BF28) {
  bool ours;
  {
    std::lock_guard lock(g_lock);
    g_level = float(ctx.f1.f64);
    ours = g_tap.state.song >= 0;
  }
  if (std::getenv("MSXX_MUSIC")) REXLOG_INFO("music: volume {}", ctx.f1.f64);
  if (ours) ctx.f1.f64 = 0;
  __imp__sub_8256BF28(ctx, base);
}

// Its two levels (a byte): the sound's own step asks for them and sets what has changed, so ours are taken off the answers it
// gets. The game's Settings screen and its save ask too, and see the game's own.
static void Less(PPCContext& ctx, int percent) {
  const uint32_t by = uint32_t(ctx.lr), level = ctx.r3.u8;
  if (percent >= 100 || by < 0x8256C000 || by >= 0x8256D000 || !level) return;
  ctx.r3.u64 = percent <= 0 ? 0 : std::max(1u, (level * uint32_t(percent) + 50) / 100);
}
extern "C" REX_FUNC(__imp__sub_823DF190);
extern "C" REX_FUNC(sub_823DF190) {
  const uint64_t by = ctx.lr;
  __imp__sub_823DF190(ctx, base);
  ctx.lr = by;
  Less(ctx, REXCVAR_GET(music_volume));
}
extern "C" REX_FUNC(__imp__sub_823DF198);
extern "C" REX_FUNC(sub_823DF198) {
  const uint64_t by = ctx.lr;
  __imp__sub_823DF198(ctx, base);
  ctx.lr = by;
  Less(ctx, REXCVAR_GET(effects_volume));
}

// The music stops
extern "C" REX_FUNC(__imp__sub_8256BE18);
extern "C" REX_FUNC(sub_8256BE18) {
  bool ours;
  {
    std::lock_guard lock(g_lock);
    ours = g_tap.state.song >= 0 && !g_starting;
    g_tap.state.song = -1;
  }
  __imp__sub_8256BE18(ctx, base);
  if (ours) Turn(ctx, base, g_level);
}

// A song starts (r3: bgm000 and so on). It stops the one before itself
extern "C" REX_FUNC(__imp__sub_8256C7C0);
extern "C" REX_FUNC(sub_8256C7C0) {
  const uint32_t song = ctx.r3.u32;
  bool ours = false;
  {
    std::lock_guard lock(g_lock);
    Follow();
    ours = song < kSongs && g_tap.Replaced(uint16_t(kFirst + song));
  }
  if (std::getenv("MSXX_MUSIC")) REXLOG_INFO("music: song {} {}", song, ours ? "(file)" : "");
  if (ours) Turn(ctx, base, 0);  // (before it starts: not a moment of it is heard)
  g_starting = ours;
  __imp__sub_8256C7C0(ctx, base);
  g_starting = false;
  if (!ours) return;
  std::lock_guard lock(g_lock);
  g_tap.Request(uint8_t(kFirst + song), 0);
  rex::options::on_music = &Block;
}
