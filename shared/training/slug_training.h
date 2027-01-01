/* The training tools of 3/4/5 in the players of 1, 2 and X: the plain interface.
 *
 * ng.c (the frame loop) calls slug_train_frame before each frame and slug_train_after after each one run; the window
 * calls slug_overlay for what is written over the picture. The options are listed by
 * slug_train_option_*; with all of them off nothing here touches the board. */
#ifndef SLUG_TRAINING_H
#define SLUG_TRAINING_H
#include <stdint.h>
#include <stdio.h>
#include <neogeorecomp/neogeo.h>
#ifdef __cplusplus
extern "C" {
#endif

/* ---- what the frame loop gives (ng.c) ---- */
typedef struct {
    int (*state_write)(FILE *);
    int (*state_read)(FILE *);
    /* One frame run unseen and unheard with nothing pressed, for the picture of a state gone back to */
    void (*render)(void);
    const uint32_t *(*picture)(void);
    /* One frame with these controls, unseen and unheard (on the way to a stage) */
    void (*run)(const ng_input_t *);
} slug_board;

void slug_train_init(const slug_board *);

/* Before a frame: `in` is the player's controls (replaced by a replay's). Returns 1 when the game takes no frame
 * (rewinding, or a countdown). */
int slug_train_frame(long frame, ng_input_t *in);
void slug_train_after(const ng_input_t *in); /* A frame was run with `in` */
void slug_train_lost(void);                  /* A state loaded: rewind's moments are no more */
void slug_train_amend(const ng_input_t *in); /* The last frame was run again with these controls */
int slug_train_begins(void);                 /* The launcher asked for a mission: no usual start-up */
int slug_train_power(void);       /* The board made anew: 1 when it is run on to a stage (no usual start-up) */
void slug_train_booted(void);     /* A frame of the usual start-up was run */
int slug_train_exit(int reset);   /* Not 0: the game ends with this code, and the go-between starts it again
                                     (slug_attack.h); reset: the player chose Reset */
int slug_train_wants_reset(void); /* Begin at the stage was chosen */
void slug_train_save(FILE *);     /* The end of a save file: the tools' own words, when one that has any is on */
void slug_train_load(FILE *);
int slug_train_fast(void);      /* fast forward held: so many times the pace; else 0 */
int slug_train_replaying(void); /* The practice point's attempt is shown again, not played */
int slug_train_quiet(void);     /* No sound for this frame */
/* Sound in fast forward and rewind: io has the frame's sound (ran: one was run), then what is to be heard, `room` at
 * most; waiting: what the device still has (-1: there is none). Gives how much it is */
size_t slug_train_sound(int16_t *io, size_t count, size_t room, int ran, long waiting);
int slug_train_loud(void);      /* That is heard although slug_train_quiet() */
int slug_train_stopped(void);   /* P / Frame advance */
void slug_train_makers(void);   /* The Debug menu hotkey: as the row Open debug menu, or says why not */

/* ---- what the window gives ---- */
typedef struct {
    uint32_t (*tools)(const ng_input_t *); /* The training buttons held (port::kTool...) */
    void (*clear_audio)(void);
} slug_window;

void slug_train_window(const slug_window *);

/* What is written over the picture: red in the low byte, alpha in the high, `*w` x `*h`; NULL when nothing */
const uint32_t *slug_overlay(int *w, int *h);
/* 60fps: the hit boxes of the picture just shown are kept, before the next frame is run; *late: the picture shown next
 * is that one again, or halfway from it */
void slug_boxes_keep(const int *late);

/* ---- the options ---- */
void slug_train_list(void); /* The rows of Training and Cheats for the launcher, to stdout */
int slug_train_option_count(void);
const char *slug_train_option_name(int);
const char *slug_train_option_title(int);
const char *slug_train_option_page(int);
const char *slug_train_option_description(int);
int slug_train_option_choices(int); /* 0: off or on */
const char *slug_train_option_choice(int, int);
int slug_train_option_get(const char *name);
void slug_train_option_set(const char *name, int value); /* Kept in the settings file */
int slug_training_uses(uint32_t tool);                   /* The tool's option is on */
/* The Controllers page's choice for each of SLUG_BIND_NAMES (slug_buttons.h): "" the usual */
const char *slug_bind(int tool, int pad, int player);

void slug_train_say(const char *words); /* A note over the picture, at once */
void slug_train_menu_closed(void); /* The pause menu closed: the Countdown after the menu, when chosen */

#ifdef __cplusplus
}
#endif
#endif
