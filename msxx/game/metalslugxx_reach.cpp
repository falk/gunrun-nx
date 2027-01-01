// metalslugxx - Widescreen: the player's own shots and steps reach the edges of the wide picture.
//
// The game ends a shot when it leaves the 320 pixels of the original screen and stops the players 12 to
// 28 pixels before them. With the switch on those limits lie msxx_wide_reach() pixels further out, for the players' shots
// and the players (and the vehicle they sit in) only. Hits need nothing: the game tests them from 160
// pixels left to 160 pixels right of the screen. The enemies' shots go on to those edges as well. Enemies, spawns, removals, the
// camera and its stops keep reading the original limits. Off, and in the attract demos (recorded input), nothing here acts.

#include <rex/hook.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <rex/chrono/clock.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

bool msxx_wide();
int msxx_wide_reach();
void msxx_ghost_out(uint32_t object, uint32_t by);  // metalslugxx_ghost.h
void msxx_ghost_attack(uint32_t object);
uint32_t msxx_wide_map(uint32_t* loads);

namespace {
constexpr uint32_t kLeft = 0x82DAA4EC, kRight = 0x82DAC4B0;  // the screen's limits, 0 and 320
constexpr uint32_t kCameraX = 0x82D74750, kReplay = 0x82D30330, kPlayer = 0x82BD3E58;
constexpr uint32_t kWalk = 0x82D7CAF0;  // where the players may stand: left, top, width, height

uint32_t Get32(const uint8_t* p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return __builtin_bswap32(v);
}
void Put32(uint8_t* p, uint32_t v) {
  v = __builtin_bswap32(v);
  std::memcpy(p, &v, 4);
}
int S16(const uint8_t* p) { return int16_t(p[0] << 8 | p[1]); }
void Put16(uint8_t* p, int v) {
  p[0] = uint8_t(v >> 8);
  p[1] = uint8_t(v);
}

// Columns of 8 px the ground of each map has (MS7_*_Atr.bin; the maps' order as in metalslugxx_wide.cpp)
constexpr int kGround[] = {208, 176, 144, 96, 144, 304, 288, 256, 288, 176, 128, 208, 64, 272, 256, 432, 64, 64, 200, 128, 96, 240, 240, 384, 304, 320, 128, 320,
                           400, 144, 336, 48, 288, 48, 288, 320, 432, 368, 192};

// How each map's ground ends at its left and its right: -1 = flat, so for the players it goes on where our
// scenery is drawn; -1 - n = the same, but the flat ground begins n columns before that end (nothing or a wall nobody sees there);
// otherwise the number of empty columns before the first ground, where the player stops.
constexpr int8_t kEnds[][2] = {{-21, 0}, {1, 3}, {-1, -1}, {-1, -1}, {-2, -1}, {-2, -1}, {6, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, 3}, {-1, 0}, {1, 1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {0, 0}, {0, 0}, {0, -1}, {-1, 5}, {0, -1}, {-1, -1}, {0, 0}, {0, 6}, {7, -1}, {-1, -1}, {7, -1}, {-1, 8}, {-1, 0}, {0, 0}, {-1, -1}, {-19, 14}, {-1, -1}, {2, 14}, {-1, -1}, {-1, -1}, {-1, 0}, {-1, -1}};

bool Off(const char* name) {  // test runs: MSXX_REACH=0, MSXX_WALK=0
  const char* v = std::getenv(name);
  return v && *v == '0';
}
int Map() {  // or -1
  uint32_t loads = 0;
  const uint32_t map = msxx_wide_map(&loads);
  return loads && map < std::size(kGround) ? int(map) : -1;
}
bool Playing() {
  const uint8_t* m = rex::system::kernel_state()->memory()->virtual_membase();
  return Get32(m + kReplay) == 0;
}
bool Reach() {
  static const bool off = Off("MSXX_REACH");
  return msxx_wide() && !off && Playing();
}
bool Walk() {
  static const bool off = Off("MSXX_WALK");
  return msxx_wide() && !off && Playing();
}

// Test record: which attacks of the players were alive where, and what they hit beside the original screen.
struct Seen { int n = 0, lo = 9999, hi = -9999; };
struct Hit { int n = 0, hurt = 0, x = 0; };
bool g_record = false;
int g_attack = 0;
std::map<std::pair<uint32_t, int>, Seen> g_seen;
std::map<std::pair<uint32_t, int>, Hit> g_hits;
int ScreenX(const uint8_t* base, uint32_t object) {
  const uint32_t pose = Get32(base + object + 0x88);
  return pose ? S16(base + pose + 0x18) - S16(base + kCameraX) : 0;
}

// Everything leaves at the wide edges: enemies and what they fire, items, prisoners, what can be shot. The game's three "has this left
// the screen" helpers say that something is outside and on its way out, and nearly all who ask delete it then. What comes in is not
// touched by that. The first time something asks it has the original's edge, so nothing made outside lives longer than it did (the
// players' shots, asked for from inside the code of their weapons, have the wide one at once).
constexpr uint32_t kStep = 0x82CF1954;
bool FromShot(uint32_t lr) {
  return lr >= 0x82252000 && lr < 0x822A2400 && !(lr >= 0x8225A000 && lr < 0x8225C000);
}
bool WideEdge(const uint8_t* base, uint32_t object, uint32_t by) {
  static std::unordered_map<uint32_t, uint32_t> asked;  // object: the step it asked in last
  static uint32_t last = 0, since = 0;
  if (!Reach()) return false;
  const uint32_t step = Get32(base + kStep);
  if (step - last > 2) {  // (a stage begins)
    asked.clear();
    since = step;
  }
  last = step;
  const auto was = asked.find(object);
  const bool first = step - since > 2 && (was == asked.end() || step - was->second > 2);
  asked[object] = step;
  static const char* const log = std::getenv("MSXX_EDGELOG");  // tests; MSXX_EDGE=0: only the players' shots
  static const bool off = Off("MSXX_EDGE");
  if (log) std::printf("ASK %u obj %08X from %08X step %08X x %d first %d\n", step, object, by, Get32(base + object + 8), ScreenX(base, object), first);
  return FromShot(by) || (!first && !off);
}
struct WideLimits {
  WideLimits(uint8_t* base, bool on) : base_(base), on_(on) {
    if (!on_) return;
    left_ = Get32(base + kLeft);
    right_ = Get32(base + kRight);
    Put32(base + kLeft, left_ - msxx_wide_reach());
    Put32(base + kRight, right_ + msxx_wide_reach());
  }
  ~WideLimits() {
    if (!on_) return;
    Put32(base_ + kLeft, left_);
    Put32(base_ + kRight, right_);
  }
  uint8_t* base_;
  bool on_;
  uint32_t left_ = 0, right_ = 0;
};
}  // namespace

// After a load of the screen's left / right limit in a function that only moves a player's shot.
void msxx_wide_shot_left(PPCRegister& r) {
  if (Reach()) r.s64 = r.s32 - msxx_wide_reach();
}
void msxx_wide_shot_right(PPCRegister& r) {
  if (Reach()) r.s64 = r.s32 + msxx_wide_reach();
}
// Before a comparison of a screen x (16.16) with 0 and 320 written into the code itself.
void msxx_wide_shot_x(PPCRegister& r) {
  const int x = r.s32 >> 16;
  if (const int more = msxx_wide_reach(); x >= -more && x < 320 + more && Reach()) r.s64 = int64_t(std::clamp(x, 0, 319)) << 16;
}

extern "C" REX_FUNC(__imp__sub_82245530);
extern "C" REX_FUNC(sub_82245530) {
  WideLimits wide(base, WideEdge(base, ctx.r3.u32, uint32_t(ctx.lr)));
  const uint32_t object = ctx.r3.u32, by = uint32_t(ctx.lr);
  __imp__sub_82245530(ctx, base);
  if (ctx.r3.u32) msxx_ghost_out(object, by);
}
extern "C" REX_FUNC(__imp__sub_82245980);
extern "C" REX_FUNC(sub_82245980) {
  WideLimits wide(base, WideEdge(base, ctx.r3.u32, uint32_t(ctx.lr)));
  const uint32_t object = ctx.r3.u32, by = uint32_t(ctx.lr);
  __imp__sub_82245980(ctx, base);
  if (ctx.r3.u32) msxx_ghost_out(object, by);
}

extern "C" REX_FUNC(__imp__sub_82245268);  // a third one, with its own margins: there the box (x, y, width, height) is made larger
extern "C" REX_FUNC(sub_82245268) {
  const uint32_t object = ctx.r3.u32, by = uint32_t(ctx.lr);
  if (WideEdge(base, object, by)) {
    const uint32_t box = ctx.r4.u32 + rex::memory::detail::PhysicalHostOffset(ctx.r4.u32), own = ctx.r1.u32 - 1024;  // (below the caller's stack)
    const int more = msxx_wide_reach();
    Put32(base + own, uint32_t(S16(base + box) - more) << 16 | uint16_t(S16(base + box + 2)));
    Put32(base + own + 4, uint32_t(S16(base + box + 4) + 2 * more) << 16 | uint16_t(S16(base + box + 6)));
    ctx.r4.u64 = own;
  }
  __imp__sub_82245268(ctx, base);
  if (ctx.r3.u32) msxx_ghost_out(object, by);
}

// Mission 5's boss: once beaten its three parts drive out to the right and stop just past the original's edge, so their rear stood in
// the wide picture until the mission's end. Drawing only: from there on they are drawn driving on, 15 px a step as they came, until they
// are out. Where they are for the game stays: it still throws things out of them.
static uint32_t DrivenOut(uint8_t* base, uint32_t object) {
  if (!Reach() || !msxx_wide_reach()) return 0;
  struct Part { uint32_t handler, waits, after, last, count; };  // its step function; its states once it has stopped; where the first one counts down from 40
  static constexpr Part kParts[] = {{0x823A2870, 0x823A4568, 0x823A4118, 0x823A2C10, 12}, {0x823A30B0, 0x823A4728, 0x823A41F0, 0x823A3460, 10},
                                    {0x823A3A58, 0x823A48E8, 0x823A4330, 0x823A3DE0, 10}};
  for (int up = 0; object >= 0x82D7D6A0 && object < 0x82D7D6A0 + 255 * 196 && up < 5; ++up, object = Get32(base + object + 0x18))
    for (const Part& p : kParts) {
      const uint32_t state = Get32(base + object + 0xC0);
      if (Get32(base + object + 8) != p.handler || !state) continue;
      const uint32_t now = Get32(base + state);
      return now == p.waits ? std::clamp(40 - S16(base + state + p.count), 0, 5) * 15 : now == p.after || now == p.last ? 75 : 0;
    }
  return 0;
}
template <class Draw> static void DrawDriven(uint8_t* base, uint32_t object, Draw draw) {
  const uint32_t by = DrivenOut(base, object) << 16, pose = by ? Get32(base + object + 0x88) : 0;
  const uint32_t x = pose ? Get32(base + pose + 0x18) : 0;
  if (pose) Put32(base + pose + 0x18, x + by);
  draw();
  if (pose) Put32(base + pose + 0x18, x);
}
extern "C" REX_FUNC(__imp__ms_render_list_add_sprite);  // the game's two ways to draw an object
extern "C" REX_FUNC(ms_render_list_add_sprite) { DrawDriven(base, ctx.r3.u32, [&] { __imp__ms_render_list_add_sprite(ctx, base); }); }
extern "C" REX_FUNC(__imp__ms_obj_anim_stream_emit_sprite);
extern "C" REX_FUNC(ms_obj_anim_stream_emit_sprite) { DrawDriven(base, ctx.r3.u32, [&] { __imp__ms_obj_anim_stream_emit_sprite(ctx, base); }); }

// Test runs: player 1 gets a weapon the way an item gives it. The call goes below the caller's stack.
extern "C" REX_FUNC(sub_8227C3C8);
static std::atomic<int> g_arm{-1};
void msxx_arm(int weapon) { g_arm = weapon; }
static void Arm(PPCContext& ctx, uint8_t* base) {
  if (g_arm < 0) return;
  PPCContext own = ctx;
  own.r1.u64 = ctx.r1.u32 - 1024;
  own.r3.u64 = 0;
  own.r4.u64 = uint32_t(g_arm.exchange(-1));
  own.r5.u64 = 0;
  sub_8227C3C8(own, base);
}

// The players, what enemies can hit like them (a vehicle with somebody in it), and the vehicles they left.
static bool PlayersOwn(const uint8_t* base, uint32_t object) {
  static std::array<uint32_t, 4> left{};
  static size_t next = 0;
  for (uint32_t p : {kPlayer, kPlayer + 0xC8}) {
    if (object == p) return true;
    const uint32_t state = Get32(base + p + 0xC0), ride = state ? Get32(base + state + 0x2C) : 0;
    if (ride && std::find(left.begin(), left.end(), ride) == left.end()) left[next++ % left.size()] = ride;
  }
  if (!object) return false;
  const uint32_t body = Get32(base + object + 0x90);
  return (body && (base[body + 3 + rex::memory::detail::PhysicalHostOffset(body)] & 1)) || std::find(left.begin(), left.end(), object) != left.end();
}

// The game asks here which piece of ground is at a place: 82D7CAC0 = x, y (16.16, inside the layer), +32 the
// layer, +40 who asks. Beside a map that ends flat the players get the answer of its last column.
extern "C" REX_FUNC(__imp__sub_8220DB48);
extern "C" REX_FUNC(sub_8220DB48) {
  constexpr uint32_t kAsk = 0x82D7CAC0, kLayers = 0x82D744C0, kSizes = 0x82D74020;
  const uint32_t layer = Get32(base + kAsk + 32);
  if (layer < kLayers || layer >= kLayers + 3 * 136 || !Walk()) return __imp__sub_8220DB48(ctx, base);
  const int map = Map(), x = S16(base + kAsk), start = S16(base + layer + 56) * 16;
  const auto before = [&](int side) { return map < 0 ? 0 : std::max(0, -1 - kEnds[map][side]) * 8; };
  const int first = start + before(0), last = map < 0 ? 0 : start + kGround[map] * 8 - 1 - before(1);
  const bool beside = map >= 0 && ((x < first && kEnds[map][0] < 0) || (x > last && kEnds[map][1] < 0));
  const uint32_t what = beside ? Get32(base + layer + 52) : 0;
  if (!what || S16(base + kSizes + S16(base + what + 4) * 16 + 4) * 2 != kGround[map] || !PlayersOwn(base, Get32(base + kAsk + 40))) {
    return __imp__sub_8220DB48(ctx, base);
  }
  Put16(base + kAsk, std::clamp(x, first, last));
  __imp__sub_8220DB48(ctx, base);
  Put16(base + kAsk, x);
}

// The furthest places in the wide picture with something to stand on, or false if the picture has none (flying). Counted is what
// has its top in the picture and can be reached from where he last stood, with jumps, or while he falls: the level's own ground
// (cells C8 to CB are walls, nobody stands on them) and the floors that are objects (lifts, logs; 32 places of 52 bytes: +4 x, +8 y,
// +44 its shape or -1), so a lift that is not there yet does not count.
struct Feet { int x, y, last, stood, steps; };  // of one player: his place in the level, the height a step ago, the one he last stood at, steps beside a ledge
bool Ground(const uint8_t* base, Feet& p, int& from, int& to) {
  constexpr int kJump = 64, kStep = 16;
  struct Top { int left, right, height; };
  static thread_local std::vector<Top> tops;
  tops.clear();
  constexpr uint32_t kLayers = 0x82D744C0, kSizes = 0x82D74020, kCells = 0x82DAA50C, kFloors = 0x82CF66F8;
  const int x = S16(base + kCameraX), y = S16(base + kCameraX + 4), a = x - 56, b = x + 320 + 56;
  const auto shown = [&](int top) { return top >= y && top <= y + 240; };  // heights count upwards, y + 240 is the picture's top
  const uint32_t cells = Get32(base + kCells);
  const int map = Map();
  for (uint32_t layer = kLayers; layer < kLayers + 3 * 136 && cells; layer += 136) {
    const uint32_t what = Get32(base + layer + 52);
    if (!what) continue;
    const uint32_t size = kSizes + S16(base + what + 4) * 16;
    const int wide = S16(base + size + 4) * 2, high = S16(base + size + 6) * 2, ox = S16(base + layer + 56) * 16, oy = S16(base + layer + 58) * 16;
    if (wide <= 0 || high <= 0) continue;
    const int row = std::max(0, (oy - y - 240) / 8), rows = std::min(high, (oy - y) / 8 + 1);
    const auto flat = [&](int side) { return map < 0 || kGround[map] != wide ? 0 : std::max(0, -1 - kEnds[map][side]); };  // it goes on from there
    const int first = flat(0), last = wide - 1 - flat(1);
    for (int c = (a - ox) >> 3; c <= (b - ox) >> 3; c++) {
      const uint32_t n = uint32_t(std::clamp(c, first, last)), column = cells + 2 * (n + uint16_t(S16(base + cells + 2 * n)));
      for (int i = row; i < rows; i++) {
        const int cell = S16(base + column + 2 * i);
        if (!cell || (cell & 0xFC) == 0xC8 || (i && S16(base + column + 2 * i - 2)) || !shown(oy - i * 8)) continue;
        tops.push_back({ox + c * 8, ox + c * 8 + 8, oy - i * 8});
      }
    }
  }
  for (uint32_t f = kFloors; f < kFloors + 32 * 52; f += 52) {
    const uint32_t shape = Get32(base + f + 44);
    if (!Get32(base + f) || !shape || shape == 0xFFFFFFFF) continue;
    const int l = S16(base + f + 4) + S16(base + shape) * 8, r = l + S16(base + shape + 4) * 8, top = S16(base + f + 8) - S16(base + shape + 2) * 8 + 8;
    if (r > a && l < b && shown(top)) tops.push_back({l, r, top});
  }
  if (tops.empty()) return false;
  if (std::abs(p.stood - p.y) > 240) p.stood = p.y;  // somewhere else now
  int under = 1 << 20;
  for (const Top& t : tops) {
    if (p.x >= t.left && p.x < t.right && std::abs(t.height - p.y) <= kStep) under = t.height;
  }
  p.steps = under == 1 << 20 ? 0 : p.steps + 1;  // a jump passes ledges, and hangs beside one for some 20 steps at the most
  if (p.steps && (p.steps > 24 || under < p.stood)) p.stood = under;
  const int start = !p.steps && p.y < p.last ? p.y + kStep : p.stood + kJump;  // falling, he reaches nothing above him
  p.last = p.y;
  // From him outwards: every piece can be the step to the next higher one (slopes, stairs)
  std::sort(tops.begin(), tops.end(), [](const Top& m, const Top& n) { return m.left < n.left; });
  int lo = 1 << 20, hi = -lo, high = start;
  const auto add = [&](const Top& t) {
    if (t.height <= high) lo = std::min(lo, t.left), hi = std::max(hi, t.right), high = std::max(high, t.height + kJump);
  };
  for (const Top& t : tops) if (t.right > p.x) add(t);
  high = start;
  for (size_t i = tops.size(); i--;) if (tops[i].left <= p.x) add(tops[i]);
  from = lo - x + 2;
  to = hi - x - 3;
  return true;
}

constexpr int kLastBoss = 38;  // the map of Mission 7's last area
// Where a player (or the vehicle he sits in) may stand, set every step.
extern "C" REX_FUNC(__imp__sub_8221C0C8);
extern "C" REX_FUNC(sub_8221C0C8) {
  const uint32_t player = ctx.r3.u32;
  const bool first = player == kPlayer;
  __imp__sub_8221C0C8(ctx, base);
  if (first) Arm(ctx, base);
  if (!Walk()) return;
  const int left = S16(base + kWalk), right = left + S16(base + kWalk + 4), camera = S16(base + kCameraX);
  int from = left - msxx_wide_reach(), to = right + msxx_wide_reach();
  // Past the end of a map there is no ground: it goes on there if it was flat (sub_8220DB48), otherwise he
  // would fall to his death, so he stops where it ends. Never sooner than in the original.
  if (const int map = Map(); map >= 0) {
    if (kEnds[map][0] >= 0) from = std::max(from, std::min(left, kEnds[map][0] * 8 + 8 - camera));
    if (kEnds[map][1] >= 0) to = std::min(to, std::max(right, (kGround[map] - kEnds[map][1]) * 8 - 8 - camera));
  }
  // The same where a ledge ends beside the original picture and nothing follows in the wide one. A gap whose other side can be
  // seen stays open. Whoever is further out already is not pushed back.
  static Feet feet[2] = {{0, 0, 0, 1 << 20, 0}, {0, 0, 0, 1 << 20, 0}};
  Feet& his = feet[!first];
  const uint32_t pose = Get32(base + player + 0x88);
  const int at = pose ? S16(base + pose + 0x18) - camera : 160;
  if (pose) his.x = at + camera, his.y = S16(base + pose + 0x1C);
  if (int l, r; pose && Ground(base, his, l, r)) {
    from = std::max(from, std::min({left, l, std::max(from, at)}));
    to = std::min(to, std::max({right, r, std::min(to, at)}));
  }
  if (Map() == kLastBoss) from = left;  // lava left of the first slab, where the original lets nobody go
  Put16(base + kWalk, from);
  Put16(base + kWalk + 4, to - from);
}

// Test record only.
void msxx_attack_boxes(PPCContext& ctx, uint8_t* base);  // metalslugxx_extras.cpp
extern "C" REX_FUNC(__imp__ms_collision_query_active_hitboxes);
extern "C" REX_FUNC(ms_collision_query_active_hitboxes) {
  msxx_attack_boxes(ctx, base);
  if (ctx.r3.u32) msxx_ghost_attack(ctx.r3.u32);
  if (g_record && ctx.r3.u32 && ctx.r4.u32) {
    g_attack = base[ctx.r4.u32 + 11] & 2;  // bit 1: looks for enemies
    const uint32_t state = Get32(base + kPlayer + 0xC0);
    if (g_attack) {
      auto& s = g_seen[{Get32(base + ctx.r3.u32 + 8), state ? base[state + 0x4F] : 0}];
      const int x = ScreenX(base, ctx.r3.u32);
      ++s.n;
      s.lo = std::min(s.lo, x);
      s.hi = std::max(s.hi, x);
    }
  }
  __imp__ms_collision_query_active_hitboxes(ctx, base);
}
extern "C" REX_FUNC(__imp__ms_collision_process_candidate_hit);
extern "C" REX_FUNC(ms_collision_process_candidate_hit) {
  const uint32_t target = ctx.r4.u32;
  if (!g_record || !g_attack || !target) return __imp__ms_collision_process_candidate_hit(ctx, base);
  const int x = ScreenX(base, target), before = S16(base + target + 0x8C);
  const uint32_t handler = Get32(base + target + 8);
  __imp__ms_collision_process_candidate_hit(ctx, base);
  if (x >= 0 && x < 320) return;
  auto& h = g_hits[{handler, base[0x82D29B77] * 256 + base[0x82D744AE]}];
  ++h.n;
  h.x = x;
  if (S16(base + target + 0x8C) != before) ++h.hurt;
}

// Test record of the rumble: what the game asks of the pads, and which of its 22 patterns it starts.
// Times are the game's own steps (30 a second) and guest milliseconds.
static std::FILE* g_rumble = nullptr;
void msxx_rumble_record(const std::string& file) { g_rumble = std::fopen(file.c_str(), "w"); }
extern "C" REX_FUNC(__imp__ms_xam_input_set_state_checked);
extern "C" REX_FUNC(ms_xam_input_set_state_checked) {
  if (g_rumble) {
    const uint8_t* v = base + ctx.r4.u32;
    std::fprintf(g_rumble, "%u ms step %u pad %u motors %u %u\n", rex::chrono::Clock::QueryGuestUptimeMillis(),
                 Get32(base + 0x82CF1954), ctx.r3.u32, uint32_t(v[0] << 8 | v[1]), uint32_t(v[2] << 8 | v[3]));
    std::fflush(g_rumble);
  }
  __imp__ms_xam_input_set_state_checked(ctx, base);
}
extern "C" REX_FUNC(__imp__sub_823FB6A0);
extern "C" REX_FUNC(sub_823FB6A0) {
  if (g_rumble) {
    std::fprintf(g_rumble, "%u ms step %u player %u pattern %u from %08X\n", rex::chrono::Clock::QueryGuestUptimeMillis(),
                 Get32(base + 0x82CF1954), ctx.r3.u32, ctx.r4.u32, uint32_t(ctx.lr));
  }
  __imp__sub_823FB6A0(ctx, base);
}

// Test runs: starts the record, or writes it and starts again.
void msxx_reach_record(const std::string& file) {
  if (FILE* f = g_record ? std::fopen(file.c_str(), "w") : nullptr) {
    for (auto& [k, v] : g_seen) std::fprintf(f, "attack %08X weapon %d: x %d..%d, %d steps\n", k.first, k.second, v.lo, v.hi, v.n);
    for (auto& [k, v] : g_hits) std::fprintf(f, "side hit m%d a%d on %08X: %d, health lost in %d, last x %d\n", k.second / 256 + 1, k.second % 256, k.first, v.n, v.hurt, v.x);
    std::fclose(f);
  }
  g_seen.clear();
  g_hits.clear();
  g_record = true;
}
