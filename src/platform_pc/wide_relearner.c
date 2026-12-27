/* wide_relearner.c - choosing a move to teach or to remember, in one wide
 * picture: at the left what the Pokemon knows (the top screen), at the right the
 * list, and the messages below it instead of over its last lines. */
#include "wide_big.h"

#include "wide_menu.h"
#include "wide_menu_parts.h"
#include "wide_ui.h"

#define LIST_Y 24             /* the list and what the move does, on the touch screen */
#define LIST_H 140
#define BOX_Y  144            /* where the text box is on it, down to its end */

/* The list as it was before the text box, or YES and NO, came over it. */
static uint32_t s_list[LIST_H][PC_SCREEN_W];
static bool     s_known;

static void list_seen(void) {
    for (int y = 0; y < LIST_H; y++) {
        for (int x = 0; x < PC_SCREEN_W; x++) {
            s_list[y][x] = wide_pixel(1, x, LIST_Y + y);
        }
    }
    s_known = true;
}

static PcYesNo s_asked;       /* they stay there for a moment after the answer */

static bool hidden(int x, int y) {
    const PcYesNo *b = &s_asked;
    return y >= BOX_Y || (b->there && x >= b->x - 4 && y >= b->y - 4 && y < b->y + 2 * b->h + 4);
}

/* The list; what is hidden is as dark as the rest is now. */
static void list_at(int left, int top) {
    const uint32_t now = wide_pixel(1, 2, 28), was = s_list[28 - LIST_Y][2];   /* the plain ground */
    for (int y = 0; y < LIST_H; y++) {
        for (int x = 0; x < PC_SCREEN_W; x++) {
            uint32_t c = wide_pixel(1, x, LIST_Y + y);
            if (g_pc_big.relearner.message && s_known && hidden(x, LIST_Y + y)) {
                c = 0xFF000000u;
                for (int k = 0; k < 24; k += 8) {
                    const uint32_t full = (was >> k & 255) ? was >> k & 255 : 1, p = (s_list[y][x] >> k & 255) * (now >> k & 255) / full;
                    c |= (p > 255 ? 255 : p) << k;
                }
            }
            wide_dot(left + x, top + y, c);
        }
    }
}

/* What the Pokemon knows, w wide, on the ground of the top screen. */
static void known(int w, int rows, int *face_x, int *face_y) {
    const WidePart header[] = { { 0, 86, 0 }, { 97, 17, 0 }, { 140, 0, (short)(w - 103) } }, high[] = { { 0, 27, 0 } };
    const uint32_t ground = wide_pixel(0, 1, 30);
    wide_fill(0, 0, w, rows, ground);
    wide_parts(0, header, 3, high, 1, 0, 0);
    if (w >= 250) {           /* as on the DS */
        const int x = (w - 244) / 3, y = 27 + (rows - 27 - 138) / 2;
        wide_copy(0, 12, 40, 80, 32, 8 + x, y);
        wide_copy(0, 12, 88, 80, 80, 8 + x, y + 48);
        wide_copy(0, 105, 35, 142, 138, w - 2 - 142 - 6 - x, y);
        *face_x = 8 + x, *face_y = y + 48;
    } else {
        const int y = rows - 138 - 3;
        wide_copy(0, 12, 40, 80, 32, 8, 27 + (y - 27 - 32) / 2);
        *face_x = w - 2 - 82, *face_y = y - 81;
        wide_copy(0, 12, 90, 80, 74, *face_x, *face_y + 2);
        wide_copy(0, 105, 35, 142, 138, (w - 2 - 142) / 2, y);
    }
    wide_fill(w - 2, 0, 1, rows, wide_pixel(0, 140, 11));
    wide_fill(w - 1, 0, 1, rows, wide_pixel(0, 140, 12));
}

/* The two screens do not fade at the same time: all is as dark as the darker one. */
static void fade(float width, PcPicture *out) {
    static int s_frames;
    const uint32_t top = wide_pixel(0, 1, 30) & 255, below = wide_pixel(1, 2, 28) & 255, full = 198;
    const uint32_t light = top < below ? top : below;
    s_frames = light < full - 8 && !g_pc_yes_no.there ? s_frames + 1 : 0;
    if (s_frames > 1 && out->count < PC_PIECES) {
        out->piece[out->count++] = (PcPiece){ -1, 0, 0, 1, 1, 0, 0, width, WIDE_H, 0, 1 - (float)light / (float)full, false, 0 };
    }
}

bool pc_wide_relearner(float width, PcPicture *out) {
    const bool message = g_pc_big.relearner.message;
    int rows, face_x, face_y;
    if (width >= 440) {
        wide_start_for(width, 510, 212, &rows);
    } else {
        wide_start_for(width, 430, 244, &rows);
    }
    const int w = wide_edge(width * (float)rows / WIDE_H);
    const int left = w - PC_SCREEN_W, space = rows - 24 - LIST_H - 48, top = space > 0 ? space / 3 : 0;
    const int list = 24 + (space > 0 ? space * 2 / 3 : 0);

    if (!message || g_pc_yes_no.there) {
        s_asked = g_pc_yes_no;
    }
    if (!message && (wide_pixel(1, 2, 28) & 255) > 150) {
        list_seen();
    }
    known(left, rows, &face_x, &face_y);
    wide_fill(left, 0, PC_SCREEN_W, rows, wide_pixel(1, 2, 28));
    wide_copy(1, 0, 2, PC_SCREEN_W, 20, left, top + 2);
    list_at(left, list);
    wide_zone(left, list + 8, 128, 128, 0, 32, 128, 128, true);
    if (message) {
        wide_copy(1, 2, BOX_Y + 1, 252, 46, left + 2, rows - 47);
        wide_corners(left + 2, rows - 47, 252, 46, wide_pixel(1, 2, 28));
    } else {
        wide_big_part(1, 0, 166, PC_SCREEN_W, 26, left, rows - 26);
    }
    if (g_pc_yes_no.there) {
        wide_yes_no(w - 4, rows - 48 - g_pc_yes_no.h, 4);
    }
    wide_show(out);
    if (left >= 250) {
        wide_screen(out, 0, 12, 88, 80, 80, face_x, face_y);
    } else {                  /* not over the edge of the title */
        wide_screen(out, 0, 24, 88, 68, 6, face_x + 12, face_y);
        wide_screen(out, 0, 12, 94, 80, 74, face_x, face_y + 6);
    }
    fade(width, out);
    return true;
}
