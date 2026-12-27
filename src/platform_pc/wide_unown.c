/* wide_unown.c - the puzzles of the Ruins of Alph and the Unown report in one
 * wide picture, and the dowsing machine over the world. */
#include "wide_big.h"

#include "wide_menu_parts.h"
#include "wide_ui.h"

#define CLUE_Y 112            /* what is written on the wall, on the top screen */
#define CLUE_H 66
#define WALL   24             /* the bricks at both sides */

/* The clue, below it the slabs; the ground goes on to the walls at the edges. */
static void puzzle(float width, PcPicture *out) {
    int rows;
    wide_start_for(width, 300, CLUE_H + PC_SCREEN_H, &rows);
    const int w = wide_edge(width * (float)rows / WIDE_H), left = (w - PC_SCREEN_W) / 2, right = w - WALL;
    wide_tile(0, 48, 88, 160, 18, 0, 0, w, rows);
    for (int y = 0; y < rows; y++) {        /* the walls of the top screen, back and forth: no slab lies there */
        const int k = y % 192, from = 92 + (k < 96 ? k : 191 - k);
        wide_copy(0, 0, from, WALL, 1, 0, y);
        wide_copy(0, PC_SCREEN_W - WALL, from, WALL, 1, right, y);
    }
    wide_copy(0, WALL + 3, CLUE_Y, PC_SCREEN_W - 2 * WALL - 6, CLUE_H, left + WALL + 3, 0);   /* without the shadow of the walls */
    wide_copy(1, WALL + 3, 0, PC_SCREEN_W - 2 * WALL - 6, PC_SCREEN_H, left + WALL + 3, CLUE_H);
    wide_zone(left, CLUE_H, PC_SCREEN_W, PC_SCREEN_H, 0, 0, PC_SCREEN_W, PC_SCREEN_H, true);
    if ((wide_pixel(1, 60, 184) & 0xF0F0F0) == 0xF0F0F0) {   /* a text box, and maybe YES and NO */
        for (int y = 76; y < 144; y++) {   /* the buttons lie over the wall: they are grey or red, the bricks brown */
            for (int x = PC_SCREEN_W - WALL - 3; x < PC_SCREEN_W; x++) {
                const uint32_t p = wide_pixel(1, x, y);
                const int r = p & 255, g = p >> 8 & 255, b = p >> 16 & 255;
                if ((r - b < 24 && b - r < 24) || (r > 200 && g < 80)) {
                    wide_dot(left + x, CLUE_H + y, p);
                }
            }
        }
        wide_copy(1, 0, 144, PC_SCREEN_W, 48, left, rows - 48);
    } else {
        wide_tile(0, 48, 88, 160, 18, left + 202, rows - 24, PC_SCREEN_W - WALL - 202, 24);
        wide_big_part(1, 206, 169, 50, 23, w - 50, rows - 23);
    }
    wide_show(out);
}

#define PAGE_W 222            /* of a page; at the right of it is the cover */
#define EDGE   30             /* its upper edge on the top screen, with the ring */
#define FOOT   30             /* the lower one on the other, with the button */

/* Both screens as the two pages of an open book. */
static void report(float width, PcPicture *out) {
    int rows;
    wide_start_for(width, PAGE_W + PC_SCREEN_W, PC_SCREEN_H + EDGE, &rows);
    const int w = wide_edge(width * (float)rows / WIDE_H), x = (w - PAGE_W - PC_SCREEN_W) / 2, second = x + PAGE_W;
    const int above = (rows - PC_SCREEN_H - EDGE) / 2, foot = rows - FOOT;
    wide_fill(0, 0, w, rows, wide_pixel(0, 250, 100));
    for (int y = 0; y < rows; y++) {        /* the page, also where it is longer than a screen */
        const int own = y - EDGE - above;   /* the row of the second one */
        wide_copy(0, 0, y < PC_SCREEN_H ? y : PC_SCREEN_H - 1, PAGE_W, 1, x, y);
        if (y < EDGE || own < 0) {
            wide_copy(0, 0, y < EDGE ? y : EDGE, PC_SCREEN_W, 1, second, y);
        } else if (y < foot) {
            wide_copy(1, 0, own < PC_SCREEN_H - FOOT ? own : PC_SCREEN_H - FOOT - 1, PC_SCREEN_W, 1, second, y);
        }
    }
    wide_copy(1, 0, PC_SCREEN_H - FOOT, 190, FOOT, x, foot);
    for (int i = 0; i < PAGE_W - 190; i++) {   /* the button is over that corner: it is like the left one */
        wide_copy(1, i, PC_SCREEN_H - FOOT, 1, FOOT, second - 1 - i, foot);
    }
    wide_zone(second, EDGE + above, PC_SCREEN_W, PC_SCREEN_H - FOOT, 0, 0, PC_SCREEN_W, PC_SCREEN_H - FOOT, true);
    wide_big_part(1, 0, PC_SCREEN_H - FOOT, PC_SCREEN_W, FOOT, second, foot);
    wide_show(out);
}

bool pc_wide_unown(int page, float width, PcPicture *out) {
    if (page == 1) {
        report(width, out);
    } else {
        puzzle(width, out);
    }
    return true;
}

/* The radar at the right, dot for dot, and beside it what can be pressed. */
void pc_wide_dowsing(float width, PcPicture *out) {
    const int w = wide_edge(width), x = w - 157;   /* the player stays in sight */
    wide_start(width);
    wide_big_part(1, 5, 0, 156, PC_SCREEN_H - 4, x, 2);
    wide_round(x, 2, 156, PC_SCREEN_H - 4);
    wide_big_part(1, 200, 8, 56, 30, x - 58, 122);
    wide_round(x - 58, 122, 56, 30);
    wide_big_part(1, 168, 148, 88, 40, x - 90, 150);
    wide_round(x - 90, 150, 88, 40);
    wide_show(out);
}
