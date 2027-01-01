#include "metalslugxx_extras.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

#include <imgui.h>
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/options.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include "metalslugxx_attack.h"
#include "metalslugxx_menu.h"
#include "../attack/slug_timer.h"

REXCVAR_DEFINE_INT32(fps_counter, 0, "Options", "FPS counter: 1 on, 2 with the game's speed");
REXCVAR_DEFINE_BOOL(input_lag, false, "Options", "Input lag readout");
REXCVAR_DEFINE_BOOL(input_display, false, "Options", "Input display");
REXCVAR_DEFINE_BOOL(boss_health, false, "Options", "Boss health bar");
REXCVAR_DECLARE(bool, speedrun);
REXCVAR_DECLARE(bool, boss_rush);
REXCVAR_DECLARE(int32_t, pause_key);
REXCVAR_DECLARE(int32_t, step_key);
REXCVAR_DEFINE_INT32(overlay_opacity, 0, "Options", "0 soft, 1 faint, 2 high contrast");
REXCVAR_DEFINE_BOOL(fast_forward, false, "Options", "Fast forward: hold Tab or the right stick's click");
REXCVAR_DEFINE_BOOL(cheat_armor, false, "Options", "Infinite vehicle armor");
REXCVAR_DEFINE_BOOL(hit_boxes, false, "Options", "Show hit boxes");
REXCVAR_DEFINE_INT32(hit_box_ship, 0, "Options", "Hit boxes: the player's colour");
REXCVAR_DEFINE_INT32(hit_box_bullet, 0, "Options", "Hit boxes: enemy attacks' colour");
REXCVAR_DEFINE_INT32(hit_box_body, 0, "Options", "Hit boxes: enemies' colour");
REXCVAR_DEFINE_INT32(hit_box_shot, 0, "Options", "Hit boxes: player attacks' colour");
REXCVAR_DEFINE_INT32(hit_box_pickup, 0, "Options", "Hit boxes: pickups' colour");
REXCVAR_DEFINE_BOOL(log_armor, false, "Options", "Test: what takes the enemies' hits, and what is drawn of it");

namespace {
using Clock = std::chrono::steady_clock;
constexpr uint32_t kPlayer = 0x82BD3E58, kSteps = 0x82CF1954;
// (on Windows, everything above E0000000 sits 0x1000 further on: rex/system/xmemory.h)
uint8_t R8(const uint8_t* b, uint32_t a) { return b[uint64_t(a) + rex::memory::detail::PhysicalHostOffset(a)]; }
uint32_t R32(const uint8_t* b, uint32_t a) { return uint32_t(R8(b, a)) << 24 | R8(b, a + 1) << 16 | R8(b, a + 2) << 8 | R8(b, a + 3); }
uint16_t R16(const uint8_t* b, uint32_t a) { return uint16_t(R8(b, a) << 8 | R8(b, a + 1)); }

std::atomic<uint32_t> g_swaps{0};
std::atomic<int64_t> g_read{0};       // when the game last read the buttons (ns)
std::atomic<float> g_program{0};      // from there to the picture, in ms
std::atomic<int64_t> g_until{0};      // the countdown's end (ns)
std::atomic<bool> g_advance{false};
int64_t Now() { return Clock::now().time_since_epoch().count(); }
bool Down(int key) { return !rex::options::away && (GetAsyncKeyState(key) & 0x8000); }
bool Pad(uint32_t user, rex::input::X_INPUT_STATE& s) {
  auto* input = static_cast<rex::input::InputSystem*>(rex::system::kernel_state()->emulator()->input_system());
  return input && input->GetState(user, &s) == 0;
}

class Overlay : public rex::ui::ImGuiDialog {
 public:
  explicit Overlay(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}
  bool Passive() const override { return g_until <= Now(); }  // (the countdown is drawn while the game stands still)

 protected:
  void OnDraw(ImGuiIO& io) override {
    const int opacity = REXCVAR_GET(overlay_opacity);
    const int back = opacity == 1 ? 60 : opacity == 2 ? 230 : 130, front = opacity == 1 ? 150 : 255;
    auto* list = ImGui::GetForegroundDrawList();
    const float size = std::max(16.0f, io.DisplaySize.y / 40);
    const auto say = [&](const char* text, float right, float x, float y, float s, ImU32 shade = 0xFFFFFF) {
      const ImVec2 w = ImGui::GetFont()->CalcTextSizeA(s, 1e9f, 0, text);
      const ImVec2 a(right ? x - w.x * right : x, y);
      list->AddRectFilled(ImVec2(a.x - 8, a.y - 4), ImVec2(a.x + w.x + 8, a.y + w.y + 4), IM_COL32(0, 0, 0, back), 4);
      list->AddText(ImGui::GetFont(), s, a, (shade & 0xFFFFFF) | ImU32(front) << 24, text);
    };
    char text[160];
    if (REXCVAR_GET(fps_counter)) {
      const auto now = Clock::now();
      if (const double s = std::chrono::duration<double>(now - since_).count(); s >= 0.5) {
        const uint32_t n = g_swaps, steps = R32(rex::system::kernel_state()->memory()->virtual_membase(), kSteps);
        fps_ = (n - last_) / s;
        speed_ = (steps - steps_) / s / 30 * 100;
        last_ = n;
        steps_ = steps;
        since_ = now;
      }
      if (REXCVAR_GET(fps_counter) == 2 && speed_ > 0.5 && speed_ < 1000) std::snprintf(text, sizeof text, "%.0f FPS  %.0f%%", fps_, speed_);
      else std::snprintf(text, sizeof text, "%.0f FPS", fps_);
      say(text, 1, io.DisplaySize.x - 16, 12, size);
    }
    slugboss::DrawBar(metalslugxx::BossNow(), [&](float x0, float y0, float x1, float y1, uint32_t fill, uint32_t edge) {
      const ImVec2 a(x0 * io.DisplaySize.x, y0 * io.DisplaySize.y), b(x1 * io.DisplaySize.x, y1 * io.DisplaySize.y);
      list->AddRectFilled(a, b, fill);
      if (edge >> 24) list->AddRect(a, b, edge);
    }, [&](float x, float y, const char* words) { say(words, 0.5f, x * io.DisplaySize.x, y * io.DisplaySize.y, size); });
    uint32_t colour = 0;
    if (const std::string clock = metalslugxx::AttackClock(colour); !clock.empty()) say(clock.c_str(), 1, io.DisplaySize.x - 16, io.DisplaySize.y * slugtimer::kPlace, size, colour);
    if (REXCVAR_GET(input_lag)) {
      // (a press waits half a step on the average until the game reads the buttons; the game moves in that same step: seen in build/lag)
      std::snprintf(text, sizeof text, "INPUT LAG %.0f MS   GAME %.0f MS   PROGRAM %.0f MS", 1000.0 / 60 + g_program, 1000.0 / 60, g_program.load());
      say(text, 0.5f, io.DisplaySize.x / 2, io.DisplaySize.y - size - 12, size);
    }
    if (REXCVAR_GET(input_display)) Buttons(list, io, size, back, front);
    if (const int64_t left = g_until - Now(); left > 0) {
      std::snprintf(text, sizeof text, "%lld", (long long)(left / 1000000000 + 1));
      say(text, 0.5f, io.DisplaySize.x / 2, io.DisplaySize.y * 0.4f, io.DisplaySize.y / 8);
    }
  }

 private:
  void Buttons(ImDrawList* list, const ImGuiIO& io, float u, int back, int front) {
    rex::input::X_INPUT_STATE s{};
    Pad(0, s);
    const uint16_t b = s.gamepad.buttons;
    const int lx = int16_t(s.gamepad.thumb_lx), ly = int16_t(s.gamepad.thumb_ly);
    const float x = 24, y = io.DisplaySize.y - u * 7.5f;
    list->AddRectFilled(ImVec2(x - 10, y - 10), ImVec2(x + u * 13.4f, y + u * 4 + 10), IM_COL32(0, 0, 0, back), 6);
    const auto one = [&](float cx, float cy, float r, const char* name, bool held) {
      const ImVec2 c(x + cx * u, y + cy * u);
      held ? list->AddCircleFilled(c, r * u, IM_COL32(255, 210, 70, front)) : list->AddCircle(c, r * u, IM_COL32(255, 255, 255, front / 2), 0, 1.5f);
      const ImVec2 w = ImGui::GetFont()->CalcTextSizeA(u * 0.8f, 1e9f, 0, name);
      list->AddText(ImGui::GetFont(), u * 0.8f, ImVec2(c.x - w.x / 2, c.y - w.y / 2), held ? IM_COL32(0, 0, 0, 255) : IM_COL32(255, 255, 255, front), name);
    };
    const auto way = [&](float cx, float cy, float dx, float dy, bool held) {
      const ImVec2 c(x + cx * u, y + cy * u);
      const float r = u * 0.55f;
      const ImVec2 p(c.x + dx * r, c.y + dy * r), q(c.x - dx * r + dy * r, c.y - dy * r + dx * r), t(c.x - dx * r - dy * r, c.y - dy * r - dx * r);
      held ? list->AddTriangleFilled(p, q, t, IM_COL32(255, 210, 70, front)) : list->AddTriangle(p, q, t, IM_COL32(255, 255, 255, front / 2), 1.5f);
    };
    way(2, 0.6f, 0, -1, b & 1 || ly > 16000);
    way(2, 3.4f, 0, 1, b & 2 || ly < -16000);
    way(0.6f, 2, -1, 0, b & 4 || lx < -16000);
    way(3.4f, 2, 1, 0, b & 8 || lx > 16000);
    one(6, 1, 0.8f, "X", b & 0x4000), one(8, 1, 0.8f, "Y", b & 0x8000), one(6, 3, 0.8f, "A", b & 0x1000), one(8, 3, 0.8f, "B", b & 0x2000);
    one(10.2f, 1, 0.8f, "LB", b & 0x100), one(12.2f, 1, 0.8f, "RB", b & 0x200);
    one(10.2f, 3, 0.8f, "LT", s.gamepad.left_trigger > 125), one(12.2f, 3, 0.8f, "RT", s.gamepad.right_trigger > 125);
  }
  Clock::time_point since_ = Clock::now();
  uint32_t last_ = g_swaps, steps_ = 0;
  double fps_ = 0, speed_ = 0;
};

constexpr uint32_t kColours[] = {0xFFFFFF00, 0xFFFF2020, 0xFFFF70C0, 0xFFFF9000, 0xFF30E030, 0xFF30E0FF, 0xFF4070FF, 0xFFB050FF, 0xFFFFFFFF, 0};
// (each row begins with its usual colour: Yellow Red Pink Orange Green Cyan Blue Purple White Hidden, the usual one taken out)
uint32_t Colour(int row, int usual) {
  if (row == 0) return kColours[usual];
  const int i = row - 1;
  return kColours[std::clamp(i < usual ? i : i + 1, 0, 9)];
}
void Rects(PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t rects, uint32_t colour);
}  // namespace

namespace metalslugxx {
void ExtrasSwap(uint32_t swaps) {
  g_swaps = swaps;
  if (const int64_t at = g_read.exchange(0)) {
    const float ms = float(Now() - at) / 1e6f;
    g_program = g_program == 0 ? ms : g_program * 0.95f + ms * 0.05f;
  }
}
void ExtrasRead() {
  int64_t none = 0;
  g_read.compare_exchange_strong(none, Now());
}
bool FastForward() {
  if (!REXCVAR_GET(fast_forward) || AttackOn()) return false;
  for (uint32_t user = 0; user < 2; ++user) {
    rex::input::X_INPUT_STATE s{};
    if (!rex::options::away && Pad(user, s) && (s.gamepad.buttons & 0x80)) return true;
  }
  return false;
}
bool Advancing() { return g_advance; }
void StartAdvance() { g_advance = !AttackOn(); }
bool AdvanceHolds(bool& one) {
  static bool was = false;
  if (!g_advance) return false;
  const bool o = Down(REXCVAR_GET(step_key));
  one = o && !was;
  was = o;
  if (Down(REXCVAR_GET(pause_key))) g_advance = false;
  return g_advance;
}
void StartCountdown(int seconds) { g_until = Now() + int64_t(seconds) * 1000000000; }
bool CountdownHolds() { return g_until > Now(); }
std::unique_ptr<rex::ui::ImGuiDialog> MakeOverlay(rex::ui::ImGuiDrawer* drawer) {
  if (!REXCVAR_GET(fps_counter) && !REXCVAR_GET(input_lag) && !REXCVAR_GET(input_display) && !REXCVAR_GET(boss_health) && !REXCVAR_GET(speedrun) && !REXCVAR_GET(boss_rush) && !CountdownHolds()) return nullptr;
  return std::make_unique<Overlay>(drawer);
}
}  // namespace metalslugxx

// ---- hit boxes: the game's own numbers, drawn by the game's own test drawing. A thing that can be hit says so once a step
// (its descriptor: +2 bit 0 = by enemies: the players and their vehicles, bits 1 and 2 = by players; one box at +12, or the list at +20); an attack
// asks who is in its boxes (descriptor +11: bit 0 looks for players, 1 and 2 for enemies; the list at +16).
extern "C" REX_FUNC(ms_collision_debug_draw_hitbox_rect);
namespace {
void Rects(PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t rects, uint32_t colour) {
  if (!colour) return;
  for (int n = 0; n < 16 && R16(base, rects) != 0x8000; ++n, rects += 8) {
    PPCContext own = ctx;
    own.r1.u64 = ctx.r1.u32 - 1024;
    own.r3.u64 = object;
    own.r4.u64 = rects;
    own.r5.u64 = colour;
    own.r6.u64 = 0;
    ms_collision_debug_draw_hitbox_rect(own, base);
  }
}
bool Boxes() { return REXCVAR_GET(hit_boxes) && !metalslugxx::AttackOn(); }
}  // namespace
extern "C" REX_FUNC(__imp__ms_collision_register_active_object);
extern "C" REX_FUNC(ms_collision_register_active_object) {
  const uint32_t object = ctx.r3.u32, what = object ? R32(base, object + 0x90) : 0;
  if (what && REXCVAR_GET(log_armor)) {
    static std::set<uint64_t> seen;
    if (const uint32_t h = R32(base, object + 8); seen.size() < 300 && seen.insert(uint64_t(h) << 32 | what).second) {
      std::string t;
      for (int i = 0; i < 48; i += 2) { char x[8]; std::snprintf(x, sizeof x, "%04X ", R16(base, what + i)); t += x; }
      REXLOG_INFO("box: {:08X} handler {:08X} what {:08X}: {}", object, h, what, t);
    }
  }
  if (what && Boxes()) {
    const uint32_t by = R16(base, what + 2);
    const uint32_t colour = by & 1 ? Colour(REXCVAR_GET(hit_box_ship), 0) : by & 6 ? Colour(REXCVAR_GET(hit_box_body), 2) : 0;
    Rects(ctx, base, object, R16(base, what + 20) == 0x8000 ? what + 12 : what + 20, colour);
  }
  __imp__ms_collision_register_active_object(ctx, base);
}
// Items: once a step each, right after the game has looked whether a player touches it (sub_82233B80: its own box for the item's
// kind, sub_82232BD8, against the player's). Not yet or no longer to be taken: no box.
extern "C" REX_FUNC(sub_82232BD8);
extern "C" REX_FUNC(__imp__sub_82233DA0);
extern "C" REX_FUNC(sub_82233DA0) {
  const uint32_t object = ctx.r3.u32, item = Boxes() && object ? R32(base, object + 0xC0) : 0;
  const uint32_t colour = item ? Colour(REXCVAR_GET(hit_box_pickup), 3) : 0;
  if (colour && !R8(base, item + 30) && !(R8(base, item + 32) & 4) && R16(base, item + 26) >= 1 && R16(base, item + 26) < 6) {
    PPCContext own = ctx;
    own.r1.u64 = ctx.r1.u32 - 1024;
    sub_82232BD8(own, base);
    const uint32_t rect = own.r3.u32;
    own.r3.u64 = object;
    own.r4.u64 = rect;
    own.r5.u64 = colour;
    own.r6.u64 = 0;
    ms_collision_debug_draw_hitbox_rect(own, base);
  }
  __imp__sub_82233DA0(ctx, base);
}
void msxx_attack_boxes(PPCContext& ctx, uint8_t* base) {  // (from ms_collision_query_active_hitboxes: metalslugxx_reach.cpp)
  const uint32_t object = ctx.r3.u32, attack = ctx.r4.u32;
  if (!object || !attack || !Boxes()) return;
  Rects(ctx, base, object, attack + 16, R8(base, attack + 11) & 1 ? Colour(REXCVAR_GET(hit_box_bullet), 1) : Colour(REXCVAR_GET(hit_box_shot), 5));
}

// ---- a hit is taken off the target's health here: {attacker, target, attack, ...}. A vehicle is what enemies can hit, has health
// and is not a player himself.
extern "C" REX_FUNC(__imp__ms_collision_resolve_hit_pair);
extern "C" REX_FUNC(ms_collision_resolve_hit_pair) {
  const uint32_t target = ctx.r4.u32, what = target ? R32(base, target + 0x90) : 0;
  const bool vehicle = what && (R8(base, what + 3) & 1) && target != kPlayer && target != kPlayer + 0xC8;
  const uint16_t before = vehicle ? R16(base, target + 0x8C) : 0;
  if (vehicle && REXCVAR_GET(cheat_armor) && !metalslugxx::AttackOn()) ctx.r8.u64 = 0;  // (hit all the same, but nothing is taken off)
  __imp__ms_collision_resolve_hit_pair(ctx, base);
  if (vehicle && REXCVAR_GET(log_armor)) {
    REXLOG_INFO("armor: {:08X} handler {:08X} health {} -> {}, player's vehicle {:08X} {:08X}", target, R32(base, target + 8), int16_t(before), int16_t(R16(base, target + 0x8C)),
                R32(base, R32(base, kPlayer + 0xC0) + 0x2C), R32(base, target + 0xC0));
  }
}

// ---- Screen flashes --------------------------------------------------------------------------
// A flash is a byte the game sets for a few steps: while it is there ms_scene_render, the only one that asks, draws nothing
// but a white sheet. Off: it is told there is none and draws the scene as it stands. The byte itself stays, so the game plays the same.
// A white that lasts longer is no flash and is shown.
REXCVAR_DEFINE_BOOL(screen_flashes, true, "Options", "Screen flashes");
extern "C" REX_FUNC(__imp__ms_scroll_get_mode);
extern "C" REX_FUNC(ms_scroll_get_mode) {
  __imp__ms_scroll_get_mode(ctx, base);
  static int white = 0;  // pictures on end
  white = ctx.r3.u8 ? white + 1 : 0;
  if (white && white <= 24 && !REXCVAR_GET(screen_flashes)) ctx.r3.u64 = 0;
}
