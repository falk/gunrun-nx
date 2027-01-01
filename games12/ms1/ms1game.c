// The Metal Slug (NGH-201) ROM set, shared by the player and the translator so that both load the program identically.
#include "game.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

// Limits of the game that are changed while it runs. Only the wide play area opts in. The original's off-screen
// padding is kept relative to the outer edge.
// clang-format off
#define BOUNDS(X) \
    /* Sprite submission uses wrapped 9-bit X in bits 7-15. */ \
    X(0x5aaf8, 0xf800, -128, 0) X(0x5ab00, 0xa000, 128, 0) \
    X(0x5ab7e, 0xf800, -128, 0) X(0x5ab86, 0xa000, 128, 0) \
    X(0x5ac06, 0xf800, -128, 0) X(0x5ac0e, 0xa000, 128, 0) \
    X(0x5ac9a, 0xf800, -128, 0) X(0x5aca2, 0xa000, 128, 0) \
    X(0x5adc0, 0xf800, -128, 0) X(0x5adc8, 0xa000, 128, 0) \
    X(0x5aef2, 0xf800, -128, 0) X(0x5aefa, 0xa000, 128, 0) \
    X(0x5b02c, 0xf800, -128, 0) X(0x5b034, 0xa000, 128, 0) \
    X(0x5b172, 0xf800, -128, 0) X(0x5b17a, 0xa000, 128, 0) \
    /* Both players stop 15 pixels inside either edge of the wide picture, as in Metal Slug 2. */ \
    X(0x28082, 30, -1, -15) X(0x28098, 279, 1, 26) \
    /* Additional active and inactive object gates. */ \
    X(0x8d190, 0, -1, -16) X(0x8d19a, 320, 1, 16) \
    X(0x8d1b0, 320, 1, 0) X(0x8d1ba, 0, -1, 0) \
    X(0x8d1f4, -32, -1, 0) X(0x8d1fe, 320, 1, 16) \
    X(0x8d214, 320, 1, 0) X(0x8d21e, 0, -1, 0) \
    X(0x8d278, 320, 1, 0) X(0x8d282, 0, -1, 0) \
    X(0x6e8e2, 320, 1, 16) X(0x83c4e, 320, 1, 16) \
    /* The stage list's enemies, bosses and holders and the positional script are not widened. What the game \
       creates, when and where, stays the original's. */ \
    /* Enemies that come early or are moved could be lost and hold a camera stop. */ \
    /* Object bounds, including per-object extents. */ \
    X(0x2894a, 0, -1, -16) X(0x2894e, 320, 1, 16) \
    /* Leave the shared scripted entry and exit tests at their native bounds. */ \
    /* Unsigned range checks for moving objects. */ \
    X(0x51594, 16, 1, 0) X(0x51598, 352, 2, 0) \
    X(0x5a620, 16, 1, 0) X(0x5a624, 352, 2, 0) \
    X(0x4344c, 48, 1, 0) X(0x43450, 416, 2, 0) \
    X(0x4a364, 32, 1, 0) X(0x4a368, 384, 2, 0) \
    X(0x48ade, -32, -1, 0) X(0x48af2, 352, 1, 0) \
    /* The general window for "still on screen", 0..320, of shots and much else (5dd56). */ \
    X(0x5dd76, 0, -1, -16) X(0x5dd7a, 320, 1, 16) \
    /* How far right the stage list makes its next piece: stage_list() sets it for every piece. */ \
    X(0x969e8, 320, 0, 0) X(0x96a34, 320, 0, 0)
// clang-format on
#define LIVE(a, v, m, b) a,
static const uint32_t live[] = {BOUNDS(LIVE) 0};
#define SITE(a, v, m, b) {a, (uint16_t)(v), m, b},

static const struct {
    size_t offset;
    uint16_t expected;
    int factor, bias;
} sites[] = {BOUNDS(SITE)};

static unsigned read_word(const uint8_t *p) { return ((unsigned)p[0] << 8) | p[1]; }

// Follow the command lengths used by the script walker at 0x446b6. Children of groups, random choices and timers are
// never rescheduled.
static size_t command_end(const uint8_t *rom, size_t pos, size_t limit, unsigned depth) {
    if (depth > 16 || pos + 4 > limit) return limit;
    int op = rom[pos];
    if (op == 0) return pos + 18;
    if (op == 1) return command_end(rom, pos + 10, limit, depth + 1);
    if (op == 2 || op == 3) {
        pos += 4;
        while (pos < limit && rom[pos] != op + 11) pos = command_end(rom, pos, limit, depth + 1);
        return pos + 2;
    }
    if (op == 4 || op == 10 || op == 11) {
        pos += 6;
        for (int n = op == 11 ? 3 : 2; n; n--) pos = command_end(rom, pos, limit, depth + 1);
        return pos;
    }
    return op < 12 ? pos + 4 : limit;
}

// Harmless things come in at the edge of the wide picture instead of the 4:3 one, only for Full width: parked cars,
// barrels, crates, animals, items, prisoners. These are only kinds that no camera stop can wait for: the script marks
// each of them as not counted (bit 4), and none has code that holds the screen (the clearing of 10E39A; so not 102, fd,
// 1d, 37 and so on). Soldiers, vehicles, gun positions and everything counted keep the original moment and place:
// moving those early locked Mission 4. The entry fires `shift` pixels of camera earlier. Where its x is counted from
// the screen, it stands as much further right, so the place in the level is the same. In the script it may go in front
// of plain entries, but never of a stop, wait, timer or condition.
#include "things.h"

// 1 for those that may, 2 for those that keep their place in the script (see TRIAL_8 in things.py).
static int harmless(int type) {
    for (size_t i = 0; i < sizeof early_kinds / sizeof *early_kinds; i++)
        if (early_kinds[i] == type) return i < EARLY_PASSING ? 1 : 2;
    return 0;
}

static int early_ok(const uint8_t *p, int trigger) {
    int x = (int16_t)read_word(p + 6), at = p[1] & 0x80 ? x : x - trigger;
    return p[0] == 0 && (p[1] & 0x50) == 0x10 && at >= 300 && at <= 372 ? harmless(read_word(p + 4)) : 0;
}

static void put_word(uint8_t *p, int v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

// A demo is a recording of button presses. It only plays as recorded with the cartridge's own limits and its own
// moments of making things. So everything that Full width changes in the game holds only while somebody plays: the
// system ROM's user mode, work RAM 10FDAF, is 2 from the moment Start is taken until the game is over (arcade and home
// console), and 0 or 1 in the logo, title, demos and scores. It is read before every frame, so a loaded state needs
// nothing of its own. SLUG_DEMO_LOG writes down the changes.
// The stretches of the script whose entries changed places.
static struct {
    size_t from, to;
} moved[512];

static int moved_n;

static void note_moved(size_t from, size_t to) {
    for (int i = 0; i < moved_n; i++)
        if (from < moved[i].to && moved[i].from < to) {
            if (moved[i].from < from) from = moved[i].from;
            if (moved[i].to > to) to = moved[i].to;
            moved[i--] = moved[--moved_n];
        }
    if (moved_n < 512) {
        moved[moved_n].from = from;
        moved[moved_n++].to = to;
    }
}

static int early_things(uint8_t *rom, size_t size, int margin) {
    enum { MOST = 2048 };

    static struct {
        size_t at, len;
        int trigger, fires, op, wall; // fires: earlier than its trigger if it kept its place
    } c[MOST];

    int total = 0, full = 0;
    if (size < 0x100000) return 0;
    for (int i = 0; i < 6; i++) {
        const uint8_t *entry = rom + 0x44266 + 4 * i;
        size_t pos = ((size_t)read_word(entry) << 16) | read_word(entry + 2);
        size_t limit = ((size_t)read_word(entry + 4) << 16) | read_word(entry + 6);
        if (pos < 0xe8000 || limit > 0x100000 || pos >= limit) continue;
        int n = 0, timed = 0;
        while (n < MOST && pos + 4 <= limit && rom[pos] < 12 && read_word(rom + pos + 2) != 65535) {
            size_t next = command_end(rom, pos, limit, 0);
            if (next > limit || next <= pos) break;
            int op = rom[pos], type = read_word(rom + pos + 4);
            if (op == 5 || op == 6) timed = 1;
            // Mission 5's fish and Mission 6's clouds come again and again. They keep their moments and start one margin
            // further right.
            if (op == 1 && (rom[pos + 10] == 2 || rom[pos + 10] == 3))
                for (size_t e = pos + 14; e < next; e += 18) {
                    int kind = read_word(rom + e + 4);
                    if (kind != 0x99 && (kind < 0xfe || kind > 0x101)) break;
                    put_word(rom + e + 6, read_word(rom + e + 6) + margin);
                }
            // What nothing may be moved in front of: stops, waits, timers, conditions, and the entries that ahead.inc
            // knows by their address.
            int wall = timed || (op != 0 && op != 2 && op != 3) || (op == 0 && (type == 0x100 || type == 0x10f));
            if (op == 8) timed = 0;
            c[n].at = pos;
            c[n].len = next - pos;
            c[n].trigger = c[n].fires = read_word(rom + pos + 2);
            c[n].op = op;
            c[n].wall = wall;
            n++;
            pos = next;
        }
        for (int k = 0; k < n; k++) {
            uint8_t *p = rom + c[k].at;
            int trigger = c[k].trigger, ok = 0;
            if (c[k].wall) continue;
            if (c[k].op == 0)
                ok = early_ok(p, trigger);
            else if (c[k].op == 3) {
                // One of several is picked with a random number, so its moment is the one trial 8 gave it.
                size_t end = c[k].at + c[k].len, e = c[k].at + 4;
                for (ok = 1; ok && e < end && rom[e] != 14; e = command_end(rom, e, end, 1))
                    ok = early_ok(rom + e, trigger) == 1;
                if (e == c[k].at + 4) ok = 0;
            }
            if (!ok) continue;
            // The script is read in order, so the entry goes in front of the plain ones that fire later than it now
            // does.
            uint8_t own[1024];
            size_t len = c[k].len;
            int j = k, want = trigger - margin;
            while (ok == 1 && len <= sizeof own && j > 0 && !c[j - 1].wall && c[j - 1].trigger > want) j--;
            int before = j == 0 ? 0 : ok == 1 ? c[j - 1].trigger : c[j - 1].fires, now = before > want ? before : want;
            if (now < 0) now = 0;
            int shift = trigger - now;
            if (shift <= 0) continue;
            if (c[k].op == 0) {
                if (p[1] & 0x80) put_word(p + 6, read_word(p + 6) + shift);
            } else
                for (size_t end = c[k].at + c[k].len, e = c[k].at + 4; e < end && rom[e] != 14;
                    e = command_end(rom, e, end, 1))
                    if (rom[e + 1] & 0x80) put_word(rom + e + 6, read_word(rom + e + 6) + shift);
            put_word(p + 2, now);
            if (j < k) {
                size_t to = c[j].at;
                note_moved(to, c[k].at + len);
                memcpy(own, p, len);
                memmove(rom + to + len, rom + to, c[k].at - to);
                memcpy(rom + to, own, len);
                for (int q = k; q > j; q--) {
                    c[q] = c[q - 1];
                    c[q].at += len;
                }
                c[j].at = to;
                c[j].len = len;
                c[j].op = rom[to];
                c[j].wall = 0;
                c[j].trigger = c[j].fires = now;
            } else if (ok == 1)
                c[k].trigger = c[k].fires = now;
            else
                c[k].fires = now;
            total++;
            full += shift == margin;
        }
    }
    fprintf(stderr, "%d of them by the whole margin.\n", full);
    return total;
}

#ifdef MSLUG_HAVE_RECOMP
#include <neogeorecomp/bus.h>
static int left_margin, camera_still; // The margin the game knows of. 0 in a demo.
static int full_margin;
static uint8_t *live_rom;

// The stage list (96b9c, eight lists of 20-byte pieces at fixed places in the level): lampposts, wreck parts, houses,
// bridges. The game makes the next piece when it is 320 pixels from the screen's left side; scenery and breakable
// things come in one margin earlier. These keep the original moment: all that can hold the screen (10E39A), all that
// makes counted objects, and the bosses' pieces.
static int stage_piece_waits(uint32_t handler) {
    for (size_t i = 0; i < sizeof stage_waits / sizeof *stage_waits; i++)
        if (stage_waits[i] == handler) return 1;
    return 0;
}

static uint32_t live_long(size_t a) { return ((uint32_t)read_word(live_rom + a) << 16) | read_word(live_rom + a + 2); }

static void stage_list(uint32_t obj) {
    // The reader lives outside the object table.
    if (obj < 0x100000 || obj >= 0x10ff00 || obj & 1) return;
    const uint8_t *o = bus_wram() + (obj - 0x100000);
    uint32_t h = ((uint32_t)read_word(o) << 16) | read_word(o + 2);
    // The objects that read the list.
    if (!(h >= 0x96800 && h < 0x969c2) && !(h >= 0x8cec0 && h < 0x8d190)) return;
    size_t at = live_long(0x96b9c + 4 * (o[0x21] > 7 ? 7 : o[0x21])) + read_word(o + 0x70);
    int far = 320;
    if (at >= 0x96bbc && at + 20 <= 0x97720 && read_word(live_rom + at) != 65535 &&
        !stage_piece_waits(live_long(at + 6)))
        far += left_margin;
    live_rom[0x969e8] = live_rom[0x96a34] = far >> 8;
    live_rom[0x969e9] = live_rom[0x96a35] = (uint8_t)far;
}

// While a thing is made, it marks its own ground in the collision map (43fac). It leaves out all columns further right
// than x 392, because the level's own ground is still to be filled in there. For things that come in early those
// columns are kept here and marked as soon as they are that near.
static struct {
    int x, y, value;
} ground_late[2048];

static int ground_n, ground_was, ground_loaded; // ground_was: the camera's place; ground_loaded: from a save

void ms1_ground(uint32_t obj, uint32_t list) {
    if (!left_margin || obj < 0x100440 || obj >= 0x106e00) return;
    int x = (int16_t)bus_peek16(obj + 0x22) + (int16_t)bus_peek16(list),
        y = (int16_t)bus_peek16(obj + 0x24) + (int16_t)bus_peek16(list + 2);
    int cols = bus_peek16(list + 4), rows = bus_peek16(list + 6);
    if (cols < 1 || cols > 64 || rows < 1 || rows > 64 || x + 8 * (cols - 1) <= 392 || x > 392 + left_margin) return;
    int ox = (int16_t)bus_peek16(0x106f70) + 16 * bus_peek16(0x106f8e),
        oy = (int16_t)bus_peek16(0x106f74) + 16 * bus_peek16(0x106f90);
    for (int c = 0; c < cols; c++)
        if (x + 8 * c > 392)
            for (int j = 0; j < rows && ground_n < 2048; j++) {
                uint32_t at = list + 8 + c * rows + j;
                int v = bus_peek16(at & ~1u);
                ground_late[ground_n].x = x + 8 * c + ox;
                ground_late[ground_n].y = oy - (y - 8 * j);
                ground_late[ground_n++].value = at & 1 ? v & 255 : v >> 8;
            }
}

static void ground_arrives(void) {
    int ox = (int16_t)bus_peek16(0x106f70) + 16 * bus_peek16(0x106f8e), n = 0;
    // Another place.
    if (abs(ox - ground_was) > 64) ground_n = 0;
    ground_was = ox;
    for (int i = 0; i < ground_n; i++) {
        int x = ground_late[i].x, y = ground_late[i].y;
        if (x - ox > 392) {
            ground_late[n++] = ground_late[i];
            continue;
        }
        bus_wram()[0x6fe8 + ((x & 0x1f0) << 3) + ((y & 0x1f8) >> 2) + ((x & 8) >> 3)] = (uint8_t)ground_late[i].value;
    }
    ground_n = n;
}

// The ground that still waits is not in the game's memory, so a save has it at its end. Older saves have no such part.
int ms1_save_ground(FILE *f) {
    const int32_t head[2] = {ground_n, ground_was};
    if (!full_margin) return 1;
    return fwrite("MS1LATE1", 1, 8, f) == 8 && fwrite(head, sizeof head, 1, f) == 1 &&
        fwrite(ground_late, sizeof *ground_late, ground_n, f) == (size_t)ground_n;
}

void ms1_load_ground(FILE *f) {
    char tag[8];
    int32_t head[2];
    const size_t got = fread(tag, 1, 8, f);
    if (got != 8 || memcmp(tag, "MS1LATE1", 8)) {
        fseek(f, -(long)got, SEEK_CUR);
        return;
    }
    ground_n = 0;
    if (fread(head, sizeof head, 1, f) != 1 || head[0] < 0 || head[0] > 2048 ||
        fread(ground_late, sizeof *ground_late, head[0], f) != (size_t)head[0] || !full_margin)
        return;
    ground_n = head[0];
    ground_was = head[1];
    ground_loaded = !left_margin; // The game starts wide with the next frame (demo_or_game)
}

// A counted enemy that has been in the 4:3 picture and leaves it is removed at the edge of the wide picture, like
// everything else. The player can walk there and shoot it. But nothing out of reach may stand in the added strip and
// hold a camera stop for good (Mission 2, camera 593: the electric poles in front, step 53a86, placed at y 258, under
// the picture). So what is placed below or above the picture has two seconds in the strip, then the original windows.
// A thing that was never in the picture has the original window 5dd56 at once, and once the camera has stood still
// for two seconds, all other original windows that remove objects. So do the players, and the few places that ask
// 5dd56 for something else than leaving (window_asks, their return addresses). Drawing, the player's limits and
// everything not counted keep the wide ones. exec.c calls this before each block with the current object (A6), the
// place in the program and the stack.
enum { WINDOW_FIRST = 0x100580, WINDOW_SIZE = 0xa0, WINDOW_THINGS = (0x106e00 - WINDOW_FIRST) / WINDOW_SIZE };
static const uint32_t window_asks[] = {0x5e8d2, 0x5f2ee, 0x8d468};
static uint8_t window_strip[WINDOW_THINGS]; // 0 not in the picture yet, 1 in it, more: frames out of reach in the strip
static int window_now;

// Once a frame
static void window_frame(void) {
    for (int i = 0; i < WINDOW_THINGS; i++) {
        const uint32_t obj = WINDOW_FIRST + (uint32_t)i * WINDOW_SIZE;
        const int x = (int16_t)bus_peek16(obj + 0x22), y = 496 - (int16_t)bus_peek16(obj + 0x24);
        const uint32_t step = (uint32_t)bus_peek16(obj) << 16 | bus_peek16(obj + 2);
        // The last three: a free slot, one of the fixed ones, and a thing that is being removed
        if (!left_margin || !step || step == 0xffffffff || step == 0x400 || step == 0x52a)
            window_strip[i] = 0;
        else if (x >= 0 && x <= 320)
            window_strip[i] = 1;
        else if (window_strip[i] && y >= 0 && y < 224)
            window_strip[i] = 1;
        else if (window_strip[i] && window_strip[i] < 121)
            window_strip[i]++;
    }
}

static int window_leaves(uint32_t obj, uint32_t pc, uint32_t stack) {
    if (obj < WINDOW_FIRST) return 0;
    const int n = window_strip[(obj - WINDOW_FIRST) / WINDOW_SIZE];
    if (!n || n > 120) return 0;
    if (pc >= 0x5dd56 && pc < 0x5ddbe) {
        const uint32_t back = (uint32_t)bus_peek16(stack) << 16 | bus_peek16(stack + 2);
        for (unsigned i = 0; i < sizeof window_asks / sizeof *window_asks; i++)
            if (window_asks[i] == back) return 0;
    }
    return 1;
}

void ms1_window(uint32_t obj, uint32_t pc, uint32_t stack) {
    if (!left_margin) return;
    stage_list(obj);
    int counted = obj >= 0x100440 && obj < 0x106e00 && (bus_wram()[obj - 0x100000 + 0x12] & 2);
    int state = !counted || window_leaves(obj, pc, stack) ? 0 : camera_still >= 120 ? 2 : 1;
    if (state == window_now) return;
    for (size_t i = 0; i < sizeof sites / sizeof sites[0]; i++) {
        size_t a = sites[i].offset;
        if (a == 0x28082 || a == 0x28098 || a == 0x969e8 || a == 0x96a34 || (a >= 0x5aaf8 && a <= 0x5b17a)) continue;
        int from = a == 0x5dd76 || a == 0x5dd7a ? 1 : 2;
        if ((state >= from) == (window_now >= from)) continue;
        uint16_t v =
            (uint16_t)(sites[i].expected + (state >= from ? 0 : left_margin * sites[i].factor + sites[i].bias));
        live_rom[a] = v >> 8;
        live_rom[a + 1] = (uint8_t)v;
    }
    window_now = state;
}

// All that enemies fire or throw asks the general window, except one lobbed shell (its step is 76efa). At 76f1a it
// compares its x with 320 itself, and would be gone beside the 4:3 picture. exec.c goes past that test for this shell
// while it is on the wide picture.
int ms1_shell(uint32_t obj) {
    if (!left_margin || obj < 0x100440 || obj >= 0x106e00) return 0;
    int x = (int16_t)bus_peek16(obj + 0x22);
    return bus_peek16(obj) == 7 && bus_peek16(obj + 2) == 0x6efa && x > -left_margin - 16 && x < 320 + left_margin + 16;
}

// Every byte of the program that Full width changed: the cartridge's, and the wide one.
static struct {
    uint32_t at;
    uint8_t own, wide, held;
} changed[32768];

static int changed_n, changed_held;

// An entry's place in the script differs between the two orders. If a script walker (44368, its place at +70) stands
// in a stretch, that stretch keeps its order until the walker has left it or is gone.
static int walked(size_t from, size_t to) {
    const uint8_t *r = bus_wram();
    for (int o = 0; o + 0x74 <= 0x10000; o += 2) {
        if (r[o] || r[o + 1] != 4 || r[o + 2] != 0x43 || r[o + 3] != 0x68) continue;
        size_t p = ((size_t)read_word(r + o + 0x70) << 16) | read_word(r + o + 0x72);
        if (p >= from && p < to) return 1;
    }
    return 0;
}

static void demo_or_game(void) {
    if (!full_margin) return;
    int play = bus_wram()[0xfdaf] == 2, turn = play != (left_margin != 0);
    if (!turn && !changed_held) return;
    if (turn) {
        left_margin = play ? full_margin : 0;
        if (!play || !ground_loaded) ground_n = 0;
        ground_loaded = 0;
        window_now = 0;
        live_rom[0x969e8] = live_rom[0x96a34] = 320 >> 8;
        live_rom[0x969e9] = live_rom[0x96a35] = 320 & 255;
    }
    char hold[512];
    for (int m = 0; m < moved_n; m++) hold[m] = (char)walked(moved[m].from, moved[m].to);
    int held = 0;
    for (int i = 0; i < changed_n; i++) {
        if (!turn && !changed[i].held) continue;
        changed[i].held = 0;
        for (int m = 0; m < moved_n; m++)
            if (hold[m] && changed[i].at >= moved[m].from && changed[i].at < moved[m].to) changed[i].held = 1;
        if (changed[i].held) {
            held++;
            continue;
        }
        live_rom[changed[i].at] = play ? changed[i].wide : changed[i].own;
    }
    if (turn || held != changed_held)
        if (getenv("SLUG_DEMO_LOG")) fprintf(stderr, "[demo] play %d, %d bytes, %d held\n", play, changed_n, held);
    changed_held = held;
}

// A level's ground map is as wide as the level is in 4:3, and the game loads nothing past its end (51d84). The margin
// there would keep ground from 512 pixels further left: a hole at the last boss, and walls in the air. The map's last
// column (its number is in the ring too, 51ccc) goes on to the edge of the wide picture.
static void ground_goes_on(void) {
    uint32_t map = ((uint32_t)bus_peek16(0x106f7a) << 16) | bus_peek16(0x106f7c);
    if (!map || map >= 0x200000) return;
    int columns = bus_peek16(map), end = 16 * columns - (int16_t)bus_peek16(0x106f70);
    if (columns < 20 || end < 320 || end >= 320 + left_margin) return;
    int last = bus_peek16(0x106f8e) + columns - 1;
    uint8_t *ring = bus_wram() + 0x6fe8;
    for (int d = 1; end + 16 * (d - 1) < 320 + left_margin; d++)
        memcpy(ring + 128 * ((last + d) & 31), ring + 128 * (last & 31), 128);
}

// Mission 3, the climb: a ledge (level x 736 to 800) whose end the cartridge's limit keeps out of reach. The floor below it
// (level height 1200) is under the picture once the camera is up here, so nobody walks off that end. The next ledge up
// (1104, from level x 768) goes on to the right: free from there.
static int ledge_ends(void) {
    const int top = (int16_t)bus_peek16(0x106f74) + 16 * bus_peek16(0x106f90) + 1; // Level height = top - the screen's
    int on = 0;
    if (bus_peek16(0x106f7a) != 9 || bus_peek16(0x106f7c) != 0x2d94 || top - 1200 >= 256) return 0;
    for (int side = 0; side < 2; side++) {
        const uint32_t soldier = side ? 0x1004e0 : 0x100440;
        if ((bus_peek16(0x10fdb6) >> (side ? 0 : 8) & 255) != 1) continue;
        const int x = (int16_t)bus_peek16(soldier + 0x22), height = top - (int16_t)bus_peek16(soldier + 0x24);
        const int ledge = x >= 224 && x <= 288 && height > 1104 && height <= 1152;
        if (!ledge && x >= 276) return 0; // The limit is one for both: it must not hold him
        on |= ledge;
    }
    return on;
}

// Mission 3, the ruined house: the street runs in under a ledge, and the rubble that leads up to it only comes after the
// fight. Until then the way ends before the ledge (28098, a step of 4 past it), but never before the cartridge's end.
static void way_ends(void) {
    const int cam = bus_peek16(0x106f70) + 16 * bus_peek16(0x106f8e);
    const int y = bus_peek16(0x106f74) + 16 * bus_peek16(0x106f90) - 312; // Of the rubble in column 200
    int most = 305 + left_margin;
    if (bus_peek16(0x106f7a) == 9 && bus_peek16(0x106f7c) == 0x2f16 &&
        !bus_wram()[0x6fe8 + ((1600 & 0x1f0) << 3) + ((y & 0x1f8) >> 2)]) {
        const int stop = 1584 - cam;
        if (stop < most) most = stop < 279 ? 279 : stop;
    }
    if (most > 284 && cam == 512 && ledge_ends()) most = 284;
    live_rom[0x28098] = (uint8_t)(most >> 8);
    live_rom[0x28099] = (uint8_t)most;
}

// Fill only the unused negative columns of the opening collision ring (43f02). Other maps can legitimately start over
// empty space. The snowfield already starts inside its collision map.
static void entrance_floor(void) {
    static uint32_t last;
    uint32_t cam = ((uint32_t)bus_peek16(0x106f50) << 16) | bus_peek16(0x106f54);
    camera_still = cam == last ? camera_still + 1 : 0;
    last = cam;
    demo_or_game();
    window_frame();
    if (left_margin) ground_arrives(), ground_goes_on(), way_ends();
    if (!left_margin || bus_peek16(0x106f7a) != 9 || !(bus_peek16(0x106f78) & 0x100)) return;
    switch (bus_peek16(0x106f7c)) {
    case 0x1940:
    case 0x21f2:
    case 0x2728:
    case 0x34b6:
    case 0x373a:
        break;
    default:
        return;
    }
    int x = (int16_t)bus_peek16(0x106f70);
    if (x < 0 || x >= left_margin) return;
    int first = bus_peek16(0x106f8e) & 31;
    uint8_t *ring = bus_wram() + 0x6fe8;
    for (int d = 1; 16 * (d - 1) < left_margin - x; d++)
        memcpy(ring + 128 * ((first + 32 - d) & 31), ring + 128 * first, 128);
}
#else
// Without the translated code the margin is never extended, and these have nothing to do. exec.c still calls them.
void ms1_ground(uint32_t obj, uint32_t list) { (void)obj; (void)list; }
void ms1_window(uint32_t obj) { (void)obj; }
#endif

static void extended(uint8_t *rom, size_t size, int width) {
    // For tests: start at another mission. Uses the game's own stage entry in the first script slot. The internal
    // order swaps Missions 3 and 4.
    const char *test = width > 320 ? getenv("MS_TEST_MISSION") : NULL;
    if (test && test[0] >= '1' && test[0] <= '6' && !test[1] && size >= 0xd32) {
        const int index[] = {0, 1, 3, 2, 4, 5};
        int idx = index[test[0] - '1'];
        size_t off = 0xc8e + 32 * idx;
        if (rom[0xc90] == 0x19 && rom[0xc91] == 0x22 && (rom[off + 2] * 256 + rom[off + 3]) == 0x1922 + 30 * idx) {
            if (idx) memcpy(rom + 0xc8e, rom + off, 4);
            fprintf(stderr, "Test start mission %c\n", test[0]);
        }
    }
#ifdef MSLUG_HAVE_RECOMP
    left_margin = full_margin = 0;
#endif
    const char *mode = getenv("MSLUG_EXTENDED");
    if (!mode || mode[0] != '1' || (width != 400 && width != 360)) return;
    int margin = (width - 320) / 2;
#ifdef MSLUG_HAVE_RECOMP
    uint8_t *own = malloc(size);
    if (!own) return;
    memcpy(own, rom, size);
#endif
    for (size_t i = 0; i < sizeof sites / sizeof sites[0]; i++) {
        size_t a = sites[i].offset;
        if (a + 1 >= size || (rom[a] * 256 + rom[a + 1]) != sites[i].expected) {
            fprintf(stderr, "Unsupported game revision at %zx. Extended bounds disabled.\n", a);
            return;
        }
    }
    for (size_t i = 0; i < sizeof sites / sizeof sites[0]; i++) {
        size_t a = sites[i].offset;
        uint16_t v = (uint16_t)(sites[i].expected + margin * sites[i].factor + sites[i].bias);
        rom[a] = v >> 8;
        rom[a + 1] = (uint8_t)v;
    }
    // The scenery handler at 4d70c retires a strip when its anchor passes the negative extent at +10. Allow the last
    // tile to clear the wider viewport, including its inset from that anchor.
    if (size >= 0x100000 && read_word(rom + 0x96b9e) == 0x6bbc) {
        for (unsigned i = 0; i < 8; i++) {
            const uint8_t *entry = rom + 0x96b9c + 4 * i;
            size_t p = ((size_t)read_word(entry) << 16) | read_word(entry + 2);
            size_t end = i == 7 ? 0x97720 : (((size_t)read_word(entry + 4) << 16) | read_word(entry + 6));
            if (p < 0x96bbc || end > 0x97720) continue;
            for (; p + 20 <= end && read_word(rom + p) != 65535; p += 20) {
                if (read_word(rom + p + 6) != 4 || read_word(rom + p + 8) != 0xd70c) continue;
                unsigned extent = read_word(rom + p + 10) + margin + 24;
                rom[p + 10] = extent >> 8;
                rom[p + 11] = extent;
            }
        }
    }
    int early = early_things(rom, size, margin);
#ifdef MSLUG_HAVE_RECOMP
    // It starts with the cartridge's own. demo_or_game() turns it wide when a game begins.
    full_margin = margin;
    live_rom = rom;
    changed_n = changed_held = 0;
    for (size_t a = 0; a < size; a++)
        if (own[a] != rom[a]) {
            if (changed_n == (int)(sizeof changed / sizeof *changed)) {
                fprintf(stderr, "Extended view: too many changes\n");
                break;
            }
            changed[changed_n].at = (uint32_t)a;
            changed[changed_n].own = own[a];
            changed[changed_n].wide = rom[a];
            changed[changed_n++].held = 0;
            rom[a] = own[a];
        }
    free(own);
#endif
    fprintf(stderr, "Extended view.  Margin %d, %d harmless things come in at the wide edge.\n", margin, early);
}

// MAME set "mslug". The 2 MB P ROM holds the banked half first; the fixed $000000 half is its second MB. Both are
// stored byte-swapped.
const ng_game_t k_mslug = {
#ifdef MSLUG_HAVE_RECOMP
    .before_frame = entrance_floor,
#endif
    .patch = extended,
    .live_words = live,
    .name = "mslug",
    .title = "Metal Slug - Super Vehicle-001",
    .prom_size = 0x200000,
    .prom =
        {
            {"201-p1.p1", 0x100000, 0x000000, 0x100000, 1},
            {"201-p1.p1", 0x000000, 0x100000, 0x100000, 1},
        },
    .crom_size = 0x1000000,
    .crom_pairs =
        {
            {"201-c1.c1", "201-c2.c2"},
            {"201-c3.c3", "201-c4.c4"},
        },
    .srom = "201-s1.s1",
    .m1 = "201-m1.m1",
    .vrom = {"201-v1.v1", "201-v2.v2"},
};

unsigned ms1_program(uint8_t **at) {
#ifndef MSLUG_HAVE_RECOMP
    (void)at; // Nothing of the program is changed for the margin: as if no game had begun
    return 0;
#else
    if (!live_rom) return 0;
    size_t from = 0x969e8, to = 0x96a36;
    for (int i = 0; i < changed_n; i++) {
        if (changed[i].at < from) from = changed[i].at;
        if (changed[i].at >= to) to = changed[i].at + 1;
    }
    for (size_t i = 0; i < sizeof sites / sizeof sites[0]; i++) {
        size_t a = sites[i].offset;
        if (a < from) from = a;
        if (a + 2 > to) to = a + 2;
    }
    *at = live_rom + from;
    return (unsigned)(to - from);
#endif
}
