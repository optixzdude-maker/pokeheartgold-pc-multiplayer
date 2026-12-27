/* wide_flip.c - Voltorb Flip in the one wide picture: the board as it is, above
 * it the title and what the cards do, and at its right the Coins. */
#include "wide_big.h"

#include "wide_menu_parts.h"

#define ROWS 240
#define HEAD 44                             /* the title's band */

static uint32_t top(int x, int y) {
    return wide_pixel(0, x, y);
}

/* What is written on the top screen there, without its ground. */
static void ink(int sx, int sy, int w, int h, int x, int y, uint32_t ground) {
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            const uint32_t p = top(sx + i, sy + j);
            if (p != ground) {
                wide_dot(x + i, y + j, p);
            }
        }
    }
}

/* The columns between x0 and x1 that something is written on. */
static int written(int *x0, int x1, int y, int h, uint32_t ground) {
    int first = x1, last = *x0 - 1;
    for (int j = y; j < y + h; j++) {
        for (int i = *x0; i < x1; i++) {
            if (top(i, j) != ground) {
                first = i < first ? i : first, last = i > last ? i : last;
            }
        }
    }
    *x0 = first;
    return last >= first ? last - first + 1 : 0;
}

/* One of the two boxes with a number: its words above the number. */
static void coins(int sy, int x, int y, int w, uint32_t field) {
    const uint32_t paper = top(14, sy + 12), green = top(250, 60);
    int from = 24, n = written(&from, 150, sy + 4, 30, paper);
    wide_box(0, 3, sy, 251, 38, 6, 5, 14, sy + 12, x, y, w, 64);
    for (int k = 0; k < 4 * 36; k++) {      /* its corners are round */
        const int i = k / 4 % 6, j = k / 24, at_x = k & 1 ? x + w - 1 - i : x + i, at_y = k & 2 ? y + 63 - j : y + j;
        if (wide_canvas()[at_y * WIDE_W + at_x] == green) {
            wide_dot(at_x, at_y, field);
        }
    }
    ink(from, sy + 4, n, 30, x + (w - n) / 2, y + 4, paper);
    ink(166, sy + 6, 84, 25, x + (w - 84) / 2, y + 35, paper);
}

static void board(int w, int rows) {
    enum { WORDS = 156 };                   /* the column of the Coins */
    const uint32_t band = top(2, 20), green = top(250, 60), field = wide_pixel(1, 255, 189);   /* what is around the board */
    int left = (w - PC_SCREEN_W - WORDS) / 3;
    left = left < 0 ? 0 : left;
    const int column = left + PC_SCREEN_W + (w - left - PC_SCREEN_W - WORDS) / 2, y0 = rows - WIDE_H;
    for (int y = 0; y < HEAD; y++) {
        for (int x = 0; x <= w; x++) {
            wide_dot(x, y, y < 5 ? top(x % 32, y) : top(2, y));
        }
    }
    int name = 0, n = written(&name, PC_SCREEN_W, 8, 32, band);
    int sum = 4, m = written(&sum, 240, 46, 26, green);
    const int gap = (w - n - m) / 3;
    ink(name, 8, n, 32, gap, 8, band);
    ink(sum, 46, m, 27, w - gap - m, 11, green);
    wide_fill(0, HEAD, w + 1, rows - HEAD, field);
    wide_big_part(1, 0, 0, PC_SCREEN_W, WIDE_H, left, y0);
    int over = 60, k = written(&over, 240, 78, 26, green);
    ink(over, 78, k, 27, column + (WORDS - k) / 2, y0 + 8, green);
    coins(109, column, y0 + 46, WORDS, field);
    coins(149, column, y0 + 118, WORDS, field);
}

/* How the game is played: that page, and the text box below it. */
static void lesson(int w, int rows) {
    const int left = (w - PC_SCREEN_W) / 2, y0 = rows - 48;
    for (int y = 0; y < y0; y++) {
        const int from_y = y < WIDE_H ? y : WIDE_H - 1;
        for (int x = 0; x <= w; x++) {
            const int c = (x - left + 320) % 16;            /* the squares above, plain below */
            wide_dot(x, y, top(from_y > 33 ? 0 : c < 4 ? c : 240 + c, from_y));
        }
    }
    wide_fill(0, y0, w + 1, rows - y0, top(1, WIDE_H - 1));
    wide_copy(0, 0, 0, PC_SCREEN_W, WIDE_H, left, 0);
    wide_copy(1, 2, 145, 252, 46, left + 2, y0 + 1);
    wide_corners(left + 2, y0 + 1, 252, 46, top(1, WIDE_H - 1));
    wide_zone(0, 0, w, rows, 20, 150, 200, 36, false);
}

bool pc_wide_flip(float width, PcPicture *out) {
    int rows, w = wide_start_for(width, g_pc_big.flip.lesson ? PC_SCREEN_W : 414, ROWS, &rows);
    if (g_pc_big.flip.lesson) {
        lesson(w, rows);
    } else {
        board(w, rows);
    }
    wide_show(out);
    return true;
}
