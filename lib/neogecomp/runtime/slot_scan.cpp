// SPDX-License-Identifier: GPL-3.0-only
#include "slot_scan.h"

namespace neogecomp::native {

// Metal Slug 2 / Turbo. Batch the null-pointer arm of the eight-record
// search. Leave all candidate handling (including parent checks) to the ROM.
bool SkipEmptyObjects(M68K& c) {
    constexpr uint32_t base = 0x10C3B6, stride = 44, end = base + 8 * stride;
    if (!c.objectSearch.enabled || !c.ram || c.romWait || c.accessWait || c.cycles >= c.budget ||
        c.ramBase != 0x100000 || c.ramSize < 0x10000 || c.a[5] != 0x108000 ||
        c.a[6] < c.ramBase || c.a[6] > 0x10FFFF - 0x68) return false;

    uint8_t* cursor = c.ram + (end - c.ramBase);
    const unsigned index = cursor[1];
    const uint32_t owner = c.a[6] + 0x68;
    if (cursor[0] || index > 6 || c.a[1] != base + index * stride ||
        owner == end || owner == end + 1) return false;

    // Unrolled 68000 estimate: MOVEQ/MOVE.B (16), TST.L/BNE.S (24 per
    // record), SUBA.L A2,A2 (8), ADDQ.W (16), LEA (8), CMPA.L (14)
    // and BCS.W (10 taken, 12 falling through). Never cross a scheduler event.
    const auto available = c.budget - c.cycles;
    for (unsigned count : {4u, 2u}) {
        if (index + count > 8) continue;
        const unsigned exitCost = index + count == 8 ? 2 : 0;
        const unsigned cost = 72 + 24 * count + exitCost;
        if (available < cost) continue;
        const auto* ptr = c.ram + (c.a[1] - c.ramBase) + 38;
        unsigned occupied = 0;
        for (unsigned i = 0; i < count; ++i, ptr += stride)
            occupied |= ptr[0] | ptr[1] | ptr[2] | ptr[3];
        if (occupied) continue;

        // Only one index can equal the owner. At least one null load
        // therefore cleared A2. ADDQ on the bounded cursor clears X.
        const unsigned self = c.ram[owner - c.ramBase];
        c.d[7] = self;
        c.a[2] = 0;
        c.a[1] += count * stride;
        c.readTime = c.cycles + 16 + 24 * count + 8 + 4;
        cursor[1] = index + count;
        c.flagX = false;
        c.Sub(c.a[1], end, 2, false, false, false);
        c.cycles += cost;
        c.objectSearch.records += count;
        // Scalar cost: 128 per null record, 90 for the owner shortcut.
        const unsigned discount = self >= index && self < index + count ? 38 : 0;
        c.objectSearch.savedCycles += 128 * count - discount + exitCost - cost;
        return true;
    }
    return false;
}

bool ScanEmptySlots(M68K& c, uint32_t limit, SlotFlag flag) {
    // Rebuild the mask from the live RAM bytes. No index to invalidate on a
    // guest write, interrupt, restored state or interpreter/native transition.
    if (!c.slotScans.enabled || !c.ram || c.romWait || c.accessWait || c.cycles >= c.budget) return false;

    constexpr unsigned count = 8;
    const bool bit0 = flag == SlotFlag::Bit0;
    // Model an unrolled 68000 scan. BTST #0,d16(A2) / BNE.S costs 16+8
    // on an empty slot, TST.B d16(A2) / BMI.S costs 12+8. The group ends
    // with two LEAs, CMPA.L #limit,A4 and a taken BNE. The bit-0 loop's
    // watchdog store runs in the original code once before each group.
    const unsigned test = bit0 ? 24 : 20;
    const unsigned cost = count * test + 8 + 8 + 14 + 10;
    if (c.budget - c.cycles < cost) return false;

    // Leave the terminal iteration, partial groups and unusual pointers to
    // the original code. No group can cross an event or touch a bus device.
    const uint32_t remaining = limit - c.a[4];
    if (c.a[4] >= limit || remaining > 256 * 32 || remaining <= count * 32 || remaining % 32) return false;
    const uint32_t offset = c.a[2] - c.ramBase;
    if (offset >= c.ramSize || c.ramSize - offset < count * 16) return false;

    const uint8_t* flags = c.ram + offset + (bit0 ? 12 : 15);
    const unsigned mask = bit0 ? 1 : 128;
    unsigned occupied = 0;
    for (unsigned i = 0; i < count; ++i) occupied |= flags[i * 16];
    if (occupied & mask) return false;

    c.readTime = c.cycles + (count - 1) * test + (bit0 ? 8 : 4);
    c.a[2] += count * 16;
    c.a[4] += count * 32;
    c.Sub(c.a[4], limit, 2, false, false, false); // CMPA leaves X unchanged
    c.cycles += cost;
    c.slotScans.skipped += count;
    c.slotScans.savedCycles += count * (bit0 ? 94 : 70) - cost - (bit0 ? 16 : 0);
    return true;
}

} // namespace neogecomp::native
