// The button pictures and words of the game's own menus follow what player 1 used last (rex::options::device): the key that
// does it, or the pad's button with that pad's own marks. On an Xbox pad and a Steam Deck the game's own pictures stay as they
// are. Everything here is drawn by this file; nothing of the game's files changes. Included by metalslugxx_xbox.cpp.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <rex/logging.h>
#include <rex/options.h>
#include <rex/system/xmemory.h>

#include "../menu/text.h"
#include "metalslugxx_pads.h"

namespace button_art {
using recomp::text::Canvas;
using recomp::text::Color;
constexpr int kSide = 20;  // the game's A, B, X and Y are 20 x 20
using Art = std::array<uint32_t, kSide * kSide>;  // alpha, red, green, blue from the top byte down
enum { A, B, X, Y };

inline uint32_t Over(uint32_t under, uint32_t rgb, float a) {  // straight alpha
  a = std::clamp(a, 0.0f, 1.0f);
  const float ua = float(under >> 24) / 255, out = a + ua * (1 - a);
  if (out <= 0) return 0;
  uint32_t v = uint32_t(out * 255 + 0.5f) << 24;
  for (const int s : {16, 8, 0}) v |= uint32_t((float(rgb >> s & 255) * a + float(under >> s & 255) * ua * (1 - a)) / out + 0.5f) << s;
  return v;
}
// How much of each point a shape covers: 4 x 4 looks at `inside`
template <typename F> void Shape(Art& art, uint32_t rgb, F inside) {
  for (int y = 0; y < kSide; ++y)
    for (int x = 0; x < kSide; ++x) {
      int n = 0;
      for (int k = 0; k < 16; ++k) n += inside(x + (k % 4 + 0.5f) / 4 - 10, y + (k / 4 + 0.5f) / 4 - 10);
      if (n) art[size_t(y * kSide + x)] = Over(art[size_t(y * kSide + x)], rgb, n / 16.0f);
    }
}
inline auto Round(float w, float h, float r, float dy = 0) {  // a rounded box, w x h around the middle
  return [=](float x, float y) {
    const float a = std::max(std::abs(x) - w / 2 + r, 0.0f), b = std::max(std::abs(y - dy) - h / 2 + r, 0.0f);
    return a * a + b * b <= r * r;
  };
}
inline auto Disc(float r, float cx = 0, float cy = 0) {
  return [=](float x, float y) { return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r; };
}
inline auto Line(float ax, float ay, float bx, float by, float w) {
  return [=](float x, float y) {
    const float dx = bx - ax, dy = by - ay, t = std::clamp(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
    const float ex = x - ax - t * dx, ey = y - ay - t * dy;
    return ex * ex + ey * ey <= w * w / 4;
  };
}
// Letters of the menu's own dot fonts, their middle at (x, y)
inline void Letters(Art& art, const std::string& s, float x, float y, uint32_t rgb) {
  const bool small = s.size() > 2;
  const int wide = int(s.size()) * (small ? 4 : 6) - 1, high = small ? 5 : 7;
  std::array<uint32_t, kSide * kSide> dots{};
  const Canvas canvas{dots.data(), kSide, kSide};
  const float left = std::floor(x + 10 - wide / 2.0f + 0.5f), top = std::floor(y + 10 - high / 2.0f + 0.5f);
  if (small) canvas.SmallText(left, top, 1, {255, 255, 255, 255}, s.c_str());
  else canvas.Chars(left, top, 1, s.c_str(), s.size(), {255, 255, 255, 255});
  for (size_t i = 0; i < dots.size(); ++i) if (dots[i]) art[i] = Over(art[i], rgb, 1);
}

// The round button the game's own ones are, in one dark colour
inline Art Button() {
  Art art{};
  Shape(art, 0xFFFFFF, Disc(9.6f));
  for (auto& p : art) p = (p >> 24) / 3 << 24 | (p & 0xFFFFFF);  // (the soft edge)
  Shape(art, 0xF4F4F4, Disc(8.6f));
  Shape(art, 0x34363C, Disc(7.2f));
  return art;
}
inline Art PlayStation(int which) {
  Art art = Button();
  if (which == A) Shape(art, 0x8FB4FF, Line(-3, -3, 3, 3, 1.9f)), Shape(art, 0x8FB4FF, Line(3, -3, -3, 3, 1.9f));
  if (which == B) Shape(art, 0xFF7A7A, [](float x, float y) { const float r = std::sqrt(x * x + y * y); return r <= 4.4f && r >= 2.6f; });
  if (which == X) Shape(art, 0xFF9AD8, [](float x, float y) { const float r = std::max(std::abs(x), std::abs(y)); return r <= 4 && r >= 2.4f; });
  if (which == Y)
    for (const auto& l : {Line(0, -4, 4, 2.8f, 1.7f), Line(4, 2.8f, -4, 2.8f, 1.7f), Line(-4, 2.8f, 0, -4, 1.7f)}) Shape(art, 0x7CE0B4, l);
  return art;
}
// The letters where a Nintendo pad has them: the button at the bottom is its B
inline Art Nintendo(int which) {
  Art art = Button();
  constexpr const char* letters[] = {"B", "A", "Y", "X"};
  Letters(art, letters[which], 0, 0, 0xFFFFFF);
  return art;
}
// A pad whose marks nobody knows: where the button is among the four
inline Art Place(int which) {
  Art art = Button();
  constexpr float at[4][2] = {{0, 3.9f}, {3.9f, 0}, {-3.9f, 0}, {0, -3.9f}};
  for (int i = 0; i < 4; ++i) Shape(art, i == which ? 0xFFFFFF : 0x80848C, Disc(i == which ? 2.5f : 1.5f, at[i][0], at[i][1]));
  return art;
}
// A key, as the game's own LB and RB look
inline Art KeyCap(const std::string& key) {
  static const std::map<std::string, std::string> brief = {
      {"Return", "ENT"}, {"NumpadEnter", "ENT"}, {"Escape", "ESC"}, {"Space", "SPC"}, {"Backspace", "BKS"}, {"Delete", "DEL"}, {"Insert", "INS"}, {"Home", "HOM"},
      {"End", "END"}, {"PageUp", "PGU"}, {"PageDown", "PGD"}, {"Shift", "SHF"}, {"Control", "CTL"}, {"Alt", "ALT"}, {"Tab", "TAB"},
      {"Comma", ","}, {"Period", "."}, {"NumpadPlus", "N+"}, {"NumpadMinus", "N-"}, {"NumpadStar", "N*"}, {"NumpadSlash", "N/"}};
  Art art{};
  Shape(art, 0x1E2226, Round(19, 18.5f, 4, 0.5f));
  Shape(art, 0x8C9094, Round(17.4f, 16.6f, 3, 0));
  Shape(art, 0xECEEEE, Round(17, 14.6f, 3, -0.9f));
  constexpr uint32_t ink = 0x3A3D42;
  const float y = -1;
  const int way = key == "Up" ? 0 : key == "Down" ? 1 : key == "Left" ? 2 : key == "Right" ? 3 : -1;
  if (way >= 0) {
    Shape(art, ink, [&](float px, float py) {
      py -= y;
      const float along = way == 0 ? -py : way == 1 ? py : way == 2 ? -px : px, across = std::abs(way < 2 ? px : py);
      return (along >= 0 && along <= 4.5f && across <= 4.5f - along) || (along < 0 && along >= -4 && across <= 1.2f);
    });
    return art;
  }
  const auto at = brief.find(key);
  Letters(art, at != brief.end() ? at->second : key.rfind("Numpad", 0) == 0 ? "N" + key.substr(6) : key.substr(0, 3), 0, y, ink);
  return art;
}
inline Art Draw(int device, int which) {
  constexpr int actions[4] = {metalslugxx::kMoveA, metalslugxx::kMoveB, metalslugxx::kMoveX, metalslugxx::kMoveY};
  if (device == 2) return PlayStation(which);
  if (device == 3) return Nintendo(which);
  if (device == 4) return Place(which);
  return KeyCap(metalslugxx::KeyName(0, actions[which]));
}

// ---- in the game's memory
struct Picture {
  uint32_t texture, fetch[3];
  int which;
  Art own, last;
  std::string shown;
};
inline std::vector<Picture> g_pictures;
inline std::atomic<bool> g_original{false};  // How to Play is open: the game's own pictures
inline uint32_t Word(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
// Where the points of a 32 bit picture are (the console's own order when it is tiled)
inline uint32_t PlaceOf(uint32_t x, uint32_t y, uint32_t pitch, bool tiled) {
  if (!tiled) return (y * pitch + x) * 4;
  const uint32_t macro = ((x >> 5) + (y >> 5) * (pitch >> 5)) << 9, micro = ((x & 7) + ((y & 6) << 2)) << 2;
  const uint32_t o = macro + ((micro & ~15u) << 1) + (micro & 15) + ((y & 8) << 5) + ((y & 1) << 4);
  return ((o & ~511u) << 3) + ((o & 448) << 2) + (o & 63) + ((y & 16) << 7) + ((((y & 8) >> 2) + (x >> 3) & 3) << 6);
}
template <typename F> void EachPoint(uint8_t* base, const Picture& p, F one) {
  // (the game's own address, as its Direct3D keeps it; from E0000000 on they lie 4 KB further in ours, except on x86-64 Linux)
  const uint32_t address = p.fetch[1] & 0xFFFFF000;
  uint8_t* const at = base + address + rex::memory::detail::PhysicalHostOffset(address);
  const uint32_t pitch = (p.fetch[0] >> 22 & 0x1FF) * 32;
  for (uint32_t y = 0; y < kSide; ++y)
    for (uint32_t x = 0; x < kSide; ++x) one(at + PlaceOf(x, y, pitch, p.fetch[0] >> 31), y * kSide + x);
}
inline Art Read(uint8_t* base, const Picture& p) {
  Art art;
  EachPoint(base, p, [&](uint8_t* at, size_t i) { art[i] = Word(at); });
  return art;
}
// A picture was loaded. Only the four are kept, and only as they are expected: 20 x 20, 32 bits, bytes swapped as usual.
inline void Loaded(uint8_t* base, const std::string& name, uint32_t texture) {
  std::erase_if(g_pictures, [&](const Picture& p) { return p.texture == texture; });
  const size_t dot = name.rfind(".png");
  if (dot == std::string::npos || dot < 10 || name.compare(dot - 10, 9, "imgButton")) return;
  const size_t which = std::string("ABXY").find(name[dot - 1]);
  if (which == std::string::npos) return;
  Picture p{texture, {}, int(which), {}, {}, ""};
  for (uint32_t i = 0; i < 3; ++i) p.fetch[i] = Word(base + texture + 28 + i * 4);
  if ((p.fetch[1] & 0xFF) != 0x86 || p.fetch[2] != ((kSide - 1) << 13 | (kSide - 1))) {
    REXLOG_INFO("button pictures: {} is not as expected ({:08X} {:08X} {:08X})", name, p.fetch[0], p.fetch[1], p.fetch[2]);
    return;
  }
  p.own = p.last = Read(base, p);
  if (std::getenv("MSXX_TEXTS")) REXLOG_INFO("button pictures: {} {:08X} {:08X} {:08X} mips {:08X} {:08X}, {:08X}", name, texture, p.fetch[0], p.fetch[1], Word(base + texture + 40), Word(base + texture + 48), p.own[210]);
  g_pictures.push_back(p);
}
// At every picture shown: the button pictures as the device wants them. One that is no longer what was put there is the game's
// again (its memory went to something else).
inline void Step(uint8_t* base) {
  const int device = g_original ? 1 : int(rex::options::device);
  for (size_t i = 0; i < g_pictures.size();) {
    Picture& p = g_pictures[i];
    constexpr int actions[4] = {metalslugxx::kMoveA, metalslugxx::kMoveB, metalslugxx::kMoveX, metalslugxx::kMoveY};
    const std::string want = std::to_string(device) + (device ? "" : metalslugxx::KeyName(0, actions[p.which]));
    if (p.shown == want) { ++i; continue; }
    bool same = true;
    for (uint32_t k = 0; k < 3; ++k) same &= Word(base + p.texture + 28 + k * 4) == p.fetch[k];
    if (!same || Read(base, p) != p.last) {
      if (std::getenv("MSXX_TEXTS")) REXLOG_INFO("button pictures: {:08X} given up, {}", p.texture, same);
      g_pictures.erase(g_pictures.begin() + long(i));
      continue;
    }
    p.last = device == 1 || (!device && metalslugxx::KeyName(0, actions[p.which]).empty()) ? p.own : Draw(device, p.which);
    EachPoint(base, p, [&](uint8_t* at, size_t k) {
      const uint32_t v = p.last[k];
      at[0] = uint8_t(v >> 24), at[1] = uint8_t(v >> 16), at[2] = uint8_t(v >> 8), at[3] = uint8_t(v);
    });
    p.shown = want;
    if (std::getenv("MSXX_TEXTS")) REXLOG_INFO("button pictures: {:08X} is {}", p.texture, want);
    ++i;
  }
}

// ---- words that name a button (English in every language of the game; one that is no such text stays)
inline std::string Shown(const std::string& key) {
  static const std::map<std::string, std::string> words = {{"Return", "Enter"}, {"NumpadEnter", "Keypad Enter"}, {"Control", "Ctrl"}, {"PageUp", "Page Up"},
      {"PageDown", "Page Down"}, {"NumpadPlus", "Keypad +"}, {"NumpadMinus", "Keypad -"}, {"NumpadStar", "Keypad *"}, {"NumpadSlash", "Keypad /"}};
  const auto at = words.find(key);
  return at != words.end() ? at->second : key.rfind("Numpad", 0) == 0 ? "Keypad " + key.substr(6) : key;
}
inline std::string Words(const std::string& text) {
  const int device = rex::options::device;
  const bool title = text == "Press A or START button", capitals = text == "PRESS A OR START BUTTON";
  std::string now;
  if (title || capitals) {
    if (device == 1) return text;
    const std::string a = Shown(metalslugxx::KeyName(0, metalslugxx::kMoveA)), start = Shown(metalslugxx::KeyName(0, metalslugxx::kMoveStart));
    if (device == 0 && a.empty() && start.empty()) return text;
    now = device == 2 ? "Press Cross or OPTIONS button" : device == 3 ? "Press B or + button" : device == 4 ? "Press START button"
          : "Press " + a + (a.empty() || start.empty() ? "" : " or ") + start;
    if (capitals) for (char& c : now) c = char(c >= 'a' && c <= 'z' ? c - 32 : c);
    return now;
  }
  // The character select asks the other player to join: with the key that player has, if any
  if (text == "PRESS START" && !device)
    if (const std::string start = Shown(metalslugxx::KeyName(1, metalslugxx::kMoveStart)); !start.empty()) {
      now = "PRESS " + start;
      for (char& c : now) c = char(c >= 'a' && c <= 'z' ? c - 32 : c);
      return now;
    }
  return text;
}
}  // namespace button_art
