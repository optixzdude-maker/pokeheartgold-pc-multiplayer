/* wide_any.h - what the one wide picture (one_screen.h) shows when there is no
 * arrangement made for it: both screens as one sheet, or the one that shows
 * something, with its ground going on to the edges. Never two windows. */
#ifndef PHG_WIDE_ANY_H
#define PHG_WIDE_ANY_H

#include <stdbool.h>
#include <stdint.h>

#include "one_screen.h"

/* How far a DS screen is from its own colours: -16 black .. 0 .. 16 white. */
int  pc_screen_faded(int screen);
/* The colour of a screen that has only one, else 0. */
uint32_t pc_screen_plain(int screen);
/* Nothing is on both screens: `colour` is what is seen. */
bool pc_screens_empty(uint32_t *colour);

/* Fills the picture with it. */
void pc_wide_nothing(uint32_t colour, float width, PcPicture *out);
/* The sheet. */
void pc_wide_any(float width, PcPicture *out);
/* One screen in the middle; what is beside it goes on. */
void pc_wide_one(int screen, float width, PcPicture *out);

/* The names of all who made the game walk over both screens, on one path. */
void pc_wide_credits(float width, PcPicture *out);

/* What lies around x, y, w, h of the canvas, up to 0, 0 and to_w, to_h: the
 * pattern or the lines of its edges go on, or else their ground. */
void wide_go_on(int x, int y, int w, int h, int to_w, int to_h);

#endif /* PHG_WIDE_ANY_H */
