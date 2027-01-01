/*
 * wide_menu_battle.c - the bag and the party of a battle over the whole wide
 * picture. The pockets are as wide as there is room; the items are three in a
 * row, and below them stands what the chosen one does, which the DS tells only
 * on the next page. The party has the chosen one with its moves at its side.
 */
#include <string.h>

#include "wide_chosen.h"
#include "wide_menu_parts.h"

PcBattleBag g_pc_battle_bag;

#define WHITE WIDE_RGB(255, 255, 255)
#define N     WIDE_N

static int s_w;

/* The light bands above and below, without anything on them. */
static void ground(void) {
    for (int y = 0; y < WIDE_H; y++) {
        /* the cursor on a button can reach one edge of the touch screen */
        const uint32_t c = wide_pixel(1, 255, y);
        const bool cursor = (c & 0xFF00) == 0 || c == WHITE;
        wide_fill(0, y, s_w, 1, cursor ? wide_pixel(1, 0, y) : c);
    }
    const uint32_t now = wide_pixel(1, 255, 151);   /* the pages about moves are yellow */
    wide_light(now, (now >> 16 & 255) * 2 < (now & 255) ? WIDE_RGB(255, 214, 90) : WIDE_RGB(255, 247, 231));
}

/* Of the touch screen's columns from..from + w - 1 a button `more` wider: 14
 * columns in, it is plain and has not the cursor's corners either; `end` before
 * the last one. */
static void wider(int from, int w, int end, int more, int sy, int h, int x) {
    const WidePart columns[] = {
        { (short)from, 14, 0 }, { (short)(from + 14), 0, (short)(more / 2) }, { (short)(from + 14), (short)(w - 14 - end), 0 },
        { (short)(from + 14), 0, (short)(more - more / 2) }, { (short)(from + w - end), (short)end, 0 },
    };
    const WidePart rows[] = { { (short)sy, (short)h, 0 } };
    if (more > 0) {
        wide_parts(1, columns, N(columns), rows, 1, x, sy);
    } else {
        wide_copy(1, from, sy, w, h, x, sy);
    }
    wide_zone(x, sy, w + more, h, from + 8, sy + 6, w - 16, h - 12, false);
}

/* The item used last has its picture at the left: the room comes behind its name. */
static void last_row(bool picture) {
    const int more = s_w - PC_SCREEN_W;
    if (picture && more > 0) {
        const WidePart columns[] = { { 0, 150, 0 }, { 160, 0, (short)more }, { 150, 62, 0 } };
        const WidePart rows[] = { { 152, 40, 0 } };
        wide_parts(1, columns, N(columns), rows, 1, 0, 152);
        wide_zone(0, 152, 212 + more, 40, 8, 158, 196, 28, false);
    } else {
        wider(0, 212, 24, more, 152, 40, 0);
    }
    wide_copy(1, 212, 152, 44, 40, s_w - 44, 152);
    wide_zone(s_w - 44, 152, 44, 40, 222, 160, 28, 24, false);
}

static void pockets(void) {
    const int half = s_w / 2;
    for (int i = 0; i < 4; i++) {
        const int right = i & 1;
        wider(128 * right, 128, 14, (right ? s_w - half : half) - 128, i & 2 ? 80 : 8, 72, right ? half : 0);
    }
    last_row(true);
}

/* The cursor on the item above or below, which is elsewhere here, reaches into
 * the first and last two rows of this one. */
static void without_the_others(int sx, int sy, int x, int y, int w) {
    if (wide_pixel(1, sx + 1, sy + 6) == WIDE_RGB(255, 0, 0)) {
        return;   /* its own */
    }
    /* that of the one beside it reaches into the columns between them: they are as at the other side */
    for (int j = 0; j < 48; j++) {
        if (wide_pixel(1, sx == 0 ? 127 : 128, sy + j) != WIDE_RGB(255, 0, 0)) {
            continue;
        }
        for (int k = 0; k < 2; k++) {   /* a red one and a white one */
            for (j = 0; j < 48; j++) {
                wide_dot(sx == 0 ? x + w - 1 - k : x + k, y + j, wide_pixel(1, sx == 0 ? k : 255 - k, sy + j));
            }
        }
    }
    for (int i = 0; i < 2; i++) {
        const int row = i ? 47 : 0, line = i ? 46 : 1;
        if (wide_pixel(1, sx + 2, sy + row) != WIDE_RGB(255, 0, 0)) {
            continue;
        }
        const uint32_t behind = wide_pixel(1, sx + 14, sy + row), edge = wide_pixel(1, sx + 14, sy + line);
        wide_fill(x, y + row, w, 1, behind);
        wide_fill(x, y + line, w, 1, edge);
        for (int k = 0; k < 5; k++) {
            const uint32_t c = k < 4 ? behind : wide_lit(WIDE_RGB(148, 148, 148));
            wide_dot(x + k, y + line, c), wide_dot(x + w - 1 - k, y + line, c);
        }
    }
}

/* One of the six, w wide with what is around it: without some plain columns. */
static void item(int i, int x, int y, int w) {
    const int sx = 128 * (i & 1), sy = 8 + 48 * (i / 2);
    const int middle = w - 24, from = 64 - middle / 2;
    const WidePart columns[] = { { (short)sx, 12, 0 }, { (short)(sx + from), (short)middle, 0 }, { (short)(sx + 116), 12, 0 } };
    const WidePart rows[] = { { (short)sy, 48, 0 } };
    bool cut = false;
    wide_zone(x, y, w, 48, sx + 12, sy + 6, 104, 36, false);
    if (w >= 128) {
        wide_copy(1, sx, sy, 128, 48, x + (w - 128) / 2, y);
        without_the_others(sx, sy, x + (w - 128) / 2, y, 128);
        return;
    }
    wide_parts(1, columns, N(columns), rows, 1, x, y);
    without_the_others(sx, sy, x, y, w);
    for (int j = 12; j < 27 && !cut; j++) {
        for (int k = 12; k < 116; k++) {
            if ((k < from || k >= from + middle) && wide_pixel(1, sx + k, sy + j) != wide_pixel(1, sx + 14, sy + j)) {
                cut = true;
                break;
            }
        }
    }
    if (cut) {
        const int room = w - 14, long_ = wide_width_of(g_pc_item_menu.name[i]) - 1;
        const int from_x = x + (w - (long_ > room ? room : long_)) / 2;
        wide_column(1, sx + 14, sy + 9, 18, x + 7, y + 9, room);
        for (int k = 0; k < 9; k++) {   /* the letters there have a dark edge all around */
            const uint32_t dark = wide_lit(WIDE_RGB(74, 74, 74));
            wide_text(from_x - 1 + k % 3, y + 8 + k / 3, g_pc_item_menu.name[i], room, dark, dark);
        }
        wide_text(from_x, y + 9, g_pc_item_menu.name[i], room, wide_lit(WHITE), 0);
    }
}

static void items(void) {
    for (int i = 0; i < 6; i++) {
        const int x = s_w * (i % 3) / 3, next = s_w * (i % 3 + 1) / 3;
        item(i, x, 8 + 48 * (i / 3), next - x);
    }
    /* a box like the one with the pocket's name */
    const WidePart columns[] = { { 84, 3, 0 }, { 88, 0, (short)(s_w - 8 - 6) }, { 209, 3, 0 } };
    const WidePart rows[] = { { 153, 3, 0 }, { 186, 0, 41 }, { 188, 3, 0 } };
    wide_parts(1, columns, N(columns), rows, N(rows), 4, 104);
    for (int i = 0; i < 3; i++) {
        wide_text(14, 104 + 15 * i, g_pc_battle_bag.about[i], s_w - 26, wide_lit(WHITE), wide_lit(WIDE_RGB(90, 90, 90)));
    }
    wide_copy(1, 0, 152, 82, 40, 0, 152);
    wide_copy(1, 82, 152, 132, 40, (82 + s_w - 42 - 132) / 2, 152);
    wide_copy(1, 214, 152, 42, 40, s_w - 42, 152);
    wide_zone(0, 152, 40, 40, 8, 160, 24, 24, false);
    wide_zone(40, 152, 40, 40, 48, 160, 24, 24, false);
    wide_zone(s_w - 42, 152, 42, 40, 222, 160, 28, 24, false);
}

static void one_item(void) {
    const int more = s_w - PC_SCREEN_W;
    const WidePart columns[] = { { 0, 236, 0 }, { 238, 0, (short)more }, { 236, 20, 0 } };
    const WidePart rows[] = { { 8, 140, 0 } };   /* below them is the cursor on the button */
    wide_parts(1, columns, more > 0 ? 3 : 1, rows, 1, 0, 8);
    for (int y = 58; y < 70; y++) {   /* the dots between the two halves */
        for (int x = 0; x < more; x++) {
            wide_dot(236 + x, y, wide_pixel(1, 232 + x % 4, y));
        }
    }
    last_row(false);
}

void wide_battle_bag(int page, float width, PcPicture *out) {
    s_w = wide_edge(width);
    out->world = false;
    if (wide_page_new(PC_AT_BATTLE_BAG * 100 + page)) {
        return;
    }
    wide_start(width);
    ground();
    if (g_pc_battle_bag.plain) {   /* a message over it, or somebody shows how it is done */
        wide_copy(1, 0, 0, PC_SCREEN_W, PC_SCREEN_H, (s_w - PC_SCREEN_W) / 2, 0);
        wide_zone(0, 0, s_w, WIDE_H, 0, 0, PC_SCREEN_W, PC_SCREEN_H, true);
    } else if (page == 0) {
        pockets();
    } else if (page == 1) {
        items();
    } else {
        one_item();
    }
    wide_show(out);
}

/* A question of the battle: its two answers above the text box, as wide as the
 * words and as high as the other buttons in the wide picture. */
bool pc_wide_battle_answers(float width, PcPicture *out) {
    const int sx = 8, sw = 240, plain = sx + 14;
    int half = 24;
    static unsigned s_serial;
    static int s_there;
    if (width < WIDE_LEAST) {
        return false;
    }
    s_there = pc_picture_serial() == s_serial + 1 ? s_there + 1 : 0;
    s_serial = pc_picture_serial();
    if (s_there < 4) {            /* the touch screen has them a moment later */
        return true;
    }
    s_w = wide_edge(width);
    for (int i = 0; i < 2; i++) {
        for (int x = plain; x < 128 - half; x++) {
            for (int y = 58 + 72 * i; y < 78 + 72 * i; y++) {
                if (wide_pixel(1, x, y) != wide_pixel(1, plain, y)) {
                    half = 128 - x;
                    break;
                }
            }
        }
    }
    const int w = 2 * half + 20, x = s_w - w - 6;
    wide_start(width);
    for (int i = 0; i < 2; i++) {
        const int sy = 40 + 72 * i, y = 79 + 32 * i;
        const WidePart columns[] = { { (short)sx, 6, 0 }, { (short)plain, 0, 4 }, { (short)(128 - half), (short)(2 * half), 0 }, { (short)plain, 0, 4 }, { (short)(sx + sw - 6), 6, 0 } };
        const WidePart rows[] = { { (short)sy, 5, 0 }, { (short)(sy + 18), 20, 0 }, { (short)(sy + 51), 5, 0 } };
        wide_parts(1, columns, N(columns), rows, N(rows), x, y);
        wide_round(x, y, w, 30);
        wide_zone(x, y, w, 30, sx + 20, sy + 8, sw - 40, 40, false);
        if (wide_pixel(1, sx + 1, sy + 1) == WIDE_RGB(255, 0, 0)) {
            wide_cursor(x, y, w, 30);
        }
    }
    wide_show(out);
    return true;
}

void pc_wide_battle_new(float width, PcPicture *out) {
    const float left = (width - PC_SCREEN_W) / 2;
    const int right = (int)(left + PC_SCREEN_W);
    s_w = wide_edge(width);
    wide_start(width);
    for (int y = 0; y < WIDE_H; y++) {
        wide_fill(0, y, (int)left + 2, 1, wide_pixel(0, 0, y));   /* a little over the page: no seam */
        wide_fill(right - 1, y, s_w - right + 1, 1, wide_pixel(0, 255, y));
        wide_dot((int)left + 2, y, wide_pixel(0, 0, y) & 0xFFFFFF);          /* clear, but not dark */
        wide_dot(right - 2, y, wide_pixel(0, 255, y) & 0xFFFFFF);
        /* its upright lines are 40 apart; the text covers the lower ones */
        const uint32_t line = wide_pixel(0, 67, y < 130 ? y : 60);
        for (int x = (int)left + 27 - 40; y >= 18 && x >= 0; x -= 40) {
            wide_dot(x, y, line);
        }
        for (int x = (int)left + 27 + 240; y >= 18 && x < s_w; x += 40) {
            if (x >= right) {
                wide_dot(x, y, line);
            }
        }
    }
    wide_zone(0, 0, s_w, WIDE_H, 0, 0, PC_SCREEN_W, PC_SCREEN_H, false);   /* any click goes on */
    wide_show(out);
}

/* A tall one of the green buttons. */
static void card(int x, int y, int w, int h) {
    /* a corner of them: ground, line, half, light, edge; the rest is plain */
    static const char *const corner[] = { "gggggllll", "gggllllll", "ggllllhww", "glllhwwee", "gllhwee..", "lllwe....", "llhwe....", "llwe....." };
    const uint32_t line = wide_lit(WIDE_RGB(74, 74, 74)), light = wide_lit(WIDE_RGB(255, 247, 231)), low = wide_lit(WIDE_RGB(49, 148, 74));
    const int change = y + h * 6 / 10;
    wide_fill(x, y, w, h, line);
    wide_fill(x + 2, y + 2, w - 4, h - 4, light);
    wide_fill(x + 3, y + 3, w - 6, h - 6, low);
    wide_fill(x + 4, y + 4, w - 8, change - y - 4, wide_lit(WIDE_RGB(57, 198, 123)));
    wide_fill(x + 4, change, w - 8, 2, wide_lit(WIDE_RGB(49, 181, 107)));
    wide_fill(x + 4, change + 2, w - 8, 2, wide_lit(WIDE_RGB(49, 165, 90)));
    const uint32_t half = wide_lit(WIDE_RGB(148, 148, 148));
    for (int j = 0; j < N(corner); j++) {
        for (int i = 0; corner[j][i] != '\0'; i++) {
            const char k = corner[j][i];
            if (k != '.') {
                const uint32_t c = k == 'g' ? wide_pixel(1, 255, 151) : k == 'l' ? line : k == 'h' ? half : k == 'e' ? low : light;
                wide_dot(x + i, y + j, c), wide_dot(x + w - 1 - i, y + j, c);
                wide_dot(x + i, y + h - 1 - j, c), wide_dot(x + w - 1 - i, y + h - 1 - j, c);
            }
        }
    }
}

void wide_battle_party(int page, float width, PcPicture *out) {
    int w;
    s_w = s_wide_w = wide_edge(width);
    out->world = false;
    if (wide_page_new(PC_AT_BATTLE_PARTY * 100 + page)) {
        return;
    }
    static bool s_card;
    if (s_card && !g_pc_chosen.there) {   /* it is about to close */
        pc_picture_wait(8);
    }
    s_card = s_card || g_pc_chosen.there;
    wide_start(width);
    ground();
    const int x = wide_beside(&w) + PC_SCREEN_W;
    if (g_pc_chosen.there) {
        const int y = page < 3 ? 40 : 50;   /* below the band with its name */
        card(x, y, w - 3, 184 - y);
        wide_chosen_card(x, w - 3, page < 3 ? y : y - 2, page < 3, wide_lit(WHITE), wide_lit(WIDE_RGB(66, 66, 66)));
    }
    wide_show(out);
}
