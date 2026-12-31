/* wide_battle.c - see wide_battle.h. */
#include "wide_battle.h"

#include <stdio.h>
#include <string.h>

#include "wide_ui.h"

PcBattleMenu g_pc_battle_menu;

#define TOP    144            /* of the row: it lies over the text box */
#define HIGH   44             /* a button */
#define N(a)   ((int)(sizeof(a) / sizeof(a)[0]))

static int s_w;               /* the picture's width */
static int s_up;              /* how far the row has come up, 0..48 */

bool pc_wide_battle_row(void) {
    return pc_wide_picture() >= WIDE_LEAST;
}

/* What the buttons lie on: the grey and white of the game's touch screen. */
static void plate(int y) {
    static const uint32_t rows[] = { WIDE_RGB(66, 66, 66), WIDE_RGB(197, 197, 197), WIDE_RGB(197, 197, 197), WIDE_RGB(230, 230, 230) };
    for (int i = 0; i < 48; i++) {
        wide_fill(0, y + i, WIDE_W, 1, i < N(rows) ? rows[i] : i > 40 ? rows[1] : i == 40 ? rows[3] : WIDE_RGB(255, 255, 255));
    }
}

#define PLAIN 14      /* this far in, a button has no text, nor the corners of the original's cursor */

/* A button w wide from the one at sx..sx+sw: its ends, the text in the middle
 * and as many plain columns between them as it takes. */
static void button(int sx, int sw, int text_x, int text_w, const WidePart *rows, int nrows, int x, int y, int w) {
    const int end = w < 76 ? 4 : 6, plain = w - 2 * end - text_w;
    const WidePart columns[] = {
        { (short)sx, (short)end, 0 }, { (short)(sx + PLAIN), 0, (short)(plain / 2) }, { (short)text_x, (short)text_w, 0 },
        { (short)(sx + PLAIN), 0, (short)(plain - plain / 2) }, { (short)(sx + sw - end), (short)end, 0 },
    };
    wide_parts(1, columns, N(columns), rows, nrows, x, y);
}

/* The corners of the canvas behind a button show what it lies on. */
static void corners(int x, int y, int w, int h) {
    static const char cut[] = { 3, 1, 1 };
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < cut[j]; i++) {
            const uint32_t white = WIDE_RGB(255, 255, 255);
            wide_dot(x + i, y + j, white), wide_dot(x + w - 1 - i, y + j, white);
            uint32_t low = y + h - 1 - j - TOP > 40 ? WIDE_RGB(197, 197, 197) : white;
            wide_dot(x + i, y + h - 1 - j, low), wide_dot(x + w - 1 - i, y + h - 1 - j, low);
        }
    }
}

/* The foot of BAG and POKeMON: under the original's cursor, which is larger, it
 * is made from the other one, and the green around them is that of no plate. */
static void foot(int sx, int x, int y, int w, bool chosen) {
    const int other = sx == 1 ? 177 : 1;
    const uint32_t own = wide_pixel(1, sx + PLAIN, 180), its = wide_pixel(1, other + PLAIN, 180), green = wide_pixel(1, sx + PLAIN, 191);
    for (int k = 33; k < HIGH; k++) {
        const uint32_t ground = k + 2 > 40 ? WIDE_RGB(197, 197, 197) : k + 2 == 40 ? WIDE_RGB(230, 230, 230) : WIDE_RGB(255, 255, 255);
        for (int c = 0; c < w; c++) {
            uint32_t p = wide_canvas()[(y + k) * WIDE_W + x + c];
            if (chosen && (c < 6 || c >= w - 6)) {
                p = wide_pixel(1, other + (c < 6 ? c : 78 - (w - c)), 148 + k);
                p = p == its ? own : p;
            }
            wide_dot(x + c, y + k, p == green ? ground : p);
        }
    }
}

/* The small Pokemon next to the word FIGHT: is it before it? */
static bool icon_at_left(void) {
    int other = 0;
    for (int y = 72; y < 94; y++) {
        for (int x = 86; x < 104; x++) {
            uint32_t p = wide_pixel(1, x, y);
            other += (p >> 8 & 255) > 85 || (p & 255) < 110;
        }
    }
    return other > 20;
}

/* BALL of the Safari Zone and the Pal Park has none: its word is in the middle. */
static bool no_icon(void) {
    for (int y = 72; y < 94; y++) {
        for (int x = 86; x < 170; x++) {
            if ((x < 100 || x >= 156) && wide_pixel(1, x, y) != wide_pixel(1, 24 + PLAIN, y)) {
                return false;
            }
        }
    }
    return true;
}

/* FIGHT, POKeMON, BAG and RUN. */
static void command(int page, int y) {
    /* the rows with the word and the change of colour, and the border */
    static const WidePart fight[] = { { 40, 5, 0 }, { 67, 34, 0 }, { 123, 5, 0 } };
    static const WidePart bag[] = { { 145, 5, 0 }, { 153, 39, 0 } };
    static const WidePart run_away[] = { { 153, 5, 0 }, { 161, 31, 0 } };
    const int gap = 5, n = page == 1 ? 1 : page == 2 ? 2 : 4;
    int w = (s_w - gap * 5) / 4;
    w = w > 92 ? 92 : w;
    int x = (s_w - n * w - (n - 1) * gap) / 2;
    for (int i = 0; i < 4; i++) {
        static const short zone[4][4] = { { 24, 40, 208, 88 }, { 184, 150, 64, 36 }, { 8, 150, 64, 36 }, { 96, 158, 64, 30 } };
        static const int number[4] = { 0, 2, 1, 3 };
        if ((n == 1 && i > 0) || (n == 2 && i != 0 && i != 3)) {
            continue;
        }
        switch (i) {
        case 0:
            button(24, 208, no_icon() ? 97 : icon_at_left() ? 85 : 110, 62, fight, N(fight), x, y, w);
            break;
        case 1:
            button(177, 78, 190, 54, bag, N(bag), x, y, w);
            foot(177, x, y, w, g_pc_battle_menu.cursor && g_pc_battle_menu.chosen == number[i]);
            break;
        case 2:
            button(1, 78, 13, 54, bag, N(bag), x, y, w);
            foot(1, x, y, w, g_pc_battle_menu.cursor && g_pc_battle_menu.chosen == number[i]);
            break;
        case 3: {   /* the screen ends before it: the last rows are drawn like those of the others */
            button(89, 78, 101, 54, run_away, N(run_away), x, y, w);
            const uint32_t dark = wide_pixel(1, 100, 191);
            for (int k = 8; k < 36; k++) {   /* the corners of the original's cursor are higher than the end */
                static const uint32_t line = WIDE_RGB(66, 66, 66), white = WIDE_RGB(255, 255, 255);
                const uint32_t in = wide_pixel(1, 89 + PLAIN, 153 + k);
                for (int c = 0; c < 6; c++) {
                    wide_dot(x + c, y + k, c < 2 ? line : c == 2 ? white : in);
                    wide_dot(x + w - 1 - c, y + k, c < 2 ? line : c == 2 ? white : in);
                }
            }
            /* ground, line, half, white, the button; the last column goes on */
            static const char *const end[8] = { "llhw......", "lllw......", "gllhw.....", "glllhww...", "ggllllhwww", "ggglllllll", "gggggllll", "g" };
            for (int k = 0; k < 8; k++) {
                const int many = (int)strlen(end[k]);
                for (int c = 0; c < w; c++) {
                    const int in = c < w - 1 - c ? c : w - 1 - c;
                    const char p = end[k][in < many ? in : many - 1];
                    wide_dot(x + c, y + 36 + k, p == 'g' ? (k > 2 ? WIDE_RGB(197, 197, 197) : WIDE_RGB(255, 255, 255))
                            : p == 'l' ? WIDE_RGB(66, 66, 66) : p == 'h' ? WIDE_RGB(140, 140, 140) : p == 'w' ? WIDE_RGB(255, 255, 255) : dark);
                }
            }
            break;
        }
        }
        corners(x, y, w, HIGH);
        wide_zone(x, y, w, HIGH, zone[i][0], zone[i][1], zone[i][2], zone[i][3], false);
        if (g_pc_battle_menu.cursor && g_pc_battle_menu.chosen == number[i]) {
            wide_cursor(x, y, w, HIGH);
        }
        x += w + gap;
    }
}

/* The way back: the blue button, with an arrow as those of the other menus. */
static void back(int x, int y, int w, int from_y) {
    static const char *const arrow[] = {
        "..........##", "..........##", "...#......##", "..##......##", ".###......##", "############",
        "############", ".###........", "..##........", "...#........",
    };
    const uint32_t light = wide_pixel(1, 40, from_y + 8), dark = wide_pixel(1, 40, 190), line = WIDE_RGB(66, 66, 66), white = WIDE_RGB(255, 255, 255);
    wide_fill(x, y, w, HIGH, line);
    wide_fill(x + 2, y + 2, w - 4, HIGH - 4, white);
    wide_fill(x + 3, y + 3, w - 6, 20, light);
    wide_fill(x + 3, y + 23, w - 6, HIGH - 26, dark);
    corners(x, y, w, HIGH);
    for (int j = 0; j < N(arrow); j++) {
        for (int i = 0; arrow[j][i] != '\0'; i++) {
            if (arrow[j][i] == '#') {
                wide_dot(x + (w - 12) / 2 + i + 1, y + 18 + j, line);
                wide_dot(x + (w - 12) / 2 + i, y + 17 + j, white);
            }
        }
    }
    wide_zone(x, y, w, HIGH, 40, 158, 176, 30, false);
}

static uint32_t pp_colour(int pp, int most, uint32_t *shadow) {
    /* as GetPPTextColor in battle_input.c */
    *shadow = WIDE_RGB(214, 206, 181);
    if (pp == 0) {
        return WIDE_RGB(231, 0, 0);
    }
    if (pp != most && pp <= (most > 7 ? most / 4 : 1)) {
        return WIDE_RGB(222, 90, 0);
    }
    if (pp != most && pp <= (most > 7 ? most / 2 : most > 2 ? 2 : 0)) {
        return WIDE_RGB(189, 132, 0);
    }
    return WIDE_INK;
}

static void moves(int y) {
    static const WidePart rows[2][3] = { { { 26, 25, 0 }, { 51, 6, 0 }, { 67, 13, 0 } }, { { 90, 25, 0 }, { 115, 6, 0 }, { 131, 13, 0 } } };
    const PcBattleMenu *m = &g_pc_battle_menu;
    const int gap = 3, b = 24;
    int w = (s_w - b - gap * 6) / 4;
    w = w > 100 ? 100 : w;
    int x = (s_w - 4 * w - b - gap * 4) / 2;
    for (int i = 0; i < 4; i++, x += w + gap) {
        const int sx = i & 1 ? 131 : 3, sy = i & 2 ? 90 : 26;
        const WidePart columns[] = { { (short)sx, 6, 0 }, { (short)(sx + 11), 0, (short)(w - 12) }, { (short)(sx + 116), 6, 0 } };
        wide_parts(1, columns, N(columns), rows[i / 2], 3, x, y);
        corners(x, y, w, HIGH);
        if (m->move[i].number == 0) {
            continue;
        }
        int long_ = wide_width_of(m->move[i].name) - 1, room = w - 14;
        long_ = long_ > room ? room : long_;
        wide_text(x + (w - long_) / 2, y + 6, m->move[i].name, room, WIDE_INK, WIDE_SHADOW);
        /* the sign of the type is a sprite of the game, 32 wide */
        char pp[24];
        uint32_t shadow, ink = pp_colour(m->move[i].pp, m->move[i].most, &shadow);
        snprintf(pp, sizeof pp, w >= 84 ? "PP %d/%d" : "%d/%d", m->move[i].pp, m->move[i].most);
        const uint16_t *text = wide_ascii(pp);
        int wide = wide_width_of(text) - 1, most = w - 10 - 32 - 1;
        wide = wide > most ? most : wide;
        int space = w - 12 - 32 - wide;
        space = space < 1 ? 1 : space > 10 ? 10 : space;
        int from = x + (w - 32 - space - wide) / 2;
        wide_copy(1, i & 1 ? 144 : 16, sy + 28, 32, 12, from, y + 25);
        wide_text(from + 32 + space, y + 23, text, most, ink, shadow);
        wide_zone(x, y, w, HIGH, sx + 10, sy + 6, 100, 42, false);
        if (m->cursor && m->chosen == i + 1) {
            wide_cursor(x, y, w, HIGH);
        }
    }
    back(x, y, b, 153);
    if (m->cursor && m->chosen == 0) {
        wide_cursor(x, y, b, HIGH);
    }
}

/* A name in a narrow button: the sign of male or female at the end stands by
 * itself, at sign_x, sign_y, when there is no room for both. */
static void name_and_sign(const uint16_t *name, int x, int y, int w, int room, int sign_x, int sign_y) {
    const uint32_t ink = WIDE_RGB(255, 255, 255), shadow = WIDE_RGB(66, 66, 66);
    uint16_t alone[24], sign[2] = { 0xFFFF, 0xFFFF };
    int n = 0;
    for (; n < 23 && name[n] != 0xFFFF; n++) {
        alone[n] = name[n];
    }
    alone[n] = 0xFFFF;
    if (n > 1 && (name[n - 1] == 0x01BB || name[n - 1] == 0x01BC) && wide_width_of(name) - 1 > room) {
        sign[0] = name[n - 1];
        alone[n - 1] = 0xFFFF;
        wide_text(sign_x, sign_y, sign, 0, ink, shadow);
    }
    int long_ = wide_width_of(alone) - 1;
    long_ = long_ > room ? room : long_;
    wide_text(x + (w - long_) / 2, y, alone, room, ink, shadow);
}

/* The colour of a row of an own button there without the letters: left or right
 * of the name, if it leaves something, else that of the part above or below. */
static uint32_t own_colour(int sx, int row) {
    const uint32_t light = wide_pixel(1, sx + 39, 102), dark = wide_pixel(1, sx + 4, 125);
    for (int i = 0; i < 2; i++) {
        const uint32_t c = wide_pixel(1, sx + (i ? 73 : 4), row);
        bool between = true;
        for (int k = 0; k < 24; k += 8) {
            between = between && (c >> k & 255) <= (light >> k & 255) && (c >> k & 255) >= (dark >> k & 255);
        }
        if (between) {
            return c;
        }
    }
    return row < 116 ? light : dark;
}

/* Of a triple battle: up to six. The buttons of the touch screen are 78 wide
 * there, and a name goes over nearly all of it. */
static void targets_of_three(int y) {
    static const WidePart foe[] = { { 9, 5, 0 }, { 26, 13, 0 }, { 42, 4, 0 }, { 52, 17, 0 }, { 75, 5, 0 } };
    static const WidePart own[] = { { 90, 6, 0 }, { 105, 38, 0 } };
    static const int order[6] = { 5, 3, 1, 0, 2, 4 };
    static const short left[6] = { 0, 176, 88, 88, 176, 0 };
    const PcBattleMenu *m = &g_pc_battle_menu;
    int n = 0;
    for (int i = 0; i < 6; i++) {
        n += m->target[i].there;
    }
    if (n == 0) {
        return;
    }
    const int gap = n > 4 ? 3 : 5, b = n > 4 ? 22 : 26;
    int w = (s_w - b - gap * (n + 2)) / n;
    w = w > 100 ? 100 : w;
    int x = (s_w - n * w - b - gap * n) / 2;
    for (int k = 0; k < 6; k++) {
        const int i = order[k], is_foe = i & 1, sx = left[i] + 1, inner = w - 12;
        if (!m->target[i].there) {
            continue;
        }
        const WidePart *rows = is_foe ? foe : own;
        const int nrows = is_foe ? N(foe) : N(own);
        const WidePart columns[] = { { (short)sx, 6, 0 }, { (short)(sx + 39), 0, (short)inner }, { (short)(sx + 72), 6, 0 } };
        wide_parts(1, columns, N(columns), rows, nrows, x, y);
        if (is_foe) {      /* what the name and the Pokemon stood on there, and the Pokemon again */
            for (int j = 5; j < HIGH - 5; j++) {
                const int from = j < 18 ? 22 : j < 22 ? j + 24 : j + 30;
                wide_fill(x + 6, y + j, inner, 1, wide_pixel(1, sx + 14, from));
            }
            wide_copy(1, sx + 23, 42, 32, 4, x + (w - 32) / 2, y + 18);
            wide_copy(1, sx + 23, 52, 32, 17, x + (w - 32) / 2, y + 22);
        } else {
            for (int j = 6; j < HIGH - 6; j++) {
                wide_fill(x + 6, y + j, inner, 1, own_colour(sx, 99 + j));
            }
        }
        corners(x, y, w, HIGH);
        const int room = w - 7;
        if (is_foe) {
            name_and_sign(m->target[i].name, x, y + 4, w, room, x + w - 11, y + 25);
        } else {
            const bool two = wide_width_of(m->target[i].name) - 1 > room;
            name_and_sign(m->target[i].name, x, y + (two ? 7 : 14), w, room, x + w / 2 - 3, y + 21);
        }
        wide_zone(x, y, w, HIGH, sx + 10, is_foe ? 14 : 96, 58, is_foe ? 60 : 40, false);
        if (m->cursor && (m->all ? m->chosen != 6 && m->target[i].hit : m->chosen == i)) {
            wide_cursor(x, y, w, HIGH);
        }
        x += w + gap;
    }
    back(x, y, b, 153);
    if (m->cursor && m->chosen == 6) {
        wide_cursor(x, y, b, HIGH);
    }
}

static void targets(int y) {
    static const WidePart foe[] = { { 9, 5, 0 }, { 26, 13, 0 }, { 42, 4, 0 }, { 52, 17, 0 }, { 75, 5, 0 } };
    static const WidePart own[] = { { 90, 6, 0 }, { 105, 38, 0 } };
    static const int order[4] = { 3, 1, 0, 2 };
    const PcBattleMenu *m = &g_pc_battle_menu;
    const int gap = 5, b = 26;
    int n = 0;
    for (int i = 0; i < 4; i++) {
        n += m->target[i].there;
    }
    if (n == 0) {
        return;
    }
    int w = (s_w - b - gap * (n + 2)) / n;
    w = w > 100 ? 100 : w;
    int x = (s_w - n * w - b - gap * n) / 2;
    for (int k = 0; k < 4; k++) {
        const int i = order[k], left = i == 3 || i == 0, is_foe = i & 1, sx = left ? 1 : 137;
        if (!m->target[i].there) {
            continue;
        }
        const WidePart *rows = is_foe ? foe : own;
        int nrows = is_foe ? N(foe) : N(own), inner = w - 12;
        if (is_foe) {      /* without the words, for they may be wider; the Pokemon in the middle */
            const WidePart columns[] = { { (short)sx, 6, 0 }, { (short)(sx + PLAIN), 0, (short)((inner - 32) / 2) }, { (short)(sx + 43), 32, 0 },
                { (short)(sx + PLAIN), 0, (short)(inner - 32 - (inner - 32) / 2) }, { (short)(sx + 112), 6, 0 } };
            wide_parts(1, columns, N(columns), rows, nrows, x, y);
            wide_fill(x + 6, y + 5, inner, 13, wide_pixel(1, sx + PLAIN, 22));
        } else {
            const WidePart columns[] = { { (short)sx, 6, 0 }, { (short)(sx + PLAIN), 0, (short)inner }, { (short)(sx + 112), 6, 0 } };
            wide_parts(1, columns, N(columns), rows, nrows, x, y);
        }
        corners(x, y, w, HIGH);
        int long_ = wide_width_of(m->target[i].name) - 1;
        long_ = long_ > inner ? inner : long_;
        wide_text(x + (w - long_) / 2, y + (is_foe ? 4 : 14), m->target[i].name, inner, WIDE_RGB(255, 255, 255), WIDE_RGB(66, 66, 66));
        wide_zone(x, y, w, HIGH, sx + 10, is_foe ? 14 : 96, 95, is_foe ? 60 : 40, false);
        if (m->cursor && (m->all ? m->chosen != 4 && m->target[i].hit : m->chosen == i)) {
            wide_cursor(x, y, w, HIGH);
        }
        x += w + gap;
    }
    back(x, y, b, 153);
    if (m->cursor && m->chosen == 4) {
        wide_cursor(x, y, b, HIGH);
    }
}

bool pc_wide_battle_up(void) {
    return s_up > 0;
}

bool pc_wide_battle(PcSituation at, int page, float width, PcPicture *out) {
    static PcSituation s_at;
    static int s_there;
    if (width < WIDE_LEAST || (at != PC_AT_BATTLE_COMMAND && at != PC_AT_BATTLE_MOVES && at != PC_AT_BATTLE_TARGET)) {
        s_up = s_there = 0;
        return false;
    }
    if (g_pc_battle_menu.sliding) {
        s_up = 0;
    }
    /* not to be copied yet: it comes up, or takes the place of the last one, when it is there */
    s_there = g_pc_battle_menu.sliding || at != s_at ? 0 : s_there + 1;
    s_at = at;
    if (s_there < 3) {
        if (s_up > 0) {
            wide_again(out);
        }
        return true;
    }
    s_w = (int)width;
    s_up = s_up + 12 > 48 ? 48 : s_up + 12;
    const int y = TOP + 48 - s_up;
    wide_start(width);
    plate(y);
    if (at == PC_AT_BATTLE_COMMAND) {
        command(page, y + 2);
    } else if (at == PC_AT_BATTLE_MOVES) {
        moves(y + 2);
    } else if (g_pc_battle_menu.triple) {
        targets_of_three(y + 2);
    } else {
        targets(y + 2);
    }
    wide_show(out);
    return true;
}
