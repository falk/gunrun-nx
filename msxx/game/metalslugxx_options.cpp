#include "metalslugxx_options.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>

#include <imgui.h>

#include <rex/chrono/clock.h>
#include <rex/cvar.h>
#include "metalslugxx_attack.h"
#include "metalslugxx_menu.h"
#include "metalslugxx_pads.h"
#include "metalslugxx_extras.h"
#include "metalslugxx_shade.h"
#include "metalslugxx_capture.h"
#include <rex/hook.h>
#include <rex/input/input_system.h>
#include <rex/runtime.h>
#include <rex/logging.h>
#include <rex/options.h>
#include <rex/system/kernel_state.h>
#if defined(_WIN32) || defined(__linux__) || defined(__APPLE__)
#include <windows.h>
#endif

REXCVAR_DEFINE_BOOL(pause_unfocused, false, "Options", "Pause when you switch away");
REXCVAR_DEFINE_BOOL(esc_quits, false, "Options", "Esc closes the game");
REXCVAR_DEFINE_BOOL(rapid_fire, false, "Options", "Rapid fire");
REXCVAR_DEFINE_BOOL(frontal_attack, false, "Options", "Frontal attack with shoot and jump together, the game's own setting");
REXCVAR_DEFINE_INT32(fast_forward_speed, 3, "Options", "Fast forward: so many times as fast").range(2, 8);
REXCVAR_DEFINE_BOOL(fast_forward_sound, true, "Options", "Sound while fast forwarding");
REXCVAR_DEFINE_INT32(game_speed, 100, "Options", "Speed in percent").range(25, 400);
REXCVAR_DEFINE_INT32(fast_forward_key, 9, "Options", "Fast forward: Windows key code to hold, 0 = none");
REXCVAR_DEFINE_INT32(pause_key, 80, "Options", "Pause: Windows key code, 0 = none");
REXCVAR_DEFINE_INT32(step_key, 79, "Options", "Frame advance: Windows key code, 0 = none");
REXCVAR_DEFINE_INT32(screenshot_key, 123, "Options", "Screenshot: Windows key code, 0 = none");
REXCVAR_DEFINE_INT32(debug_key, 0, "Options", "Debug menu: Windows key code, 0 = none");
REXCVAR_DEFINE_INT32(start_mission, 0, "Options", "Mission: 1 to 7, 0 = off").range(0, 7);
REXCVAR_DEFINE_INT32(start_area, 0, "Options", "Part of the mission: area, 0 = its beginning").range(0, 9);
REXCVAR_DEFINE_INT32(lives, 0, "Options", "Lives at the start and after a continue, 0 = the game's own").range(0, 99);
REXCVAR_DEFINE_BOOL(log_player, false, "Options", "Test: writes down what the player does");
REXCVAR_DEFINE_INT32(start_weapon, 0, "Options", "First weapon: weapon number, 0 = pistol").range(0, 20);
REXCVAR_DEFINE_BOOL(cheat_invincible, false, "Options", "Invincibility");
REXCVAR_DEFINE_BOOL(no_continue, false, "Options", "Continue: off");  // (metalslugxx_own.cpp)
REXCVAR_DEFINE_BOOL(cheat_lives, false, "Options", "Infinite lives");
REXCVAR_DEFINE_BOOL(cheat_ammo, false, "Options", "Infinite ammo");
REXCVAR_DEFINE_BOOL(cheat_grenades, false, "Options", "Infinite grenades");
REXCVAR_DEFINE_BOOL(cheat_time, false, "Options", "Infinite time");

void msxx_select_step();  // metalslugxx_select.cpp
void msxx_select_done();
void msxx_own_begin();  // metalslugxx_own.cpp
void msxx_own_settings(uint8_t* base);  // metalslugxx_xbox.cpp
void msxx_button_art(uint8_t* base);
void msxx_fps_pace(int speed);  // metalslugxx_hooks.cpp
namespace metalslugxx { void ProofStep(rex::Runtime* runtime); }  // (metalslugxx_proof.cpp, tests)
extern bool g_scene_shown;  // metalslugxx_hooks.cpp

namespace {
constexpr uint32_t kPlayer = 0x82BD3E58, kNextPlayer = 0xC8;
constexpr uint32_t kSteps = 0x82CF1954, kStart = 0x82DD00E0;
constexpr uint32_t kPlace1 = 0x82CF1CE0, kPlace2 = 0x82BD3C04 + 192;  // each player's place in the game (2: where it stands): +0 who, +23 lives
constexpr uint32_t kTime = 0x82D744AA;  // seconds left, two decimal digits

std::atomic<uint32_t> g_swaps{0};
uint8_t* g_mem = nullptr;
bool g_begins[2] = {};  // a game has begun, its lives are not there yet (players 1 and 2)

uint32_t R32(uint32_t a) {
  uint32_t v;
  std::memcpy(&v, g_mem + a, 4);
  return __builtin_bswap32(v);
}
uint16_t R16(uint32_t a) { return uint16_t(g_mem[a] << 8 | g_mem[a + 1]); }
void W16(uint32_t a, uint16_t v) {
  g_mem[a] = uint8_t(v >> 8);
  g_mem[a + 1] = uint8_t(v);
}

bool Down(int key) {
#if defined(_WIN32) || defined(__linux__) || defined(__APPLE__)
  return key > 0 && key < 256 && !rex::options::away && (GetAsyncKeyState(key) & 0x8000);
#else
  return false;
#endif
}

void Cheats() {
  static bool was = false;
  static uint16_t ammo[2] = {};
  static uint8_t lives[2] = {}, grenades[2] = {}, time = 0;
  const bool fair = metalslugxx::AttackOn();  // a Score attack: none of these
  const bool safe = REXCVAR_GET(cheat_invincible) && !fair;
  for (int i = 0; i < 2; ++i) {
    const uint32_t root = kPlayer + i * kNextPlayer, state = R32(root + 0xC0);
    if (state < 0x82000000 || state > 0x83000000) {
      ammo[i] = 0;
      grenades[i] = 0;
      continue;
    }
    if (safe) {  // the game's own "no damage" bits
      g_mem[root + 0x25] |= 0x40;
      g_mem[state + 0x3B] |= 1;
    } else if (was) {
      g_mem[root + 0x25] &= ~0x40;
      g_mem[state + 0x3B] &= ~1;
    }
    // shots left of the weapon in hand: one fewer than a moment ago = fired, put back
    const uint16_t now = R16(state + 0x54);
    if (REXCVAR_GET(cheat_ammo) && !fair && now < ammo[i] && ammo[i] - now <= 4) {
      W16(state + 0x54, ammo[i]);
    } else {
      ammo[i] = now;
    }
    uint8_t& bombs = g_mem[state + 0x51];
    if (REXCVAR_GET(cheat_grenades) && !fair && bombs + 1 == grenades[i]) bombs = grenades[i];
    grenades[i] = bombs;
  }
  if (REXCVAR_GET(log_player)) {
    static uint32_t last = 0;
    static int lines = 0;
    const uint32_t state = R32(kPlayer + 0xC0), now = R32(kPlayer + 8);
    if (state > 0x82000000 && now != std::exchange(last, now) && ++lines < 600) {
      REXLOG_INFO("player: step {} handler {:08X} hit {:02X} {:02X} bits {:02X} {:02X} event {:08X} {:08X} hp {:04X} feet {:08X}", R32(kSteps), now, g_mem[kPlayer + 0xAA], g_mem[kPlayer + 0xAB],
                  g_mem[kPlayer + 0x25], g_mem[state + 0x3B], R32(0x82D29CE8), R32(0x82D29CEC), R16(kPlayer + 0x8C), R32(state + 0x38));
    }
  }
  was = safe;
  uint8_t& left = g_mem[kTime];
  if (REXCVAR_GET(cheat_time) && !fair && left < time && time - left <= 7) left = time;  // 0x60 -> 0x59 is 7
  time = left;
  // The game fills the lives up at its beginning and after a continue: more than one at once.
  for (int i = 0; i < 2; ++i) {
    const uint32_t place = i ? R32(kPlace2) : kPlace1;
    if (place < 0x82000000 || place > 0x83000000 || g_mem[place] != i) {
      lives[i] = 0;
      continue;
    }
    uint8_t& have = g_mem[place + 23];
    if (const int want = fair && !metalslugxx::AttackTimed() ? 0 : REXCVAR_GET(lives); want && (have > lives[i] + 1 || (g_begins[i] && have))) {
      have = uint8_t(want);
      g_begins[i] = false;
    }
    if (REXCVAR_GET(cheat_lives) && !fair && have + 1 == lives[i]) have = lives[i];
    lives[i] = have;
  }
}

#ifdef __ANDROID__
constexpr bool kPhone = true;
#else
constexpr bool kPhone = false;
#endif
std::atomic<int> g_where{0};  // test: how far the step of a picture got
void OnSwap() {
  ++g_swaps;
  rex::options::scene = std::exchange(g_scene_shown, false);
  static bool paused = false, pause_was = false, step_was = false;
  static int speed = 100;
  g_where = 1;
  Cheats();
  msxx_own_settings(g_mem);
  msxx_button_art(g_mem);
  g_where = 2;
  metalslugxx::AttackStep(g_mem);
  msxx_select_step();
  g_where = 3;
  metalslugxx::ProofStep(rex::system::kernel_state()->emulator());
  metalslugxx::CaptureKeys();
  metalslugxx::CaptureStep();
  metalslugxx::ShadeStep();
  g_where = 4;
  metalslugxx::ExtrasSwap(g_swaps);
  const bool fast = !metalslugxx::AttackOn() && (Down(REXCVAR_GET(fast_forward_key)) || metalslugxx::FastForward());
  const int want = metalslugxx::AttackOn() ? 100 : fast ? REXCVAR_GET(fast_forward_speed) * 100 : REXCVAR_GET(game_speed);
  // Sound while fast forwarding: the engine takes the sound at its usual pace however fast the game goes, so it only has to be silenced
  static bool silent = false;
  static std::string mute_was;
  if (const bool quiet = fast && !REXCVAR_GET(fast_forward_sound); quiet != silent) {
    silent = quiet;
    if (quiet) mute_was = rex::cvar::GetFlagByName("audio_mute");
    rex::cvar::SetFlagByName("audio_mute", quiet ? "true" : mute_was);
  }
  if (want != speed) {
    speed = want;
    rex::chrono::Clock::set_guest_time_scalar(speed / 100.0);
  }
  msxx_fps_pace(speed);
  g_where = 5;
  for (;;) {
    const bool pause = !metalslugxx::AttackTimed() && Down(REXCVAR_GET(pause_key)), step = !metalslugxx::AttackOn() && Down(REXCVAR_GET(step_key));
    if (pause && !pause_was && !metalslugxx::Advancing()) paused = !paused;  // (P ends Frame advance itself)
    bool one = step && !step_was, next = false;
    const bool advance = metalslugxx::AdvanceHolds(next);
    one |= next;
    pause_was = pause;
    step_was = step;
    const bool menu = metalslugxx::MenuStep();
    const bool hold = menu || paused || advance || metalslugxx::CountdownHolds() || ((kPhone || REXCVAR_GET(pause_unfocused)) && rex::options::away);
#ifdef __ANDROID__
    metalslugxx::TellTools(!metalslugxx::AttackOn() && rex::cvar::GetFlagByName("fast_forward") == "true", paused || advance);
#endif
    if (rex::options::held.exchange(hold) != hold) {
      REXLOG_INFO("options: {}", hold ? "paused" : "goes on");
      if (hold) {  // the pads must not go on shaking; the game asks again with its next step
        auto* pads = static_cast<rex::input::InputSystem*>(rex::system::kernel_state()->emulator()->input_system());
        for (uint32_t user = 0; pads && user < 2; ++user) {
          rex::input::X_INPUT_VIBRATION none{};
          pads->SetState(user, &none);
        }
      }
    }
    if (!hold || (one && !menu) || rex::options::closing) break;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  g_where = 0;
}

}  // namespace

// The buttons as the game's actions, once per player and game step (0x400 = shoot, whatever button it is on).
extern "C" REX_FUNC(__imp__ms_input_read_gamepad_action_mask);
extern "C" REX_FUNC(ms_input_read_gamepad_action_mask) {
  const uint32_t player = ctx.r3.u32 & 1;
  metalslugxx::ExtrasRead();
  __imp__ms_input_read_gamepad_action_mask(ctx, base);
  if (!REXCVAR_GET(rapid_fire)) return;
  // by the game's own steps (30 a second): asked more than once in a step, the answer stays the same
  static uint32_t since[2] = {};
  static bool held[2] = {};
  const uint32_t now = R32(kSteps);
  if (!(ctx.r3.u32 & 0x400)) {
    held[player] = false;
    return;
  }
  if (!held[player]) since[player] = now;
  held[player] = true;
  if ((now - since[player]) & 1) ctx.r3.u64 &= ~uint64_t(0x400);
}

// A game begins: the mission and area to begin at stand in the start settings (+0 kind of game, 1 = normal;
// +5 mission, +7 area). Only when the player chose the beginning of Mission 1.
extern "C" REX_FUNC(__imp__sub_8224A4C8);
extern "C" REX_FUNC(sub_8224A4C8) {
  const bool attack = metalslugxx::AttackOn();
  const int mission = attack ? 0 : REXCVAR_GET(start_mission);
  // The attract demos are "normal games" too, with FF here: moved to another mission their recording makes the game hang.
  const bool own = (g_mem[kStart] == 1 || g_mem[kStart] == 7) && g_mem[kStart + 4] != 0xFF;  // 7 = two players
  if (attack && own && g_mem[kStart] == 1) {  // always from Mission 1, but for a Boss Rush against one boss
    g_mem[kStart + 5] = uint8_t(std::max(metalslugxx::AttackOnly() - 1, 0));
    g_mem[kStart + 7] = 0;
  }
  g_begins[0] = own;
  g_begins[1] = own && g_mem[kStart] == 7;
  msxx_select_done();
  msxx_own_begin();
  if (mission) {
    REXLOG_INFO("options: game begins, start settings {:08X} {:08X}", R32(kStart), R32(kStart + 4));
    if (own && !g_mem[kStart + 5] && !g_mem[kStart + 7]) {
      g_mem[kStart + 5] = uint8_t(mission - 1);
      // the last area of each mission that can be played: one more is only the scene after the boss, or the beginning again
      constexpr int kLast[] = {4, 3, 3, 3, 5, 4, 3};
      g_mem[kStart + 7] = uint8_t(std::min(int(REXCVAR_GET(start_area)), kLast[mission - 1]));
    }
  }
  __imp__sub_8224A4C8(ctx, base);
}

// A part of a mission is loaded, the one in 82D744AE. In a Boss Rush every mission begins at its boss
extern "C" REX_FUNC(__imp__sub_82248D10);
extern "C" REX_FUNC(sub_82248D10) {
  constexpr uint32_t kMission = 0x82D29B77, kArea = 0x82D744AE;
  constexpr uint8_t kBoss[] = {3, 3, 3, 3, 8, 6, 3};
  if (metalslugxx::AttackRush() && g_mem[kStart] == 1 && g_mem[kMission] < 7 && g_mem[kArea] < kBoss[g_mem[kMission]]) g_mem[kArea] = kBoss[g_mem[kMission]];
  __imp__sub_82248D10(ctx, base);
}

// A player begins a life: the game has just given the pistol; the chosen weapon comes the way an item gives it.
extern "C" REX_FUNC(sub_8227C3C8);
extern "C" REX_FUNC(__imp__sub_8228BA38);
extern "C" REX_FUNC(sub_8228BA38) {
  const uint32_t state = R32(ctx.r3.u32 + 192);
  __imp__sub_8228BA38(ctx, base);
  if (const int weapon = REXCVAR_GET(start_weapon); weapon > 0 && !metalslugxx::AttackOn() && (g_mem[kStart] == 1 || g_mem[kStart] == 7) && !R32(0x82D30330) && state && g_mem[state + 0x54] == 0xFF) {  // (0xFF..: it has the pistol)
    PPCContext own = ctx;
    own.r1.u64 = ctx.r1.u32 - 1024;
    own.r3.u64 = g_mem[state + 1];
    own.r4.u64 = uint32_t(weapon);
    own.r5.u64 = 0;
    sub_8227C3C8(own, base);
  }
}

int msxx_wide_picture();  // metalslugxx_wide.cpp
namespace metalslugxx {
int Where() { return g_where + int(g_swaps) * 10; }
void StartOptions() {
  g_mem = rex::system::kernel_state()->memory()->virtual_membase();
  rex::options::on_swap = &OnSwap;
  metalslugxx::StartPads();
  metalslugxx::ReadShades();
  rex::cvar::SetFlagByName("guest_picture_width", std::to_string(msxx_wide_picture()));
}

}  // namespace metalslugxx
