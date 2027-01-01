// Switches the game itself still has from its arcade days, but no page for: Blood, Continue, Time limit. Each hook only answers
// differently where the game asks for its own setting. With the rows as they come, and in Score attack: the game's own answer.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <thread>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/options.h>

#include "metalslugxx_attack.h"

REXCVAR_DEFINE_BOOL(blood_white, false, "Options", "Blood: white");
REXCVAR_DEFINE_INT32(play_time, 60, "Options", "Time limit: 60 to 90");
REXCVAR_DECLARE(bool, no_continue);
REXCVAR_DEFINE_BOOL(debug_info, false, "Options", "Debug: the makers' info");
REXCVAR_DEFINE_BOOL(debug_ground, false, "Options", "Debug: the ground as lines");
REXCVAR_DEFINE_BOOL(debug_destroy, false, "Options", "Debug: D destroys all enemies");
REXCVAR_DEFINE_BOOL(debug_menu, false, "Options", "Debug: the makers' menu may be opened");

namespace {
// Somebody plays: not Score attack (a Speedrun has the player's own), and not one of the game's demos (recorded buttons, so they need everything as it was)
bool Free(const uint8_t* base) {
  return (!metalslugxx::AttackOn() || metalslugxx::AttackTimed()) && !(base[0x82D30330] | base[0x82D30331] | base[0x82D30332] | base[0x82D30333]);
}
// The main mission: 1 = one player, 7 = two
bool Main(const uint8_t* base) { return (base[0x82DD00E0] == 1 || base[0x82DD00E0] == 7) && Free(base); }
uint32_t R32(const uint8_t* base, uint32_t a) {
  return uint32_t(base[a]) << 24 | uint32_t(base[a + 1]) << 16 | uint32_t(base[a + 2]) << 8 | base[a + 3];
}
uint8_t g_out = 0;  // the players without a life left (bit 0 = player 1), Continue Off
}  // namespace

// One turn of the graphics library's wait for the Xbox's graphics chip: it only counts to a hundred and looks again, which kept a
// whole processor busy for most of every picture. A short wait goes on as it was; after 0.1 ms each turn rests for about half a
// millisecond first. What the turn looks at and answers stays its own.
namespace {
void Rest() {
#ifdef _WIN32
  struct Timer {  // (finer than Sleep; Windows 10 from 2018 on, else Sleep)
    HANDLE h = CreateWaitableTimerExW(nullptr, nullptr, 0x2 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
    ~Timer() { if (h) CloseHandle(h); }
  };
  static thread_local Timer timer;
  LARGE_INTEGER due;
  due.QuadPart = -5000;
  if (timer.h && SetWaitableTimer(timer.h, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer.h, 5);
  else Sleep(1);
#else
  std::this_thread::sleep_for(std::chrono::microseconds(500));
#endif
}
}  // namespace
extern "C" REX_FUNC(__imp__sub_8244C2A0);
extern "C" REX_FUNC(sub_8244C2A0) {
  using Clock = std::chrono::steady_clock;
  static thread_local Clock::time_point since, last;
  const auto now = Clock::now();
  if (now - last > std::chrono::microseconds(50)) since = now;  // (a new wait)
  if (now - since > std::chrono::microseconds(100)) Rest();
  last = Clock::now();
  __imp__sub_8244C2A0(ctx, base);
}

// "Cruelty display" of the game's own test page. Everything that bleeds asks here: 0 = red, 255 = white.
extern "C" REX_FUNC(__imp__sub_822204C8);
extern "C" REX_FUNC(sub_822204C8) {
  __imp__sub_822204C8(ctx, base);
  if (REXCVAR_GET(blood_white) && Free(base)) ctx.r3.u64 = 255;
}

// The seconds a clock starts with, two decimal digits.
extern "C" REX_FUNC(__imp__sub_82209B80);
extern "C" REX_FUNC(sub_82209B80) {
  __imp__sub_82209B80(ctx, base);
  const int t = REXCVAR_GET(play_time);
  if (t > 60 && t <= 90 && Main(base)) ctx.r3.u64 = uint32_t(t / 10 * 16 + t % 10);
}

// The last life is gone: 0x82BD49AD says whether the game asks "Continue?" (0 = straight to Game Over).
extern "C" REX_FUNC(__imp__sub_82229818);
extern "C" REX_FUNC(sub_82229818) {
  const uint8_t asks = base[0x82BD49AD];
  const bool off = REXCVAR_GET(no_continue) && Main(base);
  const uint8_t player = base[R32(base, ctx.r3.u32 + 192)] & 1;
  if (off) base[0x82BD49AD] = 0, g_out |= uint8_t(1 << player);
  __imp__sub_82229818(ctx, base);
  if (off) base[0x82BD49AD] = asks;
}

// The corner of a player who is out: "Press start", or "Please wait" where nobody is let in. For him it says "Game over".
extern "C" REX_FUNC(__imp__sub_8222B6E0);
extern "C" REX_FUNC(sub_8222B6E0) {
  constexpr uint32_t kWait = 0x82BD6058, kOver = 0x82BD6090, kSize = 28;
  if (!(g_out >> (base[R32(base, ctx.r3.u32 + 192)] & 1) & 1) || !REXCVAR_GET(no_continue) || !Main(base)) return __imp__sub_8222B6E0(ctx, base);
  base[0x82D7CA73] &= uint8_t(~g_out);
  uint8_t wait[kSize];
  std::memcpy(wait, base + kWait, kSize);
  std::memcpy(base + kWait, base + kOver, kSize);
  __imp__sub_8222B6E0(ctx, base);
  std::memcpy(base + kWait, wait, kSize);
}

// Who presses Start comes in here, if his bit stands in 0x82D7CA73. With two players one can be out for good while the other
// plays on: his bit stays away until the next game (msxx_own_begin), as it does where the game itself lets nobody in.
void msxx_own_begin() { g_out = 0; }
extern "C" REX_FUNC(__imp__sub_8224FD50);
extern "C" REX_FUNC(sub_8224FD50) {
  if (g_out && REXCVAR_GET(no_continue) && Main(base)) base[0x82D7CA73] &= uint8_t(~g_out);
  __imp__sub_8224FD50(ctx, base);
}

// The Debug page: the makers' own switches, a row of bits from 82D7CA68 on, and their menu. The game can still open it from its pause,
// but nothing calls the function any more that draws it and reads the buttons (8221BB38): that call is put back here.
namespace {
constexpr uint32_t kSwitches = 0x82D7CA68, kMayOpen = 0x82D7CA6F, kPaused = 0x82D29AA5, kMenuOpen = 0x82D7489E, kText = 0x82D7CB40;
std::atomic<bool> g_makers_ask{false};
std::atomic<const uint8_t*> g_base{nullptr};
bool g_makers_ours = false;  // their pause is on because our row opened the menu
}  // namespace

// The menu's command. Why not, or nullptr: it opens with the game's next step
const char* msxx_makers_open() {
  const uint8_t* base = g_base;
  if (!REXCVAR_GET(debug_menu)) return "Turn on Enable debug page first.";
  const auto plays = [&](uint32_t player) { return R32(base, player + 0xC0) >= 0x82000000 && R32(base, player + 0xC0) <= 0x83000000; };
  if (!base || !Main(base) || metalslugxx::AttackOn() || !(plays(0x82BD3E58) || plays(0x82BD3E58 + 0xC8))) return "You can only open it during a mission.";
  g_makers_ask = true;
  return nullptr;
}

extern "C" REX_FUNC(sub_82227588);  // who plays: 1, 2
extern "C" REX_FUNC(sub_8223AFC8);  // the pause begins
extern "C" REX_FUNC(sub_8223B098);  // the pause ends, and the menu with it
extern "C" REX_FUNC(sub_8223C468);  // the menu opens
extern "C" REX_FUNC(sub_8221BB38);  // a step of the menu; -1: none is left open
extern "C" REX_FUNC(__imp__ms_scene_substate_step);
extern "C" REX_FUNC(ms_scene_substate_step) {
  g_base = base;
  const auto call = [&](auto* function) {
    PPCContext own = ctx;
    own.r1.u64 = ctx.r1.u32 - 1024;
    function(own, base);
    return own.r3.u32;
  };
  // With every row off nothing is written, but once what was on. With the makers' menu go the switches set in it
  static uint8_t was[2] = {}, before[7] = {};
  static bool opened = false;
  static int wipe = 0;
  const bool may = !metalslugxx::AttackOn();
  const uint8_t want[2] = {uint8_t((may && REXCVAR_GET(debug_info) ? 0x01 : 0) | (may && REXCVAR_GET(debug_ground) ? 0x18 : 0)), uint8_t(may && REXCVAR_GET(debug_destroy) ? 1 : 0)};
  if (opened && !(may && REXCVAR_GET(debug_menu)) && !base[kPaused]) {
    if (base[kSwitches] & 1) wipe = 8;
    std::memcpy(base + kSwitches, before, sizeof before);
    opened = false;
  }
  for (int i = 0; i < 2; ++i) {
    if (!i && was[0] & ~want[0] & 1) wipe = 8;  // (a step under way may still draw it)
    if (want[i] | was[i]) base[kSwitches + i] = uint8_t((base[kSwitches + i] & ~(was[i] & ~want[i])) | want[i]);
    was[i] = want[i];
  }
  if (wipe) {  // the info stays in the text layer: cleared where it stands, by the game's own blank
    --wipe;
    for (uint32_t x = 3; x < 38 && !(base[kSwitches] & 1); ++x)
      for (uint32_t y = 6; y < 13; ++y) base[kText + (x * 32 + y) * 2] = 0x03, base[kText + (x * 32 + y) * 2 + 1] = 0x20;
  }
  if (g_makers_ask.exchange(false) && !base[kPaused] && may) {
    if (const uint32_t who = call(sub_82227588) & 3) {
      if (!opened) std::memcpy(before, base + kSwitches, sizeof before);
      before[0] &= uint8_t(~want[0]), before[1] &= uint8_t(~want[1]);
      base[kPaused] = who & 1 ? 1 : 2;
      call(sub_8223AFC8);
      base[kMayOpen] = 1;
      call(sub_8223C468);
      base[kMayOpen] = 0;
      opened = g_makers_ours = true;
    }
  }
  __imp__ms_scene_substate_step(ctx, base);
  if (!base[kPaused]) g_makers_ours = false;
  if (g_makers_ours && base[kMenuOpen] == 0xFF && call(sub_8221BB38) == 0xFFFFFFFF) {
    call(sub_8223B098);
    g_makers_ours = false;
  }
}
