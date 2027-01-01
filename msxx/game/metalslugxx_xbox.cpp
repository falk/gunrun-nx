// What only worked on the console is grey in the game's own menus and can't be chosen: Xbox LIVE, Achievements, Unlock Full Game /
// Download Content, Online in the leaderboards. The entries keep their places; the cursor steps over them. The menu
// toolkit's own "enabled" switch works for some entries only and its skin has no grey pictures, so both is done here.
// Grey too, and named as such: what GunRun's own settings do instead (Display Settings, the Controls page). Both stand at
// their defaults while the game runs, and the save keeps what is in it.
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>

#include "metalslugxx_buttonart.h"

REXCVAR_DECLARE(bool, frontal_attack);
REXCVAR_DEFINE_INT32(log_elements, 0, "Options", "Test: write down where everything drawn in the menus stands, now");

extern "C" REX_FUNC(sub_8240D218);  // enabled (element, 0 or 1)
extern "C" REX_FUNC(sub_825081E0);  // opacity (element, 0 to 1)
extern "C" REX_FUNC(sub_8250D540);  // the cursor goes here (element, player)
extern "C" REX_FUNC(sub_82506C28);  // an element's data (element, class; 82D3F3C0 = what all have)
extern "C" REX_FUNC(sub_82541158);  // the colour everything drawn next is multiplied with (device, ARGB)

namespace {
constexpr float kGrey = 0.4375f;  // as an element's opacity: the mark of a grey entry (drawn solid, at this brightness)
constexpr float kOurs = 0.4376f;  // the same, for what is set in GunRun
constexpr char kOursText[] = "Configure via GunRun";
uint32_t R32(const uint8_t* base, uint32_t a) {
  return uint32_t(base[a]) << 24 | uint32_t(base[a + 1]) << 16 | uint32_t(base[a + 2]) << 8 | base[a + 3];
}
void W32(uint8_t* base, uint32_t a, uint32_t v) {
  base[a] = uint8_t(v >> 24), base[a + 1] = uint8_t(v >> 16), base[a + 2] = uint8_t(v >> 8), base[a + 3] = uint8_t(v);
}
void Grey(PPCContext& ctx, uint8_t* base, uint32_t element, float mark = kGrey) {
  if (!element) return;
  const PPCContext was = ctx;
  ctx.r1.u64 = was.r1.u32 - 128;
  ctx.r3.u64 = element;
  ctx.r4.u64 = 0;
  sub_8240D218(ctx, base);
  ctx.r3.u64 = element;
  ctx.f1.f64 = mark;
  sub_825081E0(ctx, base);
  ctx = was;
}
uint32_t DataOf(PPCContext& ctx, uint8_t* base, uint32_t element) {
  if (!element) return 0;
  const PPCContext was = ctx;
  ctx.r1.u64 = was.r1.u32 - 128;
  ctx.r3.u64 = element;
  ctx.r4.u64 = R32(base, 0x82D3F3C0);
  sub_82506C28(ctx, base);
  const uint32_t data = ctx.r3.u32;
  ctx = was;
  return data;
}
bool IsGrey(PPCContext& ctx, uint8_t* base, uint32_t element) {
  const uint32_t data = DataOf(ctx, base, element);
  return data && (R32(base, data + 20) == std::bit_cast<uint32_t>(kGrey) || R32(base, data + 20) == std::bit_cast<uint32_t>(kOurs));
}
uint32_t g_drawn = 0;  // the element drawn last: its texts follow
uint32_t g_screen[3] = {};  // Settings: the screen's entry, its Full Screen, its 4:3
bool Under(const uint8_t* base, uint32_t element, uint32_t what) {
  for (int n = 0; element && n < 16; ++n, element = R32(base, element + 40)) if (element == what) return true;
  return false;
}
// The entry of ours an element belongs to, or 0
uint32_t Ours(const uint8_t* base, uint32_t element) {
  for (int n = 0; element && n < 16; ++n, element = R32(base, element + 40)) if (R32(base, element + 20) == std::bit_cast<uint32_t>(kOurs)) return element;
  return 0;
}

// ---- The game's own settings that ours replace, live: the screen (1 = Full Screen), Auto Fire and Frontal Attack of both players
// (82DD0180), and which button does what (82BFB7F4, 8 per player). Kept apart while the game runs, and back for each save.
constexpr uint32_t kLive = 0x82DD0180, kButtons = 0x82BFB7F4;
struct Kept { uint8_t five[5], buttons[32]; };
constexpr Kept kUsual = {{1, 0, 0, 0, 0}, {4, 0, 0, 2, 0, 1, 1, 0, 2, 0, 0x80, 0, 0x40, 0, 8, 0, 4, 0, 0, 2, 0, 1, 1, 0, 2, 0, 0x80, 0, 0x40, 0, 8, 0}};
Kept g_save = kUsual;
Kept Live(const uint8_t* base) {
  Kept k;
  std::memcpy(k.five, base + kLive, 5);
  std::memcpy(k.buttons, base + kButtons, 32);
  return k;
}
void Live(uint8_t* base, const Kept& k) {
  std::memcpy(base + kLive, k.five, 5);
  std::memcpy(base + kButtons, k.buttons, 32);
}
}  // namespace

// Once a picture: ours count (Auto Fire stays off, our Rapid fire does the same, as fast) (not in the demos, 82DD00E4 = FF: they play what was recorded).
void msxx_own_settings(uint8_t* base) {
  Kept k = kUsual;
  if (base[0x82DD00E4u] != 0xFF) k.five[3] = k.five[4] = REXCVAR_GET(frontal_attack);
  Live(base, k);
}
void msxx_button_art(uint8_t* base) { button_art::Step(base); }
extern "C" REX_FUNC(__imp__sub_823E5010);  // the save's settings become the live ones
extern "C" REX_FUNC(sub_823E5010) {
  __imp__sub_823E5010(ctx, base);
  g_save = Live(base);
  msxx_own_settings(base);
}
extern "C" REX_FUNC(__imp__sub_823E4EA0);  // the live ones go into the save
extern "C" REX_FUNC(sub_823E4EA0) {
  Live(base, g_save);
  __imp__sub_823E4EA0(ctx, base);
  msxx_own_settings(base);
}
extern "C" REX_FUNC(__imp__ms_render_task_scene_state_changed);  // is there anything to save?
extern "C" REX_FUNC(ms_render_task_scene_state_changed) {
  Live(base, g_save);
  __imp__ms_render_task_scene_state_changed(ctx, base);
  msxx_own_settings(base);
}

// One of the console's menu pages (860x480 in the middle of the screen) was drawn just now.
static std::chrono::steady_clock::time_point g_page;
bool msxx_menu_page() { return std::chrono::steady_clock::now() - g_page < std::chrono::milliseconds(150); }

// How to Play is open (its part with the pages) and was drawn a moment ago
constexpr float kHow = 0.99999f;  // the mark on it: as good as fully seen. (Its place alone won't do: another page may get that memory)
static uint32_t g_how = 0;
static std::chrono::steady_clock::time_point g_how_seen;
static bool ours_screen(const uint8_t* base, uint32_t element);
// An element and all it holds is about to be drawn: {device, colour factor, ...}.
extern "C" REX_FUNC(__imp__sub_825252D0);
extern "C" REX_FUNC(sub_825252D0) {
  const uint32_t element = ctx.r3.u32, draw = ctx.r4.u32, mark = R32(base, element + 20);
  const bool ours = mark == std::bit_cast<uint32_t>(kOurs);
  g_drawn = element;
  if (element == g_how && mark == std::bit_cast<uint32_t>(kHow)) g_how_seen = std::chrono::steady_clock::now(), button_art::g_original = true;
  else if (button_art::g_original && std::chrono::steady_clock::now() - g_how_seen > std::chrono::milliseconds(250)) button_art::g_original = false;
  // (the words in place of the screen's choices are longer than those: room for them)
  if (ours_screen(base, element) && std::bit_cast<float>(R32(base, element + 12)) < 280) W32(base, element + 12, std::bit_cast<uint32_t>(280.0f));
  if (R32(base, element + 12) == 0x44570000 && R32(base, element + 16) == 0x43F00000) g_page = std::chrono::steady_clock::now();  // 860, 480
  static std::FILE* const list = std::getenv("MSXX_ELEMENTS") ? std::fopen(std::getenv("MSXX_ELEMENTS"), "w") : nullptr;  // (tests: where each one stands)
  if (list) {
    static std::set<uint32_t> seen;
    if (REXCVAR_GET(log_elements)) {
      REXCVAR_SET(log_elements, 0);
      seen.clear();
      std::fputs("-- now\n", list);
    }
    if (seen.insert(element).second) {
      std::fprintf(list, "%08X in %08X:", element, R32(base, element + 40));
      for (uint32_t a = 0; a < 64; a += 4) {
        const uint32_t v = R32(base, element + a);
        const float f = std::bit_cast<float>(v);
        if (f == 0 || (std::abs(f) > 0.001f && std::abs(f) < 5000)) std::fprintf(list, " +%u=%g", a, f);
        else std::fprintf(list, " +%u=%08X", a, v);
      }
      std::fputs("\n", list);
      std::fflush(list);
    }
  }
  if (!ours && mark != std::bit_cast<uint32_t>(kGrey)) return __imp__sub_825252D0(ctx, base);
  W32(base, element + 20, std::bit_cast<uint32_t>(1.0f));
  __imp__sub_825252D0(ctx, base);
  W32(base, element + 20, mark);
  const uint32_t c = R32(base, draw + 4);
  auto dark = [&](int shift) { return uint32_t(float(c >> shift & 255) * kGrey) << shift; };
  const uint32_t colour = (c & 0xFF000000u) | dark(16) | dark(8) | dark(0);
  W32(base, draw + 4, colour);
  const PPCContext was = ctx;
  ctx.r1.u64 = was.r1.u32 - 128;
  ctx.r3.u64 = R32(base, draw);
  ctx.r4.u64 = colour;
  sub_82541158(ctx, base);
  ctx = was;
}

// The entry beside this one (element, way, usable ones only, shown ones only): from a grey one on to the next the same way.
// Most entries don't know the "enabled" switch (the leaderboards' do), so the mark counts.
extern "C" REX_FUNC(__imp__sub_8250BBE8);
extern "C" REX_FUNC(sub_8250BBE8) {
  const uint32_t from = ctx.r3.u32, way = ctx.r4.u32, shown = ctx.r6.u32;
  ctx.r5.u64 = 1;
  __imp__sub_8250BBE8(ctx, base);
  for (int n = 0; n < 8 && IsGrey(ctx, base, ctx.r3.u32); ++n) {
    ctx.r4.u64 = way, ctx.r5.u64 = 1, ctx.r6.u64 = shown;
    __imp__sub_8250BBE8(ctx, base);
  }
  if (ctx.r3.u32 == from || IsGrey(ctx, base, ctx.r3.u32)) ctx.r3.u64 = 0;  // nothing there: the cursor stays
}

// Main menu opens. Fields: 52 Main Mission, 56 Combat School, 60 POW List, 64 Xbox LIVE, 68 Leaderboards, 72 Achievements,
// 76 Help & Options, 80 Exit Game, 84 Unlock Full Game, 88 Download Content.
extern "C" REX_FUNC(__imp__sub_8240D458);
extern "C" REX_FUNC(sub_8240D458) {
  const uint32_t menu = ctx.r3.u32;
  __imp__sub_8240D458(ctx, base);
  for (const uint32_t at : {64u, 72u, 84u, 88u}) Grey(ctx, base, R32(base, menu + at));
}

// The cursor moves in the main menu: here the game chose between Unlock Full Game and Download Content. Both are grey, and the
// entries' own links lead past them.
extern "C" REX_FUNC(sub_8240D6B8) { ctx.r3.u64 = 0; }

// Pause menus: main mission (60 Achievements), Combat School (60 Achievements).
extern "C" REX_FUNC(__imp__sub_8240F120);
extern "C" REX_FUNC(sub_8240F120) {
  const uint32_t menu = ctx.r3.u32;
  __imp__sub_8240F120(ctx, base);
  Grey(ctx, base, R32(base, menu + 60));
}
extern "C" REX_FUNC(__imp__sub_8240F460);
extern "C" REX_FUNC(sub_8240F460) {
  const uint32_t menu = ctx.r3.u32;
  __imp__sub_8240F460(ctx, base);
  Grey(ctx, base, R32(base, menu + 60));
}

// Help & Options (from the main menu and from the pause): 60 Controls, 76 its words.
extern "C" REX_FUNC(__imp__sub_824062C8);
extern "C" REX_FUNC(sub_824062C8) {
  const uint32_t menu = ctx.r3.u32;
  __imp__sub_824062C8(ctx, base);
  for (const uint32_t at : {60u, 76u}) Grey(ctx, base, R32(base, menu + at), kOurs);
}
// Settings: 60 music, 64 sound effects, 68 the screen.
extern "C" REX_FUNC(__imp__sub_82417A40);
extern "C" REX_FUNC(sub_82417A40) {
  const uint32_t menu = ctx.r3.u32;
  __imp__sub_82417A40(ctx, base);
  Grey(ctx, base, R32(base, menu + 68), kOurs);
  int n = 0;
  for (const uint32_t at : {68u, 160u, 164u}) g_screen[n++] = DataOf(ctx, base, R32(base, menu + at));
}

// A picture of the menus is loaded: device, name (16 bits a letter), about it, where the texture goes.
static std::string Letters(const uint8_t* base, uint32_t a) {
  std::string s;
  for (; a && s.size() < 120 && (base[a] | base[a + 1]); a += 2) s += base[a] ? '?' : char(base[a + 1]);
  return s;
}
extern "C" REX_FUNC(__imp__sub_8289F8A0);
extern "C" REX_FUNC(sub_8289F8A0) {
  const std::string name = Letters(base, ctx.r4.u32);
  const uint32_t to = ctx.r6.u32;
  __imp__sub_8289F8A0(ctx, base);
  if (std::getenv("MSXX_TEXTS")) REXLOG_INFO("picture {} {:08X}", name, R32(base, to));
  if (ctx.r3.s32 >= 0) button_art::Loaded(base, name, R32(base, to));
}

// A page looks for a part of its own by name (scene, name, where to). How to Play stays as the console has it, for as
// long as it is drawn.
extern "C" REX_FUNC(__imp__sub_82508330);
extern "C" REX_FUNC(sub_82508330) {
  const bool how = Letters(base, ctx.r4.u32) == "tabscnHowToPlay";
  const uint32_t to = ctx.r5.u32;
  __imp__sub_82508330(ctx, base);
  if (how) {
    const PPCContext was = ctx;
    ctx.r1.u64 = was.r1.u32 - 128;
    g_how = DataOf(ctx, base, R32(base, to));
    ctx = was;
    if (g_how) W32(base, g_how + 20, std::bit_cast<uint32_t>(kHow));
  }
}

static bool ours_screen(const uint8_t* base, uint32_t element) { return g_screen[1] && Ours(base, element) && Under(base, element, g_screen[1]); }

// Every text of the menus is drawn here (r5: the text, 16 bits a letter).
extern "C" REX_FUNC(__imp__sub_8251FE90);
extern "C" REX_FUNC(sub_8251FE90) {
  const std::string text = Letters(base, ctx.r5.u32);
  if (std::getenv("MSXX_TEXTS")) {
    static std::set<std::string> seen;
    if (seen.insert(text + (Ours(base, g_drawn) ? "+" : "")).second) REXLOG_INFO("text {}: {} ({:08X})", Ours(base, g_drawn) ? "ours" : "", text, g_drawn);
  }
  std::string now = button_art::Words(text);
  bool light = false;  // our words: easy to read on the dark bar
  size_t keep = 0;  // letters of the game's own that stay before ours
  if (const uint32_t entry = Ours(base, g_drawn)) {
    // What is grey because GunRun sets it says so: the screen in place of its choices, the others behind their name
    if (entry != g_screen[0]) {
      while (keep < 60 && (base[ctx.r5.u32 + keep * 2] | base[ctx.r5.u32 + keep * 2 + 1])) ++keep;
      now = std::string(" (") + kOursText + ")";
      light = true;
    } else if (Under(base, g_drawn, g_screen[1])) {
      now = kOursText;
      light = true;
    } else if (Under(base, g_drawn, g_screen[2])) {
      ctx.r3.u64 = 0;
      return;
    }
  }
  if (now != text) {
    static const uint32_t room = rex::system::kernel_state()->memory()->SystemHeapAlloc(256);
    std::memcpy(base + room, base + ctx.r5.u32, keep * 2);
    for (size_t i = 0; i <= now.size() && keep + i < 127; ++i) base[room + (keep + i) * 2] = 0, base[room + (keep + i) * 2 + 1] = i < now.size() ? uint8_t(now[i]) : 0;
    ctx.r5.u64 = room;
  }
  // (the text's own colour, first in r3, and the factor it is multiplied with, in r10)
  const uint32_t own = ctx.r3.u32, draw = ctx.r10.u32, had = light ? R32(base, own) : 0, factor = light ? R32(base, draw + 4) : 0;
  if (light) W32(base, own, 0xFF6C746Cu), W32(base, draw + 4, factor | 0xFFFFFFu);
  __imp__sub_8251FE90(ctx, base);
  if (light) W32(base, own, had), W32(base, draw + 4, factor);
}

// Leaderboards: 56 Online, 60 Local.
extern "C" REX_FUNC(__imp__sub_82407318);
extern "C" REX_FUNC(sub_82407318) {
  const uint32_t menu = ctx.r3.u32;
  __imp__sub_82407318(ctx, base);
  Grey(ctx, base, R32(base, menu + 56));
}
// The page is there (1 = opened): the game puts the cursor on Online, here it begins on Local.
extern "C" REX_FUNC(__imp__sub_824075F8);
extern "C" REX_FUNC(sub_824075F8) {
  const uint32_t menu = ctx.r3.u32, how = R32(base, ctx.r4.u32);
  __imp__sub_824075F8(ctx, base);
  if (how != 1) return;
  const PPCContext was = ctx;
  ctx.r1.u64 = was.r1.u32 - 128;
  ctx.r3.u64 = R32(base, menu + 60);
  ctx.r4.u64 = R32(base, R32(base, 0x82D41B40) + 592) & 0xFF;
  sub_8250D540(ctx, base);
  ctx = was;
}

// Text of the first screen: "ESRB Notice: Game Experience May Change During Online Play". There is no online play here.
extern "C" REX_FUNC(__imp__sub_82567E18);
extern "C" REX_FUNC(sub_82567E18) {
  if (ctx.r7.u32 == 0x8210C0F8) return;
  __imp__sub_82567E18(ctx, base);
}
