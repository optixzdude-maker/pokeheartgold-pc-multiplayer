/* wide_ui.h - the canvas of the one wide picture (one_screen.h): menus made for
 * it, in the pixels and with the graphics of the game, instead of a DS screen
 * made larger or smaller. One canvas pixel is one DS pixel, so what is copied
 * from a DS screen stays sharp; what must be wider or lower than the original
 * leaves out or repeats rows and columns without text (wide_parts).
 *
 * Each frame: wide_start, draw, wide_zone for what the mouse can click (it
 * becomes a touch on the DS touch screen, where the game's own menu is still
 * running), wide_show. The D-pad must fit too: where the arrangement differs
 * from the original, the game's cursor code asks pc_wide_picture(). */
#ifndef PHG_WIDE_UI_H
#define PHG_WIDE_UI_H

#include <stdbool.h>
#include <stdint.h>

#include "one_screen.h"

#define WIDE_W 512
#define WIDE_H 192
#define WIDE_RGB(r, g, b) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16 | 0xFF000000u)
#define WIDE_INK    WIDE_RGB(74, 74, 82)       /* text on white, as in the text boxes */
#define WIDE_SHADOW WIDE_RGB(173, 173, 181)

/* A run of rows or columns of a DS screen: `count` from `from` on; with
 * `times`, instead, the one at `from` that often. */
typedef struct { short from, count, times; } WidePart;

/* The width of the picture in units when the wide layout is on, else 0. The
 * menus made for it need WIDE_LEAST. */
#define WIDE_LEAST 300
int  pc_wide_picture(void);

void wide_start(float width);
void wide_fill(int x, int y, int w, int h, uint32_t colour);
uint32_t wide_pixel(int screen, int x, int y);
void wide_dot(int x, int y, uint32_t colour);
/* A part of a DS screen as it is. */
void wide_copy(int screen, int sx, int sy, int w, int h, int x, int y);
/* Rows and columns put together: a button of another size, a longer frame. */
void wide_parts(int screen, const WidePart *columns, int ncolumns, const WidePart *rows, int nrows, int x, int y);
/* The part again and again over w x h, as a pattern that began at the canvas's 0, 0. */
void wide_tile(int screen, int sx, int sy, int sw, int sh, int x, int y, int w, int h);
/* The corners of a button of these pixels made round: they become clear. */
void wide_round(int x, int y, int w, int h);
/* The game's menu font, 16 high (capitals in rows 3-12). `text` in the game's
 * characters, up to 0xFFFF. In at most `most` pixels (0: any): the letters go
 * closer together when it is too long. Returns the width. */
int  wide_width_of(const uint16_t *text);
int  wide_text(int x, int y, const uint16_t *text, int most, uint32_t ink, uint32_t shadow);
/* ASCII to that. */
const uint16_t *wide_ascii(const char *text);
/* The red corners of the D-pad's cursor around x, y, w, h. */
void wide_cursor(int x, int y, int w, int h);
/* A click there touches the DS touch screen in the middle of tx, ty, tw, th;
 * with `slide`, at the same place in it, for what one can drag. */
void wide_zone(int x, int y, int w, int h, int tx, int ty, int tw, int th, bool slide);
/* The canvas as the next piece of the picture. */
void wide_show(PcPicture *out);

/* gfx_pc.c: */
const uint32_t *wide_canvas(void);
int  wide_zone_at(float x, float y);
void wide_zone_touch(int zone, float x, float y, uint16_t *tx, uint16_t *ty);

#endif /* PHG_WIDE_UI_H */
