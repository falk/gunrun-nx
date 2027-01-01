// Host or freestanding AArch64: exercise every horizontal zoom and every pen.
#include "../../lib/neogecomp/machine/sprite_blend.h"

int main(void) {
    static const uint8_t order[] = {8,4,12,2,14,6,10,0,9,3,15,7,13,1,11,5};
    for (int zoom = 0; zoom < 16; ++zoom) {
        uint8_t columns[16];
        int n = 0;
        for (int i = 0; i < 16; ++i) {
            for (int k = 0; k <= zoom; ++k) {
                if (order[k] == i) columns[n++] = i;
            }
        }
        while (n < 16) columns[n++] = 0xff;
        for (int phase = 0; phase < 16; ++phase) {
            uint8_t pens[16];
            uint16_t data[18];
            for (int i = 0; i < 16; ++i) pens[i] = (phase + i) & 15;
            for (int i = 0; i < 18; ++i) data[i] = 0x8100 + i;
            neo_blend_sprite_row(data + 1, pens, 0x8fe0, columns, zoom);
            for (int i = 0; i < 18; ++i) {
                const int pen = i && i <= zoom + 1 ? pens[columns[i - 1]] : 0;
                if (data[i] != (pen ? 0x8fe0 | pen : 0x8100 + i)) return 1;
            }
        }
    }
    return 0;
}
