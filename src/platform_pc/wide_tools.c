/* wide_tools.c - the photo album and the viewfinder, the card's signature, and
 * what the touch screen shows over the world: number pad and link screens. */
#include "wide_big.h"

#include "wide_menu_parts.h"
#include "wide_ui.h"

#define CARD_W 222
#define CARD_H 132

/* What is known of the photo at the left, the open album at the right. */
bool pc_wide_album(float width, PcPicture *out) {
    int rows;
    wide_start_for(width, CARD_W + PC_SCREEN_W, 250, &rows);
    const int w = wide_edge(width * (float)rows / WIDE_H), y = rows - PC_SCREEN_H - 4 > 62 ? 62 : rows - PC_SCREEN_H - 4;
    const int gap = (w - CARD_W - PC_SCREEN_W) / 3, x = gap, card = y + (PC_SCREEN_H - CARD_H) / 2;
    for (int j = 0; j < rows; j++) {        /* the green beside the album goes on */
        wide_fill(0, j, w, 1, wide_pixel(1, 0, j < y ? 0 : j - y > PC_SCREEN_H - 1 ? PC_SCREEN_H - 1 : j - y));
    }
    /* the card is less wide: its lines begin at the left, the picture of the photo stays in the middle */
    wide_copy(0, 0, 60, 8, CARD_H, x, card);
    wide_copy(0, 8, 60, CARD_W - 16, CARD_H, x + 8, card);
    wide_copy(0, PC_SCREEN_W - 8, 60, 8, CARD_H, x + CARD_W - 8, card);
    wide_fill(x + 90, card + 5, 80, 50, wide_pixel(0, 40, 90));
    wide_copy(0, 104, 65, 48, 50, x + (CARD_W - 48) / 2, card + 5);
    wide_big_part(1, 0, 0, PC_SCREEN_W, PC_SCREEN_H, w - PC_SCREEN_W - gap, y);
    wide_show(out);
    return true;
}

/* The place for the autograph on the yellow of its screen. */
bool pc_wide_signature(float width, PcPicture *out) {
    static bool s_there;
    const uint32_t paper = wide_pixel(1, 1, 60);
    const int r = paper & 255, g = paper >> 8 & 255, b = paper >> 16 & 255;
    if (g > 60) {
        s_there = r > b + b / 4 && g > b + b / 4;
    }
    if (!s_there) {
        return false;
    }
    wide_start(width);
    const int w = wide_edge(width), x = (w - PC_SCREEN_W) / 2;
    for (int j = 0; j < PC_SCREEN_H; j++) {
        wide_fill(0, j, w, 1, wide_pixel(1, 1, j < 48 ? j % 8 + 56 : j));    /* a message is over the upper lines */
    }
    wide_big_part(1, 0, 0, PC_SCREEN_W, PC_SCREEN_H, x, 0);
    wide_show(out);
    return true;
}

/* The corners of the picture that is taken, at the edges of what is seen: as dark
 * as the cross in the middle, which the game draws, for both are faded in. */
void pc_wide_viewfinder(float width, PcPicture *out) {
    const int w = wide_edge(width), right = w - 14, bottom = PC_SCREEN_H - 14;
    const uint32_t ink = wide_pixel(0, 128, 84);
    const int r = ink & 255, g = ink >> 8 & 255, b = ink >> 16 & 255;
    if (r != g || g != b || r > 48) {
        return;                          /* it is not there */
    }
    wide_start(width);
    for (int i = 0; i < 4; i++) {
        const int x = i & 1 ? right - 16 : 14, y = i & 2 ? bottom - 2 : 14;
        wide_fill(x, y, 16, 2, ink | 0xFF000000u);
        wide_fill(i & 1 ? right - 2 : 14, i & 2 ? bottom - 16 : 14, 2, 16, ink | 0xFF000000u);
    }
    wide_show(out);
}

/* Over the text box: the number and the keys, at their left the three buttons. */
void pc_wide_number(float width, PcPicture *out) {
    static const short part[][2] = { { 2, 42 }, { 46, 6 }, { 58, 42 }, { 106, 42 }, { 153, 7 } };
    const int x = wide_edge(width) - PC_SCREEN_W - 2;
    int y = 2;
    wide_start(width);
    for (int i = 0; i < 5; i++) {
        wide_big_part(1, 0, part[i][0], PC_SCREEN_W, part[i][1], x, y);
        y += part[i][1];
    }
    wide_round(x, 2, PC_SCREEN_W, y - 2);
    for (int i = 0; i < 3; i++) {
        wide_big_part(1, 2 + 88 * i, 162, 76, 28, x - 80, 44 + 33 * i);
        wide_round(x - 80, 44 + 33 * i, 76, 28);
    }
    wide_show(out);
}

/* A photo of the album fills the picture: the arrows are at its edges, and what
 * is known of it is in two columns below. */
void pc_wide_photo(float width, PcPicture *out) {
    wide_start(width);
    const int w = wide_edge(width), exit = w - 64, y = 154, wide = exit - 8, second = 8 + 88 + (wide - 270) / 2;
    const uint32_t paper = wide_pixel(1, 20, 30), edge = wide_pixel(1, 2, 60), inner = wide_pixel(1, 4, 60);
    for (int i = 0; i < 2; i++) {
        const int sx = i ? 160 : 80, x = i ? w - 20 : 4;
        for (int b = 24; b < 56; b++) {
            for (int a = 0; a < 16; a++) {
                const uint32_t p = wide_pixel(1, sx + a, b);
                if (p != paper) {
                    wide_dot(x + a, 56 + b, p);
                }
            }
        }
        wide_zone(x, 80, 16, 32, sx, 24, 16, 32, false);
    }
    wide_fill(2, y, wide, 37, edge);
    wide_fill(4, y + 2, wide - 4, 33, inner);
    wide_fill(5, y + 3, wide - 6, 31, paper);
    wide_copy(1, 7, 65, 86, 14, 8, y + 4);
    wide_copy(1, 7, 112, 86, 15, 8, y + 18);
    wide_copy(1, 7, 81, 172, 14, second, y + 4);
    wide_copy(1, 7, 97, 172, 14, second, y + 19);
    wide_round(2, y, wide, 37);
    wide_big_part(1, 194, 164, 60, 24, exit, y + 7);
    wide_round(exit, y + 7, 60, 24);
    wide_show(out);
}

/* The other tools of the touch screen, dot for dot at the right. */
void pc_wide_tool(float width, PcPicture *out) {
    const int x = wide_edge(width) - PC_SCREEN_W;
    wide_start(width);
    wide_big_part(1, 0, 0, PC_SCREEN_W, PC_SCREEN_H, x, 0);
    wide_show(out);
}
