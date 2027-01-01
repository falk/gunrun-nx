/* The in-game menu of 3, 4 and 5 (recomp-common/menu.cpp, in the launcher's look) for 1, 2 and X. The window
 * (games12/window.c) gives the options' values; everything seen and every press goes through the same code as in 3, 4
 * and 5. */
#ifndef SLUG_MENU_H
#define SLUG_MENU_H
#include <stdint.h>
#include "slug_operator.h"
#ifdef __cplusplus
extern "C" {
#endif
enum {
    SO_PRESET,
    SO_SCREEN,
    SO_AREA,
    SO_SYSTEM,
    SO_SPEED,
    SO_PICTURE,
    SO_VOLUME,
    SO_DIFFICULTY,
    SO_LIVES,
    SO_OPERATOR,
    SO_FULL = SO_OPERATOR + SLUG_OP_COUNT,
    SO_LINES,
    SO_COUNT
};

enum { SM_NONE, SM_CLOSED, SM_SAVE, SM_LOAD, SM_RESET, SM_QUIT, SM_COIN, SM_TEST };

enum {
    SB_UP = 1,
    SB_DOWN = 2,
    SB_LEFT = 4,
    SB_RIGHT = 8,
    SB_OK = 16,
    SB_BACK = 32,
    SB_PREV = 64,
    SB_NEXT = 128,
    SB_DEFAULT = 256
};

/* The window's */
int slug_option_get(int option);
void slug_option_set(int option, int value);
const char *slug_slot_file(int slot);
/* The menu's */
void slug_menu_open(int slot);
int slug_menu_held(unsigned held);               /* Once each 1/60 s, what is down; returns SM_... */
int slug_menu_rest(unsigned held);               /* The same, while something else has the buttons: SM_NONE */
int slug_menu_mouse(int what, float x, float y); /* 0 move, 1 left, 2 right, 3 wheel up, 4 wheel down */
void slug_menu_ask(int what); /* The question before the play area or the system changes (slug_popup.h) */
int slug_menu_asking(void);
int slug_menu_answer(void); /* once: 1 Continue, 2 Cancel */
void slug_menu_drop(void);
int slug_menu_is_open(void);
int slug_menu_slot(void);
const char *slug_menu_slot_line(int slot); /* "SLOT 3: EMPTY" */
int slug_menu_state_locked(int load);       /* Save state (load: Load state) is locked in the menu now */
void slug_menu_note(const char *text);
void slug_menu_saved(void);
void slug_menu_pad(int pad);                                  /* The hints name a gamepad's buttons, or the keys */
void slug_menu_draw(uint32_t *pixels, int width, int height); /* red in the low byte */
#ifdef __cplusplus
}
#endif
#endif
