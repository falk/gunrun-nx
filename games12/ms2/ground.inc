// Metal Slug 2 uses a 64 x 64 collision grid with 8-pixel cells that repeats at its edges. Only the solid entrance
// columns are continued. The scrolling streamer owns every column once inside the stage. A bridge must never be made
// over a pit.
extern uint8_t *bus_wram(void);
#include "../feet.inc"

void feet_exec(unsigned a0, unsigned a6, unsigned d0, unsigned d1) {
    uint8_t *ram = bus_wram();
    feet_look(ms2_wide ? ram : NULL, a0, a6, (int)d0, (int)d1);
}

void ms2_ground(void) {
    if (!ms2_playpad) return;
    uint8_t *ram = bus_wram();
    // A demo (see bounds2.inc).
    if (!ms2_playing(ram)) return;

    uint8_t *layer = ram + 0xc538;
    unsigned desc = ((unsigned)layer[0x2c] << 24) | (layer[0x2d] << 16) | (layer[0x2e] << 8) | layer[0x2f];
    int cam = -(int16_t)((layer[0] << 8) | layer[1]);
    uint8_t *grid = layer + 0x86;
    // Where the ground ends in the wide picture, the way ends too, but never before the cartridge's own end (28 + 264).
    // Mission 5, the hall before the subway: the wall behind the way out stands before everybody. After the fight the
    // game itself walks the players out. Mission 6, the hut in the snow: the slope behind it goes down under the picture
    // until the camera has followed it to its foot.
    int ends = desc == 0x55452 ? 1640 + 292 : desc == 0x56638 && cam < 2452 ? 2560 : 32767;
    int way = ends - cam < 292 ? 292 : ends - cam > 305 + ms2_playpad ? 305 + ms2_playpad : ends - cam;
    for (int a = 0x8ed30; a <= 0x8ed38; a += 8) ms2_put(ms2_live_rom, a, way - (15 - ms2_playpad));
    // Mission 2, pyramid, first left-hand switchback. The 400-wide left limit places P1 at world X 231 while the
    // original collision starts at 232. Continue the lower step by one cell on the visible ledge. Check the loaded
    // slope and camera before touching the ring.
    if (desc == 0xc7a5a && ms2_playpad == 40 && cam == 256 && grid[29 * 64 + 41] == 0x0b &&
        grid[30 * 64 + 41] == 0x0b && grid[31 * 64 + 40] == 0x05 && grid[32 * 64 + 40] == 0x0b && !grid[28 * 64 + 41])
        grid[28 * 64 + 41] = grid[29 * 64 + 41];

    // Same tower, rightmost step. The last walkable cell is 53. The column ring wraps at the 59*16 pixel map boundary.
    if (desc == 0xc7a5a && cam == 624 && grid[52 * 64 + 24] == 0x0b && grid[53 * 64 + 24] == 0x0b &&
        grid[54 * 64 + 31] == 0xe1 && grid[55 * 64 + 31] == 0xe2)
        for (int j = 0; j * 8 < ms2_playpad; j++)
            if (!grid[(54 + j) * 64 + 24]) grid[(54 + j) * 64 + 24] = 0x0b;

    switch (desc) {
    case 0x531ae:
    case 0x54574:
    case 0xc82ac:
    case 0xcac6a:
    case 0x55452:
    case 0x56638:
        break;
    default:
        return;
    }
    if (cam >= 0 && cam < ms2_playpad + 8) {
        for (int i = 1; i * 8 <= ms2_playpad + 8; i++) {
            uint8_t *dest = grid + (64 - i) * 64;
            if (8 * (i - 1) > ms2_playpad + 6 - cam) break;
            for (int n = 0; n < 64; n++)
                if (!dest[n]) dest[n] = grid[n];
            if (desc == 0x531ae && grid[55] == 0xc1) {
                dest[55] = 0;
                dest[56] = 0xcb;
            }
        }
    }
    if (desc == 0x531ae && cam > 3520 - ms2_playpad - 8 && cam <= 3520) {
        for (int i = 1; i * 8 <= ms2_playpad + 8; i++)
            for (int n = 0; n < 64; n++) {
                uint8_t *dest = grid + (31 + i) * 64 + n;
                if (!*dest) *dest = grid[31 * 64 + n];
            }
    }
}
