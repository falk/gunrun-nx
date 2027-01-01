#include "native68k.h"
#include "slot_scan.h"
#include <array>
#include <cassert>
#include <cstdlib>
#include <fstream>

using namespace neogecomp;

struct Memory : M68KBus {
    std::array<uint8_t, 0x400> program{};
    std::array<uint8_t, 512> bytes{};
    unsigned feeds = 0;
    uint8_t Read8(uint32_t a) override { return bytes.at(a - 0x100000); }
    void Write8(uint32_t a, uint8_t v) override {
        if (a == 0x300001) ++feeds;
        else bytes.at(a - 0x100000) = v;
    }
    uint16_t Read16(uint32_t) override { std::abort(); }
    void Write16(uint32_t, uint16_t) override { std::abort(); }
    uint16_t Fetch16(uint32_t a) override { return program.at(a) * 256 + program.at(a + 1); }
};

int main() {
    Memory mem;
    std::ifstream("program", std::ios::binary).read(reinterpret_cast<char*>(mem.program.data()), mem.program.size());
    M68K initial(mem);
    initial.UseNativeCode(mem.program.data(), mem.program.size(), nullptr, 0, 0);
    assert(initial.nativeImages & 1);
    initial.ram = mem.bytes.data();
    initial.ramSize = mem.bytes.size();
    initial.a[2] = initial.ramBase = 0x100000;
    initial.a[4] = 0x102000;
    initial.flagX = true;
    unsigned checks = 0;
    for (unsigned pc : {0x100, 0x200}) {
        const bool bit0 = pc == 0x100;
        const auto flag = bit0 ? native::SlotFlag::Bit0 : native::SlotFlag::Bit7;
        const unsigned cost = bit0 ? 232 : 200;
        const unsigned mark = bit0 ? 12 : 15;
        M68K probe = initial;
        probe.slotScans.enabled = true;
        probe.budget = cost - 1;
        assert(!native::ScanEmptySlots(probe, 0x102400, flag));
        probe.budget++;
        probe.ramSize = 127;
        assert(!native::ScanEmptySlots(probe, 0x102400, flag));
        probe.ramSize = 512;
        assert(!native::ScanEmptySlots(probe, 0x102100, flag));
        assert(!native::ScanEmptySlots(probe, 0x102401, flag));
        // Every position in the group blocks the fast path. Clearing the
        // live flag immediately makes it eligible again.
        for (unsigned i = 0; i < 8; ++i) {
            mem.bytes[mark + 16 * i] = 255;
            assert(!native::ScanEmptySlots(probe, 0x102400, flag));
            mem.bytes[mark + 16 * i] = 0;
        }
        assert(native::ScanEmptySlots(probe, 0x102400, flag));
        assert(probe.cycles == cost && probe.a[2] == 0x100080 && probe.a[4] == 0x102100);
        for (unsigned flags : {0u, 1u, 128u, 0x800100u, 0xffffffffu}) {
            for (bool enabled : {false, true}) {
                for (unsigned budget = 1; budget <= 4400; ++budget) {
                    mem.bytes.fill(bit0 ? 0xFE : 0x7F);
                    for (int i = 0; i < 32; ++i)
                        if (flags & (1u << i)) mem.bytes[mark + 16*i] = 255;
                    auto before = mem.bytes;
                    mem.feeds = 0;
                    M68K fast = initial, ref = initial;
                    fast.pc = ref.pc = pc;
                    fast.slotScans.enabled = enabled;
                    fast.Run(budget, M68K::Mode::Native);
                    auto after = mem.bytes;
                    const auto feeds = mem.feeds;
                    mem.bytes = before;
                    mem.feeds = 0;
                    // Align on the same guest boundary, restoring the cost
                    // of every elided iteration for the original interpreter.
                    ref.Run(fast.cycles + fast.slotScans.savedCycles, M68K::Mode::Interpreter);
                    assert(fast.cycles + fast.slotScans.savedCycles == ref.cycles);
                    assert(!fast.interpreted && fast.pc == ref.pc && fast.LastTail() == ref.LastTail());
                    assert(fast.SR() == ref.SR() && after == mem.bytes);
                    for (int i = 0; i < 8; ++i) assert(fast.a[i] == ref.a[i] && fast.d[i] == ref.d[i]);
                    assert(mem.feeds == feeds + (bit0 ? 7 * fast.slotScans.skipped / 8 : 0));
                    if (!enabled || flags == 0xffffffffu) assert(!fast.slotScans.skipped);
                    if (enabled && !flags && budget == 4400) {
                        assert(fast.slotScans.skipped == 24 && fast.slotScans.completed == 1);
                    }
                    ++checks;
                }
            }
        }
        mem.bytes.fill(0);
    }
    std::printf("%u slot scan comparisons passed\n", checks);
}
