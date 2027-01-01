#pragma once
// Experimental host-only substitutions. Operate on the loaded image, never the ROM set.
// The interpreter fetches and charges each replacement just like any other opcode.
#include <cstdint>
#include <cstring>
#include <vector>

namespace trial {
inline const char* rewrite(std::vector<uint8_t>& image, unsigned pc) {
    if ((pc & 1) || pc < 0x80 || pc > 0x100000 - 110 || image.size() < pc + 110) return nullptr;
    auto* p = image.data() + pc;
    auto word = [p](unsigned i) { return (p[i] << 8) | p[i+1]; };
    auto put = [p](unsigned i, unsigned w) { p[i] = w >> 8; p[i+1] = w; };
    if ((word(0) & 0xF1FF) == 0xD0FC) {
        // ADDA.W #imm,An -> LEA (imm,An),An. Same signed extension, width and CCR.
        unsigned reg = (word(0) >> 9) & 7;
        put(0, 0x41E8 | (reg << 9) | reg);
        return "stride";
    }
    // Experimental only. Keep the watchdog write on the first iteration of
    // this 256-slot scan. Retarget its back edge to the bit test on repeats.
    if (word(0) == 0x13C0 && word(2) == 0x30 && word(4) == 1 &&
        word(6) == 0x08AA && word(8) == 0 && word(10) == 12 &&
        word(12) == 0x6700 && word(14) == 40 &&
        word(54) == 0xD8FC && word(56) == 32 && word(58) == 0xD4FC && word(60) == 16 &&
        word(62) == 0xB9FC && word(68) == 0x66BA) {
        put(68, 0x66C0);
        return "watchdog-on-entry";
    }
    // A four-test scan of one indexed status byte. Test the byte once:
    // zero skips all four tests, negative skips the lower three as before.
    // The branch target increments the index, replacing all five flags.
    if (word(0) == 0x0831 && word(2) == 7 && word(4) == 0x1000 &&
        word(6) == 0x6600 && word(8) == 94 &&
        word(10) == word(0) && word(12) == 1 && word(14) == word(4) &&
        word(16) == 0x6700 && word(18) == 16 &&
        word(34) == word(0) && word(36) == 0 && word(38) == word(4) &&
        word(40) == 0x6700 && word(42) == 28 &&
        word(70) == word(0) && word(72) == 6 && word(74) == word(4) &&
        word(76) == 0x6700 && word(78) == 24 &&
        word(102) == 0x0641 && word(104) == 32 && word(106) == 0x51C8 && word(108) == 0xFF94) {
        put(0, 0x4A31);  // TST.B (d8,A1,D1.W)
        put(2, word(4));
        put(4, 0x6760);  // BEQ.S to the increment
        put(6, 0x6B00);  // BMI.W to the same target
        return "zero-byte";
    }
    // A bit-7 test-and-clear followed by a forward skip over the occupied case.
    // The following two loads + compare use no old flags. The skipped path's
    // LEAs preserve X, then CMPA replaces NZVC before the loop branch.
    if (word(0) != 0x08AA || word(2) != 7 || word(4) != 15 || word(6) != 0x6700 ||
        word(8) != 66 || word(10) != 0x7E00 || word(12) != 0x7C00 ||
        word(14) != 0x3E2A || word(18) != 0x3C2A || word(22) != 0xBE46 ||
        word(24) != 0x6600 || word(26) < 4 || word(26) > 46 ||
        word(74) != 0x49EC || word(76) != 32 || word(78) != 0x45EA || word(80) != 16 ||
        word(82) != 0xB9FC || word(88) != 0x66A6) return nullptr;
    // TST.B / BPL.S skips the write on empty RAM slots. Keep BCLR for
    // occupied slots. Shorten the following BNE.W to fit the original space.
    unsigned disp = word(26) - 2;
    std::memmove(p + 12, p + 10, 14);
    std::memmove(p + 6, p, 6);
    put(0, 0x4A2A);
    put(2, 15);
    put(4, 0x6A00 | (74 - 6));
    put(26, 0x6600 | disp);
    return "slots";
}
}
