/* wide_mail.c - mail in the one wide picture: a letter with its own paper going
 * on at both sides, the words to choose for it, and the mailbox with the letter
 * in full size beside the list's place. */
#include "wide_big.h"

#include "wide_menu_parts.h"

/* A letter as it is, all of its height, before more of its paper. */
static void letter(float width, PcPicture *out) {
    const int w = wide_edge(width), left = (w - PC_SCREEN_W) / 2;
    enum { FROM = 6, TO = 16 };         /* nothing is written on these columns */
    const bool asked = wide_pixel(1, 4, 168) != wide_pixel(1, 4, 100);   /* a text box lies over the letter's edge */
    wide_start(width);
    for (int x = 0; x < w; x++) {
        if (x >= left && x < left + PC_SCREEN_W) {
            continue;
        }
        const bool right = x >= left;
        int at = (right ? x - left - PC_SCREEN_W : left - 1 - x) % (2 * (TO - FROM));
        at = FROM + (at < TO - FROM ? at : 2 * (TO - FROM) - 1 - at);   /* to and fro, so that no seam is seen */
        for (int y = 0; y < WIDE_H; y++) {
            const int from_y = y < 6 ? 11 - y : asked && y > 144 ? 289 - y : y > 184 ? 369 - y : y;
            const uint32_t p = wide_pixel(1, right ? PC_SCREEN_W - 1 - at : at, from_y);
            wide_dot(x, y, 0xFF000000u | (p >> 2 & 0x3F3F3F) * 3);
        }
    }
    wide_big_part(1, 0, 0, PC_SCREEN_W, WIDE_H, left, 0);
    wide_show(out);
}

/* The words: the sentence is at the lower edge of the top screen while a word is
 * looked for, so that edge is shown above the touch screen. */
static void words(float width, PcPicture *out) {
    int rows, w = wide_start_for(width, PC_SCREEN_W, WIDE_H + 48, &rows);
    const int left = (w - PC_SCREEN_W) / 2, above = rows - WIDE_H;
    /* the frame of the text box is on the columns of the dots, and so is the arrow of the slider */
    const bool slider = wide_pixel(1, 3, 64) != wide_pixel(1, 0, 64);
    for (int y = 0; y < rows; y++) {
        const int screen = y >= above, from_y = screen ? y - above : WIDE_H - above + y;
        const bool plain = screen && (from_y >= 156 || (slider && from_y >= 52 && from_y < 76));
        for (int x = 0; x <= w; x++) {
            const int from_x = x - left;
            wide_dot(x, y, from_x >= 0 && from_x < PC_SCREEN_W ? wide_pixel(screen, from_x, from_y)
                                                               : wide_pixel(screen, plain ? 0 : (from_x + PC_SCREEN_W * 4) % 4, from_y));
        }
    }
    wide_zone(left, above, PC_SCREEN_W, WIDE_H, 0, 0, PC_SCREEN_W, WIDE_H, true);
    wide_show(out);
}

/* The sign with the envelope, as narrow as there is room, and MAILBOX on it. */
static void sign(int x, int y, int w) {
    const int plain = w - 4 - 66 - 7, half = plain / 2;
    const WidePart columns[] = { { 11, 4, 0 }, { 40, 0, (short)half }, { 95, 66, 0 }, { 40, 0, (short)(plain - half) }, { 241, 7, 0 } };
    const WidePart rows[] = { { 30, 154, 0 } };
    /* its upper left corner is below the name: made of the right one */
    const WidePart upper_columns[] = { { 11, 4, 0 }, { 120, 0, (short)(w - 11) }, { 241, 7, 0 } }, upper[] = { { 11, 19, 0 } };
    const WidePart plate[] = { { 5, 8, 0 }, { 26, 52, 0 }, { 91, 9, 0 } }, name[] = { { 4, 26, 0 } };
    wide_parts(0, upper_columns, 3, upper, 1, x, y + 11);
    wide_parts(0, columns, 5, rows, 1, x, y + 30);
    wide_parts(0, plate, 3, name, 1, x - 2, y + 4);
    const uint32_t ground = wide_pixel(0, 0, 100);
    for (int j = 0; j < WIDE_H; j++) {      /* where that shows beside it, the bands of the list go on */
        for (int i = -2; i < w; i++) {
            if (wide_canvas()[(y + j) * WIDE_W + x + i] == ground) {
                wide_dot(x + i, y + j, wide_pixel(1, 0, j));
            }
        }
    }
}

static void mailbox(float width, PcPicture *out) {
    int rows, w = wide_start_for(width, 340, WIDE_H, &rows);
    const int y0 = (rows - WIDE_H) / 2;
    int room = w - PC_SCREEN_W - 2;
    room = room > 150 ? 150 : room;
    const int left = (w - PC_SCREEN_W - room - 2) / 2, x = left + PC_SCREEN_W;
    for (int y = 0; y < rows; y++) {
        wide_fill(0, y, w + 1, 1, wide_pixel(1, 0, y < y0 ? 0 : y - y0 >= WIDE_H ? WIDE_H - 1 : y - y0));
    }
    if (!g_pc_big.mail.reading) {
        wide_big_part(1, 0, 0, PC_SCREEN_W, WIDE_H, left, y0);
        sign(x, y0, room);
        wide_show(out);
        return;
    }
    wide_copy(0, 2, 3, 252, 186, left + 2, y0 + 3);
    /* whose it is, as short as its name, and CLOSE */
    const WidePart columns[] = { { 36, 60, 0 }, { 122, 18, 0 } }, plate[] = { { 59, 26, 0 } };
    wide_parts(1, columns, 2, plate, 1, x + (room - 78) / 2, y0 + 20);
    wide_big_part(1, 194, 164, 60, 24, x + (room - 60) / 2, y0 + 164);
    wide_show(out);
}

bool pc_wide_mail(int page, float width, PcPicture *out) {
    switch (page) {
    case 1:
        letter(width, out);
        break;
    case 2:
        words(width, out);
        break;
    case 3:
        mailbox(width, out);
        break;
    default:                                /* between two of them it is dark */
        wide_start(width);
        wide_fill(0, 0, wide_edge(width), WIDE_H, WIDE_RGB(0, 0, 0));
        wide_show(out);
        break;
    }
    return true;
}
