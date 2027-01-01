// Run with ram_poll_test.py. The program and its native translation are temporary.
#include "native68k.h"
#include <array>
#include <cassert>
#include <cstdlib>
#include <fstream>

using namespace neogecomp;

struct Memory : M68KBus {
    std::array<uint8_t, 336> program{};
    uint8_t bytes[2]{};
    unsigned accesses = 0;
    uint8_t Read8(uint32_t a) override { ++accesses; return bytes[a & 1]; }
    void Write8(uint32_t a, uint8_t v) override { ++accesses; bytes[a & 1] = v; }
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
    initial.ram = mem.bytes;
    initial.ramBase = 0x100000;
    initial.a[0] = initial.ramBase + 2;
    initial.a[1] = initial.ramBase + 1;
    initial.d[2] = 255;
    initial.d[3] = 0x12345678;
    initial.flagX = true;
    for (unsigned pc : {0x100, 0x110, 0x120, 0x130, 0x140}) {
        for (unsigned size : {0, 1, 2}) { // bus, mixed, direct RAM
            for (unsigned byte : {0, 4, 5, 8, 255}) {
                for (unsigned budget = 1; budget <= 256; ++budget) {
                    M68K ref = initial, fast = initial;
                    ref.pc = fast.pc = pc;
                    ref.ramSize = fast.ramSize = size;
                    mem.bytes[0] = byte;
                    mem.bytes[1] = 5;
                    mem.accesses = 0;
                    ref.Run(budget, M68K::Mode::Interpreter);
                    const auto accesses = mem.accesses;
                    const auto result = mem.bytes[0];
                    mem.bytes[0] = byte;
                    mem.accesses = 0;
                    fast.Run(budget, M68K::Mode::Native);
                    assert(fast.pc == ref.pc && fast.cycles == ref.cycles && fast.LastTail() == ref.LastTail());
                    assert(fast.d[3] == ref.d[3] && fast.SR() == ref.SR() && mem.bytes[0] == result);
                    if (!size) assert(mem.accesses == accesses);
                }
            }
        }
    }
}
