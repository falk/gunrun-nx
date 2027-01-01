// metalslugxx - [Graphics] Widescreen: more of the level at both sides, original scale.
//
// The scene is drawn in pixels into a 320x240 target. With a wide shape the target gets Margin() columns more at
// each side (16:9: 56, 432x240; 16:10: 40, 400x240; 8 px of the finished picture lie past each edge) and
// every vertex of the scene pass moves right by that, so the original picture is the untouched
// middle and the extra columns show what the game's own maps and objects have there. Only drawing
// changes: camera, scrolling, spawning, despawning and hits never read anything set here.
// With the switch off every hook returns without touching a register.

#include <set>
#include <rex/hook.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <rex/logging.h>

#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <rex/cvar.h>
#include "metalslugxx_settings.h"

REXCVAR_DEFINE_INT32(play_area, 0, "Options", "Widescreen: 0 = the players and their shots reach the picture's edges, 1 = the original's limits");

namespace {
int Shape() {  // metalslugxx::kShape...
  static const char* const test = std::getenv("MSXX_WIDE");  // test runs, instead of the setting: 0 = 4:3, 1 = 16:9, 2 = 16:10
  return test ? (*test == '1' ? 0 : *test == '2' ? 1 : 2) : metalslugxx::config().shape;
}
bool Wide() { return Shape() != metalslugxx::kShape43; }
int Margin() { return Shape() == metalslugxx::kShape1610 ? 40 : 56; }
int Width() { return 320 + 2 * Margin(); }

uint32_t g_stride = 0;   // of the vertices being written
bool g_scene = false;    // inside ms_scene_render

// Guest address to host pointer (on Windows, addresses from 0xE0000000 up sit one page higher).
uint8_t* At(uint32_t a) {
  return rex::system::kernel_state()->memory()->virtual_membase() + a +
         rex::memory::detail::PhysicalHostOffset(a);
}
uint32_t R32(uint32_t a) {
  uint32_t v;
  std::memcpy(&v, At(a), 4);
  return __builtin_bswap32(v);
}
float RF(uint32_t a) { return __builtin_bit_cast(float, R32(a)); }
void WF(uint32_t a, float f) {
  const uint32_t v = __builtin_bswap32(__builtin_bit_cast(uint32_t, f));
  std::memcpy(At(a), &v, 4);
}
}  // namespace

bool msxx_wide() { return Wide(); }
int msxx_shape() { return Shape(); }
// How far past the original's edges the player's shots and steps go: 3 px more than the picture shows (53 and 32).
int msxx_wide_reach() {  // how much further than the original's edges the players and their shots go
  static const bool original = REXCVAR_GET(play_area) == 1;
  if (original) return 0;
  return Shape() == metalslugxx::kShape1610 ? 35 : 56;
}
// The finished picture is the console's 1280x720; at 16:10 the window gets its middle 1152x720 (command_processor.cpp).
int msxx_wide_picture() { return Shape() == metalslugxx::kShape1610 ? 1152 : 0; }

// ms_scene_render, first instruction and just before its last call.
void msxx_wide_scene_begin() { g_scene = Wide(); }
void msxx_wide_scene_end() { g_scene = false; }

// 0x823E7848, before the targets are created: r3+0x2C = width of the scene target, its depth surface
// and its texture. (The 320 is stored by a start-up routine that runs before the settings are read.)
void msxx_wide_scene_width(PPCRegister& r3) {
  if (!Wide()) return;
  const uint32_t v = __builtin_bswap32(uint32_t(Width()));
  std::memcpy(At(r3.u32 + 0x2C), &v, 4);
}

// The doubled 640x480 copy: texture width / resolve width (r3, r5), quad width and sampler constant.
void msxx_wide_double_width(PPCRegister& reg) {
  if (Wide()) reg.u64 = 2 * Width();
}
void msxx_wide_double_width_f(PPCRegister& reg) {
  if (Wide()) reg.f64 = 2 * Width();
}

// The game reads its finished picture a little too far up and to the left, so the first line and column would come from the
// opposite edges. The next quad, the final one, reads it this much further on.
static int g_texel_u = 0, g_texel_v = 0;  // of 640 x 480
void msxx_wide_present_texels(int u, int v) {
  g_texel_u = u;
  g_texel_v = v;
}

// Final quad (called from msxx_force_integer_playfield_scale): exactly 3x, 8 px over each edge (the game samples half a pixel to the left and the texture wraps).
void msxx_wide_present_rect(PPCRegister& left, PPCRegister& top, PPCRegister& right,
                            PPCRegister& bottom) {
  left.f64 = 640.0 - Width() * 1.5;
  right.f64 = 640.0 + Width() * 1.5;
  top.f64 = 0.0;
  bottom.f64 = 720.0;
  msxx_wide_present_texels(0, 1);
}

// 0x823F8570: rectangle handed to the demo logo overlay; it stays over the original middle.
void msxx_wide_overlay_rect(PPCRegister& left, PPCRegister& width) {
  if (!Wide()) return;
  left.f64 = 160.0;
  width.f64 = 960.0;
}

bool msxx_menu_page();  // metalslugxx_xbox.cpp

// 0x8243CCC0 ms_d3d_begin_vertices.
void msxx_wide_begin_vertices(PPCRegister& stride) { g_stride = stride.u32; }

// 0x8243CC88 ms_d3d_end_vertices: the reserved vertices are complete. x is the first float.
void msxx_wide_end_vertices(PPCRegister& device) {
  const uint32_t first = R32(device.u32 + 13656);
  const uint32_t bytes = R32(device.u32 + 13664) * 4;
  const uint32_t stride = g_stride;
  if (static const bool log = std::getenv("MSXX_ELEMENTS"); log && !g_scene && first && stride && bytes <= 400) {
    std::string t;
    for (uint32_t o = 0; o < bytes; o += 4) t += (o % stride ? " " : " | ") + std::to_string(RF(first + o));
    static std::set<std::string> seen;
    if (seen.size() < 200 && seen.insert(t).second) REXLOG_INFO("quad stride {}:{}", stride, t);
  }
  if (g_texel_v) {
    if (first && stride == 24 && bytes == 72)
      for (uint32_t o = 0; o + stride <= bytes; o += stride) {
        WF(first + o + 16, RF(first + o + 16) + g_texel_u / 640.0f);
        WF(first + o + 20, RF(first + o + 20) + g_texel_v / 480.0f);
      }
    g_texel_u = g_texel_v = 0;
  }
  if (!g_scene) {
    // 16:10: the brick wall behind the console's menu pages has their logo close to its right edge. The wall alone moves 40 px to the left.
    if (Shape() == metalslugxx::kShape1610 && first && stride == 28 && bytes == 84 && msxx_menu_page() && RF(first) == 0.0f && RF(first + 28) == 1280.0f &&
        RF(first + 60) == 720.0f) {
      for (uint32_t o = 0; o < bytes; o += stride) WF(first + o, RF(first + o) - 40.0f);
    }
    return;
  }
  if (!first || !stride || stride > 64) return;
  float lo = 1e9f, hi = -1e9f;
  for (uint32_t o = 0; o + stride <= bytes; o += stride) {
    lo = std::min(lo, RF(first + o));
    hi = std::max(hi, RF(first + o));
  }
  // Untextured full-width quads are backdrops, fades and flashes: they cover the margins too.
  const bool full = stride == 20 && lo <= 0.0f && hi >= 320.0f;
  for (uint32_t o = 0; o + stride <= bytes; o += stride) {
    float x = RF(first + o);
    if (full && x <= 0.0f) x = std::min(x, float(-Margin()));
    if (full && x >= 320.0f) x = std::max(x, float(320 + Margin()));
    WF(first + o, x + Margin());
  }
}

// 0x82201420: f0 = smallest, f12 = largest x of a sprite (1/4096 px); the game skips it when it is
// outside 0..320. Report one that touches a margin as inside.
void msxx_ghost_bounds(double lo, double hi);  // metalslugxx_ghost.h
void msxx_wide_sprite_bounds(PPCRegister& f0, PPCRegister& f12) {
  if (!Wide()) return;
  msxx_ghost_bounds(f0.f64, f12.f64);
  if (f0.f64 <= (320 + Margin()) * 4096.0 && f12.f64 >= -Margin() * 4096.0) f0.f64 = f12.f64 = 0.0;
}

// ---- Scenery past the ends of a map -----------------------------------------------------------
// wide/<map>.bin (made by scripts/extend.py + pack.py from the user's own copy, local only) holds extra
// 128x128 pages in the map's own palettes and the cells they belong to. They are added to the map's page
// list while it loads, so they scroll, fade and light up with their layer and lie behind every sprite.
namespace {
constexpr uint32_t kFirstPage = 720, kMaxPages = 1024;  // no map uses a page number above 705
struct ExtraCell {
  uint8_t layer, frames;
  int16_t column, row;
  uint16_t page;
};
std::vector<ExtraCell> g_cells;
uint32_t g_map = 0;
}  // namespace

// 0x822043E8, first instruction: r3 = number of the map being loaded.
static uint32_t g_loads = 0;
void msxx_wide_map_begin(PPCRegister& r3) { g_map = r3.u32; ++g_loads; }
uint32_t msxx_wide_map(uint32_t* loads) { *loads = g_loads; return g_map; }  // for test runs

// 0x82204624, before the pages become textures: r3 = page list, r31 = end of the loaded data.
void msxx_wide_map_pages(PPCRegister& r3, PPCRegister& r31, PPCRegister& r21, PPCRegister& r22) {
  g_cells.clear();
  if (!Wide() || g_map > 38) return;
  static const char* const kMaps[39] = {
      "0101", "0102", "0103", "0104", "0201", "0202", "0203", "0204", "0301", "0302", "0303", "0304", "0305",
      "0401", "0402", "0403", "0404", "0405", "0501", "0502", "0503", "0504", "0505", "0506", "0507", "0508",
      "0509", "0510", "0601", "0602", "0603", "0604", "0605", "0606", "0607", "0701", "0702", "0703", "0704"};
  std::ifstream f(std::string("wide/") + kMaps[g_map] + ".bin", std::ios::binary);
  const std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), {});
  if (d.size() < 8 || std::memcmp(d.data(), "XXWD", 4)) return;
  const uint32_t cells = d[4] | d[5] << 8, pages = d[6] | d[7] << 8;
  const uint32_t base = r3.u32 + 32 + 2048 * 4;                    // page 0 of the map
  const uint32_t first = (r31.u32 - base + 16383) / 16384;         // first free 16-KB slot behind the data
  const uint32_t end = base + (first + pages) * 16384;
  const uint32_t start = R32(r22.u32), room = R32(r21.u32);        // the buffer before this map: address, bytes left
  if (d.size() != 8 + cells * 8 + pages * 16388u || pages > kMaxPages - kFirstPage || end - start > room) {
    REXLOG_ERROR("Wide scenery for map {} not used: {} bytes, {} pages, room {}", kMaps[g_map], d.size(), pages, room);
    return;
  }
  for (uint32_t i = 0; i < pages; ++i) {
    const uint8_t* p = d.data() + 8 + cells * 8 + i * 16388;
    const uint32_t entry = p[0] << 24 | (first + i);               // little-endian, as in the file
    std::memcpy(At(r3.u32 + 32 + (kFirstPage + i) * 4), &entry, 4);
    std::memcpy(At(base + (first + i) * 16384), p + 4, 16384);
  }
  g_cells.resize(cells);
  std::memcpy(g_cells.data(), d.data() + 8, cells * sizeof(ExtraCell));
  for (const ExtraCell& c : g_cells) {  // layer 255: one of the map's own pages (column = its number) gets a new picture
    if (c.layer == 255 && uint32_t(c.column) < kFirstPage && c.page < pages) {
      std::memcpy(At(r3.u32 + 32 + c.column * 4), At(r3.u32 + 32 + (kFirstPage + c.page) * 4), 4);
    }
  }
  r31.u64 = end;
  REXLOG_INFO("Wide scenery for map {}: {} cells, {} pages", kMaps[g_map], cells, pages);
}

// 0x821FA56C, before the map's own bounds are looked at: r6 = column, r7 = row, r16 = 0 C, 1 B, 2 A, r25 = the layer's
// record (+12 bit 13: past its ends it repeats itself), r29 = its columns.
bool msxx_wide_cell(PPCRegister& r6, PPCRegister& r7, PPCRegister& r16, PPCRegister& r11, PPCRegister& r25, PPCRegister& r29) {
  for (const ExtraCell& c : g_cells) {
    if (c.column == r6.s32 && c.row == r7.s32 && c.layer == 2 - r16.u32) {
      if (*At(r25.u32 + 12) & 0x20) {
        static uint64_t said = 0;
        if (!(said >> g_map & 1)) {
          said |= uint64_t(1) << g_map;
          REXLOG_INFO("Wide scenery of map number {}: layer {} repeats itself, column {} of {}", g_map, c.layer, c.column, r29.s32);
        }
        if (g_map == 7) return false;  // 0204, the boss of Mission 2: the rails run in a circle, the game's own picture is right
      }
      r11.u64 = kFirstPage + c.page;
      return true;
    }
  }
  return false;
}

// 0x82206E68 ms_render_draw_sprite_page_entry: r4 = page. The map's animation frame applies to extra pages too.
void msxx_fps_bg_shift_page_entry(PPCRegister& r3, uint32_t page);
void msxx_wide_page_frame(PPCRegister& r3, PPCRegister& r4) {
  msxx_fps_bg_shift_page_entry(r3, r4.u32);  // 60fps: the background halfway (one hook only per address)
  if (g_cells.empty() || r4.s32 < int32_t(kFirstPage)) return;
  for (const ExtraCell& c : g_cells) {
    if (c.page + kFirstPage == r4.u32 && c.frames > 1) {
      const uint32_t frame = R32(0x82D95AC0);
      if (frame < c.frames) r4.u64 += frame;
      return;
    }
  }
}

// 0x821F8344, after each row of the Mission 4 waterfall: four 128-px pages wrap within 512 px, which leaves
// the right margin empty at some scroll positions. The leftmost page is then drawn a second time there.
void msxx_wide_waterfall_row(PPCRegister& r11) {
  if (!Wide()) return;
  constexpr uint32_t kCount = 0x82DA9544, kQuads = 0x82D966E0, kPages = 0x82DAB680, kQuadBytes = 96;
  constexpr float kUnit = 4096.0f;  // the queue counts 1/4096 pixel
  const float kLimit = float(320 + Margin() - 512) * kUnit;
  const uint32_t count = R32(kCount);
  if (count < 4 || count >= 48) return;
  for (uint32_t i = count - 4; i < count; ++i) {
    const uint32_t from = kQuads + i * kQuadBytes, to = kQuads + count * kQuadBytes;
    if (RF(from) >= kLimit && RF(from + 24) >= kLimit &&
        RF(from + 48) >= kLimit && RF(from + 72) >= kLimit)
      continue;
    std::memcpy(At(to), At(from), kQuadBytes);
    for (uint32_t v = 0; v < 4; ++v) WF(to + v * 24, RF(from + v * 24) + 512.0f * kUnit);
    std::memcpy(At(kPages + count * 4), At(kPages + i * 4), 4);
    const uint32_t next = __builtin_bswap32(count + 1);
    std::memcpy(At(kCount), &next, 4);
    r11.u64 = count + 1;
    return;
  }
}

// 0x822035F4, after each 8-px column of the tile layer (HUD text, dissolves between screens): column r23 (in
// 1/4096 px), tiles at r25, 40 columns of 32 rows. A dissolve fills whole columns with one tile; then the edge
// column is repeated over the margin (7 columns at each side, 5 at 16:10). Text never fills a column, so it is not repeated.
bool msxx_wide_tile_column(PPCRegister& r23, PPCRegister& r25) {
  constexpr uint32_t kTiles = 0x82D7CB40;
  constexpr int32_t kColumn = 8 << 12, kEnd = 40 * kColumn;
  const int32_t kExtra = Margin() / 8 * kColumn;
  if (!Wide()) return false;
  auto whole = [](uint32_t column) {
    uint16_t first, tile;
    std::memcpy(&first, At(kTiles + column * 64), 2);
    for (uint32_t row = 1; row < 30; ++row) {
      std::memcpy(&tile, At(kTiles + column * 64 + row * 2), 2);
      if (tile != first) return false;
    }
    return true;
  };
  const int32_t x = r23.s32;
  if (x == 0) {  // the left margin is done, or column -1 does not exist: cannot happen from the normal loop
    r23.s64 = kEnd;
    return false;
  }
  if (x >= kEnd && x < kEnd + kExtra && whole(39)) {
    r25.u64 = kTiles + 39 * 64;
    return true;
  }
  if (x >= kEnd) {
    if (!whole(0)) return false;
    r23.s64 = -kExtra;
    r25.u64 = kTiles;
    return true;
  }
  if (x < 0) {
    r25.u64 = kTiles;
    return true;
  }
  return false;
}
