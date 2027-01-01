/* From neogeorecomp by sp00nznet and Danilo P. da Silva's version of it (MIT). Modified by deaconblue5 for GunRun, December 2026. */
/*
 * audio.c — the Z80 sound CPU, its latches to the 68000, and the YM2610.
 *
 * Z80 memory: $0000-$7FFF fixed cartridge M1 ROM, $8000/$C000/$E000/$F000 four switchable
 * windows of 16/8/4/2 KB, $F800-$FFFF 2 KB RAM. Reading ports $08-$0B
 * selects a window's bank from the upper byte of the port address.
 *
 * Ports: $00 (r) command from the 68k, $04-$07 YM2610, $08/$18 (w) NMI
 * enable/disable, $0C (w) reply to the 68k.
 *
 * A 68k command write latches the byte and raises NMI (when enabled); that
 * is how the BIOS and every sound driver talk. The Z80 runs lazily: it is
 * caught up to the 68k's clock (12 MHz / 3) whenever the 68k touches the
 * sound latches, and at the end of each frame.
 *
 * The YM2610 here models the timers, status and IRQ line that drivers
 * sync to; ym2610.cpp makes the sound. Samples are generated up to the
 * Z80's clock before every register write, so each write lands on the
 * right sample, and the frame loop takes them at the end of each frame.
 */
#include "../../../shared/slug_music12.h"
#include "ng_internal.h"
#include <neogeorecomp/cpu.h>
#include "z80.h"  /* Legacy save layout only. */
/* floooh/chips 7ef8776f637a6424ac615da64de6b968b06de791, zlib license. */
#define CHIPS_IMPL
#define z80_init ng_z80_init
#include "chips_z80.h"
#undef z80_init
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

static z80_t s_z;
static uint64_t s_pins;
static const uint8_t *s_m1, *s_sm1;
static size_t s_m1_size;
static int s_use_bios_rom;
static uint8_t s_ram[0x800];
static uint32_t s_bank[4];          /* byte offsets for $F000, $E000, $C000, $8000 */
static uint8_t s_cmd, s_reply;
slug_music_t slug_music;
static int s_nmi_enabled, s_nmi_pending, s_nmi_line;
static int64_t s_z80_clock;         /* Z80 clocks executed, tracks ng_cycles / (3 * ng_cpu_factor) */

/* Synthesis (ym2610.cpp): one stereo sample per 72 Z80 clocks (8 MHz / 144). */
void    ym2610_init(const uint8_t *const *vroms, const size_t *sizes, int n);
void    ym2610_program(const uint8_t *m1, size_t size, const uint8_t *ram);
void    ym2610_reset(void);
void    ym2610_write(int port, uint8_t v);
uint8_t ym2610_read(int port);
void    ym2610_generate(int16_t *out, size_t n);

#define SAMPLE_CLOCKS 72
#define RING 16384                  /* stereo samples, about 0.3 s */
static int16_t s_ring[RING * 2];
static size_t s_ring_head, s_ring_count;
static int64_t s_samples_done;      /* samples generated since power-on */

static void generate_to_now(void) {
    int64_t target = s_z80_clock / SAMPLE_CLOCKS;
    while (s_samples_done < target) {
        size_t n = (size_t)(target - s_samples_done), tail = (s_ring_head + s_ring_count) % RING;
        if (n > RING - tail) n = RING - tail;
        ym2610_generate(s_ring + tail * 2, n);
        s_samples_done += (int64_t)n;
        s_ring_count += n;
        if (s_ring_count > RING) {   /* nobody is taking them: keep the newest */
            s_ring_head = (s_ring_head + s_ring_count - RING) % RING;
            s_ring_count = RING;
        }
    }
}

/* ---- YM2610: timers and status only ---- */
static struct {
    uint8_t addr[2];
    uint8_t regs[2][256];
    uint8_t ctrl, status;
    int64_t ta_deadline, tb_deadline;   /* in Z80 clocks */
} s_ym;

/* The YM2610 runs from 8 MHz; a timer A tick is one FM sample (144 clocks
 * = 72 Z80 clocks at 4 MHz), timer B ticks 16 times slower. */
static int64_t ym_ta_period(void) {
    int na = (s_ym.regs[0][0x24] << 2) | (s_ym.regs[0][0x25] & 3);
    return (int64_t)(1024 - na) * 72;
}
static int64_t ym_tb_period(void) { return (int64_t)(256 - s_ym.regs[0][0x26]) * 72 * 16; }

static void ym_update_timers(void) {
    while (s_z80_clock >= s_ym.ta_deadline) {
        if (s_ym.ctrl & 0x04) s_ym.status |= 1;
        s_ym.ta_deadline += ym_ta_period();
    }
    while (s_z80_clock >= s_ym.tb_deadline) {
        if (s_ym.ctrl & 0x08) s_ym.status |= 2;
        s_ym.tb_deadline += ym_tb_period();
    }
}

/* JT10 counts 32 synthesis enables after a data write. The divider
 * ticks every three Z80 clocks and continues across watchdog resets.
 * Sample one clock before the I/O boundary in this Z80 time base. */
enum { YM_BUSY_CLOCKS = 32 * 3, YM_TIMER_PHASE = 4 };
static int64_t s_ym_origin, s_busy_until;

static void ym_write(int port, uint8_t v) {
    int part = port >> 1;
    if (!(port & 1)) { s_ym.addr[part] = v; return; }
    s_busy_until = s_z80_clock - s_z80_clock % 3 + YM_BUSY_CLOCKS - 1;
    uint8_t r = s_ym.addr[part];
    s_ym.regs[part][r] = v;
    if (part == 0 && r == 0x27) {
        if ((v & 1) && !(s_ym.ctrl & 1)) {
            int64_t phase = (s_z80_clock - s_ym_origin + SAMPLE_CLOCKS - YM_TIMER_PHASE) % SAMPLE_CLOCKS;
            s_ym.ta_deadline = s_z80_clock + ym_ta_period() - phase;
        }
        if ((v & 2) && !(s_ym.ctrl & 2)) s_ym.tb_deadline = s_z80_clock + ym_tb_period();
        if (!(v & 1)) s_ym.ta_deadline = INT64_MAX;
        if (!(v & 2)) s_ym.tb_deadline = INT64_MAX;
        if (v & 0x10) s_ym.status &= (uint8_t)~1;
        if (v & 0x20) s_ym.status &= (uint8_t)~2;
        s_ym.ctrl = v;
    }
}

static uint8_t ym_read(int port) {
    switch (port) {
    case 0: return s_ym.status | (s_z80_clock < s_busy_until ? 0x80 : 0);
    case 1: return s_ym.regs[0][s_ym.addr[0]];
    case 2: generate_to_now(); return ym2610_read(2);   /* ADPCM end flags */
    default: return 0;
    }
}

/* ---- Z80 bus ---- */

static const uint8_t *rom(void) { return s_use_bios_rom ? s_sm1 : s_m1; }
static size_t rom_size(void) { return s_use_bios_rom ? 0x20000 : s_m1_size; }

static uint8_t z_read(uint16_t a) {
    const uint8_t *r = rom();
    size_t size = rom_size();
    if (a < 0x8000) return r[a % size];
    if (a >= 0xF800) return s_ram[a & 0x7FF];
    uint32_t off;
    if (a >= 0xF000) off = s_bank[0] + (a & 0x7FF);
    else if (a >= 0xE000) off = s_bank[1] + (a & 0xFFF);
    else if (a >= 0xC000) off = s_bank[2] + (a & 0x1FFF);
    else off = s_bank[3] + (a & 0x3FFF);
    return r[off % size];
}

static void z_write(uint16_t a, uint8_t v) {
    if (a >= 0xF800) s_ram[a & 0x7FF] = v;
}

/* NMI is edge-triggered: enable is sampled when the command arrives. */
static void update_nmi(void) {
    s_nmi_line = s_nmi_pending;
}

static uint8_t z_in(uint16_t port) {
    switch (port & 0x0F) {
    case 0x01: case 0x02: case 0x03: case 0x00:
        s_nmi_pending = 0;
        update_nmi();
        return s_cmd;
    case 0x04: case 0x05: case 0x06: case 0x07:
        ym_update_timers();
        return ym_read(port & 3);
    case 0x08: case 0x09: case 0x0A: case 0x0B: {
        static const uint32_t unit[4] = {0x800, 0x1000, 0x2000, 0x4000};
        int w = port & 3;
        s_bank[w] = (port >> 8) * unit[w];
        return 0;
    }
    default: return 0;
    }
}

static void z_out(uint16_t port, uint8_t v) {
    switch (port & 0x0F) {
    case 0x01: case 0x02: case 0x03: case 0x00: s_cmd = 0; break;
    case 0x04: case 0x05: case 0x06: case 0x07:
        ym_update_timers();
        ym_write(port & 3, v);
        generate_to_now();
        ym2610_write(port & 3, v);
        break;
    case 0x09: case 0x0A: case 0x0B: case 0x08: s_nmi_enabled = !(port & 0x10); update_nmi(); break;
    case 0x0D: case 0x0E: case 0x0F: case 0x0C: s_reply = v; break;
    default: break;
    }
}

/* ---- interface to the 68k side ---- */

void audio_reset(void) {
    memset(s_ram, 0, sizeof(s_ram));
    audio_warm_reset();
    s_ym_origin = s_z80_clock;
}

void audio_warm_reset(void) {
    s_cmd = s_reply = 0;
    slug_music_reset();
    s_pins = ng_z80_init(&s_z);
    s_bank[0] = 0x1E * 0x800; s_bank[1] = 0x0E * 0x1000;
    s_bank[2] = 0x06 * 0x2000; s_bank[3] = 0x02 * 0x4000;
    s_nmi_enabled = 0; s_nmi_pending = 0; s_nmi_line = 0;
    memset(&s_ym, 0, sizeof(s_ym));
    s_ym.ta_deadline = s_ym.tb_deadline = INT64_MAX;
    s_z80_clock = ng_cycles / (3 * ng_cpu_factor);
    ym2610_reset();
    s_busy_until = 0;
    s_samples_done = s_z80_clock / SAMPLE_CLOCKS;
}

int audio_init(const uint8_t *m1, size_t m1_size, const uint8_t *sm1,
               const uint8_t *const *vroms, const size_t *vrom_sizes, int nvrom) {
    ym2610_init(vroms, vrom_sizes, nvrom);
    ym2610_program(m1, m1_size, s_ram);
    s_m1 = m1; s_m1_size = m1_size; s_sm1 = sm1;
    s_cmd = 0; s_reply = 0;
    slug_music_board(m1, m1_size);
    audio_reset();
    return 0;
}

/* One T-state per step. Match T80pa sampling of the current timer
 * level at the opcode boundary. NMI remains latched on the pin edge.
 * Acknowledge cycles use the undriven data bus, never a port read. */
static void audio_run_to(int64_t target) {
    uint64_t pins = s_pins;
    while (s_z80_clock < target) {
        uint64_t irq = (s_ym.status & 3) ? Z80_INT : 0;
        pins = (pins & ~(Z80_INT | Z80_NMI)) | irq | (s_nmi_line ? Z80_NMI : 0);
        s_z.int_bits = (s_z.int_bits & Z80_NMI) | irq;
        pins = z80_tick(&s_z, pins);
        uint16_t addr = Z80_GET_ADDR(pins);
        if (pins & Z80_MREQ) {
            if (pins & Z80_RD) {
                uint8_t data = z_read(addr);
                Z80_SET_DATA(pins, data);
            } else if (pins & Z80_WR) z_write(addr, Z80_GET_DATA(pins));
        } else if (pins & Z80_IORQ) {
            if (pins & Z80_M1) {
                Z80_SET_DATA(pins, 0xff);
            } else if (pins & Z80_RD) {
                uint8_t data = z_in(addr);
                Z80_SET_DATA(pins, data);
            } else if (pins & Z80_WR) z_out(addr, Z80_GET_DATA(pins));
        }
        s_z80_clock++;
        ym_update_timers();
    }
    s_pins = pins;
}

void audio_sync(void) {
    audio_run_to(ng_cycles / (3 * ng_cpu_factor));
}

/* Do not advance sound past the raster boundary just because the last
 * 68000 instruction ran a few clocks long. */
void audio_frame_end(void) {
    audio_run_to(ng_frame_start / (3 * ng_cpu_factor));
    slug_music_frame();
}

void audio_command(uint8_t cmd) {
    audio_run_to(exec_sound_clock() / (3 * ng_cpu_factor));
    s_cmd = slug_music_command(cmd);
    s_nmi_pending = s_nmi_enabled;
    update_nmi();
}

uint8_t audio_reply(void) {
    audio_run_to(exec_reply_clock() / (3 * ng_cpu_factor));
    return slug_music_reply(s_reply);
}

/* Cartridge configuration of NeoGeo_MiSTer: BRDFIX selects only
 * the fixed graphics layer. M1 is connected continuously. */
void audio_select_bios_rom(int bios) {
    (void)bios;
    s_use_bios_rom = 0;
}

size_t audio_take_samples(int16_t *out, size_t max_frames) {
    generate_to_now();
    size_t n = s_ring_count < max_frames ? s_ring_count : max_frames;
    for (size_t i = 0; i < n; i++) {
        out[i * 2] = s_ring[s_ring_head * 2];
        out[i * 2 + 1] = s_ring[s_ring_head * 2 + 1];
        s_ring_head = (s_ring_head + 1) % RING;
    }
    s_ring_count -= n;
    return n;
}

int ym2610_snapshot(FILE *file, int saving);

/* Legacy saves lack chip playback state. Reconstruct their register mirror. */
static void ym_replay(void) {
    ym2610_reset();
    for (int part = 0; part < 2; part++)
        for (int r = 0; r < 256; r++) {
            ym2610_write(part * 2, (uint8_t)r);
            ym2610_write(part * 2 + 1, s_ym.regs[part][r]);
        }
}

int audio_state_save(FILE *f) {

    int32_t flags[4];
    uint8_t cr[2];
    flags[0] = s_use_bios_rom; flags[1] = s_nmi_enabled; flags[2] = s_nmi_pending; flags[3] = s_nmi_line;
    cr[0] = s_cmd; cr[1] = s_reply;
    if (slug_music_save(f)) return -1;
    if (fwrite("Z80TICK3", 8, 1, f) != 1 ||
        fwrite(&s_z, sizeof(s_z), 1, f) != 1 ||
        fwrite(&s_pins, sizeof(s_pins), 1, f) != 1) return -1;
    if (fwrite(s_ram, 1, sizeof(s_ram), f) != sizeof(s_ram)) return -1;
    if (fwrite(s_bank, sizeof(s_bank), 1, f) != 1) return -1;
    if (fwrite(flags, sizeof(flags), 1, f) != 1) return -1;
    if (fwrite(cr, 1, 2, f) != 2) return -1;
    if (fwrite(&s_z80_clock, sizeof(s_z80_clock), 1, f) != 1) return -1;
    if (fwrite(&s_samples_done, sizeof(s_samples_done), 1, f) != 1) return -1;
    return fwrite(&s_ym, sizeof(s_ym), 1, f) == 1 &&
           fwrite(&s_ym_origin, sizeof(s_ym_origin), 1, f) == 1 &&
           fwrite(&s_busy_until, sizeof(s_busy_until), 1, f) == 1 &&
           ym2610_snapshot(f, 1) == 0 ? 0 : -1;
}

/* Old slots were saved after an instruction. Resume at a fresh
 * fetch and retain the old register banks and interrupt flags. */
static void migrate_z80(const z80 *old) {
    s_pins = ng_z80_init(&s_z);
    s_z.pc = old->pc; s_z.sp = old->sp;
    s_z.ix = old->ix; s_z.iy = old->iy; s_z.wz = old->mem_ptr;
    s_z.a = old->a; s_z.b = old->b; s_z.c = old->c;
    s_z.d = old->d; s_z.e = old->e; s_z.h = old->h; s_z.l = old->l;
    s_z.f = old->cf | old->nf<<1 | old->pf<<2 | old->xf<<3 |
            old->hf<<4 | old->yf<<5 | old->zf<<6 | old->sf<<7;
    s_z.af2 = old->a_<<8 | old->f_; s_z.bc2 = old->b_<<8 | old->c_;
    s_z.de2 = old->d_<<8 | old->e_; s_z.hl2 = old->h_<<8 | old->l_;
    s_z.i = old->i; s_z.r = old->r; s_z.im = old->interrupt_mode;
    s_z.iff1 = old->iff1; s_z.iff2 = old->iff2;
    if (old->nmi_pending) s_z.int_bits |= Z80_NMI;
    if (old->halted) { s_z.pc--; s_pins |= Z80_HALT; }
}

int audio_state_load(FILE *f) {
    int32_t flags[4];
    uint8_t cr[2];
    char marker[8];
    if (fread(marker, 8, 1, f) != 1 || slug_music_load(f, marker)) return -1;
    int chip = !memcmp(marker, "Z80TICK3", 8);
    int timed = chip || !memcmp(marker, "Z80TICK2", 8);
    if (timed || !memcmp(marker, "Z80TICK1", 8)) {
        if (fread(&s_z, sizeof(s_z), 1, f) != 1 ||
            fread(&s_pins, sizeof(s_pins), 1, f) != 1 ||
            s_z.hlx_idx > 2 || s_z.im > 2) return -1;
    } else {
        z80 old;
        if (fseek(f, -8, SEEK_CUR) || fread(&old, sizeof(old), 1, f) != 1) return -1;
        migrate_z80(&old);
    }
    if (fread(s_ram, 1, sizeof(s_ram), f) != sizeof(s_ram)) return -1;
    if (fread(s_bank, sizeof(s_bank), 1, f) != 1) return -1;
    if (fread(flags, sizeof(flags), 1, f) != 1) return -1;
    if (fread(cr, 1, 2, f) != 2) return -1;
    if (fread(&s_z80_clock, sizeof(s_z80_clock), 1, f) != 1) return -1;
    if (fread(&s_samples_done, sizeof(s_samples_done), 1, f) != 1) return -1;
    if (fread(&s_ym, sizeof(s_ym), 1, f) != 1) return -1;
    s_ym_origin = NG_RELEASE_CLOCK / 3;
    s_busy_until = 0;
    if (timed && (fread(&s_ym_origin, sizeof(s_ym_origin), 1, f) != 1 ||
                  fread(&s_busy_until, sizeof(s_busy_until), 1, f) != 1)) return -1;
    s_use_bios_rom = flags[0]; s_nmi_enabled = flags[1]; s_nmi_pending = flags[2]; s_nmi_line = flags[3];
    s_cmd = cr[0]; s_reply = cr[1];
    s_ring_head = 0; s_ring_count = 0;
    if (chip) return ym2610_snapshot(f, 0);
    ym_replay();
    return 0;
}

void audio_shutdown(void) {}
