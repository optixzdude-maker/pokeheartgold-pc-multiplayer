/* wide_big_dex.c - the Pokedex in one wide picture: what one chooses from at the
 * left, what it says about it at the right, on one sheet of squared paper. */
#include "wide_big.h"

#include "wide_ui.h"

#define N(a) ((int)(sizeof(a) / sizeof(a)[0]))
#define HEAD 17               /* the coloured line above */

static int s_w, s_rows;

typedef enum { TITLE, LIST, AREA, SIZE, FORMS, LEAVE, SEARCH, OTHER } Page;

static int red(uint32_t p) { return (int)(p & 255); }
static int green(uint32_t p) { return (int)(p >> 8 & 255); }
static int blue(uint32_t p) { return (int)(p >> 16 & 255); }

/* Which page the two screens show, told by the colours of its paper: they
 * change together with the pictures, while it is dark in between. */
static Page page_now(void) {
    static Page s_last = OTHER;
    static unsigned s_serial;
    const uint32_t head = wide_pixel(0, 230, 8), side = wide_pixel(0, 20, 100), band = wide_pixel(0, 5, 172);
    const int r = red(head), g = green(head), b = blue(head), light = r > g ? (r > b ? r : b) : (g > b ? g : b);
    if (pc_picture_serial() != s_serial + 1) {
        s_last = OTHER;           /* it was black: maybe it is another one now */
    }
    s_serial = pc_picture_serial();
    if (light < 60) {
        return s_last;
    }
    if (red(side) > 2 * green(side) && red(side) > 2 * blue(side)) {
        s_last = TITLE;
    } else if (r > 2 * g && r > 2 * b) {
        s_last = LIST;
    } else if (r > g + light / 4 && g > b + light / 8) {
        s_last = SIZE;
    } else if (b > g + light / 4 && r > g + light / 8) {
        s_last = FORMS;
    } else if (g > r + light / 4 && g > b + light / 8) {
        s_last = AREA;
    } else if (blue(band) > red(band) + light / 4 && green(band) > red(band) + light / 4) {
        s_last = SEARCH;
    } else if (r == g && g == b && red(wide_pixel(0, 230, 16)) < light / 3) {
        s_last = LEAVE;
    } else {
        s_last = OTHER;
    }
    return s_last;
}

static uint32_t s_white;

/* White or a line of the paper. */
static bool paper(uint32_t p) {
    const int r = red(p), w = red(s_white);
    return p == s_white || (r == green(p) && r == blue(p) && r * 100 > w * 62 && r * 100 < w * 70);
}

static void sheet(int line_x, int line_y) {
    s_white = 0;
    for (int y = 1; y < 192; y += 6) {
        for (int x = 1; x < 256; x += 5) {
            const uint32_t p = wide_pixel(0, x, y);
            s_white = red(p) + green(p) + blue(p) > red(s_white) + green(s_white) + blue(s_white) ? p : s_white;
        }
    }
    const int grey = red(s_white) * 173 / 255;
    for (int y = 0; y < s_rows; y++) {
        for (int x = 0; x < s_w; x++) {
            wide_dot(x, y, (x + 400 - line_x) % 40 == 0 || (y + 400 - line_y) % 40 == 0 ? WIDE_RGB(grey, grey, grey) : s_white);
        }
    }
}

/* The coloured line above, with its shadow on the paper. */
static void head(void) {
    const WidePart columns[] = { { 0, 60, 0 }, { 230, 0, (short)(s_w - 72) }, { 244, 12, 0 } }, rows[] = { { 0, 18, 0 } };
    wide_parts(0, columns, N(columns), rows, 1, 0, 0);
    for (int y = 18; y < 27; y++) {
        const uint32_t p = wide_pixel(0, 251, y);
        for (int x = 0; x < s_w && !paper(p); x++) {
            wide_dot(x, y, p);
        }
    }
}

/* A row of the touch screen's buttons over the whole width: each in the middle
 * of its part, or as wide as that (plain: a column without text in it). */
static void buttons(const short *ends, int n, int sy, int h, int plain) {
    const int y = s_rows - h;
    int x = 0;
    for (int i = 0; i < n; i++) {
        const int from = ends[i], w = ends[i + 1] - from, to = s_w * (ends[i + 1]) / 256, more = to - x - w;
        const int at = plain != 0 ? from + plain : from;
        const WidePart columns[] = { { (short)from, (short)(at - from + 1), 0 }, { (short)at, 0, (short)(more / 2) }, { (short)(at + 1), (short)(w - 2 * (at - from) - 2), 0 },
            { (short)(from + w - 1 - (at - from)), 0, (short)(more - more / 2) }, { (short)(from + w - 1 - (at - from)), (short)(at - from + 1), 0 } };
        const WidePart rows[] = { { (short)sy, (short)h, 0 } };
        if (more >= 0) {
            wide_parts(1, columns, N(columns), rows, 1, x, y);
        }
        wide_zone(x, y, to - x, h, from + 6, sy + 6, w - 12, h - 12, false);
        x = to;
    }
}

static const short k_four[] = { 0, 64, 128, 192, 256 };

/* The cover: the device at the left, the name and the numbers at the right. */
static void title(void) {
    const WidePart all[] = { { 0, 192, 0 }, { 191, 0, 60 } };
    const WidePart device[] = { { 44, 168, 0 } }, name[] = { { 0, 0, 34 }, { 0, 72, 0 } }, tongue[] = { { 56, 144, 0 } };
    const int left = s_w / 2 - 176, right = s_w * 3 / 4 - 82;
    wide_fill(0, 0, s_w, s_rows, wide_pixel(0, 20, 100));
    wide_parts(0, device, 1, all, 2, left, (s_rows - 38 - 192) / 2 > 0 ? (s_rows - 38 - 192) / 2 : 0);
    wide_parts(1, tongue, 1, name, 2, right, 0);
    wide_copy(1, 30, 74, 90, 28, right - 28, 120);
    wide_copy(1, 158, 74, 90, 28, right + 82, 120);
    static const short ends[] = { 0, 64, 192, 256 };
    buttons(ends, 3, 152, 38, 7);
}

static void list(void) {
    const int side = 256, top = HEAD + 14, x = side + 3, w = s_w - side - 5;
    /* the paper goes on behind the list, which moves on it */
    wide_big_part(1, 24, 1, 206, 150, 2, top);
    for (int y = top + 150; y < s_rows - 38; y++) {
        wide_dot(207, y, s_white);
    }
    wide_big_cut(1, 230, 2, 26, 148, 212, top + 1, paper);
    /* what it says about the chosen one */
    wide_big_cut(0, 103, 23, 150, 39, x + (w - 150) / 2, HEAD + 7, paper);
    wide_big_cut(0, 6, 30, 84, 84, x - 1, HEAD + 44, paper);
    wide_big_cut(0, 143, 63, 49, 18, x + 79, HEAD + 47, paper);
    wide_big_cut(0, 192, 63, 49, 18, x + 79, HEAD + 66, paper);
    wide_big_cut(0, 102, 62, 40, 40, x + w - 38, HEAD + 46, paper);
    {
        const WidePart columns[] = { { 143, 5, 0 }, { 155, 18, 0 }, { 192, 57, 0 } }, rows[] = { { 87, 34, 0 } };
        const uint32_t shadow = wide_pixel(0, 251, 110);
        wide_fill(x + 89, HEAD + 91, 80, 34, shadow);
        wide_parts(0, columns, N(columns), rows, 1, x + 85, HEAD + 87);
    }
    const int y = HEAD + 128, h = s_rows - y - 6, tw = w - 2;
    const uint32_t ink = wide_pixel(0, 100, 134);
    wide_fill(x + 4, y + 4, tw, h, wide_pixel(0, 251, 160));
    wide_box(0, 6, 134, 244, 52, 3, 4, 20, 140, x, y, tw, h);
    if (g_pc_big.dex.text[0] != 0xFFFF && !paper(ink)) {
        const int grey = red(s_white) * 173 / 255;
        wide_lines(x + 7, y + 3, tw - 12, (h - 4) / 16, g_pc_big.dex.text, ink, WIDE_RGB(grey, grey, grey));
    }
    for (int j = 0; j < 38; j++) {       /* its buttons, below the list only */
        wide_copy(1, 0, 152 + j, side, 1, 0, s_rows - 38 + j);
    }
    wide_zone(0, s_rows - 38, side, 38, 0, 152, side, 38, true);
    wide_fill(side, s_rows - 38, 2, 38, wide_pixel(1, 100, 152));
}

static void area(void) {
    const int right = s_w - 190, middle = 76 + (right - 76 - 178) / 2;
    /* the map, and which one it is */
    wide_big_cut(0, 66, 23, 190, 165, right, HEAD + 25, paper);
    wide_big_cut(1, 86, 5, 170, 25, s_w - 170, HEAD + 2, paper);
    /* the Pokemon and the time of day */
    wide_big_cut(0, 1, 101, 69, 44, 1, HEAD + 8, paper);
    wide_big_cut(1, 0, 23, 74, 137, 0, HEAD + 54, paper);
    /* the places */
    wide_copy(0, 2, 19, 68, 23, middle + 40, HEAD + 10);
    wide_big_cut(1, 78, 36, 178, 125, middle, HEAD + 46, paper);
    buttons(k_four, 4, 163, 27, 0);
}

static void size(void) {
    const int half = s_w / 2, x = (half - 213) / 2 > 0 ? (half - 213) / 2 : 0, y = HEAD + (s_rows - HEAD - 27 - 170) / 2;
    for (int i = 0; i < 2; i++) {        /* the values, with less between them */
        const WidePart columns[] = { { 11, 6, 0 }, { 22, 40, 0 }, { 67, 57, 0 }, { 124, 8, 0 }, { 142, 40, 0 }, { 182, 53, 0 }, { 237, 12, 0 } };
        const WidePart rows[] = { { (short)(i ? 134 : 166), 24, 0 } };
        wide_parts(i, columns, N(columns), rows, 1, i * half + x, y + 145);
    }
    {
        const WidePart columns[] = { { 23, 6, 0 }, { 30, 88, 0 }, { 138, 88, 0 }, { 228, 6, 0 } }, rows[] = { { 67, 90, 0 } };
        wide_fill(x + 12 + 4, y + 50, 188, 90, wide_pixel(0, 236, 110));
        wide_parts(0, columns, N(columns), rows, 1, x + 12, y + 46);
    }
    wide_big_cut(0, 28, 21, 78, 25, x + 20, y - 4, paper);
    wide_big_cut(0, 156, 21, 74, 25, x + 116, y - 4, paper);
    wide_copy(0, 70, 46, 116, 21, x + 48, y + 25);
    wide_big_cut(1, 68, 4, 124, 28, half + x + 42, y + 12, paper);
    wide_big_cut(1, 26, 32, 206, 92, half + x + 2, y + 45, paper);
    wide_fill(half, HEAD + 14, 1, s_rows - HEAD - 27 - 28, wide_pixel(0, 100, 0));
    buttons(k_four, 4, 163, 27, 0);
}

static void forms(void) {
    const int left = 226, w = s_w - left, y = HEAD + (s_rows - HEAD - 27 - 150) / 2;
    wide_big_cut(1, 29, 4, 226, 124, 4, y + 14, paper);
    const WidePart columns[] = { { 15, 18, 0 }, { 44, 60, 0 }, { 138, 82, 0 }, { 223, 22, 0 } }, rows[] = { { 38, 24, 0 } };
    wide_parts(0, columns, N(columns), rows, 1, left + (w - 182) / 2, y);
    wide_big_cut(0, 18, 71, 96, 100, left + w / 2 - 98, y + 36, paper);
    wide_big_cut(0, 146, 71, 96, 100, left + w / 2 + 2, y + 36, paper);
    buttons(k_four, 4, 163, 27, 0);
}

static void leave(void) {
    wide_big_cut(1, 38, 60, 184, 56, (s_w - 180) / 2, (s_rows - 60) / 2, paper);
    buttons(k_four, 4, 163, 27, 0);
}

static void search(void) {
    const WidePart band[] = { { 0, 20, 0 }, { 20, 0, (short)((s_w - 256) / 2) }, { 20, 216, 0 }, { 235, 0, (short)(s_w - 256 - (s_w - 256) / 2) }, { 236, 20, 0 } };
    const WidePart rows[] = { { 152, 40, 0 } };
    const uint32_t start = wide_pixel(1, 1, 14);
    wide_parts(0, band, N(band), rows, 1, 0, 0);
    if (!paper(start)) {      /* the list of what to look for: its lines begin at the edge */
        const WidePart order[] = { { 0, 230, 0 }, { 250, 0, (short)(s_w - 230) } }, line[] = { { 4, 22, 0 } };
        wide_parts(1, order, 2, line, 1, 0, 43);
        wide_zone(0, 43, 230, 22, 0, 4, 230, 22, true);
        wide_big_cut(1, 0, 26, 190, 70, 0, 67, paper);
        wide_big_cut(1, 0, 96, 256, 62, 0, 137, paper);
        wide_big_cut(1, 192, 26, 64, 70, s_w - 64, 67, paper);
        wide_big_cut(0, 94, 46, 68, 68, 256 + (s_w - 64 - 256 - 68) / 2, 100, paper);
    } else {
        wide_big_cut(1, 0, 3, 256, 155, (s_w - 256) / 2, 42, paper);
    }
    const WidePart foot[] = { { 0, 82, 0 }, { 82, 0, (short)((s_w - 256) / 2) }, { 82, 92, 0 }, { 174, 0, (short)(s_w - 256 - (s_w - 256) / 2) }, { 174, 82, 0 } };
    const WidePart low[] = { { 160, 32, 0 } };
    const int y = s_rows - 32;
    wide_parts(1, foot, N(foot), low, 1, 0, y);
    wide_zone(0, y, 82, 32, 0, 160, 82, 32, true);
    wide_zone((s_w - 92) / 2, y, 92, 32, 82, 160, 92, 32, true);
    wide_zone(s_w - 82, y, 82, 32, 174, 160, 82, 32, true);
}

bool pc_wide_dex(float width, PcPicture *out) {
    static bool s_drawn;
    const int state = g_pc_big.dex.state;
    if (s_drawn && (state == 8 || state == 9 || state == 10 || state == 12 || state == 17 || state == 20)) {
        pc_picture_wait(60);      /* the cover slides away or over it: not made for this picture */
        return false;
    }
    const Page page = page_now();
    if (page == OTHER) {
        s_drawn = false;
        pc_picture_wait(20);
        return false;
    }
    s_w = wide_start_for(width, 427, 240, &s_rows);
    if (page != TITLE) {
        sheet(page == LIST ? 5 : 27, 4);
    }
    if (page != TITLE && page != SEARCH) {
        head();
    }
    switch (page) {
    case TITLE:
        title();
        break;
    case LIST:
        list();
        break;
    case AREA:
        area();
        break;
    case SIZE:
        size();
        break;
    case FORMS:
        forms();
        break;
    case SEARCH:
        search();
        break;
    default:
        leave();
        break;
    }
    wide_show(out);
    s_drawn = true;
    return true;
}
