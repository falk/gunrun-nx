// For 2, 2 Turbo and X: with Full width everything that leaves the picture is removed a little past the edge of the WIDE
// picture: enemies, shots, items, prisoners, scenery. The cartridge asks two shared tests whether a thing has left the
// 4:3 picture and deletes it then. For these the thing's outline {left, top, width, height}, which the test reads, is
// replaced by one that is wider by the added strip at both sides. That is the same as a wider picture. Whatever APPEARS
// does so where and when it always did: the few places that ask the same tests whether something is in view yet, may
// start, fire or turn (foe_stay in exec.c, their return addresses) keep the old edge. Things that compare their screen x
// with a limit of their own are in foe_owns (exec.c). There the interpreter runs the few instructions up to the branch.
#define FOE_BOX 0x3c8

int foe_pad;       // The width of one added strip while somebody plays with Full width, or 0
uint8_t *foe_rom;  // The program

static int foe_stays(uint32_t back) {
    for (unsigned i = 0; i < sizeof foe_stay / sizeof *foe_stay; i++)
        if (foe_stay[i] == back) return 1;
    return 0;
}

static uint32_t foe_long(uint32_t at) { return (uint32_t)bus_peek16(at) << 16 | bus_peek16(at + 2); }

// One of the tests is entered. `box`: the address of the outline (a0), `self`: the thing (a6; it begins with its step),
// `stack`: a7. The outline to use.
static uint32_t foe_box(uint32_t box, uint32_t self, uint32_t stack) {
    if (!foe_pad || foe_stays(foe_long(stack))) return box;
    for (int i = 0; i < 8; i += 2) {
        int v = bus_peek16(box + i) + (i == 0 ? -foe_pad : i == 4 ? 2 * foe_pad : 0);
        foe_rom[FOE_BOX + i] = (uint8_t)(v >> 8);
        foe_rom[FOE_BOX + i + 1] = (uint8_t)v;
    }
    return FOE_BOX;
}

// The code before one of the branches of foe_owns
static int foe_under_way(uint32_t pc) {
    if (!foe_pad) return 0;
    for (unsigned i = 0; i < sizeof foe_owns / sizeof *foe_owns; i++)
        if (pc >= foe_owns[i].from && pc <= foe_owns[i].branch) return 1;
    return 0;
}

// At one of these branches: in the added strip the thing stays, whatever the compare says. The cycles, or 0.
static int foe_own(uint32_t pc, uint32_t self) {
    if (!foe_pad) return 0;
    for (unsigned i = 0; i < sizeof foe_owns / sizeof *foe_owns; i++) {
        if (foe_owns[i].branch != pc) continue;
        int x = (int16_t)bus_peek16(self + 0x3c) + foe_owns[i].add, limit = foe_owns[i].limit;
        int stays = foe_owns[i].kind == 'U' ? x >= -foe_pad && x < limit + foe_pad
            : foe_owns[i].kind == 'L'       ? x >= limit - foe_pad
                                            : x < limit + foe_pad;
        if (!stays) return 0;
        m68k_set_reg(M68K_REG_PC, foe_owns[i].stay);
        return foe_owns[i].cycles;
    }
    return 0;
}
