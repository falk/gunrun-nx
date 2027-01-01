#pragma once
#include "neogeo.h"

inline constexpr int kAutoPlayFrom = 900;

// Identical inputs for the host guest-cycle profiler and the Switch autotest.
inline void gameplay_script(int f, std::uint32_t& p1, std::uint32_t& sys) {
  p1 = 0;
  if ((f >= 20 && f < 28) || (f >= 40 && f < 48)) sys |= neogecomp::NeoGeo::kCoin1;
  if (f >= 60 && f < kAutoPlayFrom && (f % 70) < 8) sys |= neogecomp::NeoGeo::kStart1;
  if (f >= 180 && f < kAutoPlayFrom && (f % 40) < 4) p1 |= 1u << 4;
  if (f >= kAutoPlayFrom) {
    p1 |= 1u << 3;
    if (f % 6 < 3) p1 |= 1u << 4;
    if (f % 90 >= 40 && f % 90 < 48) p1 |= 1u << 5;
    if (f % 110 >= 70 && f % 110 < 76) p1 |= 1u << 6;
    if (f % 600 < 8) sys |= neogecomp::NeoGeo::kCoin1;
    if (f % 600 >= 30 && f % 600 < 38) sys |= neogecomp::NeoGeo::kStart1;
  }
}
