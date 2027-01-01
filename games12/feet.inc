// Metal Slug 2, 2 Turbo and X: where a room's picture goes on past its first ground column, the ground goes on too, for
// the feet of the players and what they ride. The cell is lent for the one instruction that reads it (feet.h); the
// ground in the game's memory stays as it is, and everybody else finds what the cartridge has there. A stair that comes
// down from the left goes on up, one cell for each column.
#ifdef FEET_X
enum { FEET_LAYER = 0xc72e, FEET_GRID = 0x88, FEET_MAP = 0x2f, FEET_HIGH = 0x0e };
static const unsigned feet_soldier[2] = {0x14c4, 0x1574}, feet_ride[2] = {0xc608, 0xc62c};
#else
enum { FEET_LAYER = 0xc538, FEET_GRID = 0x86, FEET_MAP = 0x2d, FEET_HIGH = 0x0c };
static const unsigned feet_soldier[2] = {0x1494, 0x153c}, feet_ride[2] = {0xe882, 0xe8a6};
#endif
uint8_t *feet_cell, feet_value; // For feet.h: the cell this look-up is about to read, and what it is to find there

// Mission 4: some pieces of the ground are put in when the camera comes to a place, right of the old picture and so
// under whoever stands there: three wells in the village (X), and parts of the chase's two big huts, which until then
// are the ruin with its lower roof. He would be inside the hut and die with it. For his feet they are there from the
// start, until the camera is at `until`: some pixels past the place, as the game takes up to four frames.
static const struct {
    uint16_t map;            // (Its low half; the high one is FEET_HIGH)
    int16_t until, from, to; // The camera; the columns, as places in the level
    uint8_t cells[3][2];     // {row, what the game will put there}
} feet_late[] = {
#ifdef FEET_X
    {0x6d7c, 1663, 1976, 2000, {{8, 0xf}, {9, 0xf}}},
    {0x6d7c, 1781, 2104, 2128, {{8, 0xf}, {9, 0xf}}},
    {0x6d7c, 2168, 2488, 2512, {{8, 0xf}, {9, 0xf}}},
    {0x6da8, 5341, 5648, 5648, {{49, 5}}},
    {0x6da8, 5341, 5656, 5656, {{48, 5}, {49, 0}, {50, 0xb}}},
    {0x6da8, 5341, 5664, 5664, {{47, 5}, {48, 0}, {50, 0xb}}},
    {0x6da8, 5376, 5696, 5712, {{45, 0x1b}, {46, 0}, {50, 0xb}}},
    {0x6da8, 5833, 6160, 6160, {{49, 5}}},
    {0x6da8, 5833, 6168, 6168, {{48, 5}, {49, 0}, {50, 0xb}}},
    {0x6da8, 5833, 6176, 6176, {{47, 5}, {48, 0}, {50, 0xb}}},
    {0x6da8, 5881, 6208, 6224, {{45, 0x1b}, {46, 0}, {50, 0xb}}},
#else // (These huts have no floor inside.)
    {0xac82, 5341, 5648, 5648, {{49, 5}, {50, 0}}},
    {0xac82, 5341, 5656, 5656, {{48, 5}, {49, 0}}},
    {0xac82, 5341, 5664, 5664, {{47, 5}, {48, 0}}},
    {0xac82, 5376, 5696, 5712, {{45, 0x1b}, {46, 0}}},
    {0xac82, 5833, 6160, 6160, {{49, 5}, {50, 0}}},
    {0xac82, 5833, 6168, 6168, {{48, 5}, {49, 0}}},
    {0xac82, 5833, 6176, 6176, {{47, 5}, {48, 0}}},
    {0xac82, 5881, 6208, 6224, {{45, 0x1b}, {46, 0}}},
#endif
};

// The game looks the ground up: a0 the layer, a6 who asks, d0 and d1 the place in the level. ram: NULL when nobody plays.
static void feet_look(uint8_t *ram, unsigned a0, unsigned a6, int d0, int d1) {
    feet_cell = NULL;
    if (!ram || (a0 & 0xffff) != FEET_LAYER) return;
    int who = 0;
    a6 &= 0xffff;
    for (int i = 0; i < 2; i++) {
        unsigned ride = ram[feet_ride[i]] << 8 | ram[feet_ride[i] + 1];
        who |= a6 == feet_soldier[i] || (ride && a6 == ride);
    }
    if (!who) return;
    uint8_t *layer = ram + FEET_LAYER, *grid = layer + FEET_GRID;
    int cam = -(int16_t)(layer[0] << 8 | layer[1]), column = (int16_t)d0 >> 3, row = (~d1 >> 3) & 63, v = 0;
    uint8_t *cell = grid + (column & 63) * 64 + row;
    if (layer[FEET_MAP] == FEET_HIGH && 8 * column + 7 >= cam + 320)
        for (unsigned i = 0; i < sizeof feet_late / sizeof *feet_late; i++) {
            if (feet_late[i].map != (layer[FEET_MAP + 1] << 8 | layer[FEET_MAP + 2]) || cam >= feet_late[i].until ||
                8 * column < feet_late[i].from || 8 * column > feet_late[i].to)
                continue;
            for (int j = 0; j < 3 && feet_late[i].cells[j][0]; j++)
                if (feet_late[i].cells[j][0] == row) {
                    feet_cell = cell;
                    feet_value = feet_late[i].cells[j][1];
                    return;
                }
        }
    if (cam < 0 || column >= 0 || column < -7 || *cell) return;
    for (int up = 0; up < 2 && !v; up++) {
        int n = up ? row - column : row;
        if (n > 63 || !grid[n]) continue;
        int stair = n < 61 && !grid[64 + n] && grid[65 + n] == grid[n] && grid[130 + n] == grid[n] &&
                    grid[195 + n] == grid[n];
        if (stair == up) v = grid[n];
    }
    if (!v) return;
    feet_cell = cell;
    feet_value = v;
}
