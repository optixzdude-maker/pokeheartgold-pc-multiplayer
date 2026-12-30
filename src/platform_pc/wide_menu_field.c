/*
 * wide_menu_field.c - what lies over the world in the wide picture: answers to
 * choose from, as buttons no larger than their words above the text box.
 */
#include <string.h>

#include "battle_wide.h"
#include "wide_menu_parts.h"

PcChoice g_pc_choice;

#define HIGH 42               /* the rows of such a button on the touch screen */

static bool plain(int x, int y, int h, int like) {
    for (int j = 0; j < h; j++) {
        if (wide_pixel(1, x, y + j) != wide_pixel(1, like, y + j)) {
            return false;
        }
    }
    return true;
}

/* Where the words stand is not the same in all of them, and some have two lines:
 * the rows between the edges with something in any button, and those around it. */
static int rows_with_words(const PcChoice *c, WidePart *rows) {
    bool used[HIGH + 1] = { false };
    int n = 0;
    for (int i = 0; i < c->count; i++) {
        const int half = c->at[i].x == 128 ? 125 : 60, top = c->at[i].y - 21;
        for (int y = 5; y < HIGH - 6; y++) {
            for (int x = c->at[i].x - half + 9; x < c->at[i].x + half - 9 && !used[y]; x++) {
                used[y] = !plain(x, top + y, 1, c->at[i].x + half - 9);
            }
        }
    }
    bool usual = true;
    for (int y = 0; y < HIGH; y++) {
        usual = usual && !(used[y] && (y < 13 || y > 28));
    }
    if (usual) {
        rows[0] = (WidePart){ 0, 6, 0 }, rows[1] = (WidePart){ 13, 16, 0 }, rows[2] = (WidePart){ 36, 6, 0 };
        return 3;
    }
    rows[n++] = (WidePart){ 0, 4, 0 };
    for (int y = 4; y < HIGH - 5; y++) {
        if (used[y - 1] || used[y] || used[y + 1]) {
            if (n > 1 && rows[n - 1].from + rows[n - 1].count == y) {
                rows[n - 1].count++;
            } else if (n < 6) {
                rows[n++] = (WidePart){ (short)y, 1, 0 };
            }
        }
    }
    rows[n++] = (WidePart){ HIGH - 5, 5, 0 };
    return n;
}

/* The buttons with their words are on the touch screen: they come a moment after
 * the choice is asked for, and go before it is over. */
static bool buttons_there(const PcChoice *c) {
    bool grey = false, words = false;
    for (int i = 0; i < c->count; i++) {
        const int half = c->at[i].x == 128 ? 125 : 60, end = c->at[i].x + half - 9;
        const uint32_t p = wide_pixel(1, end, c->at[i].y - 12);
        const int r = p & 255, g = p >> 8 & 255, b = p >> 16 & 255;
        grey |= r - g < 24 && g - r < 24 && g - b < 24 && b - g < 24;
        for (int x = c->at[i].x - half + 9; x < end && !words; x++) {
            words = !plain(x, c->at[i].y - 16, 31, end);
        }
    }
    return grey && words;
}

void wide_choice(int page, float width, PcPicture *out) {
    static const PcChoice yes_no = { 2, { { 128, 72 }, { 128, 120 } } };
    const PcChoice *c = page == 1 ? &yes_no : &g_pc_choice;
    const int s_w = wide_edge(width);
    if (!buttons_there(c)) {
        return;
    }
    bool two = false;
    int words = 24, lines = 0, high = 0;
    WidePart parts[8];
    const int nparts = rows_with_words(c, parts), usual = nparts == 3 && parts[1].from == 13;

    for (int i = 0; i < nparts; i++) {
        high += parts[i].count;
    }
    wide_start(width);
    for (int i = 0; i < c->count; i++) {
        const int half = c->at[i].x == 128 ? 125 : 60, left = c->at[i].x - half, y = c->at[i].y - (usual ? 8 : 16), h = usual ? 16 : 31;
        two |= half == 60;
        if (page == 1) {   /* in the middle, and mostly short */
            words = words < 72 ? 72 : words;
            for (int k = half - 12; 2 * k > words - 4; k--) {
                if (!plain(c->at[i].x + k, y, 16, c->at[i].x + half - 9) || !plain(c->at[i].x - k, y, 16, c->at[i].x + half - 9)) {
                    words = 2 * k + 4;
                    break;
                }
            }
            continue;
        }
        for (int x = c->at[i].x + half - 12; x > left + words; x--) {   /* the letters begin at the left */
            if (!plain(x, y, h, c->at[i].x + half - 9)) {
                words = x - left + 2;
                break;
            }
        }
    }
    words = words < 56 ? 56 : words;
    const int w = words + (page == 1 ? 16 : 14), right = out->side_layers & PC_BATTLE_BOX ? s_w - 6 : s_w / 2 + 126;   /* the end of the text box */
    for (int i = 0; i < c->count; i++) {   /* how many are below each other */
        int above = 0;
        for (int k = 0; k < c->count; k++) {
            above += c->at[k].y < c->at[i].y && c->at[k].x == c->at[i].x;
        }
        lines = above + 1 > lines ? above + 1 : lines;
    }
    for (int i = 0; i < c->count; i++) {
        const int half = c->at[i].x == 128 ? 125 : 60, left = c->at[i].x - half, top = c->at[i].y - 21;
        const int step = c->count > 1 ? 48 : 1;
        const int line = (c->at[i].y - c->at[0].y) / step;
        const int x = right - w - (two && c->at[i].x == 64 ? w + 2 : 0), y = 143 - (lines - line) * (high + 1);
        WidePart rows[8];
        for (int k = 0; k < nparts; k++) {
            rows[k] = (WidePart){ (short)(top + parts[k].from), parts[k].count, 0 };
        }
        if (page == 1) {
            const WidePart columns[] = { { (short)left, 8, 0 }, { (short)(c->at[i].x - words / 2), (short)words, 0 }, { (short)(left + 2 * half - 8), 8, 0 } };
            wide_parts(1, columns, 3, rows, nparts, x, y);
        } else {
            const WidePart columns[] = { { (short)left, (short)(w - 8), 0 }, { (short)(left + 2 * half - 8), 8, 0 } };
            wide_parts(1, columns, 2, rows, nparts, x, y);
        }
        wide_round(x, y, w, high);
        wide_zone(x, y, w, high, left + 10, top + 8, 2 * half - 20, 26, false);
    }
    wide_show(out);
}

/* The report: at the right, over the world, and below it the question in the
 * place of every text box. */
void wide_save(float width, PcPicture *out) {
    const int s_w = wide_edge(width), left = (s_w - PC_SCREEN_W) / 2, w = 168, x = s_w - w - 5;
    const uint32_t box = wide_pixel(1, 228, 170);
    out->side_layers = 0xE;
    wide_start(width);
    if (wide_pixel(1, 44, 60) == wide_pixel(1, 210, 40)) {   /* it has come */
        wide_copy(1, 44, 13, w, 86, x, 4);
        for (int y = 45; y < 80; y++) {   /* YES lies over the edge of it */
            wide_copy(1, 209, 40, 3, 1, x + w - 3, 4 + y);
        }
        wide_fill(x + w - 3, 4 + 80, 3, 4, wide_pixel(1, 209, 40));
        wide_fill(x + w - 2, 4 + 80, 2, 4, wide_pixel(1, 211, 40));
        wide_fill(x + w - 5, 4 + 84, 5, 2, wide_pixel(1, 120, 97));
        wide_round(x, 4, w, 86);
    }
    if ((box & 0xF0F0F0) == 0xF0F0F0) {
        wide_copy(1, 2, 145, 252, 46, left + 2, 145);
        wide_round(left + 2, 145, 252, 46);
        wide_zone(left + 2, 145, 252, 46, 60, 150, 100, 36, false);
    }
    if (g_pc_yes_no.there) {
        const int from = wide_yes_no(left + 254, 113, 4);
        for (int i = 0; i < 2; i++) {
            wide_round(from + i * (g_pc_yes_no.w + 2), 113, g_pc_yes_no.w - 2, g_pc_yes_no.h - 2);
        }
    }
    wide_show(out);
}

/* The options as they are, and at their side the frame of the text boxes that
 * is chosen: a smaller one, before the ground of the top screen. */
void wide_options(float width, PcPicture *out) {
    int w;
    s_wide_w = wide_edge(width);
    out->world = false;
    wide_start(width);
    for (int y = 0; y < WIDE_H; y++) {   /* light above, as the touch screen, and dark below */
        wide_fill(0, y, s_wide_w, 1, wide_pixel(0, 1, y < 129 ? 120 : y < 171 ? 236 - y : 10));
    }
    const int x = wide_beside(&w) + PC_SCREEN_W, high = 46;
    if (w >= 44) {
        const int in = w - 6 - 12 - 26;
        const WidePart columns[] = { { 2, 12, 0 }, { 200, 0, (short)in }, { 228, 26, 0 } };
        const WidePart rows[] = { { 145, (short)high, 0 } };
        wide_parts(0, columns, 3, rows, 1, x + 3, 135);
    }
    wide_show(out);
}

PcNaming g_pc_naming;

/* Without room at the side: whose name it is stands in a line above the letters. */
static void naming_below(float width, PcPicture *out) {
    enum { LINE = 24 };
    int rows;
    wide_start_for(width, PC_SCREEN_W, WIDE_H + LINE, &rows);
    const int w = wide_edge(width * (float)rows / WIDE_H), left = (w - PC_SCREEN_W) / 2 & ~7, above = rows - WIDE_H;
    for (int x = left % 8 - 8; x < w; x += 8) {
        wide_copy(1, 0, 0, 8, above, x, 0);
        wide_copy(1, 0, 0, 8, WIDE_H, x, above);
    }
    wide_copy(1, 0, 0, PC_SCREEN_W, PC_SCREEN_H, left, above);
    wide_zone(left, above, PC_SCREEN_W, PC_SCREEN_H, 0, 0, PC_SCREEN_W, PC_SCREEN_H, true);
    if (g_pc_naming.question[0] == 0xFFFF) {
        if ((wide_pixel(0, 226, 170) & 0xFF) > 8) {
            wide_stretch(0, 144, 48, 226, rows - 48, w);
        }
    } else {
        const int long_ = wide_width_of(g_pc_naming.question), in = long_ + 8 < 234 ? long_ + 8 : 234;
        const WidePart columns[] = { { 8, 11, 0 }, { 140, 0, (short)in }, { 237, 11, 0 } };
        const WidePart high[] = { { 1, 4, 0 }, { 10, 0, (short)(above - 8) }, { 44, 3, 0 } };
        const int x = left + (PC_SCREEN_W - in - 22) / 2;
        wide_parts(1, columns, 3, high, 3, x, 1);
        wide_text(x + 15, 1 + (above - 1 - 16) / 2, g_pc_naming.question, in - 8, WIDE_INK, WIDE_SHADOW);
    }
    wide_show(out);
}

/* The letters as they are, and beside them whose name it is. What the game says
 * when it is written (where the caught Pokemon went) stands below, over them. */
bool wide_naming(float width, PcPicture *out) {
    int w;
    s_wide_w = wide_edge(width);
    out->world = false;
    if (s_wide_w - PC_SCREEN_W < 78) {
        naming_below(width, out);
        return true;
    }
    wide_start(width);
    for (int x = 0; x < s_wide_w; x += 8) {   /* the stripes of the ground, with their fringes */
        wide_copy(1, 0, 0, 8, WIDE_H, x, 0);
    }
    const int x = wide_beside(&w) + PC_SCREEN_W;
    if (g_pc_naming.question[0] == 0xFFFF) {
        if ((wide_pixel(0, 226, 170) & 0xFF) > 8) {   /* the white of the text box */
            wide_stretch(0, 144, 48, 226, 144, s_wide_w);
        }
        wide_show(out);
        return true;
    }
    const int in = w - 4 - 22;
    const WidePart columns[] = { { 8, 11, 0 }, { 140, 0, (short)in }, { 237, 11, 0 } };
    const WidePart rows[] = { { 1, 4, 0 }, { 10, 0, 50 }, { 44, 3, 0 } };
    wide_parts(1, columns, 3, rows, 3, x, 1);
    const uint16_t *text = g_pc_naming.question;
    wide_words(x + 12, 5, in - 2, 3, text, WIDE_INK, WIDE_SHADOW);
    wide_show(out);
    return true;
}
