/* wide_apricorn.c - the Apricorn box in the one wide picture, with what is said
 * about the chosen one at its right, and the Pokemon that drinks Aprijuice. */
#include "wide_big.h"

#include "wide_menu_parts.h"

/* The stripes of both screens: the same 32 x 16 pixels everywhere. */
static void stripes(int x0, int x1, int y0, int y1) {
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            wide_dot(x, y, wide_pixel(0, x % 32, y % 16));
        }
    }
}

static void box(float width, PcPicture *out) {
    enum { AT = 249 };                      /* the line above the box ends before it */
    int rows, w = wide_start_for(width, 340, WIDE_H, &rows);
    w += w < WIDE_W;                        /* what is left of a pixel */
    int wide = w - AT - 4;
    wide = wide > 160 ? 160 : wide;
    wide_big_part(1, 0, 0, PC_SCREEN_W, WIDE_H, 0, 0);
    stripes(PC_SCREEN_W, w, 0, WIDE_H);
    stripes(0, w, WIDE_H, rows);
    stripes(240, PC_SCREEN_W, 188, WIDE_H);         /* one is missing in that corner */
    /* the frame at the lower edge of the top screen, narrower and higher */
    const int lines = wide < 110 ? 8 : 6;
    const int high = 12 + 16 * lines;
    wide_box(0, 11, 131, 234, 57, 4, 6, 230, 160, AT, 3, wide, high);
    static const char cut[] = { 3, 1, 1 };
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < cut[j]; i++) {  /* its round corners */
            const int at[4][2] = { { AT + i, 3 + j }, { AT + wide - 1 - i, 3 + j }, { AT + i, 2 + high - j }, { AT + wide - 1 - i, 2 + high - j } };
            for (int k = 0; k < 4; k++) {
                wide_dot(at[k][0], at[k][1], wide_pixel(0, at[k][0] % 32, at[k][1] % 16));
            }
        }
    }
    /* its name in a line of its own, then the words */
    const uint16_t *text = g_pc_big.apricorn.text;
    uint16_t name[48];
    int n = 0;
    while (n < 47 && text[n] != 0xFFFF && text[n] != 0xE000) {
        name[n] = text[n], n++;
    }
    name[n] = 0xFFFF;
    wide_text(AT + 7, 8, name, wide - 12, WIDE_INK, WIDE_SHADOW);
    if (text[n] == 0xE000) {
        wide_lines(AT + 7, 24, wide - 12, lines - 1, text + n + 1, WIDE_INK, WIDE_SHADOW);
    }
    wide_show(out);
}

/* The page of the stars as it is; that of the Pokemon is wider, with the picture
 * in its middle. The Pokemon itself is 3D: a piece of the screen over it. */
static void juice(float width, PcPicture *out) {
    enum { PAGE = 153, PLATE = 156, EDGE = 245 };
    const int w = wide_edge(width), more = w - PC_SCREEN_W;
    const WidePart line[] = { { 0, 150, 0 }, { 150, 0, (short)more }, { 150, 106, 0 } }, first[] = { { 0, 31, 0 } };
    const WidePart name[] = { { 0, PLATE, 0 }, { 153, 0, (short)more }, { PLATE, 100, 0 } }, second[] = { { 31, 32, 0 } };
    const WidePart page[] = { { 0, PAGE, 0 }, { 153, 0, (short)(EDGE - PAGE + more) }, { EDGE, 11, 0 } }, rest[] = { { 63, 129, 0 } };
    wide_start(width);
    wide_parts(1, line, 3, first, 1, 0, 0);
    wide_parts(1, name, 3, second, 1, 0, 31);
    wide_parts(1, page, 3, rest, 1, 0, 63);
    wide_zone(0, 0, w, WIDE_H, 0, 0, PC_SCREEN_W, WIDE_H, true);
    wide_show(out);
    wide_screen(out, 1, PAGE, 64, EDGE - PAGE, 128, PAGE + more / 2, 64);
}

bool pc_wide_apricorn(int page, float width, PcPicture *out) {
    if (page == 1) {
        box(width, out);
    } else if (page == 2) {
        juice(width, out);
    } else {                                /* between two of them it is dark */
        wide_start(width);
        wide_fill(0, 0, wide_edge(width), WIDE_H, WIDE_RGB(0, 0, 0));
        wide_show(out);
    }
    return true;
}
