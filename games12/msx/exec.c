/* From neogeorecomp by sp00nznet and Danilo P. da Silva's version of it (MIT). Modified by deaconblue5 for GunRun, December 2026. */
extern int on60;
void next60x(const unsigned *, const unsigned *);
void made60x(unsigned, unsigned, unsigned);
/*
 * exec.c — the dispatcher that runs the 68000 program.
 *
 * Control flow between recompiled routines is flat: a routine runs until
 * control leaves it (JSR, RTS, JMP, an exception, or a loop back-edge
 * once ng_cycles reaches ng_next_event), stores the next address in
 * CPU.pc and returns here. The dispatcher then takes any pending
 * interrupt the mask allows and continues at CPU.pc: natively when the
 * address has a recompiled entry, otherwise in Musashi.
 *
 * The flat model is what makes the recompiled code exact rather than
 * "usually right": return addresses live on the emulated stack, so code
 * that pops or rewrites them behaves as on hardware, and interrupts are
 * taken as real 68000 exceptions. docs/recompiler.md has the full story.
 *
 * Musashi handles interrupts itself while it runs (it checks them when
 * the SR changes), so interpreted code sees them at the exact instruction.
 */
#include "ng_internal.h"
#include <neogeorecomp/bus.h>
#include "m68k.h"
#include "musashi_glue.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint8_t  ng_irq_pending;

uint64_t exec_native_blocks, exec_interp_instrs;

/* Entry tables for the regions code runs from, indexed by addr/2. The
 * $200000 window has one table per P ROM bank; the mapped bank picks it. */
#define MAX_BANKS 8
static ng_func_t *s_tab_fixed;     /* $000000-$0FFFFF */
static ng_func_t *s_tab_bank[MAX_BANKS];   /* $200000-$2FFFFF */
static ng_func_t *s_tab_bios;      /* $C00000-$C1FFFF */
static int s_nbanks;
static int s_interp_only;
static int s_in_musashi;
// In video.c and leave.inc: things the game deletes past the left edge of the 4:3 picture.
void leave_exec(unsigned pc, unsigned a0, unsigned a6);
#define FEET_AT 0xc79fe
#define FEET_READ 0xc7a18
#include "../feet.h"
#include "../aim.h"
// The calls that keep the old edge, and things with their own limit (see foe.h): the instructions to interpret, where it
// goes on when it stays, the cycles; U stays while 0 <= x + add < limit, L while x >= limit, R while x < limit
static const uint32_t foe_stay[] = {
    0x3a0ce, 0x753ca, 0x80faa, 0x8a9ae, 0xba1a6, 0xba1c8, 0xba204, 0xd7ec0,
};
static const struct {
    uint32_t from, branch, stay;
    int cycles;
    char kind;
    int limit, add;
} foe_owns[] = {
    {0x2acd8, 0x2acd8, 0x2ace2, 10, 'L', 0, 0}, {0x2bca8, 0x2bd86, 0x2bd90, 10, 'L', -48, 0},
    {0x35c8c, 0x35cf2, 0x35cfc, 10, 'L', -64, 0}, {0x38c7a, 0x38c7a, 0x38d0c, 10, 'L', -48, 0},
    {0x38f02, 0x38f0c, 0x38f16, 10, 'L', -96, 0}, {0x38fcc, 0x38fcc, 0x3905e, 10, 'L', -48, 0},
    {0x39240, 0x39376, 0x39380, 10, 'L', -96, 0}, {0x3946e, 0x3946e, 0x39500, 10, 'L', -64, 0},
    {0x3b9aa, 0x3b9aa, 0x3b9b4, 10, 'U', 320, 0}, {0x403da, 0x403da, 0x4046c, 10, 'U', 416, 48},
    {0x405da, 0x405da, 0x405de, 12, 'U', 384, 32}, {0x47d36, 0x47d36, 0x47d40, 10, 'U', 320, 0},
    {0x53d52, 0x53d52, 0x53d56, 12, 'U', 352, 16}, {0x5dbd0, 0x5dbf2, 0x5dbfc, 10, 'L', -32, 0},
    {0x5dbd0, 0x5dc02, 0x5dc0c, 10, 'R', 352, 0}, {0x7dd06, 0x7dd8a, 0x7dd94, 10, 'L', 16, 0},
    {0x7e092, 0x7e092, 0x7e09c, 10, 'L', 0, 0}, {0x84a7e, 0x84b5c, 0x84b66, 10, 'L', -48, 0},
    {0x8718a, 0x8718a, 0x87194, 10, 'L', -96, 0}, {0x94fe8, 0x94fe8, 0x94fec, 12, 'U', 352, 16},
    {0x9521e, 0x9521e, 0x95222, 12, 'U', 352, 16}, {0x98fb2, 0x98fb2, 0x98fbc, 10, 'L', -32, 0},
    {0x9ca3e, 0x9ca3e, 0x9ca48, 10, 'U', 320, 0}, {0x9e7b6, 0x9e822, 0x9e82c, 10, 'L', -96, 0},
    {0xa0154, 0xa0154, 0xa0158, 12, 'U', 320, 0}, {0xb3a00, 0xb3a18, 0xb3a22, 10, 'L', -16, 0},
    {0xb637c, 0xb638c, 0xb6390, 12, 'R', 384, 0}, {0xb97c0, 0xb97c0, 0xb97c4, 12, 'L', 0, 0},
    {0xb9eb6, 0xb9eb6, 0xb9f48, 10, 'L', -48, 0}, {0xbc284, 0xbc28a, 0xbc294, 10, 'L', -48, 0},
    {0xc562a, 0xc565a, 0xc565e, 12, 'U', 352, 16}, {0xcc0f6, 0xcc0fc, 0xcc106, 10, 'U', 384, 0},
    {0xcc456, 0xcc456, 0xcc4e8, 10, 'U', 320, 0}, {0xcc78c, 0xcc78c, 0xcc81e, 10, 'L', -32, 0},
};
#include "../foe.h"
#define FOE_AT(pc) ((pc) == 0x1945c || (pc) == 0x19504)
// The routines that copy the player's x, once aim.h has changed them: the translated code still has them as they were.
static int aim_under_way(unsigned pc) {
    return ((pc >= 0x4935c && pc <= 0x4940a) || (pc >= AIM_STUB && pc < AIM_STUB + AIM_SIZE)) &&
        bus_peek16(0x493c4) == 0x4eb9;
}
void leave_made(unsigned d0, unsigned a6);
#define LEAVE_AT(pc) ((pc) == 0x1945c || (pc) == 0x19504 || (pc) == 0x4126 || (pc) == 0x49e8)

unsigned leave_a6(void) { return s_in_musashi ? m68k_get_reg(NULL, M68K_REG_A6) : CPU.a[6]; }

static int s_replay;

// One instruction, interpreted.
static int leave_one(void) {
    unsigned pc = m68k_get_reg(NULL, M68K_REG_PC);
    if (FOE_AT(pc) && !s_replay)
        m68k_set_reg(M68K_REG_A0, foe_box(m68k_get_reg(NULL, M68K_REG_A0), m68k_get_reg(NULL, M68K_REG_A6),
            m68k_get_reg(NULL, M68K_REG_A7)));
    int stays = s_replay ? 0 : foe_own(pc, m68k_get_reg(NULL, M68K_REG_A6));
    if (stays) return stays;
    if (LEAVE_AT(pc)) leave_exec(pc, m68k_get_reg(NULL, M68K_REG_A0), m68k_get_reg(NULL, M68K_REG_A6));
    if (pc == 0xa044 && m68k_get_reg(NULL, M68K_REG_D7))
        leave_made(m68k_get_reg(NULL, M68K_REG_D0), m68k_get_reg(NULL, M68K_REG_A6));
    return feet_one(pc);
}

/* --verify: see run_verified(). */
static int s_verify;
static uint64_t s_verify_blocks, s_verify_fails;
static int s_rp_bad;
static const ng_bus_event_t *s_rp;
static size_t s_rp_n, s_rp_i;
static char s_rp_msg[256];
#define ILOG 64
static ng_bus_event_t s_ilog[ILOG];
static size_t s_nilog;
static void ilog(int w, int size, uint32_t a, uint32_t v) {
    if (s_nilog < ILOG) {
        s_ilog[s_nilog].write = (uint8_t)w; s_ilog[s_nilog].size = (uint8_t)size;
        s_ilog[s_nilog].addr = a; s_ilog[s_nilog].value = v;
    }
    s_nilog++;
}

void exec_set_verify(int on) { s_verify = on; }

/* Addresses the interpreter ran that have no recompiled entry: fed back to
 * the recompiler as extra entry points (--dump-misses). */
#define MISS_MAX 65536
static uint32_t s_miss[MISS_MAX];
static size_t s_nmiss;
static uint8_t *s_miss_seen;       /* bitmap over the same regions */

/* The table slot for `a` in `bank` (used only for $200000-$2FFFFF). */
static ng_func_t *slot_in(uint32_t a, int bank) {
    a &= 0xFFFFFE;
    if (a < 0x100000) return &s_tab_fixed[a >> 1];
    if (a >= 0x200000 && a < 0x300000)
        return bank < s_nbanks ? &s_tab_bank[bank][(a - 0x200000) >> 1] : NULL;
    if (a >= 0xC00000 && a < 0xD00000) return &s_tab_bios[(a & 0x1FFFF) >> 1];
    return NULL;
}

static ng_func_t *slot(uint32_t a) { return slot_in(a, bus_bank()); }

static int in_bank_window(uint32_t a) { a &= 0xFFFFFF; return a >= 0x200000 && a < 0x300000; }

static inline ng_func_t lookup(uint32_t a) {
    ng_func_t *s = slot(a);
    return s ? *s : NULL;
}

void exec_init(const ng_func_entry_t *funcs, size_t nfuncs, int interp_only) {
    s_nbanks = bus_bank_count();
    if (s_nbanks > MAX_BANKS) s_nbanks = MAX_BANKS;
    s_tab_fixed = (ng_func_t *)calloc(0x80000, sizeof(ng_func_t));
    for (int b = 0; b < s_nbanks; b++) s_tab_bank[b] = (ng_func_t *)calloc(0x80000, sizeof(ng_func_t));
    s_tab_bios = (ng_func_t *)calloc(0x10000, sizeof(ng_func_t));
    /* one bit per word of every region: fixed, each bank, system ROM */
    s_miss_seen = (uint8_t *)calloc(((size_t)(1 + s_nbanks) * 0x80000 + 0x10000) / 8, 1);
    s_interp_only = interp_only;
    for (size_t i = 0; i < nfuncs; i++) {
        ng_func_t *s = slot_in(funcs[i].addr & 0xFFFFFF, (int)(funcs[i].addr >> 24));
        if (s) *s = funcs[i].fn;
    }
    m68k_init();
    m68k_set_cpu_type(M68K_CPU_TYPE_68000);
    mus_use_neo_cycles();
}

/* ---- interrupts ---- */


static void stack_irq(uint16_t old);
static void take_irq(int level) {
    uint16_t old = ng_get_sr();
    CPU.stopped = 0;
    ng_set_sr((uint16_t)(((old | 0x2000) & ~0x8700) | (level << 8)));
    stack_irq(old);
    CPU.pc = ng_r32(0x60 + (uint32_t)level * 4);
    ng_cycles += 44;
}

/* Called by io/lspc when an IRQ line changes while Musashi is running. */
void exec_irq_changed(void) {
    if (s_in_musashi) m68k_set_irq((unsigned)ng_irq_level());
}

/* Called when an event is scheduled earlier than the current slice end. */
void exec_event_changed(int64_t at) {
    if (at < ng_next_event) {
        ng_next_event = at;
        if (s_in_musashi) m68k_end_timeslice();
    }
}

/* A routine was entered at an address its switch does not cover: the
 * table and the generated code disagree, which is a recompiler bug. */
void ng_bad_dispatch(uint32_t pc) {
    fprintf(stderr, "fatal: recompiled routine entered at $%06X, which it does not contain\n", pc);
    abort();
}

/* ---- Musashi hand-over ---- */

static void to_musashi(void) {
    m68k_set_reg(M68K_REG_SR, ng_get_sr());
    for (int i = 0; i < 8; i++) m68k_set_reg((m68k_register_t)(M68K_REG_D0 + i), CPU.d[i]);
    for (int i = 0; i < 7; i++) m68k_set_reg((m68k_register_t)(M68K_REG_A0 + i), CPU.a[i]);
    m68k_set_reg(M68K_REG_A7, CPU.a[7]);
    m68k_set_reg(CPU.s ? M68K_REG_USP : M68K_REG_ISP, CPU.osp);
    m68k_set_reg(M68K_REG_PC, CPU.pc);
    if (CPU.stopped) mus_set_stopped(); else mus_clear_stopped();
    s_in_musashi = 1;
    m68k_set_irq((unsigned)ng_irq_level());
}

static void from_musashi(void) {
    s_in_musashi = 0;
    uint16_t sr = (uint16_t)m68k_get_reg(NULL, M68K_REG_SR);
    CPU.s = (sr >> 13) & 1; CPU.t = (sr >> 15) & 1; CPU.ipl = (sr >> 8) & 7;
    ng_set_ccr(sr);
    for (int i = 0; i < 8; i++) CPU.d[i] = m68k_get_reg(NULL, (m68k_register_t)(M68K_REG_D0 + i));
    for (int i = 0; i < 8; i++) CPU.a[i] = m68k_get_reg(NULL, (m68k_register_t)(M68K_REG_A0 + i));
    CPU.osp = m68k_get_reg(NULL, CPU.s ? M68K_REG_USP : M68K_REG_ISP);
    CPU.pc = m68k_get_reg(NULL, M68K_REG_PC);
    CPU.stopped = (uint8_t)mus_stopped();
}

/* Misses in the bank window are recorded with the mapped bank in bits
 * 24-31, the form the recompiler's --entries and the table use. */
static void note_miss(uint32_t a) {
    ng_func_t *s = slot(a);
    if (!s) return;
    int bank = in_bank_window(a) ? bus_bank() : 0;
    size_t bit = (size_t)(s - s_tab_fixed);
    if (in_bank_window(a)) bit = (size_t)(1 + bank) * 0x80000 + (size_t)(s - s_tab_bank[bank]);
    if (s >= s_tab_bios && s < s_tab_bios + 0x10000) bit = (size_t)(1 + s_nbanks) * 0x80000 + (size_t)(s - s_tab_bios);
    if (s_miss_seen[bit >> 3] & (1 << (bit & 7))) return;
    s_miss_seen[bit >> 3] |= (uint8_t)(1 << (bit & 7));
    if (s_nmiss < MISS_MAX) s_miss[s_nmiss++] = (a & 0xFFFFFE) | ((uint32_t)bank << 24);
}

/* Where interpretation starts, weighted by how long it runs before
 * reaching native code: the recompiler's biggest coverage gaps first.
 * Printed by exec_report() when NG_PROFILE is set. */
#define PROF_SLOTS 4096
static struct { uint32_t pc; uint64_t n; } s_prof[PROF_SLOTS];

static void profile_add(uint32_t pc, uint64_t n) {
    uint32_t h = (pc * 2654435761u) % PROF_SLOTS;
    for (int i = 0; i < PROF_SLOTS; i++, h = (h + 1) % PROF_SLOTS) {
        if (s_prof[h].n == 0 || s_prof[h].pc == pc) { s_prof[h].pc = pc; s_prof[h].n += n; return; }
    }
}

static void profile_print(void) {
    for (int k = 0; k < 20; k++) {
        int best = -1;
        for (int i = 0; i < PROF_SLOTS; i++)
            if (s_prof[i].n && (best < 0 || s_prof[i].n > s_prof[best].n)) best = i;
        if (best < 0) break;
        char buf[128];
        m68k_disassemble(buf, s_prof[best].pc, M68K_CPU_TYPE_68000);
        fprintf(stderr, "[profile] %10llu interpreted from $%06X  %s\n",
                (unsigned long long)s_prof[best].n, s_prof[best].pc, buf);
        s_prof[best].n = 0;
    }
}

static void interpret(void) {
    to_musashi();
    if (s_interp_only) {
        while (ng_cycles < ng_next_event && !mus_stopped()) {
            ng_cycles += leave_one();
            exec_interp_instrs++;
        }
    } else {
        /* Step until control reaches code that has a native entry. */
        note_miss(CPU.pc);
        uint32_t prev = CPU.pc, start = CPU.pc;
        uint64_t before = exec_interp_instrs;
        while (ng_cycles < ng_next_event && !mus_stopped()) {
            ng_cycles += leave_one();
            exec_interp_instrs++;
            uint32_t pc = m68k_get_reg(NULL, M68K_REG_PC);
            if (lookup(pc)) break;
            /* A landing more than one instruction away is a jump, call,
             * return or exception: remember it as a routine entry. */
            if (pc < prev || pc > prev + 10) note_miss(pc);
            prev = pc;
        }
        profile_add(start, exec_interp_instrs - before);
    }
    from_musashi();
}

/* ---- --verify: every native block is re-run in Musashi and compared ----
 *
 * The block runs natively with the bus logging every access to mutable
 * memory and I/O. Then Musashi starts from the same registers and runs
 * the same number of instructions, reading ROM directly and taking every
 * other read from the log (so I/O and RAM look exactly as they did);
 * its writes are checked against the log instead of performed. Registers,
 * flags and the write sequence must match exactly. Timing plays no part,
 * so any mismatch is a translation bug in that block. */

#define VERIFY_TRACE 48
static uint32_t s_trace[VERIFY_TRACE];

static void report(uint32_t start, uint64_t n, const ng_cpu_t *nat, const ng_cpu_t *ref, size_t steps) {
    s_verify_fails++;
    if (s_verify_fails > 20) return;
    fprintf(stderr, "[verify] MISMATCH in block entered at $%06X (%llu instructions)\n",
            start, (unsigned long long)n);
    if (s_rp_bad) {
        fprintf(stderr, "  bus: %s\n", s_rp_msg);
        size_t m = s_rp_n > s_nilog ? s_rp_n : s_nilog;
        for (size_t i = 0; i < m && i < ILOG; i++) {
            char a[48] = "", b[48] = "";
            if (i < s_rp_n)
                snprintf(a, sizeof(a), "%s%d $%06X=%X", s_rp[i].write ? "W" : "R", s_rp[i].size * 8,
                         s_rp[i].addr, s_rp[i].value);
            if (i < s_nilog)
                snprintf(b, sizeof(b), "%s%d $%06X=%X", s_ilog[i].write ? "W" : "R", s_ilog[i].size * 8,
                         s_ilog[i].addr, s_ilog[i].value);
            fprintf(stderr, "    native %-24s interp %s\n", a, b);
        }
    }
    for (int i = 0; i < 8; i++) {
        if (nat->d[i] != ref->d[i]) fprintf(stderr, "  D%d native %08X interp %08X\n", i, nat->d[i], ref->d[i]);
        if (nat->a[i] != ref->a[i]) fprintf(stderr, "  A%d native %08X interp %08X\n", i, nat->a[i], ref->a[i]);
    }
    if (nat->pc != ref->pc) fprintf(stderr, "  PC native %06X interp %06X\n", nat->pc, ref->pc);
    if (nat->osp != ref->osp) fprintf(stderr, "  other SP native %08X interp %08X\n", nat->osp, ref->osp);
    uint16_t sn, sr;
    { ng_cpu_t t = CPU; CPU = *nat; sn = ng_get_sr(); CPU = *ref; sr = ng_get_sr(); CPU = t; }
    if (sn != sr) fprintf(stderr, "  SR native %04X interp %04X (XNZVC)\n", sn, sr);
    size_t first = steps > VERIFY_TRACE ? steps - VERIFY_TRACE : 0;
    for (size_t i = first; i < steps; i++) {
        char buf[128];
        m68k_disassemble(buf, s_trace[i % VERIFY_TRACE], M68K_CPU_TYPE_68000);
        fprintf(stderr, "    %06X  %s\n", s_trace[i % VERIFY_TRACE], buf);
    }
}

static void run_verified(ng_func_t fn) {
    ng_cpu_t before = CPU;
    int64_t start_clock = ng_cycles, reference_clocks = 0;
    uint64_t i0 = ng_icount;
    bus_log_begin();
    fn();
    const ng_bus_event_t *ev;
    size_t nev = bus_log_end(&ev);
    ng_cpu_t after = CPU;
    uint64_t n = ng_icount - i0;
    int64_t cycles = ng_cycles;

    CPU = before;
    to_musashi();
    m68k_set_irq(0);
    s_rp = ev; s_rp_n = nev; s_rp_i = 0; s_rp_bad = 0; s_replay = 1; s_nilog = 0;
    size_t steps = 0;
    for (uint64_t k = 0; k < n && !mus_stopped(); k++) {
        s_trace[steps++ % VERIFY_TRACE] = m68k_get_reg(NULL, M68K_REG_PC);
        reference_clocks += m68k_execute(1);
    }
    s_replay = 0;
    from_musashi();
    ng_cpu_t ref = CPU;
    if (!s_rp_bad && s_rp_i != s_rp_n) {
        s_rp_bad = 1;
        snprintf(s_rp_msg, sizeof(s_rp_msg), "interpreter made %zu accesses, native %zu", s_rp_i, s_rp_n);
    }
    if (!s_rp_bad && cycles - start_clock != reference_clocks) {
        s_rp_bad = 1;
        snprintf(s_rp_msg, sizeof(s_rp_msg), "native clocks %lld, interpreter %lld",
                 (long long)(cycles - start_clock), (long long)reference_clocks);
    }
    ref.stopped = after.stopped;   /* STOP is modelled differently, not a translation result */
    if (s_rp_bad || memcmp(ref.d, after.d, sizeof(ref.d)) || memcmp(ref.a, after.a, sizeof(ref.a)) ||
        ((ref.pc ^ after.pc) & 0xFFFFFF) || ref.osp != after.osp || ref.x != after.x || ref.n != after.n ||
        ref.z != after.z || ref.v != after.v || ref.c != after.c || ref.s != after.s || ref.ipl != after.ipl)
        report(before.pc, n, &after, &ref, steps);
    s_verify_blocks++;
    CPU = after;
    ng_cycles = cycles;
}

static uint32_t replay_read(uint32_t a, int size) {
    a &= 0xFFFFFF;
    ilog(0, size, a, 0);
    if (s_rp_i < s_rp_n && !s_rp[s_rp_i].write && s_rp[s_rp_i].addr == a && s_rp[s_rp_i].size == size)
        return s_rp[s_rp_i++].value;
    if (!s_rp_bad) {
        s_rp_bad = 1;
        if (s_rp_i < s_rp_n)
            snprintf(s_rp_msg, sizeof(s_rp_msg), "interpreter read%d $%06X where native did %s%d $%06X",
                     size * 8, a, s_rp[s_rp_i].write ? "write" : "read", s_rp[s_rp_i].size * 8, s_rp[s_rp_i].addr);
        else
            snprintf(s_rp_msg, sizeof(s_rp_msg), "interpreter read%d $%06X after native's last access", size * 8, a);
    }
    return 0;
}

static void replay_write(uint32_t a, int size, uint32_t v) {
    a &= 0xFFFFFF;
    ilog(1, size, a, v);
    if (s_rp_i < s_rp_n && s_rp[s_rp_i].write && s_rp[s_rp_i].addr == a && s_rp[s_rp_i].size == size &&
        s_rp[s_rp_i].value == v) { s_rp_i++; return; }
    if (!s_rp_bad) {
        s_rp_bad = 1;
        if (s_rp_i < s_rp_n)
            snprintf(s_rp_msg, sizeof(s_rp_msg), "interpreter write%d $%06X=%X where native did %s%d $%06X=%X",
                     size * 8, a, v, s_rp[s_rp_i].write ? "write" : "read", s_rp[s_rp_i].size * 8,
                     s_rp[s_rp_i].addr, s_rp[s_rp_i].value);
        else
            snprintf(s_rp_msg, sizeof(s_rp_msg), "interpreter write%d $%06X=%X after native's last access", size * 8, a, v);
    }
}

/* Additional clocks after the interrupt sample, beyond the usual
 * four clocks. RMW instructions prefetch before their final write.
 * Track the executed opcode even when it crosses the line boundary. */
static int irq_extra;
static int sample_extra(unsigned op, int clocks) {
    unsigned group = op >> 12, mode = (op >> 3) & 7, size = (op >> 6) & 3;
    if (group >= 1 && group <= 3) {
        unsigned dest = (op >> 6) & 7;
        if (dest == 3) return 4;
        if (dest == 4) return group == 2 ? 8 : 4;
        if (group == 2 && dest >= 2 && dest != 7 && (mode < 2 || (op & 63) == 60)) return 4;
        return 0;
    }
    if (group == 14) return size == 3 ? 4 : clocks - 4;
    if (group == 5 && mode == 0 && size == 3) return clocks - 4;
    if ((op & 0xf1f8) == 0xc140 || (op & 0xf1f8) == 0xc148 ||
        (op & 0xf1f8) == 0xc188 || (op & 0xb1f8) == 0x8100) return 2;
    if (mode == 0 && ((op & 0xf9f8) == 0x4080)) return clocks - 4;
    if (group == 12 && size == 3 && mode >= 2) {
        /* MUL uses the operand read and instruction extensions before
         * sampling. The variable multiply itself follows the sample. */
        static const int fetch[8] = {4,4,8,8,10,12,14,0};
        static const int absolute[8] = {12,16,12,14,8,0,0,0};
        return clocks - (mode == 7 ? absolute[op & 7] : fetch[mode]);
    }
    if (size == 3 && mode >= 2 && (op & 63) < 60) {
        if (group == 11) return 2;
        if (group == 9 || group == 13) return (op & 256) ? 2 : 4;
    }
    if ((op & 0xfff8) == 0x4e58) return 4;
    if (group == 5 && mode < 2 && size != 3) return clocks - 4;
    unsigned high = op >> 8;
    /* The ALU continues after fetching an immediate address operand.
     * The same applies to register bit changes and postincrement MOVEM. */
    if ((group == 9 || group == 13 || group == 11) && size == 3 && (op & 63) == 60)
        return clocks - ((op & 256) ? 12 : 8);
    if ((op & 0xfff8) == 0x4c98 || (op & 0xfff8) == 0x4cd8)
        return clocks - 8;
    if (group == 0 && mode == 0 && ((op & 256) || high == 8))
        return clocks - ((op & 256) ? 4 : 8);
    if (mode == 0 && group == 0 && size == 2 &&
        (high == 0 || high == 2 || high == 4 || high == 6 || high == 10 || high == 12))
        return clocks - 12; /* immediate long: two extension words */
    if (mode < 2 && (group == 8 || group == 9 || group == 11 || group == 12 || group == 13)) {
        if (size == 2 || (size == 3 && group != 8 && group != 12))
            return clocks - 4;
        if (size == 3 && group == 12) return clocks - 4;
    }
    if (group == 0 && mode >= 2 && (op & 63) < 58 &&
        (high == 8 || (op & 256)) && size != 0) return 4;
    /* A long ALU source in memory leaves two internal clocks
     * after the last prefetch. Indexed/predecrement EA work is early. */
    if (mode >= 2 && (op & 63) <= 59 && size == 2 && !(op & 256) &&
        (group == 8 || group == 9 || group == 11 || group == 12 || group == 13)) return 2;
    if (mode < 2 || (op & 63) >= 58) return 0;
    if (group == 5 && size == 3) return 4; /* Scc to memory */
    if ((group == 5 && size != 3) ||
        (size != 3 && (high == 0x42 || high == 0x44 || high == 0x46 || high == 0x40 ||
         high == 0x00 || high == 0x02 || high == 0x04 || high == 0x06 || high == 0x0a)) ||
        (size != 3 && (op & 256) && (group == 8 || group == 9 || group == 11 || group == 12 || group == 13)))
        return size == 2 ? 8 : 4;
    return 0;
}
int exec_irq_extra(void) {
    return CPU.stopped || ng_cpu_factor != 1 ? 0 : irq_extra;
}

/* Work RAM has a 16-bit bus. A frame may end between writes from
 * one instruction. Stage only work RAM, never I/O or replay traffic.
 * The CPU has retired the instruction, so drain its remaining strobes
 * before the next dispatch or serializing that post-instruction CPU. */
typedef struct { unsigned address, value, width; } ram_strobe;
static ram_strobe pending[32]; /* MOVEM.L can store all 16 registers */
static unsigned first_pending, num_pending;
static int staging;
static int stage_ram(unsigned a, unsigned v, unsigned width) {
    if (!staging || (a & 0xf00000) != 0x100000) return 0;
    if (num_pending >= 32) abort();
    pending[num_pending++] = (ram_strobe){a,v,width};
    return 1;
}
static void commit_ram(unsigned end) {
    while (first_pending < end) {
        ram_strobe w = pending[first_pending++];
        if (w.width == 1) ng_w8(w.address, (uint8_t)w.value);
        else ng_w16(w.address, (uint16_t)w.value);
    }
    if (first_pending == num_pending) first_pending = num_pending = 0;
}
void exec_finish_ram(void) { commit_ram(num_pending); }
static void stack_irq(uint16_t old) {
    int64_t left = ng_frame_start + NG_CLOCKS_PER_FRAME - ng_cycles;
    uint32_t sp = CPU.a[7] - 6;
    if (ng_cpu_factor == 1 && left <= 21 && (sp & 0xf00000) == 0x100000 &&
        (sp & 0xfffff) <= 0xffffa) {
        /* fx68k stacks the low PC first, then SR and the high PC
         * after the interrupt acknowledge cycle. */
        CPU.a[7] = sp;
        staging = 1;
        stage_ram(sp + 4, CPU.pc, 2);
        stage_ram(sp, old, 2);
        stage_ram(sp + 2, CPU.pc >> 16, 2);
        staging = 0;
        commit_ram((left > 5) + (left > 17) + (left > 21));
    } else {
        ng_push32(CPU.pc);
        ng_push16(old);
    }
}
/* When an absolute-long MOVE reads its source from memory, both
 * following words are fetched after the destination strobe. */
static int extra_fetch(unsigned op) {
    return ((op & 0xffc0) == 0x13c0 || (op & 0xffc0) == 0x33c0 ||
            (op & 0xffc0) == 0x23c0) && (op & 63) >= 16 && (op & 63) != 60;
}
static void retire_ram(int64_t edge) {
    staging = 0;
    if (!num_pending) return;
    unsigned op = m68k_get_reg(NULL, M68K_REG_IR);
    unsigned group = op >> 12;
    /* MOVE and MOVEM normally end with a prefetch after the last
     * write. Predecrement MOVE and read/modify/write end in a write. */
    int prefetch = ((op & 0xff80) == 0x4880 ||
                    (group >= 1 && group <= 3 && ((op >> 6) & 7) != 4));
    /* BSR stacks the return PC before both target fetches. JSR
     * fetches its first target word before stacking the return PC. */
    if ((op & 0xff00) == 0x6100 || extra_fetch(op)) prefetch = 2;
    if ((op & 0xffc0) == 0x4e80) prefetch = 1;
    int64_t first = ng_cycles - 1 - 4 * (prefetch + (int)num_pending);
    unsigned n = 0;
    while (n < num_pending && first + 4 * n < edge) ++n;
    commit_ram(n);
}

// For slug_nc.cpp: a tool that is switched on looks at the program at some places.
extern int slug_hooking;
extern uint8_t slug_hook_map[];
extern int slug_hook(uint32_t pc);

// 1: it went on from another place.
static inline int slug_hooked(void) {
    const uint32_t pc = m68k_get_reg(NULL, M68K_REG_PC) & 0xFFFFFF;
    return pc < 0x100000 && (slug_hook_map[pc >> 4] >> (pc >> 1 & 7) & 1) && slug_hook(pc);
}
void exec_run(int64_t until) {
    exec_finish_ram();
    ng_next_event = until;
    /* Bound dispatch latency around the interrupt and the frame snapshot.
     * A native block can span more than a hundred 68000 clocks. */
    int64_t line = (until - ng_frame_start + NG_CLOCKS_PER_LINE - 1) / NG_CLOCKS_PER_LINE;
    int blank = NG_BLANK_IRQ_LINE + NG_RESET_LINES;
    // A long straight-line block can overrun several scanlines before returning to dispatch. Switch to single steps on
    // approach to the raster edge, including the post-watchdog line displacement.
    int near_blank = line >= blank - 12;
    int timer_window = lspc_timer_deadline() < until + 3 * NG_CLOCKS_PER_LINE;
    int precise = timer_window || near_blank;

    while (ng_cycles < ng_next_event) {
        int level = ng_irq_level();
        if (level > CPU.ipl || level == 7) take_irq(level);
        if (CPU.stopped) { ng_cycles = ng_next_event; break; }
        /* A cartridge can intentionally leave the watchdog unfed.
         * Once a complete BNKB interval passes without a write,
         * clock the CPU at board speed until the next kick. */
        if (ng_cpu_factor > 1 && ng_watchdog_edges >= 2) {
            to_musashi();
            while (ng_cycles < ng_next_event && !mus_stopped() && ng_watchdog_edges >= 2) {
                if (slug_hooking && slug_hooked()) continue;
                ng_cycles += (int64_t)ng_cpu_factor * leave_one();
                exec_interp_instrs++;
            }
            from_musashi();
            continue;
        }
        // Long BIOS MOVEM sequences can cross a visible raster boundary.
        if (precise || slug_hooking ||
            (CPU.pc >= 0xc00000 && CPU.pc < 0xc20000 && (bus_peek16(CPU.pc) & 0xfff8) == 0x48e0)) {
            to_musashi();
            while (ng_cycles < ng_next_event && !mus_stopped()) {
                if (slug_hooking && slug_hooked()) continue;
                int64_t before_step = ng_cycles;
                int64_t edge = ng_frame_start + NG_CLOCKS_PER_FRAME;
                staging = ng_cpu_factor == 1 && before_step >= edge - 160;
                ng_cycles += leave_one();
                if (staging) retire_ram(edge);
                if (timer_window ||
                    (line <= blank + 1 && ng_cycles >= ng_frame_start + blank * NG_CLOCKS_PER_LINE + NG_RESET_DELAY))
                    irq_extra = sample_extra(m68k_get_reg(NULL, M68K_REG_IR), (int)(ng_cycles - before_step));
                exec_interp_instrs++;
            }
            from_musashi();
            continue;
        }
        if (on60 && CPU.pc == 0xa044) next60x(CPU.d, CPU.a);
        ng_func_t fn = s_interp_only ? NULL : lookup(CPU.pc);
        if (fn && CPU.pc == 0xa044 && CPU.d[7]) leave_made(CPU.d[0], CPU.a[6]);
        if (fn && FOE_AT(CPU.pc)) CPU.a[0] = foe_box(CPU.a[0], CPU.a[6], CPU.a[7]);
        if (fn && LEAVE_AT(CPU.pc)) leave_exec(CPU.pc, CPU.a[0], CPU.a[6]);
        if (fn && CPU.pc == FEET_AT) feet_exec(CPU.a[0], CPU.a[6], CPU.d[0], CPU.d[1]);
        if (feet_under_way(CPU.pc) || aim_under_way(CPU.pc) || foe_under_way(CPU.pc)) {
            to_musashi();
            unsigned next;
            do {
                ng_cycles += leave_one();
                exec_interp_instrs++;
                next = m68k_get_reg(NULL, M68K_REG_PC);
            } while (ng_cycles < ng_next_event && (feet_under_way(next) || aim_under_way(next) || foe_under_way(next)));
            from_musashi();
            continue;
        }
        if (fn) { if (s_verify) run_verified(fn); else fn(); exec_native_blocks++; }
        else interpret();
    }
}

void exec_reset(void) {
    first_pending = num_pending = staging = irq_extra = 0;
    memset(&ng_cpu, 0, sizeof(ng_cpu));
    ng_cpu.s = 1;
    ng_cpu.ipl = 7;
    ng_cpu.a[7] = ng_r32(0);
    ng_cpu.pc = ng_r32(4);
}

void exec_report(void) {
    uint64_t total = exec_native_blocks + exec_interp_instrs;
    if (s_verify)
        fprintf(stderr, "[verify] %llu blocks checked, %llu mismatches\n",
                (unsigned long long)s_verify_blocks, (unsigned long long)s_verify_fails);
    (void)profile_print;
    fprintf(stderr, "[exec] native blocks %llu, interpreted instructions %llu, %zu uncovered entry points\n",
            (unsigned long long)exec_native_blocks, (unsigned long long)exec_interp_instrs, s_nmiss);
    (void)total;
}

static int cmp_u32(const void *a, const void *b) {
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}

/* Merges this run's misses into `path`: earlier runs' entries are now
 * recompiled and no longer miss, so overwriting would drop them. */
int exec_dump_misses(const char *path) {
    size_t cap = s_nmiss + 4096, n = 0;
    uint32_t *all = (uint32_t *)malloc(cap * sizeof(uint32_t));
    FILE *f = fopen(path, "r");
    if (f) {
        char line[64];
        while (fgets(line, sizeof(line), f)) {
            char *end;
            unsigned long v = strtoul(line, &end, 16);
            if (end == line) continue;
            if (n == cap) { cap *= 2; all = (uint32_t *)realloc(all, cap * sizeof(uint32_t)); }
            all[n++] = (uint32_t)v;
        }
        fclose(f);
    }
    for (size_t i = 0; i < s_nmiss; i++) {
        if (n == cap) { cap *= 2; all = (uint32_t *)realloc(all, cap * sizeof(uint32_t)); }
        all[n++] = s_miss[i];
    }
    qsort(all, n, sizeof(uint32_t), cmp_u32);
    f = fopen(path, "w");
    if (!f) { free(all); return -1; }
    size_t written = 0;
    for (size_t i = 0; i < n; i++)
        if (i == 0 || all[i] != all[i - 1]) { fprintf(f, "%06X\n", all[i]); written++; }
    fclose(f);
    free(all);
    fprintf(stderr, "[exec] %zu new entry points; %s now lists %zu\n", s_nmiss, path, written);
    return 0;
}

/* ---- Musashi memory callbacks ---- */

unsigned int m68k_read_memory_8(unsigned int a) { return s_replay ? replay_read(a, 1) : ng_r8(a); }
unsigned int m68k_read_memory_16(unsigned int a) { return s_replay ? replay_read(a, 2) : ng_r16(a); }
unsigned int m68k_read_memory_32(unsigned int a) {
    if (!s_replay) return ng_r32(a);
    uint32_t hi = replay_read(a, 2);
    return (hi << 16) | replay_read(a + 2, 2);
}
/* The generated MOVE has already charged its instruction. Musashi
 * charges after its callback. fx68k drives the destination for an
 * absolute-long MOVE two bus cycles before the next instruction.
 * The write strobe here is one clock before that accounting boundary. */
int64_t exec_video_clock(void) {
    if (!s_in_musashi) return ng_cycles - 9;
    unsigned op = m68k_get_reg(NULL, M68K_REG_IR);
    int offset = m68k_cycles_run();
    if ((op >> 12) == 3)
        offset += mus_base_cycles(op) - 9 - 4 * extra_fetch(op);
    return ng_cycles + offset;
}
/* Read the reply at the source bus cycle of MOVE.[BW] absolute
 * long,Dn. Musashi and the native path account for the instruction
 * on opposite sides of the memory callback. */
int64_t exec_reply_clock(void) {
    if (!s_in_musashi) return ng_cycles - 10;
    unsigned op = m68k_get_reg(NULL, M68K_REG_IR);
    int offset = m68k_cycles_run();
    if ((op & 0xf1ff) == 0x1039 || (op & 0xf1ff) == 0x3039)
        offset += mus_base_cycles(op) - 11 - 4 * extra_fetch(op);
    return ng_cycles + offset;
}

int64_t exec_sound_clock(void) {
    if (!s_in_musashi) return ng_cycles - 9;
    unsigned op = m68k_get_reg(NULL, M68K_REG_IR);
    int offset = m68k_cycles_run();
    if ((op & 0xffc0) == 0x13c0 || (op & 0xffc0) == 0x33c0)
        offset += mus_base_cycles(op) - 9 - 4 * extra_fetch(op);
    return ng_cycles + offset;
}
void m68k_write_memory_8(unsigned int a, unsigned int v) {
    if (s_replay) replay_write(a, 1, v & 0xFF); else if (!stage_ram(a,v,1)) ng_w8(a, (uint8_t)v);
}
void m68k_write_memory_16(unsigned int a, unsigned int v) {
    if (s_replay) replay_write(a, 2, v & 0xFFFF); else if (!stage_ram(a,v,2)) ng_w16(a, (uint16_t)v);
}
void m68k_write_memory_32(unsigned int a, unsigned int v) {
    if (!s_replay) {
        if (on60 && a - 0x109d4c < 0x1c02 && m68k_get_reg(NULL, M68K_REG_PPC) == 0xa078)
            made60x(a, v, m68k_get_reg(NULL, M68K_REG_A6));
        if (staging && (a & 0xf00000) == 0x100000 && (a & 0xfffff) <= 0xffffc) {
            unsigned op = m68k_get_reg(NULL, M68K_REG_IR);
            if ((op >> 12) == 2 && ((op >> 6) & 7) == 4) {
                stage_ram(a + 2, v, 2);
                stage_ram(a, v >> 16, 2);
            } else {
                stage_ram(a, v >> 16, 2);
                stage_ram(a + 2, v, 2);
            }
        } else ng_w32(a,v);
        return;
    }
    replay_write(a, 2, v >> 16);
    replay_write(a + 2, 2, v & 0xFFFF);
}
/* Opcode and extension-word fetches: never logged, never replayed. */
unsigned int m68k_read_immediate_16(unsigned int a) { return s_replay ? bus_peek16(a) : ng_r16(a); }
unsigned int m68k_read_immediate_32(unsigned int a) {
    return (m68k_read_immediate_16(a) << 16) | m68k_read_immediate_16(a + 2);
}
/* PC-relative operands are data reads, same as the native side's. */
unsigned int m68k_read_pcrelative_8(unsigned int a) { return m68k_read_memory_8(a); }
unsigned int m68k_read_pcrelative_16(unsigned int a) { return m68k_read_memory_16(a); }
unsigned int m68k_read_pcrelative_32(unsigned int a) { return m68k_read_memory_32(a); }
unsigned int m68k_read_disassembler_16(unsigned int a) { return ng_r16(a); }
unsigned int m68k_read_disassembler_32(unsigned int a) { return ng_r32(a); }

// MOVE.L Dn,(An) accounts for twelve clocks before the native callback.
int64_t exec_sprite_pair_clock(void) { return s_in_musashi ? ng_cycles : ng_cycles - 12; }

// NGH-250's polling loop samples raster status with ADD.W absolute long,Dn. Generated code charges its 16 clocks
// before the callback. The interpreter supplies the instruction-start time.
int x_raster_line(void) { return (int)((ng_cycles - ng_frame_start - (s_in_musashi ? 0 : 16)) / NG_CLOCKS_PER_LINE); }

void ms2_interpreted_column(unsigned a, unsigned b, unsigned c, unsigned d, unsigned e, unsigned f, unsigned g) {}

void xinterpreted(unsigned pc, const unsigned *d, const unsigned *a) {
    extern void xsubmit(unsigned, const unsigned *, const unsigned *);
    if (!s_replay) xsubmit(pc, d, a);
}
