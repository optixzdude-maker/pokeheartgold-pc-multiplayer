/*
 * wide_menu_party.c - the party over the whole wide picture: the list as on the
 * touch screen, dot for dot, and at its side a card with the one the cursor is
 * on, in the frame that rises on the other screen of the DS.
 */
#include <string.h>

#include "ui_pc.h"
#include "wide_chosen.h"
#include "wide_menu_parts.h"

#define WHITE WIDE_RGB(255, 255, 255)
#define SKY   WIDE_RGB(148, 214, 255)      /* the shadow of the letters on that frame */

void wide_picture(const uint32_t *pixels, int w, int h, int x, int y) {
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            if (pixels[j * w + i] != 0) {
                wide_dot(x + i, y + j, wide_lit(pixels[j * w + i]));
            }
        }
    }
}

static void centred(int x, int y, int w, const uint16_t *text, uint32_t ink, uint32_t shadow) {
    int long_ = wide_width_of(text) - 1;
    wide_text(x + (w - (long_ > w ? w : long_)) / 2, y, text, w, ink, shadow);
}

int wide_words(int x, int y, int w, int lines, const uint16_t *text, uint32_t ink, uint32_t shadow) {
    const uint16_t space = ui_character(' ');
    int used = 0;
    while (*text != 0xFFFF && used < lines) {
        uint16_t line[24];
        int n = 0, fits = 0;
        while (text[n] != 0xFFFF && n < 23) {
            line[n] = text[n];
            n++;
            line[n] = 0xFFFF;
            if ((text[n] == 0xFFFF || text[n] == space) && (fits == 0 || used == lines - 1 || wide_width_of(line) - 1 <= w)) {
                fits = n;
            }
        }
        line[fits] = 0xFFFF;
        centred(x, y + 15 * used++, w, line, ink, shadow);
        text += fits;
        text += *text == space;
    }
    return used;
}

/* The frame of the top screen as a card. */
static void card(int x, int y, int w, int h) {
    const WidePart columns[] = { { 0, 6, 0 }, { 126, 0, (short)(w - 12) }, { 250, 6, 0 } };
    const WidePart rows[] = { { 143, 28, 0 }, { 185, 0, (short)(h - 31) }, { 144, 0, 2 }, { 143, 1, 0 } };
    wide_parts(0, columns, WIDE_N(columns), rows, WIDE_N(rows), x, y);
}

void wide_chosen_card(int x, int w, int y, bool moves, uint32_t ink, uint32_t shadow) {
    const PcChosen *c = &g_pc_chosen;
    const int in = x + 5, room = w - 10;
    const bool high = y < 20;
    if (!c->there) {
        return;
    }
    if (w < 78) {
        wide_picture(c->icon, 32, 32, x + (w - 32) / 2, y + 8);
        centred(in, y + 42, room, c->name, ink, shadow);
        if (c->holds) {
            wide_picture(c->thing, 32, 32, x + (w - 32) / 2, y + 64);
            wide_words(in, y + 96, room, high ? 4 : 2, c->item, ink, shadow);
        }
        return;
    }
    if (high) {
        wide_picture(c->face, 80, 80, x + (w - 80) / 2, y + 4);
        centred(in, y + 82, room, c->name, ink, shadow);
        if (c->holds) {
            wide_picture(c->thing, 32, 32, x + w - 35, y + 54);
            centred(in, y + 164, room, c->item, ink, shadow);
        }
    } else {
        wide_picture(c->face, 80, 80, x + (w - 80) / 2, y);
        if (!moves && c->holds) {
            wide_picture(c->thing, 32, 32, x + (w - 32) / 2, y + 74);
            wide_words(in, y + 106, room, 2, c->item, ink, shadow);
        }
    }
    for (int i = 0; moves && i < c->moves; i++) {
        wide_text(in + 1, y + (high ? 101 : 79) + 15 * i, c->move[i].name, room, ink, shadow);
    }
}

int wide_beside(int *side) {
    const int more = s_wide_w - PC_SCREEN_W, w = more > 110 ? 110 : more;
    const int x = (more - w) / 2;
    *side = w;
    wide_copy(1, 0, 0, PC_SCREEN_W, PC_SCREEN_H, x, 0);
    wide_zone(x, 0, PC_SCREEN_W, PC_SCREEN_H, 0, 0, PC_SCREEN_W, PC_SCREEN_H, true);
    return x;
}

int s_wide_w;

void wide_party(float width, PcPicture *out) {
    s_wide_w = wide_edge(width);
    out->world = false;
    wide_start(width);
    wide_fill(0, 0, s_wide_w, WIDE_H, wide_pixel(1, 0, 0));
    int w, x = wide_beside(&w) + PC_SCREEN_W;
    /* the frame has risen, and the list is not dark: the DS lights one screen after the other */
    if (wide_pixel(0, 126, 146) != wide_pixel(0, 126, 142) && wide_pixel(1, 0, 0) != 0xFF000000u) {
        wide_light(wide_pixel(0, 126, 188), WIDE_RGB(57, 74, 74));
        card(x + 1, 4, w - 3, 184);
        wide_chosen_card(x + 1, w - 3, 4, true, wide_lit(WHITE), wide_lit(SKY));
    }
    wide_show(out);
}
