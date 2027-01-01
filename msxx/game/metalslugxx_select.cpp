// Straight to the character select: Score attack (the main menu is only seen behind the box when its run is over) and Pick a mission
// (once, --to_select=true from the launcher). The game's own select page is opened in the main menu's place, with the
// kind of game and the difficulty its pages before it would have written. The title's press of A stays, made here: it is
// where the game takes its save and the player's settings. After the choice the game would show its list of missions if
// it has been finished once; that is passed over, and sub_8224A4C8 (metalslugxx_options.cpp) begins the asked mission.
#include <atomic>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/options.h>

#include "metalslugxx_attack.h"

REXCVAR_DEFINE_BOOL(no_select, false, "Options", "Test: the game's own way through its menus");
REXCVAR_DEFINE_INT32(start_difficulty, 0, "Options", "Straight to the character select: 0 Normal, 1 Beginner, 2 Hard").range(0, 2);
REXCVAR_DEFINE_BOOL(to_select, false, "Options", "Straight to the character select at this start");

namespace {
constexpr uint32_t kKind = 0x82DD00E0, kLevel = 0x82DD00E2, kPage = 0x8202CF94, kPageName = 0x82028F2C, kShell = 0x82D41B40;
uint32_t R32(const uint8_t* base, uint32_t a) {
  return uint32_t(base[a]) << 24 | uint32_t(base[a + 1]) << 16 | uint32_t(base[a + 2]) << 8 | base[a + 3];
}
bool g_opened = false;  // the select was opened (or the main menu)
bool g_begun = false;   // a game of this start has begun
bool Wanted() { return !REXCVAR_GET(no_select) && ((!g_begun && metalslugxx::AttackOn()) || (!g_opened && REXCVAR_GET(to_select))); }
bool g_picking = false;
}  // namespace

// One call a picture: A at the title until the select stands there.
void msxx_select_step() {
  static int pictures = 0;
  rex::options::pad_a = !g_opened && Wanted() && (++pictures % 40) < 8;
}

// Opens the main menu (from the title, after a game, after the staff roll).
extern "C" REX_FUNC(__imp__sub_823EA2E0);
extern "C" REX_FUNC(sub_82574428);
extern "C" REX_FUNC(sub_821F4778);  // plays a sound (0) or music (1) by its number
extern "C" REX_FUNC(sub_823FB148);  // looks for the Leona add-on (Main Mission does it when it is pressed, in a thread of its own)
extern "C" REX_FUNC(sub_823EA2E0) {
  const bool wanted = Wanted();
  g_opened = true;
  rex::options::pad_a = false;
  if (!wanted) {
    if (g_begun) metalslugxx::AttackLeft();  // left from the pause menu, or the ending is over
    return __imp__sub_823EA2E0(ctx, base);
  }
  g_picking = true;
  base[kKind] = 1;   // the main mission
  const int level = metalslugxx::AttackOn() && !metalslugxx::AttackTimed() ? 0 : REXCVAR_GET(start_difficulty);
  base[kLevel] = level == 1 ? 0 : level == 2 ? 7 : 3;  // Beginner, Hard, Normal
  const auto lr = ctx.lr;
  const auto sp = ctx.r1;
  ctx.r1.u64 = sp.u32 - 128;
  sub_823FB148(ctx, base);
  ctx.r1.u64 = sp.u32 - 128;
  ctx.r3.u64 = kPage;
  ctx.r4.u64 = kPageName;
  ctx.r5.u64 = 0;
  ctx.r6.u64 = R32(base, R32(base, kShell) + 592);
  sub_82574428(ctx, base);
  REXLOG_INFO("straight to the character select: {:08X}", ctx.r3.u32);
  const bool open = ctx.r3.s32 >= 0;
  ctx.r1.u64 = sp.u32 - 128;
  ctx.r3.u64 = 1;
  ctx.r4.u64 = 11;  // what Main Mission starts when it is pressed; it goes on through the select
  sub_821F4778(ctx, base);
  ctx.r3.u64 = open;
  ctx.r1 = sp;
  ctx.lr = lr;
}

// The select's own step: a moment after the choice, the list of missions (if this byte is set) or the game itself.
extern "C" REX_FUNC(__imp__sub_823FEF98);
extern "C" REX_FUNC(sub_823FEF98) {
  const uint32_t at = R32(base, kShell) + 700;
  const uint8_t list = base[at];
  if (g_picking) base[at] = 0;
  __imp__sub_823FEF98(ctx, base);
  if (g_picking) base[at] = list;
}
// A game begins: the next select is the game's own again, unless it is opened here.
void msxx_select_done() {
  g_begun = g_begun || g_picking;
  g_picking = false;
}

// A menu page goes back to the one before it. From the select that is the title: not during a Score attack.
extern "C" REX_FUNC(__imp__sub_8250F430);
extern "C" REX_FUNC(sub_8250F430) {
  if (g_picking && metalslugxx::AttackOn()) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_8250F430(ctx, base);
}
