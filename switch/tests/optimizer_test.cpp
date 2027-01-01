// Run with optimizer_test.py. No RAM or I/O is allowed in these regions.
#include "native68k.h"
#include <cassert>
#include <cstdlib>
#include <fstream>
#include <iterator>

using namespace neogecomp;

struct Memory : M68KBus {
    std::vector<uint8_t> program;
    uint8_t Read8(uint32_t) override { std::abort(); }
    void Write8(uint32_t, uint8_t) override { std::abort(); }
    uint16_t Read16(uint32_t) override { std::abort(); }
    void Write16(uint32_t, uint16_t) override { std::abort(); }
    uint16_t Fetch16(uint32_t a) override { return program.at(a) * 256 + program.at(a + 1); }
};

int main() {
    Memory mem;
    std::ifstream input("program", std::ios::binary);
    mem.program.assign(std::istreambuf_iterator<char>(input), {});
    M68K initial(mem);
    initial.UseNativeCode(mem.program.data(), mem.program.size(), nullptr, 0, 0);
    assert(initial.nativeImages & 1);
    std::ifstream pcs("pcs");
    unsigned checks = 0;
    for (unsigned pc; pcs >> pc;) {
        for (unsigned flags = 0; flags < 32; ++flags) {
            initial.SetSR(0x2700 | flags);
            initial.pc = pc;
            initial.cycles = 123456;
            initial.a[4] = 0x10C21A - 32 * (flags & 3);
            initial.a[2] = 0xFFFFFFF0;
            initial.d[0] = (flags & 1) ? 0xFFFFFFFF : 0x7FFFFFFF;
            initial.d[1] = (flags & 2) ? 0x80000000 : 1;
            initial.d[3] = 0xBEEF0000 | ((flags & 4) ? 0xFFFF : flags & 3);
            for (unsigned budget = 1; budget <= 192; ++budget) {
                M68K ref = initial, fast = initial;
                ref.Run(initial.cycles + budget, M68K::Mode::Interpreter);
                fast.Run(initial.cycles + budget, M68K::Mode::Native);
                assert(!fast.interpreted);
                assert(ref.pc == fast.pc && ref.cycles == fast.cycles && ref.LastTail() == fast.LastTail());
                assert(ref.SR() == fast.SR());
                for (int i = 0; i < 8; ++i) {
                    assert(ref.a[i] == fast.a[i] && ref.d[i] == fast.d[i]);
                }
                ++checks;
            }
        }
    }
    assert(checks);
    std::printf("%u native/interpreter comparisons passed\n", checks);
}
