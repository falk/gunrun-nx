/* Screen flashes Off (slug_qol.h) for the Neo Geo games. For a flash the game turns to the chip's second bank of
 * colours, which is all white, for 2 pictures (4 when two come together), and goes on writing the real ones to the first.
 * So the picture is drawn with the first. Only what is drawn: the game's own colours stay as they are. White for longer
 * than any flash, the picture goes over to white slowly. C and C++. */
#ifndef SLUG_FLASH_H
#define SLUG_FLASH_H
#include <stdint.h>
enum { SLUG_FLASH_PENS = 0x1000, SLUG_FLASH_STAYS = 12, SLUG_FLASH_TURNS = 48 };

typedef struct {
    uint16_t shown[SLUG_FLASH_PENS];
    int age; /* So many pictures of white by now */
} slug_flash;

/* All but a few palettes are one very bright colour (the first colour of each is never seen) */
static inline int slug_flash_white(const uint16_t *pens) {
    int other = 0;
    for (int p = 0; p < SLUG_FLASH_PENS; p += 16) {
        const uint16_t c = pens[p + 1];
        int same = (c & 0x0CCC) == 0x0CCC;
        for (int i = 2; same && i < 16; i++) same = pens[p + i] == c;
        if (!same && ++other > 32) return 0;
    }
    return 1;
}

/* From one colour to another, n of `of` steps, each part by itself (the dark bit is let go) */
static inline uint16_t slug_flash_between(uint16_t a, uint16_t b, int n, int of) {
    uint16_t c = 0;
    for (int k = 0; k < 3; k++) {
        const int u = (a >> 4 * k & 15) << 1 | (a >> (12 + k) & 1), v = (b >> 4 * k & 15) << 1 | (b >> (12 + k) & 1),
                  w = u + (v - u) * n / of;
        c |= (uint16_t)((w >> 1) << 4 * k | (w & 1) << (12 + k));
    }
    return c;
}

/* Before the first line of a picture. pens: the 4096 colours in use; other: the other bank's. The colours to draw with
 * instead, or null: the game's own */
static inline const uint16_t *slug_flash_step(slug_flash *f, const uint16_t *pens, const uint16_t *other) {
    if (!slug_flash_white(pens) || slug_flash_white(other)) {
        f->age = 0;
        return 0;
    }
    if (f->age <= SLUG_FLASH_STAYS + SLUG_FLASH_TURNS) f->age++;
    const int n = f->age - SLUG_FLASH_STAYS;
    if (n <= 0) return other;
    if (n >= SLUG_FLASH_TURNS) return 0;
    for (int i = 0; i < SLUG_FLASH_PENS; i++) f->shown[i] = slug_flash_between(other[i], pens[i], n, SLUG_FLASH_TURNS);
    return f->shown;
}
#endif
