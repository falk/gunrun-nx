// How far the player may walk with Full width: 15 pixels from either edge of the wide picture, as in Metal Slug 1 and
// 2. The game keeps the limits as two {left, top, width, height} rectangles (the first on foot, the second in
// vehicles). Past the first or last column of the level there is no ground. So while such columns are in reach, the
// ground of the level's own end column goes on. The other play areas never come here.
#ifndef X_REACH_H
#define X_REACH_H
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
static int x_margin;
static uint8_t *x_record;
static const uint8_t *x_rom;

static inline uint16_t x_word(const uint8_t *p) { return (p[0] << 8) | p[1]; }

static inline void x_set(uint8_t *p, int v) {
    p[0] = (uint16_t)v >> 8;
    p[1] = (uint8_t)v;
}

// Player shots and the laser live across the whole wide picture, as in Metal Slug 2, only for Full width. The
// cartridge drops a shot once its screen x leaves 0..319 (unsigned cmpi #320), and stops the laser at x 16/304. The
// translated code leaves the instructions rewritten here to the interpreter.
static void x_shots(uint8_t *rom, int pad) {
    // Not 0x3e0, because the translation has a stray entry at 0x3e4.
    static const int sites[] = {0x1b972, 0x1bd24, 0x1c0e0, 0x1c596, 0x1e78a, 0x1e952, 0x1ea54, 0x1ebbc}, stub = 0x2f0;
    for (unsigned j = 0; j < sizeof sites / sizeof *sites; j++)
        if (x_word(rom + sites[j]) != 0x0c40 || x_word(rom + sites[j] + 2) != 320) return;
    for (int a = stub; a < stub + 10; a += 2)
        if (x_word(rom + a) != 0xffff) return;
    if (x_word(rom + 0x1c258) != 32 || x_word(rom + 0x1c25c) != 384 || x_word(rom + 0x1edbc) != 16 ||
        x_word(rom + 0x1edc6) != 304)
        return;
    x_set(rom + stub, 0x0640);
    x_set(rom + stub + 2, pad);
    x_set(rom + stub + 4, 0x0c40);
    x_set(rom + stub + 6, 320 + 2 * pad);
    x_set(rom + stub + 8, 0x4e75);
    for (unsigned j = 0; j < sizeof sites / sizeof *sites; j++) {
        x_set(rom + sites[j], 0x4eb8);
        x_set(rom + sites[j] + 2, stub);
    }
    x_set(rom + 0x1c258, 32 + pad);
    x_set(rom + 0x1c25c, 384 + 2 * pad);
    x_set(rom + 0x1edbc, -16 - pad);
    x_set(rom + 0x1edc6, 336 + pad);
}

#define EARLY_TABLE 0x800
#define EARLY_SCREEN 0x80
#define EARLY_ROOM {0x2e8a00, 0x2fff00}, {0x2b2100, 0x2c0000}
#include "xearly.h"
#include "../early.inc"
#include "../aim.h"

// A demo is a recording of button presses. It only plays as recorded with the cartridge's own limits and its own
// moments of making things. So everything that Full width changes in the game holds only while somebody plays: the
// system ROM's user mode, work RAM 10FDAF, is 2 from the moment Start is taken until the game is over (arcade and home
// console), and 0 or 1 in the logo, title, demos and scores. It is read before every frame, so a loaded state needs
// nothing of its own. SLUG_DEMO_LOG writes down the changes.
static struct {
    int at;
    uint8_t own, wide;
} x_change[4096];

static int x_changes, x_wide;
extern int foe_pad; // What leaves the picture, see foe.h
extern uint8_t *foe_rom;
static uint8_t *x_live_rom;

// `own` is the program as it was. What went into unused space stays (the shots' stub, the copies of the lists). Only
// the ways to it change, so a list walker that is on its way goes on in the list it is in.
static void x_changes_keep(uint8_t *p, const uint8_t *own, int size) {
    static const int unused[][2] = {{0x2f0, 0x2fa},
        {AIM_STUB, AIM_STUB + AIM_SIZE}, {0x2e8a00, 0x2fff00}, {0x2b2100, 0x2c0000}};
    x_changes = x_wide = 0;
    x_live_rom = p;
    for (int a = 0; a < size; a++) {
        if (p[a] == own[a]) continue;
        int skip = 0;
        for (unsigned j = 0; j < sizeof unused / sizeof *unused; j++) skip |= a >= unused[j][0] && a < unused[j][1];
        if (skip) continue;
        if (x_changes == 4096) {
            fprintf(stderr, "[x] too many changes\n");
            break;
        }
        x_change[x_changes].at = a;
        x_change[x_changes].own = own[a];
        x_change[x_changes++].wide = p[a];
        p[a] = own[a];
    }
}

// Before every frame: 1 while somebody plays.
static int x_playing(const uint8_t *ram) {
    int play = x_live_rom && ram[0xfdaf] == 2;
    if (x_live_rom && play != x_wide) {
        x_wide = play;
        foe_pad = play ? x_margin : 0;
        for (int i = 0; i < x_changes; i++) x_live_rom[x_change[i].at] = play ? x_change[i].wide : x_change[i].own;
        if (getenv("SLUG_DEMO_LOG")) fprintf(stderr, "[demo] play %d, %d bytes\n", play, x_changes);
    }
    return play;
}

static void x_bounds_init(uint8_t *rom, size_t size, int width) {
    uint32_t sum = 2166136261u;
    const char *ext = getenv("MSLUG_EXTENDED"), *raw = getenv("MSLUG_RAW");
    x_margin = foe_pad = 0;
    x_rom = foe_rom = rom;
    x_live_rom = 0;
    if (!(ext && !strcmp(ext, "1") && !(raw && !strcmp(raw, "1")) && (width == 400 || width == 360) &&
            size == 0x500000))
        return;
    x_record = rom + 0x16dbe;
    for (int i = 0; i < 16; i++) sum = (sum ^ x_record[i]) * 16777619u;
    // These are not the expected two records.
    if (sum != 0xc274cee5u) return;
    uint8_t *own = malloc(size);
    if (!own) return;
    memcpy(own, rom, size);
    x_margin = (width - 320) / 2;
    x_shots(rom, x_margin);
    static const int aim[4] = {0x49360, 0x493c4, 0x493d8, 0x493f8};
    aim_limits(rom, aim, 0x78);
    early_lists(rom, x_margin);
    for (int i = 0; i < 16; i += 8) {
        x_set(x_record + i, 15 - x_margin);
        x_set(x_record + i + 4, 290 + 2 * x_margin);
    }
    x_changes_keep(rom, own, (int)size);
    free(own);
}

static int x_bare(const uint8_t *c) {
    for (int i = 0; i < 64; i++)
        if (c[i]) return 0;
    return 1;
}

// RAM is big endian. The ground is a ring of 64 columns, 8 pixels each, 64 cells high, indexed by level position.
static void x_bounds_frame(uint8_t *ram) {
    // A demo.
    if (!x_margin || !x_playing(ram)) return;
    uint8_t *layer = ram + 0xc72e, *grid = layer + 0x88;
    unsigned desc = (unsigned)x_word(layer + 0x2e) << 16 | x_word(layer + 0x30);
    int cam = -(int16_t)x_word(layer);
    // Where the ground ends in the wide picture, the way ends too, but never before the cartridge's own end (28 + 264).
    // Mission 5, the hall before the subway: the wall behind the way out stands before everybody. Mission 6, the hut in
    // the snow: the slope behind it goes down under the picture until the camera has followed it to its foot.
    int ends = desc == 0xbb5de ? 1640 + 292 : desc == 0xbc6ba && cam < 2452 ? 2560 : 32767;
    int way = ends - cam < 292 ? 292 : ends - cam > 305 + x_margin ? 305 + x_margin : ends - cam;
    for (int i = 4; i < 16; i += 8) x_set(x_record + i, way - (15 - x_margin));
    if (!desc || (desc & 1) || desc > 0x100000 - 12) return;
    int end = 2 * x_word(x_rom + desc); // The level's width in ground columns
    if (end < 40) return;
    // Mission 1 opens on a dune whose first four columns are its steps. Flat sand goes on there, not the step.
    int dune = grid[55] == 0xc1 && grid[64 + 55] == 0xc2 && grid[128 + 55] == 0xc3 && grid[192 + 55] == 0xc4;
    for (int j = 1; cam >= 0 && j * 8 <= x_margin + 7 - cam; j++) {
        uint8_t *c = grid + ((-j) & 63) * 64;
        if (!x_bare(c)) continue;
        if (dune)
            c[56] = 0xcb;
        else
            memcpy(c, grid, 64);
    }
    for (int j = 0; (end + j) * 8 < cam + 320 + x_margin && cam + 320 <= end * 8 + 8; j++) {
        uint8_t *c = grid + ((end + j) & 63) * 64;
        if (x_bare(c)) memcpy(c, grid + ((end - 1) & 63) * 64, 64);
    }
}
#endif
