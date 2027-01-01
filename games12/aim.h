// For 2, 2 Turbo and X: the flying enemy that copies a player's screen x as the place it flies to.
// It turns back at screen x 24 and 296: there it goes to the player, and shoots again once it is inside. With the
// cartridge's walking limits (28 to 292) that always leads inside. In the wide picture a player may stand beyond, and
// it stayed with him out there: it never shot, hardly a shot reached it, and the camera waited for it (Mission 5). So
// it takes the player's x no further than the cartridge lets him walk. Four instructions copy it, to `field`.
#define AIM_STUB 0x3a0
#define AIM_SIZE 36

// `p` is the program. 0: it is another one, nothing is changed.
static inline int aim_limits(uint8_t *p, const int sites[4], int field) {
    const int stub[AIM_SIZE / 2] = {0x3d68, 0x3c, field,  // move.w $3c(a0), field(a6)
        0x0c6e, 292, field, 0x6f06, 0x3d7c, 292, field,   // not above 292
        0x0c6e, 28, field, 0x6c06, 0x3d7c, 28, field,     // not below 28
        0x4e75};
    for (int j = 0; j < 4; j++) {
        const uint8_t *s = p + sites[j];
        if (s[0] != 0x3d || s[1] != 0x68 || s[2] || s[3] != 0x3c || s[4] || s[5] != field) return 0;
    }
    for (int i = 0; i < AIM_SIZE; i++)
        if (p[AIM_STUB + i] != 0xff) return 0;
    for (int i = 0; i < AIM_SIZE; i++) p[AIM_STUB + i] = (uint8_t)(stub[i / 2] >> (i & 1 ? 0 : 8));
    for (int j = 0; j < 4; j++) {
        uint8_t *s = p + sites[j];
        s[0] = 0x4e, s[1] = 0xb9, s[2] = s[3] = 0, s[4] = AIM_STUB >> 8, s[5] = AIM_STUB & 255;  // jsr AIM_STUB
    }
    return 1;
}
