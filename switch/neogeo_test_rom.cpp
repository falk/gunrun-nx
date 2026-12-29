#include "neogeo_test_rom.h"
#include "neogeo.h"

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace gunrun_nx {
namespace {

// Minimal 8x8 1-bit bitmap font for uppercase A-Z, 0-9, space, '-', ':', '.'
// Encoded as 8 rows of 8 pixels (MSB = leftmost pixel).
struct Glyph {
    char ch;
    uint8_t rows[8];
};

constexpr Glyph kFont[] = {
    {' ', {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}},
    {'+', {0x00,0x18,0x18,0x7E,0x7E,0x18,0x18,0x00}},
    {'-', {0x00,0x00,0x00,0x7E,0x7E,0x00,0x00,0x00}},
    {':', {0x00,0x18,0x18,0x00,0x00,0x18,0x18,0x00}},
    {'.', {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00}},
    {'0', {0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0x00}},
    {'1', {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00}},
    {'2', {0x3C,0x66,0x06,0x1C,0x30,0x60,0x7E,0x00}},
    {'3', {0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0x00}},
    {'4', {0x0C,0x1C,0x3C,0x6C,0x7E,0x0C,0x0C,0x00}},
    {'5', {0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0x00}},
    {'6', {0x3C,0x60,0x7C,0x66,0x66,0x66,0x3C,0x00}},
    {'7', {0x7E,0x06,0x0C,0x18,0x30,0x30,0x30,0x00}},
    {'8', {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0x00}},
    {'9', {0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0x00}},
    {'A', {0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0x00}},
    {'B', {0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0x00}},
    {'C', {0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00}},
    {'D', {0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0x00}},
    {'E', {0x7E,0x60,0x60,0x78,0x60,0x60,0x7E,0x00}},
    {'F', {0x7E,0x60,0x60,0x78,0x60,0x60,0x60,0x00}},
    {'G', {0x3C,0x66,0x60,0x6E,0x66,0x66,0x3E,0x00}},
    {'H', {0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0x00}},
    {'I', {0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}},
    {'J', {0x1E,0x0C,0x0C,0x0C,0x6C,0x6C,0x38,0x00}},
    {'K', {0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0x00}},
    {'L', {0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00}},
    {'M', {0x63,0x77,0x7F,0x6B,0x63,0x63,0x63,0x00}},
    {'N', {0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0x00}},
    {'O', {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}},
    {'P', {0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0x00}},
    {'Q', {0x3C,0x66,0x66,0x66,0x6A,0x6C,0x36,0x00}},
    {'R', {0x7C,0x66,0x66,0x7C,0x6C,0x66,0x66,0x00}},
    {'S', {0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0x00}},
    {'T', {0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00}},
    {'U', {0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}},
    {'V', {0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0x00}},
    {'W', {0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00}},
    {'X', {0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00}},
    {'Y', {0x66,0x66,0x66,0x3C,0x18,0x18,0x18,0x00}},
    {'Z', {0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0x00}},
};

// Neo Geo Fix tile format: 32 bytes per 8x8 tile.
// Columns are stored in groups of 2 pixels (4bpp):
// bytes 0..7   = x=4,5 (low nibble=x4, high nibble=x5)
// bytes 8..15  = x=6,7
// bytes 16..23 = x=0,1
// bytes 24..31 = x=2,3
void WriteFixTile(uint8_t* fixRom, int tileIdx, const uint8_t rows[8], uint8_t fg, uint8_t shadow) {
    uint8_t* dst = fixRom + tileIdx * 32;
    std::memset(dst, 0, 32);
    auto setPx = [&](int x, int y, uint8_t col) {
        int colPair = 0;
        if (x < 2)      colPair = 16;
        else if (x < 4) colPair = 24;
        else if (x < 6) colPair = 0;
        else            colPair = 8;
        uint8_t& b = dst[colPair + y];
        if ((x & 1) == 0) b = (b & 0xF0) | (col & 0x0F);
        else              b = (b & 0x0F) | ((col & 0x0F) << 4);
    };
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            if (rows[y] & (0x80 >> x)) {
                setPx(x, y, fg);
                if (shadow && x + 1 < 8 && y + 1 < 8 && !(rows[y + 1] & (0x80 >> (x + 1)))) {
                    setPx(x + 1, y + 1, shadow);
                }
            }
        }
    }
}

// Neo Geo C-ROM sprite tile format (byte-interleaved C1/C2):
// 128 bytes per 16x16 tile:
// bytes 0..63  = right 8x16 half (4 bytes per row: bp0, bp1, bp2, bp3)
// bytes 64..127 = left 8x16 half (4 bytes per row: bp0, bp1, bp2, bp3)
void WriteSpriteTile(uint8_t* sprRom, int tileIdx, uint8_t pixels[16][16]) {
    uint8_t* dst = sprRom + tileIdx * 128;
    std::memset(dst, 0, 128);
    for (int y = 0; y < 16; ++y) {
        for (int half = 0; half < 2; ++half) {
            const int xBase = (half == 0) ? 8 : 0;
            uint8_t bp[4] = {0, 0, 0, 0};
            for (int bit = 0; bit < 8; ++bit) {
                const uint8_t c = pixels[y][xBase + bit] & 0x0F;
                for (int p = 0; p < 4; ++p) {
                    if (c & (1u << p)) bp[p] |= static_cast<uint8_t>(1u << bit);
                }
            }
            uint8_t* row = dst + half * 64 + y * 4;
            row[0] = bp[0];
            row[1] = bp[1];
            row[2] = bp[2];
            row[3] = bp[3];
        }
    }
}

// Tiny big-endian 68000 emitter
struct Asm68k {
    uint8_t* buf;
    uint32_t pc;

    void w16(uint16_t v) {
        buf[pc + 0] = static_cast<uint8_t>(v >> 8);
        buf[pc + 1] = static_cast<uint8_t>(v & 0xFF);
        pc += 2;
    }
    void w32(uint32_t v) {
        w16(static_cast<uint16_t>(v >> 16));
        w16(static_cast<uint16_t>(v & 0xFFFF));
    }
    void move_w_imm_absL(uint16_t imm, uint32_t addr) { w16(0x33FC); w16(imm); w32(addr); }
    void move_b_imm_absL(uint8_t imm, uint32_t addr)  { w16(0x13FC); w16(imm); w32(addr); }
    void move_w_sr(uint16_t sr)                       { w16(0x46FC); w16(sr); }
    void move_w_d0_absL(uint32_t addr)                { w16(0x33C0); w32(addr); }
    void move_w_d1_absL(uint32_t addr)                { w16(0x33C1); w32(addr); }
    void move_w_absL_d0(uint32_t addr)                { w16(0x3039); w32(addr); }
    void move_w_imm_d0(uint16_t imm)                  { w16(0x303C); w16(imm); }
    void move_w_imm_d1(uint16_t imm)                  { w16(0x323C); w16(imm); }
    void move_b_absL_d2(uint32_t addr)                { w16(0x1439); w32(addr); }
    void addq_w_1_d0()                                { w16(0x5240); }
    void addq_w_2_d0()                                { w16(0x5440); }
    void addq_w_1_absL(uint32_t addr)                 { w16(0x5279); w32(addr); }
    void tst_w_absL(uint32_t addr)                    { w16(0x4A79); w32(addr); }
    void clr_w_absL(uint32_t addr)                    { w16(0x4279); w32(addr); }
    void andi_w_d0(uint16_t mask)                     { w16(0x0240); w16(mask); }
    void ori_w_d0(uint16_t bits)                      { w16(0x0040); w16(bits); }
    void lsl_w_7_d0()                                 { w16(0xEF48); } // lsl.w #7, d0
    void sub_w_d0_from(uint16_t imm_d1)               { move_w_imm_d1(imm_d1); w16(0x9240); } // sub.w d0, d1
    void bne_s(int8_t disp)                           { w16(0x6600 | (disp & 0xFF)); }
    void beq_s(int8_t disp)                           { w16(0x6700 | (disp & 0xFF)); }
    void bra_w(int16_t disp)                          { w16(0x6000); w16(static_cast<uint16_t>(disp)); }
    void rte()                                        { w16(0x4E73); }
    void nop()                                        { w16(0x4E71); }
};

void EmitFixString(Asm68k& a, int col, int row, const char* str, uint16_t palBits) {
    // Neo Geo Fix VRAM address = 0x7000 + col * 32 + row
    // Set VRAM modulo to 32 so consecutive writes advance horizontally across columns!
    a.move_w_imm_absL(32, 0x3C0004);
    a.move_w_imm_absL(static_cast<uint16_t>(0x7000 + col * 32 + row), 0x3C0000);
    for (const char* p = str; *p; ++p) {
        a.move_w_imm_absL(static_cast<uint16_t>(palBits | static_cast<uint8_t>(*p)), 0x3C0002);
    }
}

// Neo Geo 15-bit RGB palette word: bit15=dark, bit14=R0, bit13=G0, bit12=B0, 11..8=R4..1, 7..4=G4..1, 3..0=B4..1
constexpr uint16_t NeoRgb(uint8_t r5, uint8_t g5, uint8_t b5) {
    return static_cast<uint16_t>(((r5 & 1) << 14) | ((g5 & 1) << 13) | ((b5 & 1) << 12) |
                                 ((r5 >> 1) << 8) | ((g5 >> 1) << 4) | (b5 >> 1));
}

} // namespace

void LoadNeoGeoTestRom(neogecomp::NeoGeo& board) {
    board.setName = "gunrun_hwtest";
    board.aes = false;
    board.cart = neogecomp::NeoGeo::Cart::Plain;
    board.portWait = 0;
    board.romWait = 0;

    // 1. Allocate ROM regions
    board.mvsBios.assign(0x20000, 0);
    board.aesBios.clear();
    board.program.assign(0x100000, 0);
    board.fix.assign(0x20000, 0);
    board.boardFix.assign(0x20000, 0);
    board.sprites.assign(0x10000, 0); // 512 sprite tiles
    board.m1.assign(0x20000, 0);
    board.boardM1.assign(0x20000, 0);
    board.adpcmA.assign(0x10000, 0);
    board.adpcmB.assign(0x10000, 0);

    // 2. Fill LSPC2 vertical zoom lookup table (000-lo.lo): identity mapping for full zoom
    for (int z = 0; z < 256; ++z) {
        for (int line = 0; line < 256; ++line) {
            board.video.zoomY[z * 256 + line] = static_cast<uint8_t>(line);
        }
    }

    // 3. Generate Fix layer font tiles (ASCII indices)
    for (const auto& g : kFont) {
        WriteFixTile(board.fix.data(), static_cast<uint8_t>(g.ch), g.rows, 1, 2);
        WriteFixTile(board.boardFix.data(), static_cast<uint8_t>(g.ch), g.rows, 1, 2);
    }

    // 4. Generate 4 animated 16x16 hardware sprite tiles (metallic tank/slug emblem + glowing orbs)
    for (int t = 0; t < 4; ++t) {
        uint8_t px[16][16]{};
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                const int dx = x - 7;
                const int dy = y - 7;
                const int d2 = dx * dx + dy * dy;
                if (t == 0) {
                    // Glowing amber orb
                    if (d2 <= 10) px[y][x] = 1;
                    else if (d2 <= 25) px[y][x] = 2;
                    else if (d2 <= 42) px[y][x] = 3;
                    else if (d2 <= 54) px[y][x] = 4;
                } else if (t == 1) {
                    // Cyan energy diamond
                    const int m = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
                    if (m <= 2) px[y][x] = 1;
                    else if (m <= 4) px[y][x] = 5;
                    else if (m <= 6) px[y][x] = 6;
                    else if (m <= 7) px[y][x] = 7;
                } else {
                    // Checkered metal block
                    if (x == 0 || x == 15 || y == 0 || y == 15) px[y][x] = 4;
                    else px[y][x] = (((x >> 2) ^ (y >> 2)) & 1) ? 2 : 3;
                }
            }
        }
        WriteSpriteTile(board.sprites.data(), t + 1, px);
    }

    // 5. Generate tiny Z80 sound driver in M1/SM1 that initializes YM2610 SSG channel A
    //    and plays a gentle retro chord/arpeggio when 68k sends a command on port 0x00!
    // Z80 ports on Neo Geo:
    //   0x04 = YM2610 addr A, 0x05 = YM2610 data A
    //   0x08 = enable NMI, 0x00 = read command, 0x0C = write reply
    {
        uint8_t* z = board.m1.data();
        int zp = 0;
        auto emit = [&](std::initializer_list<uint8_t> bytes) {
            for (uint8_t b : bytes) z[zp++] = b;
        };
        // 0x0000: DI, LD SP, 0xFFFC, JP 0x0080
        emit({0xF3, 0x31, 0xFC, 0xFF, 0xC3, 0x80, 0x00});

        // 0x0066: NMI handler (read command from port 0x00, set SSG tone period, reply on 0x0C, RETN)
        zp = 0x0066;
        emit({
            0xF5,             // PUSH AF
            0xDB, 0x00,       // IN A, (0x00)
            0xD3, 0x0C,       // OUT (0x0C), A (acknowledge)
            // Write SSG Channel A coarse/fine tone based on command value
            0x4F,             // LD C, A
            0x3E, 0x00,       // LD A, 0x00 (SSG Ch A Fine)
            0xD3, 0x04,       // OUT (0x04), A
            0x79,             // LD A, C
            0xD3, 0x05,       // OUT (0x05), A
            0x3E, 0x01,       // LD A, 0x01 (SSG Ch A Coarse)
            0xD3, 0x04,       // OUT (0x04), A
            0x3E, 0x01,       // LD A, 0x01
            0xD3, 0x05,       // OUT (0x05), A
            0x3E, 0x07,       // LD A, 0x07 (SSG Mixer: Ch A tone enable)
            0xD3, 0x04,       // OUT (0x04), A
            0x3E, 0x3E,       // LD A, 0x3E
            0xD3, 0x05,       // OUT (0x05), A
            0x3E, 0x08,       // LD A, 0x08 (SSG Ch A Volume = 7, gentle)
            0xD3, 0x04,       // OUT (0x04), A
            0x3E, 0x07,       // LD A, 0x07
            0xD3, 0x05,       // OUT (0x05), A
            0xF1,             // POP AF
            0xED, 0x45,       // RETN
        });

        // 0x0080: Init SSG silent, enable NMI, idle loop
        zp = 0x0080;
        emit({
            0x3E, 0x07, 0xD3, 0x04, 0x3E, 0x3F, 0xD3, 0x05, // mixer all off
            0x3E, 0x08, 0xD3, 0x04, 0x3E, 0x00, 0xD3, 0x05, // vol A = 0
            0xD3, 0x08,                                     // enable NMI
            0xFB,                                           // EI
            0x76,                                           // HALT
            0x18, 0xFD,                                     // JR -3
        });
        std::memcpy(board.boardM1.data(), board.m1.data(), 0x200);
    }

    // 6. Generate 68000 BIOS + Cartridge program!
    // BIOS at $C00000 provides initial vectors (0..0x7F):
    //   SP = $10F300, Reset PC = $000200, IRQ1 (VBlank, vec 25 = 0x64) = $000100, IRQ3 (vec 27 = 0x6C) = $000120
    auto writeVec = [](uint8_t* mem, uint32_t off, uint32_t val) {
        mem[off + 0] = static_cast<uint8_t>(val >> 24);
        mem[off + 1] = static_cast<uint8_t>(val >> 16);
        mem[off + 2] = static_cast<uint8_t>(val >> 8);
        mem[off + 3] = static_cast<uint8_t>(val & 0xFF);
    };
    for (uint8_t* vecMem : {board.mvsBios.data(), board.program.data()}) {
        writeVec(vecMem, 0x00, 0x0010F300); // Initial SP
        writeVec(vecMem, 0x04, 0x00000200); // Initial PC
        writeVec(vecMem, 0x64, 0x00000100); // Level 1 (VBlank)
        writeVec(vecMem, 0x68, 0x00000120); // Level 2 (Timer)
        writeVec(vecMem, 0x6C, 0x00000120); // Level 3 (Power-on)
    }

    // VBlank handler at $000100: ack IRQ1 ($3C000C = 4), set flag at $100000, increment frame counter at $100002, RTE
    Asm68k vbl{board.program.data(), 0x0100};
    vbl.move_w_imm_absL(0x0004, 0x3C000C); // ACK VBlank
    vbl.move_w_imm_absL(0x0001, 0x100000); // vblank_flag = 1
    vbl.addq_w_1_absL(0x100002);           // frame_counter++
    vbl.rte();

    // Generic IRQ2/IRQ3 handler at $000120: ack all ($3C000C = 7), RTE
    Asm68k irq{board.program.data(), 0x0120};
    irq.move_w_imm_absL(0x0007, 0x3C000C);
    irq.rte();

    // Main program at $000200
    Asm68k m{board.program.data(), 0x0200};
    m.move_w_sr(0x2700);                 // disable IRQs during init
    m.move_b_imm_absL(0x00, 0x300001);   // kick watchdog
    m.move_b_imm_absL(0x00, 0x3A001B);   // REG_CRTFIX (use cartridge fix & M1)
    m.move_b_imm_absL(0x00, 0x3A0013);   // REG_SWPROM (use cartridge vectors)
    m.move_w_imm_absL(0x0007, 0x3C000C); // ack all IRQs
    m.clr_w_absL(0x100000);              // vblank_flag = 0
    m.clr_w_absL(0x100002);              // frame_counter = 0

    // Set up Palettes at $400000:
    // Backdrop color = palette[0][0xFFF] = $401FFE
    m.move_w_imm_absL(NeoRgb(3, 5, 10), 0x401FFE); // Deep tactical navy backdrop
    // Palette 0 (Fix text: white + dark shadow)
    m.move_w_imm_absL(NeoRgb(31, 31, 31), 0x400002);
    m.move_w_imm_absL(NeoRgb(4, 4, 8),    0x400004);
    // Palette 1 (Fix amber header)
    m.move_w_imm_absL(NeoRgb(31, 22, 4),  0x400022);
    m.move_w_imm_absL(NeoRgb(12, 6, 0),   0x400024);
    // Palette 2 (Fix green status)
    m.move_w_imm_absL(NeoRgb(8, 31, 12),  0x400042);
    m.move_w_imm_absL(NeoRgb(2, 10, 4),   0x400044);
    // Palette 3 (Sprites: glowing amber/gold + cyan)
    m.move_w_imm_absL(NeoRgb(31, 31, 28), 0x400062); // col 1: bright core
    m.move_w_imm_absL(NeoRgb(31, 22, 4),  0x400064); // col 2: gold
    m.move_w_imm_absL(NeoRgb(26, 11, 2),  0x400066); // col 3: orange
    m.move_w_imm_absL(NeoRgb(14, 4, 2),   0x400068); // col 4: dark red rim
    m.move_w_imm_absL(NeoRgb(12, 30, 31), 0x40006A); // col 5: bright cyan
    m.move_w_imm_absL(NeoRgb(4, 20, 28),  0x40006C); // col 6: mid cyan
    m.move_w_imm_absL(NeoRgb(2, 10, 18),  0x40006E); // col 7: deep cyan

    // Clear Fix layer (40x32 = 1280 tiles at $7000)
    m.move_w_imm_absL(1, 0x3C0004);
    m.move_w_imm_absL(0x7000, 0x3C0000);
    m.move_w_imm_d0(1279);
    const uint32_t clrLoop = m.pc;
    m.move_w_imm_absL(0x0020, 0x3C0002); // space tile
    m.w16(0x51C8); m.w16(static_cast<uint16_t>(clrLoop - (m.pc))); // dbra d0, clrLoop

    // Draw Fix layer HUD strings
    EmitFixString(m, 5, 4,  "GUNRUN SWITCH - DEKO3D + AUDREN", 0x1000);
    EmitFixString(m, 6, 7,  "NEO GEO 68000 HARDWARE TEST",     0x0000);
    EmitFixString(m, 5, 10, "68K CPU  : 12 MHZ  LSPC2 : 320X224", 0x2000);
    EmitFixString(m, 5, 12, "Z80 + YM2610 AUDIO STREAM ACTIVE",   0x2000);
    EmitFixString(m, 6, 25, "PRESS ZL+ZR FOR PAUSE MENU",         0x1000);

    // Initialize 8 hardware sprites (sprites 1..8)
    m.move_w_imm_absL(1, 0x3C0004);
    for (int s = 1; s <= 8; ++s) {
        // SCB1 (sprite s * 64): tile = (s & 1) ? 1 : 2, palette 3 (0x0300)
        m.move_w_imm_absL(static_cast<uint16_t>(s * 64), 0x3C0000);
        m.move_w_imm_absL(static_cast<uint16_t>((s & 1) ? 1 : 2), 0x3C0002);
        m.move_w_imm_absL(0x0300, 0x3C0002);
        // SCB2 (zoom = full 16x16 = 0x0FFF)
        m.move_w_imm_absL(static_cast<uint16_t>(0x8000 + s), 0x3C0000);
        m.move_w_imm_absL(0x0FFF, 0x3C0002);
        // SCB3 (Y position + height=1 tile): Y is inverted from 496: ((496 - y) << 7) | 1
        const int yPos = 110 + (s % 4) * 24;
        m.move_w_imm_absL(static_cast<uint16_t>(0x8200 + s), 0x3C0000);
        m.move_w_imm_absL(static_cast<uint16_t>(((496 - yPos) << 7) | 1), 0x3C0002);
        // SCB4 (X position << 7)
        const int xPos = 32 + s * 32;
        m.move_w_imm_absL(static_cast<uint16_t>(0x8400 + s), 0x3C0000);
        m.move_w_imm_absL(static_cast<uint16_t>(xPos << 7), 0x3C0002);
    }

    // Enable VBlank IRQ (SR = $2000)
    m.move_w_sr(0x2000);

    // Main 60Hz loop
    const uint32_t mainLoop = m.pc;
    // Wait for vblank_flag ($100000) != 0
    const uint32_t waitVbl = m.pc;
    m.tst_w_absL(0x100000);
    m.beq_s(static_cast<int8_t>(waitVbl - (m.pc + 2)));
    m.clr_w_absL(0x100000);
    m.move_b_imm_absL(0x00, 0x300001); // feed watchdog

    // Animate all 8 sprites horizontally using frame_counter ($100002)
    for (int s = 1; s <= 8; ++s) {
        m.move_w_absL_d0(0x100002);
        // Offset each sprite by s * 36 pixels, wrap at 384 (mask 0x1FF)
        m.w16(0x0640); m.w16(static_cast<uint16_t>(s * 36)); // addi.w #(s*36), d0
        m.andi_w_d0(0x01FF);
        m.lsl_w_7_d0();
        m.move_w_imm_absL(static_cast<uint16_t>(0x8400 + s), 0x3C0000);
        m.move_w_d0_absL(0x3C0002);
    }

    // Send a new YM2610 SSG note every 16 frames (when (frame & 0x0F) == 0)
    m.move_w_absL_d0(0x100002);
    m.andi_w_d0(0x000F);
    const uint32_t skipSoundPos = m.pc;
    m.bne_s(0); // patched below
    m.move_w_absL_d0(0x100002);
    m.andi_w_d0(0x0070); // steps 0, 16, 32, ..., 112
    m.ori_w_d0(0x0060);  // audible musical range
    m.w16(0x13C0); m.w32(0x320000); // move.b d0, $320000 (send command to Z80)
    board.program[skipSoundPos + 1] = static_cast<uint8_t>(m.pc - (skipSoundPos + 2));

    // Loop forever
    m.bra_w(static_cast<int16_t>(mainLoop - (m.pc + 2)));

    board.Reset();
}

} // namespace gunrun_nx
