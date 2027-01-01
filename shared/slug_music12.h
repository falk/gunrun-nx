/* The player's own music in 1, 2, 2 Turbo and X (slug_music.h): what the arcade board's sound tells it. What is playing
 * is a part of the board's state, so a save, rewind and Less input lag take it along. */
#ifndef SLUG_MUSIC12_H
#define SLUG_MUSIC12_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    uint32_t playing[9];         /* neogecomp::Soundtrack::State */
    uint8_t sent, asked, pad[2]; /* The last command as the Z80 got it, and as the game sent it */
} slug_music_t;
extern slug_music_t slug_music; /* audio.c */

void slug_music_board(const uint8_t *m1, size_t size); /* The game's sound program: which commands are songs */
void slug_music_reset(void);
uint8_t slug_music_command(uint8_t command); /* The command the Z80 is to get */
uint8_t slug_music_reply(uint8_t reply);     /* The reply the game is to read */
void slug_music_frame(void);
int slug_music_save(FILE *f); /* Writes nothing while none of the player's songs is playing */
int slug_music_load(FILE *f, char marker[8]); /* marker: the save's next 8 bytes, read already */
void slug_music_mix(int16_t *samples, size_t frames, unsigned rate);
#ifdef __cplusplus
}
#endif
#endif
