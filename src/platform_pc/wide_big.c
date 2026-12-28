/* wide_big.c - see wide_big.h. */
#include "wide_big.h"

#include "platform_pc.h"
#include "wide_ui.h"

PcBigMenus g_pc_big;

bool pc_wide_big_on(void) {
    return pc_wide_picture() >= WIDE_LEAST;
}

void wide_big_part(int screen, int sx, int sy, int w, int h, int x, int y) {
    wide_copy(screen, sx, sy, w, h, x, y);
    if (screen == 1) {
        wide_zone(x, y, w, h, sx, sy, w, h, true);
    }
}

void wide_big_cut(int screen, int sx, int sy, int w, int h, int x, int y, bool (*around)(uint32_t pixel)) {
    static uint8_t out[PC_SCREEN_H][PC_SCREEN_W];
    static uint16_t next[PC_SCREEN_H * PC_SCREEN_W];
    int n = 0;
    w = w > PC_SCREEN_W ? PC_SCREEN_W : w, h = h > PC_SCREEN_H ? PC_SCREEN_H : h;
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            const bool edge = i == 0 || j == 0 || i == w - 1 || j == h - 1;
            out[j][i] = edge && around(wide_pixel(screen, sx + i, sy + j));
            if (out[j][i]) {
                next[n++] = (uint16_t)(j << 8 | i);
            }
        }
    }
    while (n > 0) {
        const int j = next[--n] >> 8, i = next[n] & 255;
        static const signed char step[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (int k = 0; k < 4; k++) {
            const int a = i + step[k][0], b = j + step[k][1];
            if (a >= 0 && b >= 0 && a < w && b < h && !out[b][a] && around(wide_pixel(screen, sx + a, sy + b))) {
                out[b][a] = 1;
                next[n++] = (uint16_t)(b << 8 | a);
            }
        }
    }
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            if (!out[j][i]) {
                wide_dot(x + i, y + j, wide_pixel(screen, sx + i, sy + j));
            }
        }
    }
    if (screen == 1) {
        wide_zone(x, y, w, h, sx, sy, w, h, true);
    }
}

bool pc_wide_big(PcSituation at, int page, float width, PcPicture *out) {
    if (width < WIDE_LEAST) {
        return false;
    }
    bool done = false;
    switch (at) {
    case PC_AT_SUMMARY:
        done = pc_wide_summary(width, out);
        break;
    case PC_AT_BOX:
        done = pc_wide_box(width, out);
        break;
    case PC_AT_POKEDEX:
        done = pc_wide_dex(width, out);
        break;
    case PC_AT_TRAINER_CARD:
        done = pc_wide_card(width, out);
        break;
    case PC_AT_POKEGEAR:
        done = pc_wide_gear(page, width, out);
        break;
    case PC_AT_FLY_MAP:
        done = pc_wide_fly_map(width, out);
        break;
    case PC_AT_MAIL:
        done = pc_wide_mail(page, width, out);
        break;
    case PC_AT_APRICORN:
        done = pc_wide_apricorn(page, width, out);
        break;
    case PC_AT_VOLTORB_FLIP:
        done = pc_wide_flip(width, out);
        break;
    case PC_AT_ALBUM:
        done = pc_wide_album(width, out);
        break;
    case PC_AT_UNOWN:
        done = pc_wide_unown(page, width, out);
        break;
    case PC_AT_RELEARNER:
        done = pc_wide_relearner(width, out);
        break;
    default:
        break;
    }
    if (done) {
        out->world = false;
    }
    return done;
}
