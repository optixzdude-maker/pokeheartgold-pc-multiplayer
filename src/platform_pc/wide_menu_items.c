/*
 * wide_menu_items.c - the bag and the shop over the whole wide picture: the
 * pockets or the money above, two rows of three items, what one can do below
 * them in one row, and what the item is in a text box at the bottom, which is
 * on the other screen of the DS.
 */
#include <string.h>

#include "wide_menu_parts.h"

#define SLOT_W   124          /* on the touch screen: at 2 + 128 * column, 37 + 40 * row */
#define SLOT_H   38
#define TOP      37           /* here: of the first row */
#define BAR      115          /* of the row with the choices, 26 high */
#define BELOW    141          /* the text box, as on the top screen */

static int      s_w;
static uint32_t s_ink, s_shadow;

static bool same(int x, int y, int x2, int y2) {
    return wide_pixel(1, x, y) == wide_pixel(1, x2, y2);
}

/* The last column of x..x + w - 1 with something on the plate in these rows, or -1. */
static int last_of(int x, int w, int plain, int y, int h) {
    for (int i = x + w - 1; i >= x; i--) {
        for (int j = y; j < y + h; j++) {
            if (!same(i, j, plain, j)) {
                return i;
            }
        }
    }
    return -1;
}

static int first_of(int x, int w, int plain, int y, int h) {
    for (int i = x; i < x + w; i++) {
        for (int j = y; j < y + h; j++) {
            if (!same(i, j, plain, j)) {
                return i;
            }
        }
    }
    return -1;
}

/* One item, w wide: without the last columns of the plate, and what stood there
 * further to the left. */
static void slot(int i, int x, int y, int w) {
    const int sx = 2 + 128 * (i & 1), sy = 37 + 40 * (i / 2), plain = sx + SLOT_W - 8, end = 12, room = w - 30 - 5;
    const WidePart columns[] = { { (short)sx, (short)(w - end), 0 }, { (short)(sx + SLOT_W - end), (short)end, 0 } };
    const WidePart rows[] = { { (short)sy, SLOT_H, 0 } };
    wide_parts(1, columns, WIDE_N(columns), rows, 1, x, y);
    if (w >= SLOT_W || g_pc_item_menu.name[i][0] == 0xFFFF) {
        return;
    }
    for (int half = 0; half < 2; half++) {
        const int from = 5 + 14 * half, high = half ? 15 : 14;   /* the rows of the name, of the number */
        const int last = last_of(sx + 30, SLOT_W - 30 - 8, plain, sy + from, high);
        if (last < sx + w - 5) {
            if (last >= sx + w - end) {   /* these columns came from the end */
                wide_column(1, plain, sy + from, high, x + w - end, y + from, end - 5);
                wide_copy(1, sx + w - end, sy + from, end - 5, high, x + w - end, y + from);
            }
            continue;
        }
        const int first = first_of(sx + 30, SLOT_W - 30 - 8, plain, sy + from, high);
        if (half == 0 || first < sx + 36) {
            wide_column(1, plain, sy + from, high, x + 30, y + from, room);
            wide_text(x + 30, y + 3 + 16 * half, g_pc_item_menu.name[i], room, s_ink, s_shadow);
        } else {
            const int number = first_of(sx + 64, SLOT_W - 64 - 8, plain, sy + from, high), long_ = last + 1 - number;
            wide_column(1, plain, sy + from, high, x + 62, y + from, w - 62 - 5);
            wide_copy(1, number, sy + from, long_, high, x + w - 6 - long_, y + from);
        }
    }
}

static void slots(void) {
    int w = (s_w - 2 * 4) / 3;
    w = w >= SLOT_W ? SLOT_W : SLOT_W - (SLOT_W - w + 3) / 4 * 4;   /* the dots around an empty place */
    int gap = (s_w - 3 * w) / 4;
    gap = gap > 8 ? 8 : gap;
    const int left = (s_w - 3 * w - 2 * gap) / 2;
    for (int i = 0; i < 6; i++) {
        const int x = left + i % 3 * (w + gap), y = TOP + i / 3 * (SLOT_H + 1);
        slot(i, x, y, w);
        wide_zone(x, y, w, SLOT_H, 128 * (i & 1) + 8, 40 + 40 * (i / 2), 112, 30, false);
    }
}

static void tabs(void) {
    /* between two of them, where no cursor is */
    static const short between[] = { 31, 95, 159, 223 };
    int plain = 31;
    for (int i = 0; i < 4; i++) {
        if (same(between[i], 3, 0, 3) && same(between[i], 12, 0, 12) && same(between[i] + 1, 12, 0, 12)) {
            plain = between[i];
        }
    }
    wide_column(1, plain, 0, 36, 0, 0, s_w);
    for (int i = 0; i < 8; i++) {
        const int cell = s_w * i / 8, next = s_w * (i + 1) / 8;
        wide_copy(1, 32 * i, 0, 32, 36, cell + (next - cell - 32) / 2, 0);
        wide_zone(cell, 0, next - cell, 34, 32 * i + 4, 4, 24, 24, false);
    }
}

/* The arrows, the page, and the way back. */
static void turn_pages(void) {
    wide_copy(1, 0, 163, 132, 23, 0, BAR - 1);
    wide_copy(1, 193, 163, 63, 25, s_w - 63, BAR - 1);
    wide_zone(0, BAR - 1, 40, 26, 2, 170, 34, 18, false);
    wide_zone(40, BAR - 1, 40, 26, 42, 170, 34, 18, false);
    wide_zone(s_w - 66, BAR - 1, 66, 26, 200, 170, 50, 18, false);
}

/* Of the button at sx, sy only the middle, w wide in all. */
static void cut_button(int sx, int sy, int sw, int x, int y, int w) {
    const int end = 6, middle = w - 2 * end;
    const WidePart columns[] = { { (short)sx, (short)end, 0 }, { (short)(sx + (sw - middle) / 2), (short)middle, 0 }, { (short)(sx + sw - end), (short)end, 0 } };
    const WidePart rows[] = { { (short)sy, 25, 0 } };
    wide_parts(1, columns, WIDE_N(columns), rows, 1, x, y);
    wide_zone(x, y, w, 26, sx + 6, sy + 4, sw - 12, 18, false);
}

static void choices(void) {
    const int cancel = s_w < 330 ? 46 : 62, gap = 3;
    int w = (s_w - cancel - gap * 5) / 4, x = gap - 1;
    w = w > 94 ? 94 : w;
    for (int i = 0; i < 4; i++) {
        if (g_pc_item_menu.action[i]) {
            cut_button(1 + 96 * (i & 1), 131 + 32 * (i / 2), 94, x, BAR - 1, w);
            x += w + gap;
        }
    }
    cut_button(193, 163, 62, s_w - cancel - 1, BAR - 1, cancel);
}

/* Which one, how many, and for how much. */
static void one_item(PcSituation at, int page, bool high) {
    const bool shop = at == PC_AT_SHOP, count = shop ? page != 0 : page >= 3;
    const int y = high ? 50 : 38;
    int x = count ? 4 : (s_w - 128) / 2;
    if (count) {
        const int to = s_w - 164;
        wide_copy(1, 92, 93, 164, 64, to, 49);
        if (g_pc_yes_no.there) {   /* NO lies over the edge of it */
            for (int j = 93; j < g_pc_yes_no.y + 2 * g_pc_yes_no.h; j++) {
                wide_fill(to + g_pc_yes_no.x - 92, 49 + j - 93, 256 - g_pc_yes_no.x, 1, wide_pixel(1, 188, j));
            }
        } else {
            wide_zone(to, 49, 164, 64, 92, 93, 164, 64, true);
        }
        x = to - 128 < 8 ? to - 128 : x;
    }
    if (shop) {
        wide_copy(1, 0, 106, 80, 36, 0, 90);
    }
    if (!shop && page == 2 && g_pc_item_menu.move && !high) {
        const int side = (s_w - PC_SCREEN_W) / 2;   /* type, power and so on */
        wide_column(0, 254, 102, 37, 0, 77, s_w);
        wide_copy(0, 0, 102, PC_SCREEN_W, 37, side, 77);
    }
    wide_copy(1, 64, 53, 128, 38, x, y);
    if (g_pc_yes_no.there) {
        wide_yes_no(s_w - 4, BAR - 4, 4);
    } else if (count) {
        for (int j = 0; j < 25; j++) {   /* the ground is darker at the end of the touch screen */
            for (int i = 0; i < 162; i++) {
                const uint32_t c = wide_pixel(1, 94 + i, 163 + j);
                wide_dot(s_w - 162 + i, BAR - 1 + j, c == wide_pixel(1, 90, 163 + j) ? wide_pixel(1, 255, 160) : c);
            }
        }
        wide_zone(s_w - 162, BAR - 1, 80, 26, 100, 170, 70, 18, false);
        wide_zone(s_w - 80, BAR - 1, 80, 26, 182, 170, 70, 18, false);
    } else if (!shop && !high) {
        choices();
    }
}

void wide_items(PcSituation at, int page, float width, PcPicture *out) {
    const bool shop = at == PC_AT_SHOP;
    s_w = wide_edge(width);
    page = shop ? page : g_pc_item_menu.page;
    s_ink = shop ? WIDE_RGB(90, 90, 82) : WIDE_RGB(16, 24, 33);
    s_shadow = WIDE_RGB(173, 189, 189);
    out->world = false;
    if (wide_page_new(at * 100 + page)) {
        return;
    }
    if (((wide_pixel(0, 1, 150) | wide_pixel(0, 128, 150) | wide_pixel(0, 254, 180)) & 0xFFFFFF) == 0) {
        pc_picture_wait(30);      /* the lower part comes last, and goes first */
    }
    wide_start(width);
    wide_zone(0, 0, s_w, WIDE_H, 246, 158, 4, 4, false);   /* a message goes on wherever one clicks; nothing else is there */

    /* a box over the pockets or the money is white from one end to the other */
    const bool box = shop || page != 0 || same(224, 9, 224, 25);
    const bool high = box && same(224, 9, 224, 41);
    wide_column(1, 255, 34, 4, 0, 34, s_w);
    wide_fill(0, 38, s_w, BELOW - 38, wide_pixel(1, 255, 160));
    if (page == 0 || (!shop && page == 1)) {
        slots();
        turn_pages();
    } else {
        one_item(at, page, high);
    }
    if (page == 0 && !box) {
        tabs();
    } else {
        wide_stretch(1, 0, high ? 48 : 34, 232, 0, s_w);
    }
    wide_stretch(0, BELOW, WIDE_H - BELOW, shop ? 254 : 236, BELOW, s_w);
    wide_show(out);
}
