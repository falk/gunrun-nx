// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../machine/m68k.h"

namespace neogecomp::native {
enum class SlotFlag { Bit0, Bit7 };
bool SkipEmptyObjects(M68K& c);
bool ScanEmptySlots(M68K& c, uint32_t limit, SlotFlag flag);
}
