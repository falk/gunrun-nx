// With the full width everything that leaves the picture is removed a little past the edge of the WIDE picture (3, 4 and
// 5, Extended): enemies, shots, items, prisoners, scenery. The cartridge asks one of three shared tests whether a thing
// has left the 4:3 picture, and deletes it then. The outline the test has just read (d0: left and top, d1: width and
// height) is made wider by the added strip at both sides, which is the same as a wider picture. Whatever APPEARS does so
// where and when it always did: the few places that ask the same tests whether something is in view yet, may start, turn
// or fire (kStay, their return addresses) keep the old edge. Things with a limit of their own are in kOwn.
// A few shots hold something of the enemy that fired them (it fires again when the shot has gone, or counts them). They
// give it back at the moment they would have been deleted, and fly on without it: their link to that enemy (+0xC) is
// marked in its top byte, which no address uses, and what they give back at their real end goes nowhere.
#pragma once
#include <algorithm>
#include <cstdint>
#include <iterator>

#ifndef MARGIN_GAME
#define MARGIN_GAME 3
#endif

namespace foe {
inline int pad = 0; // The width of one added strip while somebody plays with Full width, or 0

struct Slot {
    uint32_t back;       // The call
    int at, value;       // Written to the enemy's field `at`; value -1: the field, a word, goes down by one
    bool outward;        // The test turns down only what moves outwards
};

// A compare of the thing's own screen x with a number, and the branch after it that decides
struct Own {
    uint32_t branch;
    char kind;   // It stays while U: 0 <= x + add < limit, L: x >= limit, R: x < limit
    int limit, add;
};
#if MARGIN_GAME == 4
constexpr uint32_t kX = 0x3C, kTest[] = {0xB1C1E, 0xB1CA2, 0xB1D20}, kGive[] = {0x3DDF4, 0x1903C, 0x19152, 0x12E14};
constexpr uint32_t kGone = 0x1FDA; // The step of a thing that is being deleted
constexpr Slot kSlots[] = {{0x3DDA8, 0x82, 0, false}, {0x1902E, 0x72, -1, true}, {0x12DCE, 0x76, 0, true}};
constexpr uint32_t kThrough = 0x6A5E8; // A small routine around the test, for things that wait and things that leave
constexpr uint32_t kStay[] = {
    0x157fe, 0x15b80, 0x16f78, 0x16f9e, 0x16fc4, 0x16fea, 0x171b0, 0x172b4, 0x2238c, 0x468d2, 0x68608, 0x6a42c,
    0x6a4ea, 0x7277a, 0xb910c,
};
constexpr Own kOwn[] = {
    {0xcc3e, 'U', 320, 0}, {0x10280, 'U', 416, 48}, {0x19d20, 'U', 384, 32}, {0x28324, 'L', -32, 0},
    {0x2bef6, 'L', -48, 0}, {0x33280, 'U', 320, 0}, {0x452c2, 'U', 320, 0}, {0x4b3d4, 'L', -48, 0},
    {0x4cac8, 'U', 320, 0}, {0x54bbe, 'L', -96, 0}, {0x56798, 'U', 320, 0}, {0x61400, 'U', 352, 16},
    {0x78b8a, 'U', 352, 16}, {0x7a4ec, 'U', 320, 0}, {0x7a7ca, 'U', 320, 0}, {0x7f7c4, 'U', 352, 16},
    {0x7f97e, 'U', 352, 16}, {0x82a5c, 'U', 320, 0}, {0x82bd8, 'U', 320, 0}, {0x87002, 'U', 320, 0},
    {0x870ca, 'U', 384, 32}, {0x872d0, 'U', 320, 0}, {0x8747e, 'U', 320, 0}, {0x87730, 'U', 320, 0},
    {0x87eac, 'U', 320, 0}, {0x89126, 'L', -16, 0}, {0x8dd40, 'U', 320, 0}, {0x8e33c, 'L', -32, 0},
    {0x8e7bc, 'U', 320, 0}, {0x8e88e, 'U', 320, 0}, {0xa8a96, 'U', 320, 0}, {0xa8d3a, 'U', 320, 0},
    {0xc0118, 'U', 320, 0},
};
#elif MARGIN_GAME == 5
constexpr uint32_t kX = 0x42, kTest[] = {0x1AA82, 0x1AB06, 0x1AB84}, kGive[] = {~0u};
constexpr uint32_t kGone = 0x270E;
constexpr Slot kSlots[] = {{~0u, 0, 0, false}};
constexpr uint32_t kThrough = ~0u;
constexpr uint32_t kStay[] = {
    0x76f28, 0xa8db2,
};
constexpr Own kOwn[] = {
    {0x22c6c, 'U', 320, 0}, {0x22d42, 'U', 384, 32}, {0x22f64, 'U', 320, 0}, {0x2313c, 'U', 320, 0},
    {0x233fc, 'U', 320, 0}, {0x23bbe, 'U', 320, 0}, {0x2517a, 'U', 320, 0}, {0x25466, 'U', 320, 0},
    {0x2d500, 'U', 352, 16}, {0x2d6d6, 'U', 352, 16}, {0x3421a, 'L', -16, 0}, {0x37846, 'U', 320, 0},
    {0x37dee, 'L', -32, 0}, {0x425ae, 'U', 320, 0}, {0x42ea6, 'U', 320, 0}, {0x43158, 'U', 320, 0},
    {0x5f754, 'L', -32, 0}, {0x6092e, 'U', 320, 0}, {0x7523a, 'U', 320, 0}, {0x7af1e, 'U', 320, 0},
    {0x7e4b2, 'U', 320, 0}, {0x90a68, 'U', 320, 0}, {0x95378, 'L', -32, 0}, {0xab4a4, 'U', 320, 0},
    {0xac012, 'U', 352, 16}, {0xc3518, 'U', 320, 0}, {0xcc5f4, 'U', 384, 32}, {0xd44e0, 'U', 320, 0},
    {0xd46f0, 'U', 320, 0},
};
#else
constexpr uint32_t kX = 0x3C, kTest[] = {0x19FB0, 0x1A034, 0x1A0B2}, kGive[] = {0x9E5AC, 0xC3BCA, 0xC3C2A};
constexpr uint32_t kGone = 0x567A;
constexpr Slot kSlots[] = {{0x9E560, 0x82, 0, false}, {0xC3C22, 0x5C, 1, true}};
constexpr uint32_t kThrough = ~0u;
constexpr uint32_t kStay[] = {
    0x3b730, 0x3b7de, 0x6d3a8, 0x6d3f2, 0xb586a, 0xb59f6, 0xd8c9c, 0xda6aa, 0xdc6fe, 0xdc7d0, 0xdc968, 0xea37a,
    0xea6be, 0xea734, 0xea74c,
};
constexpr Own kOwn[] = {
    {0x2ce80, 'U', 416, 48}, {0x3c358, 'U', 304, 0}, {0x3ee28, 'U', 320, 0}, {0x3f002, 'U', 320, 0},
    {0x3fab0, 'U', 320, 0}, {0x3fb64, 'U', 384, 32}, {0x4ee34, 'U', 352, 16}, {0x5cbdc, 'U', 320, 0},
    {0x64216, 'U', 384, 32}, {0x77080, 'U', 320, 0}, {0x7767c, 'L', -32, 0}, {0x77764, 'R', 384, 0},
    {0x77ede, 'R', 352, 0}, {0x78192, 'R', 384, 0}, {0x796ec, 'L', -16, 0}, {0x7bfda, 'U', 320, 0},
    {0x7c280, 'U', 320, 0}, {0x883da, 'U', 352, 16}, {0x88594, 'U', 352, 16}, {0x8ecb0, 'U', 320, 0},
    {0x8ed78, 'U', 384, 32}, {0x8ef7e, 'U', 320, 0}, {0x8f12c, 'U', 320, 0}, {0x8f3de, 'U', 320, 0},
    {0x8fb5a, 'U', 320, 0}, {0x93c42, 'U', 320, 0}, {0x93dbe, 'U', 320, 0}, {0x960b4, 'U', 384, 32},
    {0x9853a, 'U', 320, 0}, {0x994c4, 'U', 320, 0}, {0x99768, 'U', 320, 0}, {0xa169a, 'U', 320, 0},
    {0xa460a, 'L', -48, 0}, {0xa75ee, 'U', 320, 0}, {0xb2214, 'U', 320, 0}, {0xb24f2, 'U', 320, 0},
    {0xba8a2, 'U', 320, 0}, {0xc2536, 'U', 320, 0}, {0xc65b4, 'L', -48, 0}, {0xc875a, 'U', 320, 0},
    {0xcdba2, 'L', -32, 0}, {0xd3280, 'U', 320, 0}, {0xd3352, 'U', 320, 0}, {0xdf5e2, 'L', -32, 0},
    {0xeb584, 'U', 352, 16},
};
#endif

template <class Bus> uint32_t word(Bus &bus, uint32_t at) { return uint32_t(bus.Read8(at)) << 8 | bus.Read8(at + 1); }
template <class Bus> uint32_t address(Bus &bus, uint32_t at) { return word(bus, at) << 16 | word(bus, at + 2); }

// A shot that holds something is about to be asked. d0 and d1 are still its own outline.
template <class Bus> void give(Bus &bus, const Slot &slot, uint32_t d0, uint32_t d1, uint32_t self) {
    if (bus.Read8(self + 0xC)) return; // Has given it back
    int left = int16_t(d0 >> 16);
    const int width = int16_t(d1 >> 16);
    if (bus.Read8(self + 0x15) & 1) left = -(left + width);
    left += int16_t(word(bus, self + kX));
    const int32_t moved = int32_t(address(bus, self + kX)) - int32_t(address(bus, self + kX + 8));
    if (!(left > 320 && (moved > 0 || !slot.outward)) && !(left + width < 0 && (moved < 0 || !slot.outward))) return;
    const uint32_t enemy = address(bus, self + 0xC);
    if ((enemy >> 16) == 0x10 && (address(bus, enemy) & 0xFFFFFF) != kGone) {
        if (slot.value < 0) {
            const uint32_t n = word(bus, enemy + slot.at) - 1;
            bus.Write8(enemy + slot.at, uint8_t(n >> 8));
            bus.Write8(enemy + slot.at + 1, uint8_t(n));
        } else
            bus.Write8(enemy + slot.at, uint8_t(slot.value));
    }
    bus.Write8(self + 0xC, 0x80);
}

// In one of the tests (kTest), after it has read the outline
template <class Bus> void look(Bus &bus, uint32_t *d, const uint32_t *a) {
    if (!pad) return;
    uint32_t back = address(bus, a[7]) & 0xFFFFFF;
    if (back == kThrough) back = address(bus, a[7] + 4) & 0xFFFFFF;
    if (std::binary_search(std::begin(kStay), std::end(kStay), back)) return;
    for (const Slot &slot : kSlots)
        if (slot.back == back) give(bus, slot, d[0], d[1], a[6]);
    d[0] -= uint32_t(pad) << 16;
    d[1] += uint32_t(2 * pad) << 16;
}

// At kGive: a0 is the enemy that gets something back. From a marked shot it goes to the program, where nothing changes.
template <class Bus> void gives(Bus &bus, uint32_t *a) {
    if (bus.Read8(a[6] + 0xC) == 0x80) a[0] = 0;
}

// At the branch after a compare of kOwn, with the compare's flags: in the added strip a thing stays
template <class Bus, class Cpu> void own(Bus &bus, uint32_t at, Cpu &cpu, const uint32_t *a) {
    if (!pad) return;
    const Own *o = std::lower_bound(std::begin(kOwn), std::end(kOwn), at, [](const Own &x, uint32_t v) { return x.branch < v; });
    if (o == std::end(kOwn) || o->branch != at) return;
    const int x = int16_t(word(bus, a[6] + kX)) + o->add;
    if (o->kind == 'U' && x >= -pad && x < o->limit + pad)
        cpu.flagC = true, cpu.flagZ = false;
    else if (o->kind == 'L' && x >= o->limit - pad)
        cpu.flagN = cpu.flagV = cpu.flagZ = false;
    else if (o->kind == 'R' && x < o->limit + pad)
        cpu.flagN = true, cpu.flagV = cpu.flagZ = false;
}

template <class Bus, class Cpu> void step(Bus &bus, uint32_t at, uint32_t *d, uint32_t *a, Cpu &cpu) {
    own(bus, at, cpu, a);
    if (at == kTest[0] || at == kTest[1] || at == kTest[2]) look(bus, d, a);
    for (const uint32_t give : kGive)
        if (at == give) gives(bus, a);
}
} // namespace foe
