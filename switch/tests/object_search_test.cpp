#include "native68k.h"
#include "slot_scan.h"
#include <array>
#include <cassert>
#include <fstream>

using namespace neogecomp;

struct Memory : M68KBus {
    std::array<uint8_t, 0xa0000> program{};
    std::array<uint8_t, 65536> bytes{};
    uint8_t Read8(uint32_t a) override { return bytes.at(a - 0x100000); }
    void Write8(uint32_t a, uint8_t v) override { bytes.at(a - 0x100000) = v; }
    uint16_t Read16(uint32_t a) override { return Read8(a) * 256 + Read8(a + 1); }
    void Write16(uint32_t a, uint16_t v) override { Write8(a, v >> 8); Write8(a + 1, v); }
    uint16_t Fetch16(uint32_t a) override { return program.at(a) * 256 + program.at(a + 1); }
};

int main() {
    Memory mem;
    std::ifstream("program", std::ios::binary).read(reinterpret_cast<char*>(mem.program.data()), mem.program.size());
    M68K initial(mem);
    initial.UseNativeCode(mem.program.data(), mem.program.size(), nullptr, 0, 0);
    assert(initial.nativeImages & 1);
    initial.pc = 0x98ad4;
    initial.ram = mem.bytes.data();
    initial.a[5] = 0x108000;
    initial.a[6] = 0x101000;
    initial.a[2] = initial.d[7] = 0xdeadbeef;
    initial.flagX = true;
    initial.objectSearch.enabled = true;
    initial.a[1] = 0x10c3b6;
    initial.budget = 119;
    assert(!native::SkipEmptyObjects(initial));
    initial.budget = 500;
    M68K probe = initial;
    probe.a[6] = 0x10c516 - 0x68;
    assert(!native::SkipEmptyObjects(probe));
    probe.a[6] = 0x300000;
    assert(!native::SkipEmptyObjects(probe));
    unsigned checks = 0;
    for (unsigned index = 0; index < 8; ++index) {
        initial.a[1] = 0x10c3b6 + index * 44;
        for (unsigned owner : {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 255u}) {
            mem.bytes[0x1068] = owner;
            for (unsigned mask : {0u, 1u, 2u, 4u, 8u, 16u, 32u, 64u, 128u, 255u}) {
                for (int i = 0; i < 8; ++i)
                    mem.Write16(0x10c3b6 + 44*i + 38 + (i & 1)*2, (mask & (1u << i)) ? 0x100 : 0);
                for (unsigned budget = 1; budget <= 1050; budget += mask ? 13 : 1) {
                    mem.Write16(0x10c516, index);
                    M68K fast = initial, ref = initial;
                    fast.Run(budget, M68K::Mode::Native);
                    const auto cursor = mem.Read16(0x10c516);
                    mem.Write16(0x10c516, index);
                    ref.Run(fast.cycles + fast.objectSearch.savedCycles, M68K::Mode::Interpreter);
                    assert(fast.cycles + fast.objectSearch.savedCycles == ref.cycles);
                    assert(!fast.interpreted && fast.pc == ref.pc && fast.LastTail() == ref.LastTail());
                    assert(fast.SR() == ref.SR() && cursor == mem.Read16(0x10c516));
                    for (int i = 0; i < 8; ++i) assert(fast.a[i] == ref.a[i] && fast.d[i] == ref.d[i]);
                    if (!index && !mask && budget == 338) assert(fast.objectSearch.records == 8);
                    ++checks;
                }
            }
        }
    }
    std::printf("%u object search comparisons passed\n", checks);
}
