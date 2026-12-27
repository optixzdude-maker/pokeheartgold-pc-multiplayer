/* wide_big_summary.c - the summary of a Pokemon in one wide picture: what the
 * touch screen and the top screen tell side by side on the coloured page, the
 * team one below the other, and the Pokemon at the right. */
#include "wide_big.h"

#include "pokemon_summary_internal.h"
#include "wide_ui.h"

#define MON_W 92              /* the column with the Pokemon */
#define TEAM_W 42

/* The coloured page: open at the left and above, its edge as on the top screen. */
static void page(int right, int bottom, uint32_t colour, uint32_t pale) {
    wide_fill(0, 0, right, bottom, colour);
    for (int y = 0; y < bottom; y++) {
        wide_copy(0, 147, 100, 5, 1, right - 5, y);
    }
    for (int j = 0; j < 8; j++) {      /* its upper corner, turned over */
        for (int x = 0; j < 5 && x < right - 12; x++) {
            wide_dot(x, bottom - 1 - j, wide_pixel(0, 100, 13 + j));
        }
        bool in = false;
        for (int i = 11; i >= 0; i--) {
            uint32_t p = wide_pixel(0, 140 + i, 13 + j);
            in = in || ((p & 255) < 90 && (p >> 8 & 255) < 90 && (p >> 16 & 255) < 90);
            wide_dot(right - 12 + i, bottom - 1 - j, in ? p : pale);
        }
    }
}

/* The frame around the name or the item, which goes over the edge at the right. */
static void plate(int sy, int h, int x, int y, int w) {
    const WidePart columns[] = { { 156, 93, 0 }, { 250, 0, (short)(w > 93 ? w - 93 : 1) } }, rows[] = { { (short)sy, (short)h, 0 } };
    wide_parts(0, columns, 2, rows, 1, x, y);
}

/* The team as last seen, for when the move's page hides it: only to look at. */
static uint32_t s_team[6][32][40];
static bool     s_team_known;

static void team(int x, int y, bool there, uint32_t pale) {
    for (int i = 0; i < 6; i++) {
        const int sx = i & 1 ? 203 : 163, sy = (i & 1 ? 46 : 38) + 32 * (i / 2);
        if (there) {
            wide_big_part(1, sx, sy, 40, 32, x, y + 32 * i);
        }
        for (int j = 0; j < 32; j++) {
            for (int k = 0; k < 40; k++) {
                if (there) {
                    s_team[i][j][k] = wide_pixel(1, sx + k, sy + j);
                } else {
                    wide_dot(x + k, y + 32 * i + j, ((s_team[i][j][k] >> 1 & 0x7F7F7F) + (pale >> 1 & 0x7F7F7F)) | 0xFF000000u);
                }
            }
        }
    }
    s_team_known = true;
}

bool pc_wide_summary(float width, PcPicture *out) {
    const int state = g_pc_big.summary.state, at = g_pc_big.summary.page;
    static bool s_details;    /* what the chosen move does is there */
    static bool s_ribbon;     /* ...or the chosen ribbon */
    /* a move to forget: its four and the new one, or the button; no tabs and no team */
    const bool forget = g_pc_big.summary.mode == POKEMON_SUMMARY_MODE_FORGET_MOVE;
    if (at == POKEMON_SUMMARY_PAGE_CONDITION) {
        return false;
    }
    int rows, w = wide_start_for(width, 434, 224, &rows);
    if (state != POKEMON_SUMMARY_STATE_FLASH_BUTTON) {
        s_details = state >= POKEMON_SUMMARY_STATE_SLIDE_IN_MOVE_INFO && state <= POKEMON_SUMMARY_STATE_FORGET_MOVE_CONFIRM_INPUT;
        s_ribbon = state >= POKEMON_SUMMARY_STATE_OPEN_RIBBON_LIST && state <= POKEMON_SUMMARY_STATE_RIBBON_PAGE_DOWN;
    }
    if (state == POKEMON_SUMMARY_STATE_START_FADE_IN) {
        s_team_known = false;
    }
    const uint32_t colour = wide_pixel(1, 2, 2), pale = wide_pixel(0, 200, 27), dark = wide_pixel(0, 200, 29);
    const int right = w - MON_W - (forget ? 6 : TEAM_W + 2), bottom = rows - (forget ? 8 : 29);
    wide_fill(0, 0, w, rows, pale);
    page(right, bottom, colour, pale);
    /* the tabs hang on the page's lower edge */
    if (!forget) {
        wide_big_part(1, 0, 163, 146, 27, 0, bottom);
    }
    if (at >= 0 && at < 3 && !forget) {             /* and the one of this page points into it */
        const int middle = at == 0 ? 24 : at == 1 ? 71 : 120;
        wide_copy(1, middle - 7, 158, 15, 5, middle - 7, bottom - 5);
    }

    const int inside = right - 5, high = 166, top = 20 + (bottom - 5 - 20 - high) / 2;
    if (forget) {
        const int x = (inside - 258) / 2, y = (bottom - 5 - 187) / 2;
        wide_big_part(1, 0, 3, 130, 187, x, y);
        wide_copy(1, 128, 5, 128, 157, x + 128, y + 2);
        wide_fill(x + 256, y + 2, 2, 157, dark);
    } else if (s_details) {
        const int x = (inside - 258) / 2;
        wide_big_part(1, 0, 3, 128, 155, x, top);
        wide_copy(1, 128, 5, 128, 157, x + 128, top + 2);
        wide_fill(x + 256, top + 2, 2, 157, dark);
    } else {
        const bool both = at != POKEMON_SUMMARY_PAGE_RIBBONS || g_pc_big.summary.athlete;
        const int gap = (inside - 146 - 146) / 3 > 0 ? (inside - 146 - 146) / 3 : 0, xa = both ? gap : (inside - 146) / 2, xb = inside - gap - 146;
        /* what the touch screen tells */
        wide_copy(1, 158, 9, 88, 15, xa + 6, top - 16);
        if (at == POKEMON_SUMMARY_PAGE_INFO) {
            wide_big_part(1, 1, 3, 146, 151, xa, top);
            wide_copy(1, 50, 152, 89, 6, xa + 49, top + 149);
        } else {
            wide_big_part(1, 1, 3, at == POKEMON_SUMMARY_PAGE_STATS ? 131 : 146, s_ribbon ? 122 : 155, xa, top);
        }
        /* what the top screen tells */
        if (both) {
            wide_copy(0, 158, 9, 88, 15, xb + 6, top - 16);
            wide_copy(0, 1, 21, 146, 166, xb, top + 2);
        }
        if (at == POKEMON_SUMMARY_PAGE_STATS) {
            wide_fill(xb, top + 2 + 112, 1, 53, dark);
        } else if (at == POKEMON_SUMMARY_PAGE_RIBBONS && !s_ribbon) {
            wide_fill(xa, top + 135, 2, 18, dark), wide_fill(xa + 146, top + 135, 2, 18, dark);
        }
    }
    const bool there = !s_details && !s_ribbon;
    if (forget) {
    } else if (g_pc_big.summary.kind != POKEMON_SUMMARY_BOX_MON_ARRAY && (there || s_team_known)) {
        team(right + 2, (rows - 28 - 192) / 2 > 0 ? (rows - 28 - 192) / 2 : 0, there, pale);
    } else if (g_pc_big.summary.kind == POKEMON_SUMMARY_BOX_MON_ARRAY && there) {
        wide_big_part(1, 193, 38, 43, 92, right + 1, (rows - 28 - 92) / 2);
    }
    /* the Pokemon */
    const int x = w - MON_W;
    plate(28, 35, x, 6, MON_W);
    plate(156, 35, x, 146, MON_W);
    wide_fill(x + 2, 181, MON_W, 2, dark);
    if (s_ribbon) {
        wide_big_part(1, 0, 126, 256, 66, 0, rows - 66);
        wide_fill(256, rows - 65, 3, 65, dark);
    } else {
        wide_big_part(1, 189, 164, 61, 26, w - 66, rows - 28);
    }
    wide_show(out);
    wide_screen(out, 0, 156, 64, 90, 92, x, 46);
    return true;
}
