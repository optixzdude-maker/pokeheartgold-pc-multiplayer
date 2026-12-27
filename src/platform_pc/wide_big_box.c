/* wide_big_box.c - the storage system in one wide picture: the box with all that
 * opens over it as on the touch screen, and at its left a card with what the top
 * screen tells about the Pokemon. */
#include "wide_big.h"

#include "wide_ui.h"

#define CARD_W 124

static bool blue(uint32_t p) {
    return (int)(p >> 16 & 255) > (int)(p & 255) + 50;
}

/* The striped blue of both screens, over the whole width. */
static void behind(int w, int rows) {
    for (int x = 0; x < w; x++) {
        int from = x < 128 ? x : x >= w - 128 ? 256 - (w - x) : 128;
        wide_fill(x, 0, 1, rows, wide_pixel(0, from, 33));
    }
}

/* The frame of the card, closed at its left as at its right. */
static void frame(int x, int y, int w, int h, bool hidden) {
    for (int j = 0; j < h; j++) {
        /* its lower edge, or the upper one when something is over that */
        const int from_y = j < 5 ? 36 + j : j < h - 5 ? 60 : hidden ? 36 + (h - 1 - j) : 189 - (h - j);
        for (int i = 0; i < w; i++) {
            const int edge = i < 4 ? i : i >= w - 4 ? w - 1 - i : 4;
            const uint32_t p = wide_pixel(0, 215 - edge, from_y);
            if (!blue(p)) {
                wide_dot(x + i, y + j, p);
            }
        }
    }
}

/* What the top screen tells, in a column. */
static void card(int x, int y) {
    const uint32_t line = wide_pixel(0, 100, 37), grey = wide_pixel(0, 100, 5), paper = wide_pixel(0, 90, 8);
    const bool item = !blue(wide_pixel(0, 250, 180)), moves = !item && !blue(wide_pixel(0, 250, 150));
    frame(x, y, CARD_W, 188, item);
    x += 5, y += 5;
    const int w = CARD_W - 10;
    wide_copy(0, 9, 41, 36, 14, x, y);                  /* the number and the types */
    wide_copy(0, 143, 41, 68, 14, x + w - 68, y);
    wide_copy(0, 62, 41, 76, 14, x + 2, y + 15);        /* its name */
    if (moves) {
        const WidePart columns[] = { { 162, 94, 0 }, { 250, 0, 10 } }, rows[] = { { 99, 74, 0 } };
        wide_parts(0, columns, 2, rows, 1, x + 4, y + 33);
        wide_fill(x + 4 + 104, y + 34, 2, 72, line);
        wide_fill(x + 4 + 102, y + 36, 2, 68, grey);
    } else {
        wide_copy(0, 98, 56, 80, 88, x, y + 28);
        wide_copy(0, 116, 144, 28, 8, x + w - 30, y + 91);
        wide_copy(0, 144, 144, 27, 8, x + w - 30, y + 99);
    }
    wide_copy(0, 5, 55, 75, 16, x, y + 112);            /* the name it was given, the level */
    wide_copy(0, 36, 71, 44, 16, x + 73, y + 112);
    if (item) {      /* the page of the item it holds goes over the rest */
        wide_fill(x - 1, y + 30, w + 2, 148, paper);
        wide_fill(x - 1, y + 30, w + 2, 2, grey);
        wide_copy(0, 6, 145, 25, 31, x, y + 36);
        wide_copy(0, 8, 128, w - 28, 14, x + 28, y + 43);
        wide_lines(x + 2, y + 72, w - 3, 6, g_pc_big.box.text, line, grey);
        return;
    }
    for (int i = 0; i < 3; i++) {
        const int sy = 87 + 32 * i;
        wide_copy(0, 5, sy, 46, 16, x, y + 129 + 17 * i);
        wide_copy(0, 6, sy + 16, w - 47, 16, x + 47, y + 129 + 17 * i);
    }
}

bool pc_wide_box(float width, PcPicture *out) {
    int rows, w = wide_start_for(width, 256 + CARD_W + 8, 221, &rows);
    const int y = 29 + (rows - 221) / 2, x = w - 256;
    behind(w, rows);
    card((x - CARD_W) / 2 > 4 ? (x - CARD_W) / 2 : 3, y + 1);
    /* the touch screen; of its upper edge only what opens there */
    wide_big_part(1, 0, 7, 256, 185, x, y + 7);
    if (!blue(wide_pixel(1, 100, 3))) {
        wide_big_part(1, 0, 0, 256, 7, x, y);
    }
    for (int j = 8; j < 165; j++) {      /* the box ends at the left */
        if (!blue(wide_pixel(1, 1, j))) {
            wide_fill(x - 2, y + j, 2, 1, wide_pixel(0, 100, 37));
        }
    }
    /* what is being done */
    const WidePart columns[] = { { 0, 200, 0 }, { 200, 0, (short)(w - 256) }, { 200, 56, 0 } }, title[] = { { 2, 26, 0 } };
    wide_parts(0, columns, 3, title, 1, 0, 1);
    wide_show(out);
    return true;
}
