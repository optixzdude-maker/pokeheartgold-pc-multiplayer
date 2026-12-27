/* wide_trade.c - a trade in one wide picture: what the main engine draws, whichever
 * of the DS's screens it is on; the Pokemon's ball goes from one to the other, and
 * the picture goes with it. What is behind goes on to the edges. Before that, both
 * players choose: the chosen Pokemon stand at the side of the team they are from. */
#include "wide_big.h"

#include "battle_wide.h"
#include "wide_menu_parts.h"

#define BOX     (1 << 2 | PC_BATTLE_BOX)
#define CONSOLE (1 << 2 | 1 << 4 | PC_WIDE_SPRITES | PC_WIDE_SKY)
#define CLOUDS  PC_WIDE_LARGER

/* In the order of sTradeSequenceScenes: good-bye, out of the console and up, the
 * sky, both pass each other, the sky again, into the console, welcome. */
static const unsigned k_layers[] = { BOX, CONSOLE, CLOUDS, 0, CLOUDS, CONSOLE, BOX };

#define CARD_W 100            /* the card of a Pokemon, on the top screen */
#define CARD_H 184

static bool choose(float width, PcPicture *out) {
    int rows;
    wide_start_for(width, 2 * CARD_W + PC_SCREEN_W + 20, 200, &rows);
    const int w = wide_edge(width * (float)rows / WIDE_H), left = (w - PC_SCREEN_W) / 2, top = (rows - PC_SCREEN_H) / 2 & ~7;
    /* the strokes behind it: a piece between the two cards; as pale as the touch
     * screen is while a menu is open */
    const uint32_t gap = wide_pixel(1, 128, 40), plain = wide_pixel(0, 115, 0);
    const int pale = (gap & 255) > (plain & 255) ? (int)(((gap & 255) - (plain & 255)) * 256 / (255 - (plain & 255))) : 0;
    for (int y = 0; y < rows; y++) {
        for (int x = 0; x < w; x++) {
            const uint32_t p = wide_pixel(0, 115 + x % 24, (y - top + PC_SCREEN_H) % PC_SCREEN_H);
            uint32_t c = 0xFF000000u;
            for (int k = 0; k < 24; k += 8) {
                c |= ((p >> k & 255) + ((255 - (p >> k & 255)) * (uint32_t)pale >> 8)) << k;
            }
            wide_dot(x, y, c);
        }
    }
    for (int i = 0; i < 2; i++) {
        const int from = 14 + 128 * i, x = i == 0 ? (left - CARD_W) / 2 : w - CARD_W - (left - CARD_W) / 2, y = top + 6;
        wide_copy(0, from + 5, 6, CARD_W - 10, CARD_H, x + 5, y);
        for (int j = 0; j < CARD_H; j++) {   /* its round corners begin at the white edge */
            for (int side = 0; side < 2; side++) {
                bool in = false;
                for (int a = 0; a < 5; a++) {
                    const int at = side == 0 ? a : CARD_W - 1 - a;
                    const uint32_t p = wide_pixel(0, from + at, 6 + j);
                    in = in || (j > 4 && j < CARD_H - 5) || (p & 255) > (plain & 255) + 80;
                    if (in) {
                        wide_dot(x + at, y + j, p);
                    }
                }
            }
        }
    }
    wide_big_part(1, 0, 0, PC_SCREEN_W, PC_SCREEN_H, left, top);
    if (wide_pixel(1, 128, 148) == gap) {   /* the teams go to the edge there; no text box is over them */
        wide_corners(left, top + 32, 128, 120, gap);
        wide_corners(left + 128, top + 32, 128, 120, gap);
    }
    wide_show(out);
    out->world = false;
    return true;
}

bool pc_wide_trade(int page, float width, PcPicture *out) {
    const unsigned scene = (unsigned)g_pc_big.trade.scene;
    if (width < WIDE_LEAST) {
        return false;
    }
    if (page == 1) {
        return choose(width, out);
    }
    out->world = true;
    out->main_engine = true;
    out->side_layers = scene < sizeof k_layers / sizeof k_layers[0] ? k_layers[scene] : 0;
    return true;
}
