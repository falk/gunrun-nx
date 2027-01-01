// For exec.c of 2, 2 Turbo and X: the player's feet past a room's ends (feet.inc says where and what).
// FEET_AT: the game's look-up of a cell begins; FEET_READ: the instruction that reads it, from a0 + d7.
void feet_exec(unsigned a0, unsigned a6, unsigned d0, unsigned d1);
extern uint8_t *feet_cell, feet_value;
extern uint8_t *bus_wram(void);

// Such a look-up is under way. It is then stepped, so that nothing else ever sees the lent cell.
static int feet_under_way(unsigned pc) { return feet_cell && pc >= FEET_AT && pc <= FEET_READ; }

// One instruction, interpreted.
static int feet_one(unsigned pc) {
    if (pc == FEET_AT)
        feet_exec(m68k_get_reg(NULL, M68K_REG_A0), m68k_get_reg(NULL, M68K_REG_A6), m68k_get_reg(NULL, M68K_REG_D0),
            m68k_get_reg(NULL, M68K_REG_D1));
    if (pc != FEET_READ || !feet_cell) return m68k_execute(1);
    uint8_t *cell = feet_cell;
    feet_cell = NULL;
    unsigned at = m68k_get_reg(NULL, M68K_REG_A0) + (int16_t)m68k_get_reg(NULL, M68K_REG_D7);
    if (cell != bus_wram() + (at & 0xffff)) return m68k_execute(1);
    uint8_t own = *cell;
    *cell = feet_value;
    int clocks = m68k_execute(1);
    *cell = own;
    return clocks;
}
