/* wide_big_card.c - the Trainer Card in one wide picture: the card itself, and
 * at its right the badges in two columns on the band of the top screen. */
#include "wide_big.h"

#include "wide_ui.h"

#define BAND_W 116

static uint32_t top(int x, int y) {
    return wide_pixel(0, x, y);
}

/* What is behind the pictures there: the band, and below it the pattern. */
static uint32_t ground(int x, int y) {
    return y < 134 ? top(1, y) : top(x, y + 32 > 191 ? y : y + 32);
}

static bool metal(uint32_t p) {
    const int r = p & 255, g = p >> 8 & 255, b = p >> 16 & 255;
    return r < 225 && g + 12 >= r && b + 12 >= g && b < g + 40;
}

/* The picture of leader i (part 0), and the badge over its corner where that is
 * out of the picture (part 1). The badges lie over the next pictures too, which
 * are elsewhere here: there the frame is mended with that of another one. */
static void leader(int i, int part, int x, int y) {
    const int sx = 55 + 48 * (i % 4), sy = 55 + 40 * (i / 4), low = i >= 4;
    for (int b = 0; b < (part ? 48 : 36); b++) {
        for (int a = 0; a < (part ? 50 : 43); a++) {
            uint32_t p = top(sx + a, sy + b);
            if (part == 0) {
                if (low && b < 5 && a >= 33) {
                    p = b < 2 || a > 38 ? top(sx + a, 55 + b) : metal(p) ? top(sx + 32, sy + b) : p;
                } else if (a < 4 && i % 4 != 0 && b > 18) {
                    p = b < 31 && a < 2 ? top(sx + a, sy + 12) : b < 31 ? p : top(103 + a - 48, sy + b);
                }
            } else {
                if (a < 30 || (a < 43 && b < 36) || p == ground(sx + a, sy + b)) {
                    continue;
                }
                if ((!low && b >= 40 && a < 45 && (!metal(p) || (p & 255) > 170)) || (a >= 48 && !metal(p))) {
                    continue;            /* of the next one */
                }
            }
            wide_dot(x + a, y + b, p);
        }
    }
}

bool pc_wide_card(float width, PcPicture *out) {
    static bool s_card;
    const uint32_t band = top(54, 60);
    const int r = band & 255, g = band >> 8 & 255, b = band >> 16 & 255;
    if (g > 40) {
        s_card = g > r + g / 6 && b > r + g / 6 && b < g + g / 6;
    }
    if (!s_card) {
        return pc_wide_signature(width, out);
    }
    int rows, w = wide_start_for(width, 256 + BAND_W, 215, &rows);
    /* the pattern of both screens; on the touch screen it goes on in the same way */
    const int x = (w - 256 - BAND_W) / 3, y = 18 + (rows - 210) / 2;
    for (int j = 0; j < rows; j++) {
        for (int i = 0; i < w; i++) {
            wide_dot(i, j, top((i + 320 - x) % 32, 140 + (j + 320 - y - 24 + 52) % 32));
        }
    }
    for (int j = 3; j < 23; j++) {
        for (int i = 5; i < 109; i++) {      /* LEAGUE BADGES, for here it is above all of them */
            const uint32_t p = top(i, j);
            if (p != top(i + 128, j)) {
                wide_dot(w - BAND_W - (w > 400 ? 8 : 0) - 112 + i, y - 18 + j - 4, p);
            }
        }
    }
    wide_big_part(1, 0, 0, 256, 192, x, y);
    /* the band, upright: its edges as above and below on the top screen */
    const int left = w - BAND_W - x / 2;
    for (int i = 0; i < BAND_W; i++) {
        const int from = i < 10 ? 49 + i : i >= BAND_W - 10 ? 49 + BAND_W - 1 - i : 62;
        wide_fill(left + i, 0, 1, rows, top(1, from));
    }
    const int from_y = (rows - 4 * 41 - 44) / 3 + 1;
    wide_copy(0, 5, 69, 46, 46, left + (BAND_W - 46) / 2, from_y > 0 ? from_y : 0);
    for (int i = 0; i < 16; i++) {
        leader(i % 8, i / 8, left + 9 + 51 * (i % 2), rows - from_y - 4 * 41 - 1 + 41 * (i % 8 / 2));
    }
    wide_show(out);
    return true;
}
