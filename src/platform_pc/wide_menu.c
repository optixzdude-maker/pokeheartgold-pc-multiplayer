/* wide_menu.c - see wide_menu.h: which menu, and the parts they share. */
#include "wide_menu.h"

#include <string.h>

#include "battle_wide.h"
#include "ui_pc.h"
#include "wide_menu_parts.h"

PcItemMenu g_pc_item_menu;
PcYesNo    g_pc_yes_no;

bool pc_wide_menus(void) {
    return pc_wide_picture() >= WIDE_LEAST;
}

void pc_wide_line(uint16_t *to, int most, const uint16_t *from, int size) {
    int n = 0;
    for (int i = 0; from != NULL && i < size && n < most - 1 && from[i] != 0xFFFF; i++) {
        if (from[i] == 0xFFFE) {   /* a colour: the code, how many more, these */
            i += 2 + (i + 2 < size ? from[i + 2] : 0);
        } else if (from[i] == 0xE000) {
            to[n++] = ui_character(' ');
        } else {
            to[n++] = from[i];
        }
    }
    to[n] = 0xFFFF;
}

void pc_wide_name(uint16_t to[24], const uint16_t *from, int size) {
    pc_wide_line(to, 24, from, size);
}

void pc_wide_lines(uint16_t to[3][48], const uint16_t *from, int size) {
    int line = 0, n = 0;
    to[0][0] = to[1][0] = to[2][0] = 0xFFFF;
    for (int i = 0; from != NULL && i < size && from[i] != 0xFFFF; i++) {
        if (from[i] == 0xE000 || from[i] == 0x25BC || from[i] == 0x25BD) {
            if (++line == 3) {
                return;
            }
            n = 0;
        } else if (from[i] == 0xFFFE) {
            i += 2 + (i + 2 < size ? from[i + 2] : 0);
        } else if (n < 47) {
            to[line][n++] = from[i];
            to[line][n] = 0xFFFF;
        }
    }
}

static int s_light[3] = { 256, 256, 256 };

void wide_light(uint32_t now, uint32_t full) {
    for (int i = 0; i < 3; i++) {
        const int is = now >> 8 * i & 255, was = full >> 8 * i & 255;
        s_light[i] = is >= was - 4 ? 256 : is * 256 / was;
    }
}

uint32_t wide_lit(uint32_t colour) {
    uint32_t c = 0xFF000000u;
    for (int i = 0; i < 3; i++) {
        c |= ((colour >> 8 * i & 255) * (uint32_t)s_light[i] >> 8) << 8 * i;
    }
    return c;
}

int wide_edge(float width) {
    int w = (int)width;
    w += width > (float)w;
    return w > WIDE_W ? WIDE_W : w;
}

void wide_stretch(int screen, int sy, int h, int at, int y, int w) {
    const WidePart columns[] = { { 0, (short)at, 0 }, { (short)at, 0, (short)(w - PC_SCREEN_W) }, { (short)at, (short)(PC_SCREEN_W - at), 0 } };
    const WidePart rows[] = { { (short)sy, (short)h, 0 } };
    wide_parts(screen, columns, w > PC_SCREEN_W ? 3 : 1, rows, 1, 0, y);
    if (w <= PC_SCREEN_W) {
        wide_copy(screen, 0, sy, w, h, 0, y);
    }
}

void wide_column(int screen, int sx, int sy, int h, int x, int y, int w) {
    for (int j = 0; j < h; j++) {
        wide_fill(x, y + j, w, 1, wide_pixel(screen, sx, sy + j));
    }
}

void wide_corners(int x, int y, int w, int h, uint32_t colour) {
    static const char cut[] = { 2, 1 };
    for (int j = 0; j < 2; j++) {
        for (int i = 0; i < cut[j]; i++) {
            wide_dot(x + i, y + j, colour), wide_dot(x + w - 1 - i, y + j, colour);
            wide_dot(x + i, y + h - 1 - j, colour), wide_dot(x + w - 1 - i, y + h - 1 - j, colour);
        }
    }
}

int wide_yes_no(int right, int y, int gap) {
    const PcYesNo *b = &g_pc_yes_no;
    const int w = b->w - 2, h = b->h - 2;
    int x = right - 2 * w - gap;
    for (int i = 0; i < 2; i++) {
        const uint32_t behind = wide_pixel(1, b->x, b->y);
        wide_copy(1, b->x + 1, b->y + 1 + i * b->h, w, h, x + i * (w + gap), y);
        wide_corners(x + i * (w + gap), y, w, h, behind);
        wide_zone(x + i * (w + gap), y, w, h, b->x + 4, b->y + 4 + i * b->h, b->w - 8, b->h - 8, false);
    }
    g_pc_yes_no.row = true;
    return x;
}

bool wide_page_new(int page) {
    static int s_page, s_since;
    static unsigned s_serial;
    if (pc_picture_serial() != s_serial + 1) {
        s_since = 3;              /* it has just been opened: nothing is there from before */
        s_page = page;
    }
    s_serial = pc_picture_serial();
    s_since = page == s_page ? s_since + 1 : 0;
    s_page = page;
    if (s_since < 3) {
        pc_picture_wait(4);
    }
    return s_since < 3;
}

bool pc_wide_menu(PcSituation at, int page, float width, PcPicture *out) {
    g_pc_yes_no.row = false;
    if (width < WIDE_LEAST) {
        return false;
    }
    switch (at) {
    case PC_AT_BAG:
    case PC_AT_SHOP:
        wide_items(at, page, width, out);
        return true;
    case PC_AT_FIELD_CHOICE:
        wide_choice(page, width, out);
        return true;
    case PC_AT_HATCH:
    case PC_AT_EVOLUTION:
        if (page != 1) {
            return false;
        }
        out->side_layers = 1 << 2 | 1 << 3 | 1 << 4 | PC_BATTLE_WIDE | PC_BATTLE_BOX;
        wide_choice(1, width, out);
        return true;
    case PC_AT_SAVE:
        wide_save(width, out);
        return true;
    case PC_AT_OPTIONS:
        wide_options(width, out);
        return true;
    case PC_AT_NAMING:
        return wide_naming(width, out);
    case PC_AT_PARTY:
        wide_party(width, out);
        return true;
    case PC_AT_BATTLE_BAG:
        wide_battle_bag(page, width, out);
        return true;
    case PC_AT_BATTLE_PARTY:
        wide_battle_party(page, width, out);
        return true;
    default:
        return false;
    }
}
