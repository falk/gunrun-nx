// Cheats > Call the Slug. The game has a function of its own for this that nothing in it calls any more (0x822A4AA8): it
// picks a player who is playing and lets an empty Slug fall in from above him. Ours is only the button: R3 or the keyboard's Back, let go
// again (with Start it is the menu's). Off: this file does nothing.
#include <cstdint>
#include <cstring>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/options.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>

#include "metalslugxx_attack.h"

REXCVAR_DEFINE_BOOL(call_vehicle, false, "Options", "Call the Slug: R3 or Backspace brings one in");

extern "C" REX_FUNC(sub_822A4AA8);
extern "C" REX_FUNC(sub_8220DB48);  // which piece of ground is at a place (metalslugxx_reach.cpp)

namespace {
constexpr uint32_t kObjects = 0x82D7D6A0, kObjectSize = 196, kSlugType = 141;
constexpr uint32_t kSlugFrom = 0x8229F000, kSlugTo = 0x822A5000;  // what the Slug's own steps are in
uint32_t R32(const uint8_t* b, uint32_t a) { return uint32_t(b[a]) << 24 | b[a + 1] << 16 | b[a + 2] << 8 | b[a + 3]; }
void W32(uint8_t* b, uint32_t a, uint32_t v) {
  for (int i = 0; i < 4; ++i) b[a + i] = uint8_t(v >> (24 - 8 * i));
}
int S16(const uint8_t* b, uint32_t a) { return int16_t(b[a] << 8 | b[a + 1]); }

// Any Slug on or near the screen (one far away, left behind, does not count)
bool SlugAbout(const uint8_t* base) {
  const int left = S16(base, 0x82D74750), low = S16(base, 0x82D74754);
  for (uint32_t i = 0; i < 255; ++i) {
    const uint32_t o = kObjects + i * kObjectSize, step = R32(base, o + 8), pose = R32(base, o + 0x88);
    if (base[o + 0x40] != kSlugType || step < kSlugFrom || step >= kSlugTo || pose < 0x82000000 || pose >= 0xA0000000) continue;
    const int x = S16(base, pose + 0x18) - left, y = S16(base, pose + 0x1C) - low;
    if (x > -160 && x < 480 && y > -240 && y < 720) return true;
  }
  return false;
}

// Nobody sits in something already (Mission 6 ends in a big robot), and there is ground below the player, down to a screen's height:
// over a pit, or over lava, it would only fall.
bool Fits(const PPCContext& ctx, uint8_t* base) {
  constexpr uint32_t kPlayers = 0x82BD3E58, kAsk = 0x82D7CAC0, kSave = 0x82D7CA50, kSaved = 0xE0, kNone = 88;
  if (R32(base, 0x82D29D58) || R32(base, 0x82D29D8C)) return false;
  bool fits = false;
  uint8_t was[kSaved];
  std::memcpy(was, base + kSave, kSaved);
  for (uint32_t p = kPlayers; p <= kPlayers + 0xC8; p += 0xC8) {
    const uint32_t pose = R32(base, p + 0x88);
    if (pose < 0x82000000 || pose >= 0xA0000000) continue;
    for (uint32_t layer = 0x82D744C0; !fits && layer < 0x82D744C0 + 3 * 136; layer += 136) {
      const uint32_t map = R32(base, layer + 52);
      if (!map || !S16(base, map + 2)) continue;
      for (int below = -16; !fits && below < 240; below += 8) {
        W32(base, kAsk, R32(base, pose + 0x18) - R32(base, layer + 24));
        W32(base, kAsk + 4, R32(base, pose + 0x1C) - R32(base, layer + 28) - below * 65536);
        W32(base, kAsk + 32, layer);
        W32(base, kAsk + 40, p);
        base[0x82D7CAA1] = 2;  // (every kind the players stand on)
        PPCContext own = ctx;
        own.r1.u64 = ctx.r1.u32 - 1024;
        sub_8220DB48(own, base);
        fits = S16(base, kAsk + 30) != int(kNone);  // (which shape: 92 flat, 32 to 91 steps and slopes)
      }
    }
  }
  std::memcpy(base + kSave, was, kSaved);
  return fits;
}

bool Asked() {  // the right stick's click, or the keyboard's Back, was let go, and Start was not held with it
  static bool was = false, menu = false;
  bool back = false, start = false;
  auto* input = static_cast<rex::input::InputSystem*>(rex::system::kernel_state()->emulator()->input_system());
  for (uint32_t user = 0; input && !rex::options::away && user < 2; ++user) {
    rex::input::X_INPUT_STATE s{};
    if (input->GetState(user, &s) != 0) continue;
    back |= (s.gamepad.buttons & 0xA0) != 0;
    start |= (s.gamepad.buttons & 0x10) != 0;
  }
  if (back && !was) menu = false;
  if (back && start) menu = true;
  const bool now = was && !back && !menu;
  was = back;
  return now;
}
}  // namespace

// Once a step, after the buttons are read and before anything moves.
extern "C" REX_FUNC(__imp__sub_82219B90);
extern "C" REX_FUNC(sub_82219B90) {
  __imp__sub_82219B90(ctx, base);
  if (!REXCVAR_GET(call_vehicle) || !Asked()) return;
  // in a mission of the main game: no demo, no Combat School, no Score attack; and with room for its parts (free places)
  if ((base[0x82DD00E0] != 1 && base[0x82DD00E0] != 7) || R32(base, 0x82D30330) || metalslugxx::AttackOn() || S16(base, 0x82DCCB04) < 48 || SlugAbout(base) || !Fits(ctx, base)) return;
  PPCContext own = ctx;
  own.r1.u64 = ctx.r1.u32 - 1024;
  sub_822A4AA8(own, base);
  REXLOG_INFO("call the Slug");
}
