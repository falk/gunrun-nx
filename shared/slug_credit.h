/* Show credits Off: the cells of the text layer that hold the coin counter, so that the drawing can leave them out. The
 * games write it with their small letters as "CREDIT 00" or "CREDITS 02". Only that is found, wherever it stands. The
 * game's memory is only read. C and C++. */
#ifndef SLUG_CREDIT_H
#define SLUG_CREDIT_H
#include <stdint.h>

enum { SLUG_CREDIT_LETTERS = 0x300 }; /* Their tiles: this and the letter's ASCII, the colour above it */

/* cells: one row of the text layer, its 40 columns. Bit n of the answer: column n */
static inline uint64_t slug_credit_cells(const uint16_t *cells) {
    static const char word[] = "CREDIT";
    uint64_t found = 0; /* The home console has one for each player */
    for (int col = 0; col + 10 <= 40; col++) {
        const uint16_t *at = cells + col;
        const int base = at[0] - 'C';
        if ((at[0] & 0xfff) != SLUG_CREDIT_LETTERS + 'C') continue;
        int i = 1;
        while (i < 6 && at[i] == base + word[i]) i++;
        if (i < 6) continue;
        const int plural = at[6] - base, tens = at[8] - base, ones = at[9] - base;
        if ((plural != ' ' && plural != 'S') || at[7] - base != ' ') continue;
        /* The games write the digits anew all the time, blanks first, so for a moment there are none. Then the word
         * counts only with nothing right before it. */
        const int digits = tens >= '0' && tens <= '9';
        const int alone = col >= 2 && ((at[-1] & 0xff) == ' ' || (at[-1] & 0xff) == 0xff) && at[-2] == at[-1];
        if (!digits && !(tens == ' ' && ones == ' ' && alone)) continue;
        found |= (uint64_t)((ones >= '0' && ones <= '9') || ones == ' ' ? 0x3ff : 0x1ff) << col;
    }
    return found;
}

#ifdef __cplusplus
inline bool slug_no_credits = false; /* 3, 4 and 5: the player's choice */
#endif
#endif
