/* From neogeorecomp by sp00nznet and Danilo P. da Silva's version of it (MIT). Modified by deaconblue5 for GunRun, December 2026. */
/*
 * neogeo.c — ng_main(): command line, ROM loading, and the frame loop.
 *
 * A frame is 264 lines of 768 68k clocks. The loop runs the CPU to the
 * start of each line, renders visible lines as they are reached, raises
 * VBlank (IRQ1) at the start of line 240, and services the LSPC timer
 * whenever its deadline falls inside the slice.
 *
 * Input comes from the window, or from an --input script so headless runs
 * are reproducible: `<frame>[-<end>] <button>[+<button>...]`, one per line.
 * A word that is not a button is a debug command (`save`, `load`, or one
 * of the game's ng_debug_item_t tokens) and runs once, on that frame.
 */
#include "../shared/slug_music12.h"
#include "ng_internal.h"
#include "60/fps60.h"
#include <neogeorecomp/bus.h>
#include <neogeorecomp/cpu.h>
#include "romload.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int ng_cpu_factor = 1, ng_raw_wide;
// Optimized: 2 and 2 Turbo still miss their time in busy places at twice the speed.
const int ng_optimized = SLUG_GAME == SLUG_MS2 || SLUG_GAME == SLUG_MS2T ? 3 : 2;
int64_t ng_frame_start;

#include "slug_training.h"
#include "../shared/slug_lag12.h"
#include "../shared/slug_capture12.h"
#include "../shared/slug_qol12.h"
// What each game has of its own in this file: its name, what a save holds beside the board, and what comes before a
// frame.
#if SLUG_GAME == SLUG_MS1
#define GAME_NAME "mslug"
int ym2610_snapshot(FILE *, int);
extern unsigned ms1_program(uint8_t **); // In ms1game.c: what it changes of the program while it runs
extern int ms1_save_ground(FILE *);
extern void ms1_load_ground(FILE *);
#define OWN_SAVE(f) ms1_save_ground(f)
#define OWN_LOAD(f) ms1_load_ground(f)
#elif SLUG_GAME == SLUG_MSX
#define GAME_NAME "mslugx"
extern int x_save(FILE *);
extern void x_load(FILE *);
extern void x_frame(uint8_t *);
#define OWN_SAVE(f) x_save(f)
#define OWN_LOAD(f) x_load(f)
#else
#if SLUG_GAME == SLUG_MS2T
#define GAME_NAME "mslug2t"
#else
#define GAME_NAME "mslug2"
#endif
extern int save_fringe(FILE *);
extern void load_fringe(FILE *);
#define OWN_SAVE(f) save_fringe(f)
#define OWN_LOAD(f) load_fringe(f)
#endif
#if SLUG_GAME == SLUG_MSX
#define OWN_FRAME() (slug_keep_now(), x_frame(bus_wram()))
#else
#define OWN_FRAME() slug_keep_now()
#endif
static void slug_keep_now(void);
static uint32_t s_fb[NG_MAX_SCREEN_W * NG_SCREEN_H];
static const ng_game_t *s_game;
static char s_status[48];

/* ---- options ---- */

#define MAX_SHOTS 64
typedef struct {
    const char *rom_path, *bios_path, *record, *input, *dump_misses, *bios_name, *wav;
    int headless, interp, verify, scale, mute, width_set;
    long frames;
    struct { long frame; const char *path; } shots[MAX_SHOTS];
    int nshots;
} options_t;

static void usage(const char *prog) {
    fprintf(stderr,
        "usage: %s [options]\n"
        "  --rom-path DIR        game ROM files (default: roms)\n"
        "  --bios-path DIR       system ROM files (default: the ROM path)\n"
        "  --bios FILE           system ROM (default: the game's, else sp-s2.sp1, MVS Asia/Europe)\n"
        "  --headless            no window; run as fast as possible\n"
        "  --record FILE.mp4     pipe frames to ffmpeg\n"
        "  --frames N            stop after N frames\n"
        "  --screenshot N:FILE   save frame N as PNG (repeatable)\n"
        "  --input FILE          scripted input (see docs/running.md)\n"
        "  --interp              run everything in the interpreter\n"
        "  --verify              re-run every recompiled block in the interpreter and compare\n"
        "  --dump-misses FILE    write interpreted entry points for the recompiler\n"
        "  --scale N             window scale (default 3)\n"
        "  --width N             output width, 320-%d: margins show what lies just off screen\n"
        "  --widescreen          --width 400 (16:9), or --width 360 for 16:10\n"
        "  --wav FILE            write the audio to a WAV file\n"
        "  --mute                no sound from the window\n", prog, NG_MAX_SCREEN_W);
}

static int parse_args(int argc, char **argv, options_t *o) {
    memset(o, 0, sizeof(*o));
    o->rom_path = "roms"; o->scale = 3; o->frames = -1;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *next = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(a, "--rom-path") && next) { o->rom_path = next; i++; }
        else if (!strcmp(a, "--bios-path") && next) { o->bios_path = next; i++; }
        else if (!strcmp(a, "--bios") && next) { o->bios_name = next; i++; }
        else if (!strcmp(a, "--headless")) o->headless = 1;
        else if (!strcmp(a, "--record") && next) { o->record = next; i++; }
        else if (!strcmp(a, "--frames") && next) { o->frames = atol(next); i++; }
        else if (!strcmp(a, "--input") && next) { o->input = next; i++; }
        else if (!strcmp(a, "--interp")) o->interp = 1;
        else if (!strcmp(a, "--verify")) o->verify = 1;
        else if (!strcmp(a, "--dump-misses") && next) { o->dump_misses = next; i++; }
        else if (!strcmp(a, "--scale") && next) { o->scale = atoi(next); i++; }
        else if (!strcmp(a, "--width") && next) { ng_screen_w = atoi(next); o->width_set = 1; i++; }
        else if (!strcmp(a, "--widescreen")) { ng_screen_w = 400; o->width_set = 1; }
        else if (!strcmp(a, "--wav") && next) { o->wav = next; i++; }
        else if (!strcmp(a, "--mute")) o->mute = 1;
        else if (!strcmp(a, "--screenshot") && next) {
            const char *colon = strchr(next, ':');
            if (!colon || o->nshots == MAX_SHOTS) { usage(argv[0]); return -1; }
            o->shots[o->nshots].frame = atol(next);
            o->shots[o->nshots].path = colon + 1;
            o->nshots++; i++;
        }
        else if (!strcmp(a, "--list-training")) { slug_train_list(); exit(0); }
        else if (!strcmp(a, "--help") || !strcmp(a, "-h")) { usage(argv[0]); exit(0); }
        else { usage(argv[0]); return -1; }
    }
    if (!o->bios_path) o->bios_path = o->rom_path;
    /* even, so both margins are equal */
    if (ng_screen_w < NG_SCREEN_W || ng_screen_w > NG_MAX_SCREEN_W || (ng_screen_w & 1)) {
        fprintf(stderr, "error: --width must be an even number from %d to %d\n", NG_SCREEN_W, NG_MAX_SCREEN_W);
        return -1;
    }
    return 0;
}

/* ---- scripted input ---- */

typedef struct { long start, end; ng_input_t in; } script_ev_t;
static script_ev_t *s_script;
static int s_nscript;

typedef struct { long frame; char cmd[64]; } dbg_ev_t;
static dbg_ev_t *s_dbg;
static int s_ndbg;

static int s_slot = 1;
static const char *slot_path(void) {
    static char path[64];
    const char *name = s_game && s_game->name ? s_game->name : "neogeo";
    if (s_slot != 1)
        snprintf(path, sizeof(path), "%s-%d.slot", name, s_slot);
    else
        snprintf(path, sizeof(path), "%s.slot", name);
    return path;
}

int ng_slot_get(void) { return s_slot; }

void ng_slot_set(int n) { s_slot = n < 1 ? 99 : n > 99 ? 1 : n; }

const char *ng_slot_file(void) { return slot_path(); }

// Slot 0: where the player was, kept over a restart.
static int slot_here(int save) {
    const int was = s_slot;
    s_slot = 0;
    const int r = save ? ng_state_save() : ng_state_load();
    s_slot = was;
    return r;
}

int ng_save_here(void) { return slot_here(1); }

// Called when a save made at the other speed is loaded.
void ng_change_speed(int factor) {
    if (factor == ng_cpu_factor || slot_here(1)) return;
    const int was = ng_cpu_factor;
    ng_cpu_factor = factor;
    if (slot_here(0)) ng_cpu_factor = was;
}

static int debug_nitems(void) {
    int n = 0;
    if (s_game && s_game->debug)
        for (const ng_debug_item_t *d = s_game->debug; d->token; d++) n++;
    return n;
}

static const ng_debug_item_t *debug_item(int index) {
    if (!s_game || !s_game->debug || index < 0) return NULL;
    const ng_debug_item_t *d = s_game->debug;
    for (int i = 0; d->token && i < index; i++) d++;
    return d->token ? d : NULL;
}

static void debug_apply(const ng_debug_item_t *d, int has, int value) {
    if (!d->set) return;
    if (d->max < d->min) { d->set(0); return; }
    if (!has) value = (d->min == 0 && d->max == 1) ? 1 : (d->get ? d->get() : d->min);
    if (value < d->min) value = d->min;
    if (value > d->max) value = d->max;
    d->set(value);
}

static void debug_run(const char *cmd) {
    char name[64];
    const ng_debug_item_t *d;
    char *eq;
    if (!strcmp(cmd, "save")) { ng_state_save(); return; }
    if (!strcmp(cmd, "load")) { ng_state_load(); return; }
    snprintf(name, sizeof(name), "%s", cmd);
    eq = strchr(name, '=');
    if (eq) *eq = 0;
    if (!s_game || !s_game->debug) return;
    for (d = s_game->debug; d->token; d++)
        if (!strcmp(d->token, name)) { debug_apply(d, eq != NULL, eq ? atoi(eq + 1) : 0); return; }
}

/* A script word the Debug page understands. Stored for the frame it names;
 * a range still fires once, at its first frame. */
static int debug_accept(long frame, const char *tok) {
    char name[64];
    char *eq;
    dbg_ev_t *grown;
    const ng_debug_item_t *d;
    if (strcmp(tok, "save") && strcmp(tok, "load")) {
        if (!s_game || !s_game->debug) return 0;
        snprintf(name, sizeof(name), "%s", tok);
        eq = strchr(name, '=');
        if (eq) *eq = 0;
        for (d = s_game->debug; d->token; d++)
            if (!strcmp(d->token, name)) break;
        if (!d->token) return 0;
    }
    grown = (dbg_ev_t *)realloc(s_dbg, (size_t)(s_ndbg + 1) * sizeof(*s_dbg));
    if (!grown) return 0;
    s_dbg = grown;
    s_dbg[s_ndbg].frame = frame;
    snprintf(s_dbg[s_ndbg].cmd, sizeof(s_dbg[s_ndbg].cmd), "%s", tok);
    s_ndbg++;
    return 1;
}

static int button(const char *name, ng_input_t *in) {
    static const struct { const char *n; int kind; uint8_t bit; } map[] = {
        {"up", 1, NG_UP}, {"down", 1, NG_DOWN}, {"left", 1, NG_LEFT}, {"right", 1, NG_RIGHT},
        {"a", 1, NG_A}, {"b", 1, NG_B}, {"c", 1, NG_C}, {"d", 1, NG_D},
        {"p2up", 2, NG_UP}, {"p2down", 2, NG_DOWN}, {"p2left", 2, NG_LEFT}, {"p2right", 2, NG_RIGHT},
        {"p2a", 2, NG_A}, {"p2b", 2, NG_B}, {"p2c", 2, NG_C}, {"p2d", 2, NG_D},
        {"start", 3, 0}, {"start2", 4, 0}, {"select", 5, 0}, {"coin", 6, 0}, {"coin2", 7, 0},
        {"service", 8, 0}, {"test", 9, 0},
    };
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
        if (strcmp(name, map[i].n)) continue;
        switch (map[i].kind) {
        case 1: in->p1 |= map[i].bit; break;
        case 2: in->p2 |= map[i].bit; break;
        case 3: in->start1 = 1; break;
        case 4: in->start2 = 1; break;
        case 5: in->select1 = 1; break;
        case 6: in->coin1 = 1; break;
        case 7: in->coin2 = 1; break;
        case 8: in->service = 1; break;
        case 9: in->test = 1; break;
        }
        return 0;
    }
    return -1;
}

static int load_script(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) { fprintf(stderr, "error: cannot open %s\n", path); return -1; }
    char line[256];
    int lineno = 0;
    while (fgets(line, sizeof(line), f)) {
        lineno++;
        char *hash = strchr(line, '#');
        if (hash) *hash = 0;
        long start, end;
        char buttons[200];
        int n = sscanf(line, "%ld-%ld %199s", &start, &end, buttons);
        if (n != 3) {
            if (sscanf(line, "%ld %199s", &start, buttons) != 2) continue;
            end = start + 5;   /* long enough for the BIOS to debounce a press */
        }
        if (!strchr(buttons, '+') && debug_accept(start, buttons)) continue;
        script_ev_t ev = {start, end, {0}};
        for (char *tok = strtok(buttons, "+"); tok; tok = strtok(NULL, "+"))
            if (button(tok, &ev.in)) {
                fprintf(stderr, "%s:%d: unknown button '%s'\n", path, lineno, tok);
                fclose(f); return -1;
            }
        s_script = (script_ev_t *)realloc(s_script, (size_t)(s_nscript + 1) * sizeof(*s_script));
        s_script[s_nscript++] = ev;
    }
    fclose(f);
    return 0;
}

static void script_input(long frame, ng_input_t *in) {
    for (int i = 0; i < s_nscript; i++) {
        const script_ev_t *e = &s_script[i];
        if (frame < e->start || frame > e->end) continue;
        in->p1 |= e->in.p1; in->p2 |= e->in.p2;
        in->start1 |= e->in.start1; in->start2 |= e->in.start2; in->select1 |= e->in.select1;
        in->coin1 |= e->in.coin1; in->coin2 |= e->in.coin2;
        in->service |= e->in.service; in->test |= e->in.test;
    }
}

/* ---- frame loop ---- */

static int s_mvs = 1;
uint8_t ng_watchdog_edges, ng_watchdog_restarted;

/* NEO-B1 counts BNKB rises. While output bit 3 is high the board
 * holds both CPUs in reset. Work, backup, video and sound RAM survive. */
static void watchdog_clock(void) {
    ng_watchdog_edges = (ng_watchdog_edges + 1) & 15;
    if (ng_watchdog_edges == 8) {
        audio_sync();
        fprintf(stderr, "[watchdog] asserted at frame %lld\n", (long long)(ng_frame_start / NG_CLOCKS_PER_FRAME));
    } else if (!ng_watchdog_edges) {
        bus_reset();
        pal_select_bank(0); pal_shadow(0);
        video_set_fix_bios(s_mvs);
        ng_watchdog_restarted = 1;
        lspc_warm_reset();
        audio_warm_reset();
        ng_irq_pending = 0;
        exec_reset();
        ng_cycles += NG_RESET_CLOCKS;
        fprintf(stderr, "[watchdog] released at frame %lld\n", (long long)(ng_frame_start / NG_CLOCKS_PER_FRAME));
    }
}

static void run_until(int64_t t) {
    if (ng_watchdog_edges & 8) { ng_cycles = t; return; }
    while (ng_cycles < t) {
        int64_t target = t, d = lspc_timer_deadline();
        if (d < target) target = d;
        if (target > ng_cycles) exec_run(target);
        if (ng_cycles >= lspc_timer_deadline()) {
            extern int exec_irq_extra(void);
            int64_t edge = lspc_timer_deadline();
            while (lspc_timer_deadline() == edge && ng_cycles < edge + exec_irq_extra())
                exec_run(ng_cycles + 1);
            if (lspc_timer_deadline() == edge) lspc_timer_fire();
        }
    }
}

static int s_short; // The last frame that is run ahead: only its picture is wanted
static void run_frame(void) {
    int64_t fs = ng_frame_start;
    for (int line = 0; line < NG_LINES_PER_FRAME; line++) {
        int64_t ls = fs + (int64_t)line * NG_CLOCKS_PER_LINE;
        /* The watchdog samples BNKB one main clock before line start. */
        if (line == NG_FIRST_VISIBLE) {
            run_until(ls - ng_cpu_factor);
            watchdog_clock();
        }
        run_until(ls);
        if (ng_watchdog_edges & 8) continue;
        const int display_line = line - NG_RESET_LINES;
        if (lag_speed_wanted && (display_line == NG_VBLANK_LINE - 1 || display_line == NG_VBLANK_LINE))
            lag_line(display_line == NG_VBLANK_LINE);
        if (ng_watchdog_restarted && display_line >= NG_FIRST_VISIBLE && display_line <= NG_VBLANK_LINE)
            run_until(ls + NG_RESET_DELAY);
        if (display_line > NG_FIRST_VISIBLE && display_line <= NG_VBLANK_LINE)
            video_finish_line(display_line - NG_FIRST_VISIBLE - 1, s_fb + (display_line - NG_FIRST_VISIBLE - 1) * ng_screen_w);
        if (display_line >= NG_FIRST_VISIBLE && display_line < NG_VBLANK_LINE)
            video_render_line(display_line - NG_FIRST_VISIBLE, s_fb + (display_line - NG_FIRST_VISIBLE) * ng_screen_w);
        if (s_short && display_line == NG_VBLANK_LINE) return;
        /* The reset pulse rephases the raster by seven lines plus
         * eight dots. The two-clock sample correction is calibrated
         * against the coupled fx68k/LSPC watchdog boot. */
        if (line == NG_BLANK_IRQ_LINE + NG_RESET_LINES) {
            int64_t irq = ls + (ng_watchdog_restarted ? NG_RESET_DELAY + 2 * ng_cpu_factor : 0);
            /* Two synchronizer samples and the final instruction prefetch.
             * Anchor the deadline to the raster even if a block overshot it. */
            extern int exec_irq_extra(void);
            run_until(irq + NG_IRQ_SAMPLE);
            while (ng_cycles < irq + NG_IRQ_SAMPLE + exec_irq_extra())
                run_until(ng_cycles + 1);
            ng_irq_pending |= 1;
        }
        if (display_line == NG_VBLANK_LINE) {
            int64_t reload = ls + NG_RESET_DELAY + NG_RELOAD_PIXEL * 2 * ng_cpu_factor;
            run_until(reload);
            lspc_vblank(reload);
        }
    }
    run_until(fs + NG_CLOCKS_PER_FRAME);
    ng_frame_start = fs + NG_CLOCKS_PER_FRAME;
    lspc_frame_end(); /* video keeps clocking during watchdog reset */
    if (!(ng_watchdog_edges & 8)) audio_frame_end();
}

/* One slot, named after the game, in the current directory. The width is
 * checked before anything is replaced: widescreen is patched into the ROM
 * at load, so a 16:9 picture cannot be restored into a 4:3 run. */
extern void ng_slot_note(const uint32_t *);
extern void lspc_clock_changed(int64_t, int64_t, int);
int ng_state_save(void) {
    FILE *f = fopen(slot_path(), "wb");
    int32_t w = ng_screen_w, h = NG_SCREEN_H | ng_cpu_factor << 16;
    int ok;
    if (!f) { snprintf(s_status, sizeof(s_status), "cannot save"); return -1; }
    exec_finish_ram();
    ok = fwrite("NGSTATE1", 1, 8, f) == 8
      && fwrite(&w, 4, 1, f) == 1
      && fwrite(&h, 4, 1, f) == 1
      && fwrite(&ng_cpu, sizeof(ng_cpu), 1, f) == 1
      && fwrite(&ng_cycles, sizeof(ng_cycles), 1, f) == 1
      && fwrite(&ng_frame_start, sizeof(ng_frame_start), 1, f) == 1
      && fwrite(&ng_irq_pending, 1, 1, f) == 1
      && bus_state_save(f) == 0
      && pal_state_save(f) == 0 && lspc_state_save(f) == 0 && audio_state_save(f) == 0 &&
        OWN_SAVE(f);
    if (ok) slug_train_save(f);
    fclose(f);
    if (!ok) { snprintf(s_status, sizeof(s_status), "cannot save"); return -1; }
    snprintf(s_status, sizeof(s_status), "saved");
    ng_slot_note(s_fb);
    fprintf(stderr, "[neogeorecomp] saved %s (%d wide)\n", slot_path(), ng_screen_w);
    return 0;
}

int ng_state_load(void) {
    FILE *f = fopen(slot_path(), "rb");
    char magic[8];
    int32_t w = 0, h = 0;
    if (!f) { snprintf(s_status, sizeof(s_status), "no save"); return -1; }
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, "NGSTATE1", 8) ||
        fread(&w, 4, 1, f) != 1 || fread(&h, 4, 1, f) != 1) {
        fclose(f);
        snprintf(s_status, sizeof(s_status), "bad save");
        return -1;
    }
    const int made = h >> 16;
    h &= 0xffff;
    if ((w != 320 && w != 360 && w != 400) || h != NG_SCREEN_H || made < 1 || made > 3) {
        fclose(f);
        snprintf(s_status, sizeof(s_status), "width differs");
        fprintf(stderr, "[neogeorecomp] save is %d wide and this run is %d; not loaded\n", w, ng_screen_w);
        return -2;
    }
    exec_finish_ram();
    if (fread(&ng_cpu, sizeof(ng_cpu), 1, f) != 1 ||
        fread(&ng_cycles, sizeof(ng_cycles), 1, f) != 1 ||
        fread(&ng_frame_start, sizeof(ng_frame_start), 1, f) != 1 ||
        fread(&ng_irq_pending, 1, 1, f) != 1 ||
        bus_state_load(f) || pal_state_load(f) || lspc_state_load(f) || audio_state_load(f)) {
        fclose(f);
        snprintf(s_status, sizeof(s_status), "bad save");
        return -1;
    }
    if (made != ng_cpu_factor) {
        const int64_t from = ng_frame_start;
        ng_frame_start = from * ng_cpu_factor / made;
        ng_cycles = ng_frame_start + (ng_cycles - from) * ng_cpu_factor / made;
        lspc_clock_changed(from, ng_frame_start, made);
    }
    OWN_LOAD(f);
    slug_train_load(f);
    fclose(f);
    new60();
    snprintf(s_status, sizeof(s_status), "loaded");
    fprintf(stderr, "[neogeorecomp] loaded %s\n", slot_path());
    slug_train_lost();
    qol_lost();
    new60();
    lag_lost();
    return 0;
}

int ng_debug_count(void) { return debug_nitems() + 2; }

void ng_debug_label(int index, char *buf, size_t n) {
    const ng_debug_item_t *d = debug_item(index);
    int v;
    if (!d) {
        snprintf(buf, n, "%s", index == debug_nitems() ? "Save slot" : "Load slot");
        return;
    }
    if (d->max < d->min) { snprintf(buf, n, "%s", d->label); return; }
    v = d->get ? d->get() : d->min;
    if (d->min == 0 && d->max == 1)
        snprintf(buf, n, "%-12s < %s >", d->label, v ? "on " : "off");
    else
        snprintf(buf, n, "%-12s < %d >", d->label, v);
}

int ng_debug_adjustable(int index) {
    const ng_debug_item_t *d = debug_item(index);
    return d && d->max >= d->min;
}

void ng_debug_action(int index, int dir) {
    const ng_debug_item_t *d;
    int v;
    if (index == debug_nitems()) { ng_state_save(); return; }
    if (index == debug_nitems() + 1) { ng_state_load(); return; }
    d = debug_item(index);
    if (!d) return;
    if (d->max < d->min) { if (dir == 0) debug_apply(d, 0, 0); return; }
    v = d->get ? d->get() : d->min;
    if (dir == 0) {
        if (d->min == 0 && d->max == 1) debug_apply(d, 1, !v);
        return;
    }
    v += dir;
    if (v < d->min) v = d->min;
    if (v > d->max) v = d->max;
    debug_apply(d, 1, v);
}

const char *ng_debug_status(void) { return s_status; }

static void power_on(void) {
    new60();
    ng_cycles = NG_RELEASE_CLOCK * ng_cpu_factor;
    ng_frame_start = 0;
    ng_watchdog_edges = ng_watchdog_restarted = 0;
    bus_reset();
    lspc_reset();
    pal_select_bank(0); pal_shadow(0);
    video_set_fix_bios(s_mvs);
    audio_select_bios_rom(s_mvs);
    audio_reset();
    exec_reset();
    ng_cycles += NG_RESET_CLOCKS;
    ng_irq_pending = 4;        /* IRQ3 is asserted at power-on until the BIOS acks it */
}

#include <stdlib.h>
#include "dips.h"
slug_dips slug_settings={0,4,3,1,60};
uint8_t slug_kept[3][16];
int slug_country = 2;

static void slug_keep_now(void) {
    if (s_mvs) slug_keep(bus_wram());
}
#if SLUG_GAME == SLUG_MSX
// Free Play is the MVS's own switch 7. The linked board object answers "all off".
uint8_t __real_io_read8(uint32_t a);

uint8_t __wrap_io_read8(uint32_t a) {
    uint8_t v = __real_io_read8(a);
    return slug_settings.freeplay && (a & 0xFE0081) == 0x300001 ? v & 0xBF : v;
}

// 0x250: the same table at the same places as in 2.
static int x_dips(uint8_t *rom, size_t n) {
    if (n < 0x122 || rom[0x108] != 2 || rom[0x109] != 0x50) return 0;
    rom[0x109] = 0x41;
    int ok = slug_apply(rom, n);
    rom[0x109] = 0x50;
    return ok;
}

#define OWN_DIPS(rom, n) x_dips(rom, n)
#else
#define OWN_DIPS(rom, n) slug_apply(rom, n)
#endif
extern int deck_select(int *, int *, int *);
extern int deck_dir(void);
extern int window_wants_restart(void);

int ng_state_write(FILE *f) {
    int32_t w = ng_screen_w, h = NG_SCREEN_H | ng_cpu_factor << 16;
    int ok;
    exec_finish_ram();
    ok = fwrite("NGSTATE1", 1, 8, f) == 8 && fwrite(&w, 4, 1, f) == 1 && fwrite(&h, 4, 1, f) == 1 &&
        fwrite(&ng_cpu, sizeof(ng_cpu), 1, f) == 1 && fwrite(&ng_cycles, sizeof(ng_cycles), 1, f) == 1 &&
        fwrite(&ng_frame_start, sizeof(ng_frame_start), 1, f) == 1 && fwrite(&ng_irq_pending, 1, 1, f) == 1 &&
        bus_state_save(f) == 0 && pal_state_save(f) == 0 && lspc_state_save(f) == 0 && audio_state_save(f) == 0 &&
        OWN_SAVE(f);
    if (!ok) {
        snprintf(s_status, sizeof(s_status), "cannot save");
        return -1;
    }
#if SLUG_GAME == SLUG_MS1
    return ym2610_snapshot(f, 1);
#else
    return 0;
#endif
}

int ng_state_read(FILE *f) {
    char magic[8];
    int32_t w = 0, h = 0;
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, "NGSTATE1", 8) || fread(&w, 4, 1, f) != 1 ||
        fread(&h, 4, 1, f) != 1) {
        return -1;
    }
    const int made = h >> 16;
    h &= 0xffff;
    if ((w != 320 && w != 360 && w != 400) || h != NG_SCREEN_H || made < 1 || made > 3) {
        return -2;
    }
    exec_finish_ram();
    if (fread(&ng_cpu, sizeof(ng_cpu), 1, f) != 1 || fread(&ng_cycles, sizeof(ng_cycles), 1, f) != 1 ||
        fread(&ng_frame_start, sizeof(ng_frame_start), 1, f) != 1 || fread(&ng_irq_pending, 1, 1, f) != 1 ||
        bus_state_load(f) || pal_state_load(f) || lspc_state_load(f) || audio_state_load(f)) {
        return -1;
    }
    if (made != ng_cpu_factor) {
        const int64_t from = ng_frame_start;
        ng_frame_start = from * ng_cpu_factor / made;
        ng_cycles = ng_frame_start + (ng_cycles - from) * ng_cpu_factor / made;
        lspc_clock_changed(from, ng_frame_start, made);
    }
    OWN_LOAD(f);
    new60();
    qol_lost();
#if SLUG_GAME == SLUG_MS1
    return ym2610_snapshot(f, 0) ? -1 : 0;
#else
    return 0;
#endif
}

int slug_board_freeplay(void) { return slug_settings.freeplay; }

static void slug_run(const ng_input_t *in) {
    static int16_t drop[4096 * 2];
    qol_lost();
    new60();
    if (s_game->before_frame) s_game->before_frame();
    io_set_inputs(in);
    OWN_FRAME();
    run_frame();
    audio_take_samples(drop, 4096);
}

static void slug_render(void) {
    ng_input_t none;
    memset(&none, 0, sizeof none);
    slug_run(&none);
}

static const uint32_t *slug_picture(void) { return s_fb; }

// The autosave has a place of its own beside the player's 99 (slug_qol.h).
static int auto_load(void) {
    const int was = s_slot;
    s_slot = 100;
    const int r = ng_state_load();
    s_slot = was;
    return r;
}

const char *qol_state_file(void) {
    const int was = s_slot;
    s_slot = 100;
    const char *p = slot_path();
    s_slot = was;
    return p;
}

int qol_state_write(FILE *f) {
    const int r = ng_state_write(f);
    if (!r) slug_train_save(f);
    return r;
}
#ifndef _WIN32
// As on Windows: "NAME=" takes the name away.
static void slug_putenv(const char *s) {
    char n[64];
    const char *is = strchr(s, '=');
    snprintf(n, sizeof n, "%.*s", (int)(is - s), s);
    if (is[1])
        setenv(n, is + 1, 1);
    else
        unsetenv(n);
}

#define _putenv slug_putenv
#endif
static long slug_boot(void) {
    static int16_t drop[4096 * 2];
    const char *e = getenv("SLUG_BOOT");
    long n = e ? atol(e) : 0;
    ng_input_t none;
    memset(&none, 0, sizeof none);
    static int once;
    const char *load = once ? NULL : getenv("SLUG_LOAD");
    once = 1;
    // A save chosen in the launcher.
    if (load) n = 8;
    for (long i = 0; i < n; i++) {
        if (s_game->before_frame) s_game->before_frame();
        io_set_inputs(&none);
        run_frame();
        audio_take_samples(drop, 4096);
        slug_train_booted();
    }
    if (load) {
        const int n0 = atoi(load);
        if (n0 && n0 != 100) ng_slot_set(n0);
        if ((n0 == 100 ? auto_load() : n0 ? ng_state_load() : slot_here(0)) == 0)
            audio_take_samples(drop, 4096);
        else {
            ng_slot_set(1);
            return n + slug_boot();
        } // If it isn't there, the usual start
    }
    return n;
}

static void lag_run(const ng_input_t *in, int short_) {
    static int16_t drop[4096 * 2];
    s_short = short_;
    if (s_game->before_frame) s_game->before_frame();
    io_set_inputs(in);
    OWN_FRAME();
    run_frame();
    if (!short_) audio_take_samples(drop, 4096);
    s_short = 0;
}
int ng_main(int argc, char **argv, const ng_game_t *game,
            const ng_func_entry_t *funcs, size_t nfuncs) {
    options_t o;
    if (deck_dir() != 0) return 1;
    int custom_dips=slug_read(getenv("MSLUG_DIPS"),&slug_settings);
    s_game = game;
    ng_screen_w = NG_SCREEN_W; /* MVS unless explicitly opted into a wider display. */
    const char *speed=getenv("MSLUG_OPTIMIZED"), *raw=getenv("MSLUG_RAW");
    ng_cpu_factor = speed && !strcmp(speed,"1") ? ng_optimized : 1;
    ng_raw_wide = raw && !strcmp(raw,"1");
    platform_early_init();
    if (parse_args(argc, argv, &o)) return 2;
    if (!custom_dips) slug_settings.freeplay = 1;
    _putenv("MSLUG_LAUNCHER=1");
    _putenv("MS_TEST_MISSION=");
    if (!o.headless) {
        int timing = 0, view = 0, aspect = 0;
        int rc = deck_select(&timing, &view, &aspect);
        if (rc <= 0) return rc < 0 ? 1 : 0;
        custom_dips = 1;
        ng_cpu_factor = timing ? ng_optimized : 1;
        ng_raw_wide = 0;
        ng_screen_w = view ? (aspect ? 400 : 360) : 320;
        o.width_set = 1;
        _putenv(view == 2 ? "MSLUG_EXTENDED=1" : "MSLUG_EXTENDED=0");
        _putenv("MSLUG_RAW=0");
        _putenv(timing ? "MSLUG_OPTIMIZED=1" : "MSLUG_OPTIMIZED=0");
    }
#ifdef SLUG_INTERPRETED
    /* Full width needs the translated code: without it, it's Widescreen. */
    _putenv("MSLUG_EXTENDED=0");
#endif
    if (o.input && load_script(o.input)) return 1;
    /* The window's saved settings; the command line wins. Headless runs
     * never read them, so they behave the same everywhere. */
    if (!o.headless) {
        int w = window_settings_load(game->name);
        if (!o.width_set && w >= NG_SCREEN_W && w <= NG_MAX_SCREEN_W && !(w & 1)) ng_screen_w = w;
    }
    if (ng_screen_w == NG_SCREEN_W) ng_raw_wide=0;
    fprintf(stderr,"[mode] CPU=%dx width=%d raw=%d\n",ng_cpu_factor,ng_screen_w,ng_raw_wide);
    if (!o.bios_name) o.bios_name = getenv("SLUG_AES") ? getenv("SLUG_AES") : game->bios ? game->bios : "sp-s2.sp1";

    size_t sz, bios_sz, sfix_sz, sm1_sz, lo_sz, srom_sz, m1_sz;
    uint8_t *prom = ng_load_prom(o.rom_path, game);
    uint8_t *bios = ng_read_file(o.bios_path, o.bios_name, &bios_sz);
    uint8_t *sfix = ng_read_file(o.bios_path, "sfix.sfix", &sfix_sz);
    uint8_t *sm1 = ng_read_file(o.bios_path, "sm1.sm1", &sm1_sz);
    uint8_t *lo = ng_read_file(o.bios_path, "000-lo.lo", &lo_sz);
    uint8_t *crom = ng_load_crom(o.rom_path, game);
    uint8_t *srom = ng_read_file(o.rom_path, game->srom, &srom_sz);
    uint8_t *m1 = ng_read_file(o.rom_path, game->m1, &m1_sz);
    if (!prom || !bios || !sfix || !sm1 || !lo || !crom || !srom || !m1) {
        fprintf(stderr, "error: missing ROM files; see docs/running.md for the expected set\n");
        return 1;
    }
    if (bios_sz < 0x20000) { fprintf(stderr, "error: %s is not a 128 KB system ROM\n", o.bios_name); return 1; }
    ng_swap16(bios, 0x20000);
#if SLUG_GAME == SLUG_MS1
    slug_country1(bios, 0x20000); // For its Japanese (dips.h)
#endif
    if (bios[0x401] <= 2) slug_country = bios[0x401];
    (void)sz;

    const uint8_t *vroms[NG_MAX_PARTS];
    size_t vsizes[NG_MAX_PARTS];
    int nv = 0;
    for (; nv < NG_MAX_PARTS && game->vrom[nv]; nv++) {
        uint8_t *v = ng_read_file(o.rom_path, game->vrom[nv], &vsizes[nv]);
        if (!v) return 1;
        vroms[nv] = v;
    }

    if (game->patch) game->patch(prom, game->prom_size, ng_screen_w);
    if (custom_dips && !OWN_DIPS(prom, game->prom_size)) {
        fprintf(stderr, "Unsupported DIP table\n");
        return 2;
    }
    s_mvs = !(game->aes || getenv("SLUG_AES"));
    ng_board_t board = {prom, game->prom_size, bios, s_mvs};
    bus_init(&board);
    io_reset(s_mvs);
    video_load(crom, game->crom_size, srom, srom_sz, sfix, lo);
    if (ng_screen_w > NG_SCREEN_W) video_set_extend(game->extend);
    free(crom);
    audio_init(m1, m1_sz, sm1, vroms, vsizes, nv);
    // The translated system program is the arcade's.
    if (!s_mvs) {
        ng_func_entry_t *mine = malloc((nfuncs + 1) * sizeof *mine);
        size_t n = 0;
        if (!mine) return 1;
        for (size_t i = 0; i < nfuncs; i++)
            if ((funcs[i].addr >> 20 & 0xF) != 0xC && funcs[i].addr != 0x99AE2 /* Only 1 (dips.h, slug_console1) */)
                mine[n++] = funcs[i];
        fprintf(stderr, "[mode] home console: %zu of %zu translated entry points\n", n, nfuncs);
        funcs = mine;
        nfuncs = n;
    }
    exec_init(funcs, nfuncs, o.interp || nfuncs == 0);
    exec_set_verify(o.verify);
    if (platform_init(game->title, o.scale, o.headless, o.record)) return 1;
    if (o.mute) platform_mute();
    if (o.wav && platform_wav(o.wav)) return 1;

    fprintf(stderr, "[neogeorecomp] %s: %zu recompiled entry points%s\n", game->name, nfuncs,
            (o.interp || nfuncs == 0) ? ", interpreter only" : "");
    power_on();

    static int16_t samples[4096 * 2];
    static const slug_board slug_b = {ng_state_write, ng_state_read, slug_render, slug_picture, slug_run};
    slug_train_init(&slug_b);
    slug_lag_board lag_b = {
        lag_run, s_fb, {&ng_frame_start, &ng_watchdog_edges, &ng_watchdog_restarted}, {sizeof ng_frame_start, 1, 1}};
    int own = 3;
#if SLUG_GAME == SLUG_MS1
    {
        uint8_t *at;
        lag_b.own_size[own] = ms1_program(&at);
        lag_b.own[own++] = at;
    }
#endif
    lag_b.sixty = &on60;
    lag_b.own[own] = first60;
    // Its block of video.c's variables (tools/sections.py).
    lag_b.own_size[own] = (unsigned)(last60 - first60);
    lag_init(&lag_b);
    cap12_begin(GAME_NAME);
    for (long frame = slug_train_begins() ? 0 : slug_boot(); o.frames < 0 || frame < o.frames; frame++) {
        ng_input_t in;
        memset(&in, 0, sizeof(in));
        // 60fps.
        {
            static int once;
            if (!once) {
                const char *e = getenv("SLUG_FPS60");
                once = 1;
                on60 = e && *e == '1' ? 2 : 0;
            }
        }
        if (!platform_frame(
                frame == 0 ? NULL : cap12_shown(lag_out(show60(lag_shown(), ng_screen_w * NG_SCREEN_H))), &in))
            break;
        lag_sixty();
        begin60();
        {
            extern int wait60;
            wait60 = SLUG_GAME != SLUG_MSX;
        }
        if (slug_train_fast()) skip60();
        {
            extern int late60;
            extern void stand60(void);
            if (on60 == 2) {
                slug_boxes_keep(&late60);
                if (slug_train_stopped()) stand60();
            }
        }
        const int taken = window_take_reset();
        if (slug_train_exit(taken)) break;
        if (taken | slug_train_wants_reset()) {
            lag_lost();
            power_on();
            if (!slug_train_power()) slug_boot();
        }
        script_input(frame, &in);
        qol_input(&in);
        for (int i = 0; i < s_ndbg; i++)
            if (s_dbg[i].frame == frame) debug_run(s_dbg[i].cmd);
        size_t heard = 0;
        int ran = 0;
        cap12_turn(&in);
        cap12_before(&in);
        if (!slug_train_frame(frame, &in)) {
            cap12_before(&in);
            lag_before(&in);
            ran = 1;
            if (s_game->before_frame) s_game->before_frame();
            qol_before();
            io_set_inputs(&in);
            OWN_FRAME();
            run_frame();
            heard = audio_take_samples(samples, 4096);
            slug_music_mix(samples, heard, NG_AUDIO_RATE);
            slug_train_after(&in);
            cap12_after(&in, s_fb, samples, heard);
            qol_after(s_fb);
        } else
            qol_still(); // No frame was run
        {
            extern long window_audio_waiting(void);
            heard = slug_train_sound(samples, heard, 4096, ran, window_audio_waiting());
        }
        if (!slug_train_quiet() || slug_train_loud()) platform_audio(samples, heard);
        if (ran)
            lag_after(&in, slug_train_quiet());
        else
            lag_idle();
        for (int i = 0; i < o.nshots; i++)
            if (o.shots[i].frame == frame) {
                if (write_png(o.shots[i].path, s_fb, ng_screen_w, NG_SCREEN_H))
                    fprintf(stderr, "error: cannot write %s\n", o.shots[i].path);
                else
                    fprintf(stderr, "[neogeorecomp] frame %ld -> %s\n", frame, o.shots[i].path);
            }
    }
    // If a run was being played, the player's own place is the one that is kept.
    if (cap12_end(window_wants_restart())) ng_save_here();
    platform_frame(s_fb, &(ng_input_t){0});

    exec_report();
    if (o.dump_misses) exec_dump_misses(o.dump_misses);
    platform_shutdown();
    video_shutdown();
    audio_shutdown();
    const int code = slug_train_exit(0) ? slug_train_exit(0) : window_wants_restart() ? 77 : 0;
#ifdef __ANDROID__
    extern void window_tell_end(int code);
    window_tell_end(code);
#endif
    return code;
}
