#pragma once
// SPDX-License-Identifier: GPL-3.0-only
// Mission 3's factory, the big lift with the control box: its floor (the shape at F8830, 8 cells) begins at the left edge
// of the old picture, while the deck is drawn on to the edge of the wide one. For the players' feet it goes on there too;
// for everybody else the lift stays as it is. So does its body above the floor (F8898): under a lift that comes down a
// Slug was caught on the body's left side and carried up. The lift waits for him now, as it does further in: reach.inc.
#include "bridge.h"

namespace lift {
constexpr uint32_t kSlots = 0xe92a, kSlot = 0x2c, kFloor = 0xf8830, kBody = 0xf8898;

// This moving platform is that lift's floor or body, and begins at the old picture's edge
inline bool here(const uint8_t *ram, uint32_t slot, uint32_t shape) {
    const int first = int16_t(bridge::word(ram, slot + 0x1c)) - 16;
    return (bridge::word(ram, slot + 0x26) << 16 | bridge::word(ram, slot + 0x28)) == shape && first > -8 && first < 8;
}

// 1E734: the game has picked the platforms near somebody (a6), one bit each in EABE
template <class Cpu> inline void near(Cpu &c) {
    const uint32_t who = c.a[6] & 0xffff;
    if (!leavers::on || !bridge::player(c.ram, who)) return;
    if (int16_t(bridge::word(c.ram, who + 0x28)) + int16_t(bridge::word(c.ram, 0xc134)) >= 8) return;
    for (int i = 0; i < 8; i++)
        if (here(c.ram, kSlots + i * kSlot, kFloor) || here(c.ram, kSlots + i * kSlot, kBody))
            c.ram[0xeabe] |= uint8_t(1 << i);
}

// 1E7C8: d4 is the column asked for on the platform a0. Up to five before the first are like the first, or in
// the body, whose first is its side, like those inside it.
template <class Cpu> inline void look(Cpu &c) {
    const int column = int16_t(c.d[4]);
    const uint32_t slot = c.a[0] & 0xffff;
    if (!leavers::on || column > 0 || column < -5 || slot < kSlots || slot >= kSlots + 8 * kSlot) return;
    if (!bridge::player(c.ram, c.a[6] & 0xffff)) return;
    if (here(c.ram, slot, kFloor)) c.d[4] &= 0xffff0000u;
    if (here(c.ram, slot, kBody)) c.d[4] = (c.d[4] & 0xffff0000u) | 1;
}
} // namespace lift
