/*
 * wide_menu_field.c - what lies over the world in the wide picture: answers to
 * choose from, as buttons no larger than their words above the text box.
 */
#include <string.h>

#include "battle_wide.h"
#include "wide_menu_parts.h"

PcChoice g_pc_choice;

#define ROW 28                /* of the 42 rows of such a button: its edges and the words */

static bool plain(int x, int y, int h, int like) {
    for (int j = 0; j < h; j++) {
        if (wide_pixel(1, x, y + j) != wide_pixel(1, like, y + j)) {
            return false;
        }
    }
    return true;
}

void wide_choice(int page, float width, PcPicture *out) {
    static const PcChoice yes_no = { 2, { { 128, 72 }, { 128, 120 } } };
    const PcChoice *c = page == 1 ? &yes_no : &g_pc_choice;
    const int s_w = wide_edge(width);
    bool two = false;
    int words = 24, lines = 0;

    wide_start(width);
    for (int i = 0; i < c->count; i++) {
        const int half = c->at[i].x == 128 ? 125 : 60, left = c->at[i].x - half, y = c->at[i].y - 8;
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
            if (!plain(x, y, 16, c->at[i].x + half - 9)) {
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
        const int x = right - w - (two && c->at[i].x == 64 ? w + 2 : 0), y = 143 - (lines - line) * (ROW + 1);
        const WidePart rows[] = { { (short)top, 6, 0 }, { (short)(top + 13), 16, 0 }, { (short)(top + 36), 6, 0 } };
        if (page == 1) {
            const WidePart columns[] = { { (short)left, 8, 0 }, { (short)(c->at[i].x - words / 2), (short)words, 0 }, { (short)(left + 2 * half - 8), 8, 0 } };
            wide_parts(1, columns, 3, rows, 3, x, y);
        } else {
            const WidePart columns[] = { { (short)left, (short)(w - 8), 0 }, { (short)(left + 2 * half - 8), 8, 0 } };
            wide_parts(1, columns, 2, rows, 3, x, y);
        }
        wide_round(x, y, w, ROW);
        wide_zone(x, y, w, ROW, left + 10, top + 8, 2 * half - 20, 26, false);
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

/* The letters as they are, and beside them whose name it is. What the game says
 * when it is written (where the caught Pokemon went) stands below, over them. */
bool wide_naming(float width, PcPicture *out) {
    int w;
    s_wide_w = wide_edge(width);
    if (s_wide_w - PC_SCREEN_W < 78) {
        return false;
    }
    out->world = false;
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
