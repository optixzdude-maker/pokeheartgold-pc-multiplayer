/* wide_big_gear.c - the Pokegear in one wide picture: the clock and what belongs
 * to the page at the left, the page itself at the right, its buttons below over
 * the whole width; and the map one flies with. */
#include "wide_big.h"

#include "wide_ui.h"

#define N(a) ((int)(sizeof(a) / sizeof(a)[0]))
#define BAR  34               /* the row with the buttons */

enum { MAP = 1, PHONE, RADIO };

/* Text as the page's own: white (or what it has instead) with a dark shadow,
 * getting dark with the screen. */
static int lines(int x, int y, int w, int most, const uint16_t *text, uint32_t white, int ink, int shadow) {
    const int light = white & 255;
    const int a = ink * light / 255, b = shadow * light / 255;
    if (text[0] == 0xFFFF || light < 8) {
        return 0;
    }
    return wide_lines(x, y, w, most, text, WIDE_RGB(a, a, a), WIDE_RGB(b, b, b));
}

/* The window of the top screen that begins at sy has something written above. */
static bool written(int sy) {
    for (int y = sy + 7; y < sy + 23; y++) {
        for (int x = 32; x < 120; x++) {
            if (wide_pixel(0, x, y) != wide_pixel(0, 240, y)) {
                return true;
            }
        }
    }
    return false;
}

/* The top screen has the window about the place on the map: its white fields
 * for the marks are in all the designs at the same place. */
static bool window_there(void) {
    const uint32_t field = wide_pixel(0, 48, 162);
    return field == wide_pixel(0, 121, 162) && field == wide_pixel(0, 152, 162) && field == wide_pixel(0, 224, 162) && field == wide_pixel(0, 48, 183)
        && field == wide_pixel(0, 224, 183) && field != wide_pixel(0, 48, 165) && field != wide_pixel(0, 126, 146);
}

/* Which row of the clock's picture to show at y, where a window hides it from
 * row `seen` on: a round figure goes on down to its middle and is closed below
 * as it is above. */
static int row_of(int y, int seen) {
    const int widest = 108;
    bool figure = false;
    if (seen == 192 || (y < seen && y < widest)) {
        return y < 192 ? y : 191;
    }
    for (int x = 76; x < 118 && seen > widest; x++) {
        figure = figure || wide_pixel(0, x, widest) != wide_pixel(0, 76, widest);
    }
    if (!figure) {
        return y < seen ? y : seen - 1;
    }
    const int turned = 2 * 129 - y;
    return y < 150 ? widest : turned >= 64 ? turned : 10;
}

/* The window about it, narrower: its head, what is between the text there, and
 * the left edge at both sides, for in some designs the head ends before the right. */
static void frame(int x, int y, int w, int h) {
    for (int j = 0; j < h; j++) {
        const int from_y = j < 21 ? 64 + j : j < h - 5 ? 114 : 190 - (h - j);
        for (int i = 0; i < w; i++) {
            const int edge = i < w - 1 - i ? i : w - 1 - i;
            wide_dot(x + i, y + j, wide_pixel(0, edge < 5 ? 2 + edge : j < 21 ? 100 : 120, from_y));
        }
    }
}

/* What the window tells: its name, its picture, what is said about it. */
static void place(int x, int y, int w, int line_y, int h, int ink, int shadow) {
    const uint32_t white = wide_pixel(0, 48, 162);
    wide_copy(0, 9, 68, 70, 15, x, y - 4);
    if (g_pc_big.gear.name[0] != 0xFFFF && (white & 255) >= 8) {   /* closer together when it is long */
        const int light = white & 255, a = ink * light / 255, b = shadow * light / 255;
        wide_text(x, y + 25, g_pc_big.gear.name, w - 55, WIDE_RGB(a, a, a), WIDE_RGB(b, b, b));
    }
    for (int i = 0; i < w - 56; i++) {
        wide_dot(x + i, y + 43, wide_pixel(0, 10 + i, line_y));
    }
    if (wide_pixel(0, 200, 88) != wide_pixel(0, 180, 114)) {
        wide_copy(0, 193, 88, 52, 52, x + w - 52, y + 15);
    }
    lines(x, y + 69, w - 2, (h - 69) / 16, g_pc_big.gear.text, white, ink, shadow);
}

static void bar(int w, int y) {
    /* the config, the three pages, the way back: each in the middle of its part */
    static const short ends[] = { 0, 56, 104, 152, 202, 256 };
    const WidePart rows[] = { { 158, BAR, 0 } };
    int x = 0;
    if (wide_pixel(1, 213, 174) == wide_pixel(1, 207, 174)) {   /* a question instead, or what ends a call */
        const WidePart columns[] = { { 0, 6, 0 }, { 6, 0, (short)(w - 256) }, { 6, 250, 0 } };
        wide_parts(1, columns, N(columns), rows, 1, 0, y);
        wide_zone(w - 256, y, 256, BAR, 0, 158, 256, BAR, true);
        return;
    }
    for (int i = 0; i < 5; i++) {
        const int from = ends[i], own = ends[i + 1] - from, to = w * (i + 1) / 5, more = to - x - own;
        const int before = i == 0 ? 0 : i == 4 ? more : more / 2;
        const int left = i == 0 ? 6 : 0, right = i == 4 ? 4 : 0;
        const WidePart columns[] = { { (short)from, (short)left, 0 }, { (short)(from + left), 0, (short)before }, { (short)(from + left), (short)(own - left - right), 0 },
            { (short)(from + own - right - 1), 0, (short)(more - before) }, { (short)(from + own - right), (short)right, 0 } };
        wide_parts(1, columns, N(columns), rows, 1, x, y);
        wide_zone(i == 4 ? x + before : x, y, i == 4 ? own : i == 0 ? own : to - x, BAR, from + 14, 166, own - 24, 18, false);
        x = to;
    }
}

bool pc_wide_gear(int page, float width, PcPicture *out) {
    if (g_pc_big.gear.moving) {
        pc_picture_wait(90);
        return false;
    }
    int rows, w = wide_start_for(width, 409, 230, &rows);
    const bool marking = page == MAP && !window_there();   /* the marks of a place are being changed */
    const int x = w - 256, left = x - 2, most = marking || page == 0 ? 149 : 158;   /* below that these two are black */
    const int sx = 128 + 4 - left / 2 > 0 ? 128 + 4 - left / 2 : 0;   /* the clock is a little right of the middle */
    const int foot = rows - (marking ? 0 : BAR);
    /* the page; above and below it goes on as at its edges */
    int y = foot - most;
    y = page == MAP && !marking ? 0 : page == RADIO ? y : page == PHONE ? y : y / 2;
    y = y < 0 ? 0 : y;
    const WidePart columns[] = { { 0, 256, 0 } };
    const WidePart all[] = { { 1, 0, (short)y }, { 0, (short)most, 0 }, { (short)(most == 149 ? 148 : most - 3), 0, (short)(foot - y - most) } };
    wide_parts(1, columns, 1, y > 0 ? all : all + 1, (y > 0) + 1 + (foot > y + most), x, 0);
    if (page == PHONE && y > 0) {    /* but the cursor's corners at the first line do not */
        const WidePart plain[] = { { 0, 8, 0 }, { 40, 0, 229 }, { 237, 19, 0 } };
        wide_parts(1, plain, N(plain), all, 1, x, 0);
    }
    wide_zone(x, y, 256, most, 0, 0, 256, most, true);
    /* the clock on its picture, as far as the page's window lets one see it */
    const int seen = page == MAP && !marking ? 63 : page == PHONE || page == RADIO ? 113 : 192;
    for (int j = 0; j < foot; j++) {
        for (int i = 0; i < left; i++) {   /* on a very wide picture its edges go on */
            const int at = left > 256 ? i - (left - 256) / 2 : sx + i;
            wide_dot(i, j, wide_pixel(0, at < 0 ? 0 : at > 255 ? 255 : at, row_of(j, seen)));
        }
    }
    wide_fill(left, 0, 2, foot, wide_pixel(1, 200, 158));
    if (page == MAP && !marking) {
        const int top = 64;
        frame(2, top, left - 4, foot - top - 3);
        place(9, top + 8, left - 18, 111, foot - top - 13, 255, 66);
        /* the marks of the place, below the map */
        wide_copy(0, 20, 144, 212, 43, x + 18, foot - 45);
    } else if (page == PHONE) {
        if (written(120)) {          /* a call: over the list, which is dark then */
            wide_copy(0, 2, 120, 252, 70, x + 2, 2);
        }
    } else if (page == RADIO) {
        wide_fill(x, 0, 256, 71, wide_pixel(1, 3, 40));
        wide_copy(0, 2, 120, 252, 70, x + 2, 1);
        wide_fill(0, 122, left, 1, wide_pixel(1, 200, 27));
        for (int j = 0; j < 20; j++) {
            wide_copy(1, 30, 7 + j, left, 1, 0, 123 + j);
        }
        wide_fill(0, 143, left, 1, wide_pixel(1, 200, 27));
    }
    if (!marking) {
        bar(w, foot);
    }
    wide_show(out);
    return true;
}

/* The map on a wall: one folder over the whole width, with its tab and the name
 * of the place from the top screen above the map. */
static void wall_map(float width, PcPicture *out) {
    enum { TAB = 145, HEAD = 192 - TAB, FOOT = 160 };
    int rows, w = wide_start_for(width, 256, HEAD + 192, &rows);
    w += w < WIDE_W;                        /* what is left of a pixel */
    const int more = w - 256, half = more / 2, body = rows - HEAD - 192;
    for (int y = 0; y < HEAD; y++) {        /* the dashes below the name go on: every 8 pixels */
        for (int x = 0; x < w; x++) {
            wide_dot(x, y, wide_pixel(0, x < 200 ? x : x < w - 40 ? 184 + (x - 184) % 16 : 256 - (w - x), TAB + y));
        }
    }
    const WidePart columns[] = { { 0, 12, 0 }, { 12, 0, (short)half }, { 12, 232, 0 }, { 244, 0, (short)(more - half) }, { 244, 12, 0 } };
    const WidePart map[] = { { 0, 2, 0 }, { 2, 0, (short)body }, { 2, FOOT - 2, 0 } };
    wide_parts(1, columns, N(columns), map, N(map), 0, HEAD);
    const WidePart foot[] = { { 0, 150, 0 }, { 150, 0, (short)more }, { 150, 106, 0 } }, low[] = { { FOOT, 192 - FOOT, 0 } };
    wide_parts(1, foot, N(foot), low, 1, 0, rows - 192 + FOOT);
    wide_zone(half, HEAD + body, 256, FOOT, 0, 0, 256, FOOT, true);
    wide_zone(w - 64, rows - 192 + FOOT, 64, 192 - FOOT, 192, FOOT, 64, 192 - FOOT, true);
    wide_show(out);
}

bool pc_wide_fly_map(float width, PcPicture *out) {
    if (g_pc_big.gear.wall) {
        wall_map(width, out);
        return true;
    }
    int rows, w = wide_start_for(width, 384, 216, &rows);
    const int foot = rows - 32, map = w - 208, left = map - 6;
    const uint32_t line = wide_pixel(0, 60, 64);
    for (int y = 0; y < foot; y++) {     /* the paper of the folder, darker around it */
        wide_fill(0, y, w, 1, wide_pixel(0, 1, 100));
    }
    wide_fill(4, 22, w - 8, foot - 26, wide_pixel(0, 180, 95));
    /* the tab of the folder: beside it what was above */
    for (int y = 0; y < 21; y++) {
        wide_copy(0, 0, 64 + y, 141, 1, 0, y);
        wide_fill(141, y, w - 141, 1, wide_pixel(0, 250, 64 + y));
    }
    wide_fill(141, 19, w - 141, 1, line);
    wide_copy(0, 9, 68, 70, 15, 10, 4);
    wide_copy(0, 23, 89, 105, 15, 12, 25);
    for (int i = 0; i < left - 12; i++) {
        wide_dot(8 + i, 42, wide_pixel(0, 10 + i % 150, 105));
    }
    lines(10, 45, left - 14, 3, g_pc_big.gear.text, wide_pixel(0, 25, 155), 231, 132);
    if (wide_pixel(0, 200, 88) != wide_pixel(0, 180, 95)) {
        wide_copy(0, 193, 88, 52, 52, 8, foot - 76);
    }
    for (int i = 0; i < 4; i++) {
        wide_copy(0, i & 1 ? 126 : 22, i & 2 ? 166 : 145, 104, 20, 62, foot - 88 + 21 * i);
    }
    /* the map, and below what to do */
    wide_big_part(1, 27, 3, 202, 154, map, 21 + (foot - 21 - 154) / 2);
    const WidePart columns[] = { { 0, 150, 0 }, { 150, 0, (short)(w - 256) }, { 150, 106, 0 } }, low[] = { { 160, 32, 0 } };
    wide_parts(1, columns, N(columns), low, 1, 0, foot);
    wide_zone(w - 62, foot, 62, 32, 194, 160, 62, 32, true);
    wide_show(out);
    return true;
}
