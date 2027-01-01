/* 1, 2 and X: the comforts (slug_qol.h) between their frame loop (neogeo.c), their window (window.c) and their menu */
#ifndef SLUG_QOL12_H
#define SLUG_QOL12_H
#include <stdint.h>
#include <stdio.h>
#include <neogeorecomp/neogeo.h>
#ifdef __cplusplus
extern "C" {
#endif
/* The frame loop's */
void qol_input(ng_input_t *in);     /* The controls read for a frame: Rapid fire */
void qol_before(void);              /* A frame is about to run, the cheats done: Controller rumble */
void qol_still(void);               /* The game stands still (menu, pause, rewind, countdown, closed): nothing shakes */
void qol_after(const uint32_t *fb); /* A frame was run and is about to be shown: Autosave, Controller rumble */
void qol_lost(void);                /* The game is somewhere else now: a save loaded, a frame run unseen */
int qol_state_write(FILE *f);       /* neogeo.c's: the game as a save file has it */
const char *qol_state_file(void);   /* neogeo.c's: the autosave's file */
/* The window's */
void qol_leaves(const uint32_t *fb); /* Android takes the app away, perhaps for good: Autosave, written when it returns */
int qol_pauses(void);
int qol_mutes(void);
int qol_esc_quits(void);
int qol_vsync(void);
int qol_calm(void); /* video.c's: Screen flashes is Off */
int qol_no_credits(void); /* video.c's: Show credits is Off */
extern void (*slug_fps60)(int); /* The player's switch for 60fps (fps60.c); none: this game does not have it */
int qol_music(void); /* slug_music12.cpp's: Custom soundtrack as it is set */
int qol_fps60(void);
void qol_fps60_set(int on);
void qol_sound(
    int16_t *samples, size_t frames, unsigned rate); /* Sound filter, on what is about to be played (stereo) */
void qol_shake(int player, int strength);            /* window.c's: both motors, 0 to 65535 */
int qol_behind(void);                                /* window.c's: another window is in front, from its first moment */
#ifdef __cplusplus
}
#include <filesystem>
std::filesystem::path qol_music_folder(); /* The game's soundtrack folder, beside its settings */
#endif
#endif
