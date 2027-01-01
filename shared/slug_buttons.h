/* "Set up buttons" of 3, 4 and 5 (recomp-common's button_panel.h, that very file) in the menu of 1, 2 and X, and "Reset
 * buttons". What is set goes to the game at once and to the game's settings.ini, as 3, 4 and 5 do it, so the launcher's
 * Controllers page shows it. An action is its place in both lists: up, down, left, right, A, B, C, D, Start, coin (the
 * window's K_..., and the first ten of port/bindings.h). */
#ifndef SLUG_BUTTONS_H
#define SLUG_BUTTONS_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* The window's (games12/window.c): the keys and gamepad inputs as the game reads them */
int slug_key_get(int player, int action);           /* An SDL scancode, 0 for none */
void slug_key_set(int player, int action, int key); /* key -1: as the game first had it */
const char *slug_pad_get(int player, int action);   /* SDL's name of a button or trigger, or "none" */
void slug_pad_set(int player, int action, const char *name);
int slug_pad_player(int pad); /* whose gamepad it is (0, 1; -1 nobody's). pad: SDL 2's number of it + 1 */
int slug_pad_down(int pad, int button);
int slug_pad_axis(int pad, int axis);
/* Which gamepad is which player's, for the window (slug_pads.inc): how many seats there are (two with nothing chosen on
 * the launcher's Controllers page), and each player's seat (-1: none). guid: SDL's text for each connected gamepad, in
 * SDL's order; at: each seat's place in that list (-1: an empty seat, -2: just let go) */
int slug_pads_seats(void);
void slug_pads_players(char (*guid)[33], int connected, const int *at, int seats, int out[2]);

/* The Controllers page's other buttons, by their names in settings.ini: five training tools, then the four of the save
 * states (bindings.h's kStateActions), Quit to launcher and the other hotkeys (kHotActions) */
#define SLUG_BIND_NAMES                                                                                                \
    "rewind", "point_back", "point_set", "fast_forward", "point_replay", "state_save", "state_load",                   \
        "state_slot_prev", "state_slot_next", "quit", "pause", "step", "run_record", "screenshot", "test", "service",    \
        "debug_menu"
enum { SLUG_BIND_STATES = 5, SLUG_BIND_PAUSE = 10, SLUG_BIND_STEP, SLUG_BIND_RECORD, SLUG_BIND_SHOT, SLUG_BIND_TEST, SLUG_BIND_SERVICE, SLUG_BIND_DEBUG, SLUG_BINDS };

/* The panel's */
enum { SBE_KEY, SBE_KEY_UP, SBE_PAD, SBE_PAD_UP, SBE_AXIS, SBE_MOVE, SBE_LEFT, SBE_RIGHT };

void slug_buttons_start(void);
int slug_buttons_open(void);
void slug_buttons_event(
    int what, int pad, int which, int value); /* A key (which), a gamepad's button (which) or axis (which, value) */
void slug_buttons_mouse(int what, float x, float y);             /* In the picture it is drawn on */
void slug_buttons_draw(uint32_t *pixels, int width, int height); /* over the game, in the menu's place */
int slug_buttons_free(void); /* Free play is on */
int slug_buttons_select(int player); /* Select alone opens the menu: it is no button of the game's, or only the coins' that Free play needs none of */
void slug_buttons_coin(void); /* The panel, for the coins' button alone */
void slug_buttons_reset(void);
void slug_buttons_again(void); // The window is in front again: what the launcher changed meanwhile counts                                   /* The row: once asks, twice does it */
const char *slug_buttons_bind(int tool, int pad, int player);    /* slug_bind's answer since a change here, or NULL */
#ifdef __cplusplus
}
#endif
#endif
