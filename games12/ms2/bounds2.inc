static int ms2_playpad;

// NGH-241 only. Modifications apply to the runtime's private program copy.
static void ms2_put(uint8_t *p, int a, int v) {
    unsigned u = (uint16_t)v;
    p[a] = u >> 8;
    p[a + 1] = u;
}

#define EARLY_TABLE 0xe0000
#define EARLY_SCREEN 8
#define EARLY_ROOM {0xfa540, 0x100000}, {0xd7b60, 0xe0000}, {0xee7e0, 0xf0000}
#include "early.h"
#include "../early.inc"
#include "../aim.h"

// Player shots and the laser live across the whole wide picture, only for Full width. The cartridge drops a shot once
// its screen x leaves 0..319 (unsigned cmpi #320), and stops the laser at x 16/304. The unsigned compares get a wider
// window that also allows negative x, through a stub in unused program space. The translated code leaves those
// instructions to the interpreter, so that it reads the rewritten opcodes. The laser stops and the vehicle gun's window
// are live immediate words.
static void ms2_shots(uint8_t *p, int pad) {
    static const int sites[] = {0x4a34, 0x4c9c, 0x4f08, 0x89b4, 0x8ba0}, stub = 0x3e0;
    for (unsigned j = 0; j < sizeof sites / sizeof *sites; j++)
        if (ms2_word(sites[j]) != 0x0c40 || ms2_word(sites[j] + 2) != 320) return;
    for (int a = stub; a < stub + 10; a += 2)
        if (ms2_word(a) != 0xffff) return;
    if (ms2_word(0x4ff8) != 32 || ms2_word(0x4ffc) != 384 || ms2_word(0x8d64) != 16 || ms2_word(0x8d6e) != 304) return;
    ms2_put(p, stub, 0x0640);
    ms2_put(p, stub + 2, pad);
    ms2_put(p, stub + 4, 0x0c40);
    ms2_put(p, stub + 6, 320 + 2 * pad);
    ms2_put(p, stub + 8, 0x4e75);
    for (unsigned j = 0; j < sizeof sites / sizeof *sites; j++) {
        ms2_put(p, sites[j], 0x4eb8);
        ms2_put(p, sites[j] + 2, stub);
    }
    ms2_put(p, 0x4ff8, 32 + pad);
    ms2_put(p, 0x4ffc, 384 + 2 * pad);
    ms2_put(p, 0x8d64, -16 - pad);
    ms2_put(p, 0x8d6e, 336 + pad);
}

// What touches what (shots, enemies, players, items) is counted from screen x 0 to 320 in this cartridge, so a player at
// the edge of the wide picture hit nothing and could not be hit. Full width counts from -32 to 352, as Metal Slug X
// does. The three places that look at an outline first sort it into 20 columns of 16 pixels, then compare the outlines
// themselves: 32 pixels wide, the same columns are enough, and the comparison stays exact. The translated code takes
// the numbers from ms2_hit_side (tools/translate/translate.py), the interpreter from the program.
int ms2_hit_side;

static int ms2_hits(uint8_t *p) {
    static const int sites[] = {0x77ce4, 0x77fde, 0x781e4};
    static const struct { int at, own, wide; } words[] = {{0, 0x0440, 0x0440}, {2, 0, -32}, {0x20, 320, 384},
        {0x28, 320, 384}, {0x30, 320, 384}, {0x54, 0xe848, 0xea48}, {0x58, 0xe84a, 0xea4a}};
    for (unsigned j = 0; j < 3; j++)
        for (unsigned i = 0; i < sizeof words / sizeof *words; i++)
            if (ms2_word(sites[j] + words[i].at) != words[i].own) return 0;
    for (unsigned j = 0; j < 3; j++)
        for (unsigned i = 0; i < sizeof words / sizeof *words; i++) ms2_put(p, sites[j] + words[i].at, words[i].wide);
    return 32;
}

// A demo is a recording of button presses. It only plays as recorded with the cartridge's own limits and its own
// moments of making things. So everything that Full width changes in the game holds only while somebody plays: the
// system ROM's user mode, work RAM 10FDAF, is 2 from the moment Start is taken until the game is over (arcade and home
// console), and 0 or 1 in the logo, title, demos and scores. It is read before every frame, so a loaded state needs
// nothing of its own. SLUG_DEMO_LOG writes down the changes.
static struct {
    int at;
    uint8_t own, wide;
} ms2_change[4096];

static int ms2_changes, ms2_wide, ms2_hit_room;
extern int foe_pad; // What leaves the picture, see foe.h
extern uint8_t *foe_rom;
static uint8_t *ms2_live_rom;

// `own` is the program as it was. What went into unused space stays (the shots' stub, the copies of the lists). Only
// the ways to it change, so a list walker that is on its way goes on in the list it is in.
static void ms2_changes_keep(uint8_t *p, const uint8_t *own, int size) {
    static const int unused[][2] = {{0x3e0, 0x3ea},
        {AIM_STUB, AIM_STUB + AIM_SIZE}, {0xfa540, 0x100000}, {0xd7b60, 0xe0000}, {0xee7e0, 0xf0000}};
    ms2_changes = ms2_wide = 0;
    ms2_live_rom = p;
    for (int a = 0; a < size; a++) {
        if (p[a] == own[a]) continue;
        int skip = 0;
        for (unsigned j = 0; j < sizeof unused / sizeof *unused; j++) skip |= a >= unused[j][0] && a < unused[j][1];
        if (skip) continue;
        if (ms2_changes == 4096) {
            fprintf(stderr, "[ms2] too many changes\n");
            break;
        }
        ms2_change[ms2_changes].at = a;
        ms2_change[ms2_changes].own = own[a];
        ms2_change[ms2_changes++].wide = p[a];
        p[a] = own[a];
    }
}

// Before every frame: 1 while somebody plays.
static int ms2_playing(const uint8_t *ram) {
    int play = ms2_live_rom && ram[0xfdaf] == 2;
    if (ms2_live_rom && play != ms2_wide) {
        ms2_wide = play;
        for (int i = 0; i < ms2_changes; i++)
            ms2_live_rom[ms2_change[i].at] = play ? ms2_change[i].wide : ms2_change[i].own;
        ms2_hit_side = play ? ms2_hit_room : 0;
        foe_pad = play && ms2_hit_room ? ms2_playpad : 0;
        if (getenv("SLUG_DEMO_LOG")) fprintf(stderr, "[demo] play %d, %d bytes\n", play, ms2_changes);
    }
    return play;
}

static void ms2_bounds(uint8_t *p, int width) {
    const char *opt = getenv("MSLUG_EXTENDED");
    if (!ms2_p || ng_raw_wide || !opt || strcmp(opt, "1") || (width != 400 && width != 360)) return;
    const int pad = (width - 320) / 2;
    // The shared on-screen and removal checks (0x2ffa, 0x30b2, 0x3170 and the like) stay the cartridge's: an enemy
    // must never live on where the original removes it. Only the player's shot handlers get the wide window.
    for (int a = 0x8ed2c; a <= 0x8ed34; a += 8)
        if (ms2_word(a) != 28 || ms2_word(a + 4) != 264) return;
    uint8_t *own = malloc(0x300000);
    ms2_live_rom = NULL;
    ms2_hit_side = foe_pad = 0;
    foe_rom = p;
    if (!own) return;
    memcpy(own, p, 0x300000);
    ms2_playpad = pad;
    ms2_shots(p, pad);
    ms2_hit_room = ms2_hits(p);
    static const int aim[4] = {0xad42c, 0xad490, 0xad4a4, 0xad4c4};
    aim_limits(p, aim, 0x76);
    early_lists(p, pad);
    // Both players use these two horizontal limits, including vehicle transitions.
    for (int a = 0x8ed2c; a <= 0x8ed34; a += 8) {
        ms2_put(p, a, 15 - pad);
        ms2_put(p, a + 4, 290 + 2 * pad);
    }
    // Enemies, and everything a camera stop could wait for, are made when and where the cartridge makes them.
    // early.inc only moves scenery that never reacts.
    ms2_changes_keep(p, own, 0x300000);
    free(own);
    fprintf(stderr, "[ms2] expanded playfield margin=%d\n", pad);
}
