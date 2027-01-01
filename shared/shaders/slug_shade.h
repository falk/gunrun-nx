/* SPDX-License-Identifier: GPL-3.0-only
 * RetroArch shader presets (.slangp) for Metal Slug 1, 2 and X: what their C window calls (slug_shade.cpp says whose
 * code it is). Everything here fails softly: a 0 returned, and the caller draws as it always did. The menu's rows:
 * slug_shader_menu.h. */
#ifndef SLUG_SHADE_H
#define SLUG_SHADE_H
#include <SDL.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

void shade_attributes(int gl); /* Before SDL_CreateWindow: for an OpenGL window (1), or as SDL has them (0) */
int shade_wanted(void); /* 1: the player has chosen shaders, and there is what draws them (else: shade_problem); 2: HDR,
                           with or without them; 3: by Vulkan */
int shade_lines(void);  /* 1, 2 and X's own Scanlines, on in player.ini from before: Scanlines: dark chosen in their
                           place, unless a shader is. 0: can't be */
int shade_open(SDL_Window *window, int hdr); /* takes an SDL_WINDOW_OPENGL window's OpenGL; hdr, or shade_wanted 3: a
                                                plain window that nothing has drawn to */
int shade_fine(void);                        /* What was opened is there, and still works */
void shade_poll(
    void); /* Before each picture: with HDR on, shade_follow when the screen is another or takes it no more */
/* HDR: the picture of the whole window that the menu is about to be drawn on, and the game's own under it (as for
 * shade_through) */
void shade_under(const uint32_t *argb, int w, int h, const SDL_Rect *where, const uint32_t *rgba, int ow, int oh);
int shade_load(int again); /* The shaders chosen; again: their files read again. 0: none of them can be drawn */
void shade_close(void);    /* Before the window is destroyed */
/* The game's picture (w x h, 0xAARRGGBB, its alpha not looked at) through the shaders into the rectangle `where` of the
 * window's pixels, the rest black. shade 0: only made larger (1, 2 and X's own small menus) */
int shade_show(const uint32_t *argb, int w, int h, const SDL_Rect *where, int shade);
/* The same into a picture of the whole window (ow x oh, red in the low byte), not shown: what the menu is drawn over */
int shade_through(const uint32_t *argb, int w, int h, const SDL_Rect *where, uint32_t *rgba, int ow, int oh);
/* A picture of the whole window, w x h its size in pixels, red in the low byte (slug_menu_draw's): shown as it is */
int shade_show_window(const uint32_t *rgba, int w, int h);
const char *shade_problem(void); /* why a shader chosen isn't drawn, in the player's words; "" when all are */

/* The window's (shade_window.inc), for the menu: draws with what is chosen now, at once */
void shade_follow(int again);

/* ---- the rest of the Display page (slug_display_names.h, slug_border.h), with a shader and without */
/* Where the game's picture (w x 224) goes in a window of ow x oh pixels, by Scaling, as port/main.cpp's place();
 * stretch: all of it */
void display_place(int ow, int oh, int w, int stretch, SDL_Rect *at);
/* The part of the game's picture that is shown: at 4:3 without the outer 8 pixels, as in 3, 4 and 5 (*w: 320 -> 304).
 * Good until the next call */
/* How many columns of the picture are shown: 304 or, with Overscan on Full, 320 in 4:3. */
int display_width(void);
const uint32_t *display_crop(const uint32_t *argb, int *w);
/* The training overlay (w x h, three times the game's 320, 360 or 400) for the next shade_show, which lays it over the
 * shaders. NULL: none */
void shade_overlay(const uint32_t *rgba, int w, int h);
/* What is laid over the whole window (ow x oh, red in the low byte, its alpha how much shows): the border. NULL:
 * nothing. cut: the game's place left free. *changed: another picture than the last time */
const uint32_t *display_layer(const SDL_Rect *at, int ow, int oh, int cut, int *changed);
/* What is laid over the game's place, stretched to it (*w x *h, the same pixels): the FPS counter. NULL: nothing. Once
 * a picture shown */
const uint32_t *display_words(int screen_w, int *w, int *h, int *changed);
extern int display_from, display_to; // ... the rows that changed
/* The border into a picture of the whole window. 0: there is none */
int display_under(uint32_t *rgba, int ow, int oh, const SDL_Rect *at);

/* tests: the window as last shown, 0xAARRGGBB, its top row first (shade_keep(1) before the picture wanted) */
void shade_keep(int on);
void shade_vsync(int on); /* Each picture waits for the screen */
int shade_read(uint32_t *argb, int w, int h);

#ifdef __cplusplus
}
#endif
#endif
