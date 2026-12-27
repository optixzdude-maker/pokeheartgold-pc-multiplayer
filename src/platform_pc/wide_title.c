/* wide_title.c - see wide_title.h. The film shows one landscape on both screens,
 * or something on only one of them: the picture is the screen where it happens,
 * and its backgrounds go on at the sides (pc_ppu_ask_wide). */
#include "wide_title.h"

#include <string.h>

#include "nitro/ppu_pc.h"
#include "platform_pc.h"
#include "render3d.h"
#include "wide_menu_parts.h"

static struct { PcTitlePart part; int step, age; } s_now;

void pc_title_mark(PcTitlePart part, int step) {
    s_now.part = part;
    s_now.step = step;
    s_now.age = 0;
}

static uint32_t faded(uint32_t p, int of256) {
    return 0xFF000000u | ((p & 255) * (uint32_t)of256 >> 8) | ((p >> 8 & 255) * (uint32_t)of256 >> 8) << 8 | ((p >> 16 & 255) * (uint32_t)of256 >> 8) << 16;
}

static bool one_colour(int screen) {
    const uint32_t *fb = pc_gfx_framebuffer(screen == 0 ? PC_SCREEN_TOP : PC_SCREEN_BOTTOM);
    for (int i = 1; i < PC_SCREEN_W * PC_SCREEN_H; i++) {
        if (fb[i] != fb[0]) {
            return false;
        }
    }
    return true;
}

/* h rows of a screen from sy on, that begins at `left`, with what goes on beside it. */
static void landscape(int screen, int left, int sy, int h, int y, int w) {
    const uint32_t *wide = pc_ppu_wide(screen);
    for (int j = 0; j < h; j++) {
        for (int x = 0; x < w; x++) {
            int from = x - left;
            if (from > PC_SCREEN_W + PC_PPU_SIDE - 1 && left < 1) {
                from = 2 * (PC_SCREEN_W + PC_PPU_SIDE) - 1 - from;   /* mirrored once more */
            }
            if (wide != NULL && from >= -PC_PPU_SIDE && from < PC_SCREEN_W + PC_PPU_SIDE) {
                wide_dot(x, y + j, wide[(sy + j) * PC_PPU_WIDE + PC_PPU_SIDE + from]);
            } else {
                wide_dot(x, y + j, wide_pixel(screen, from < 0 ? 0 : from > 255 ? 255 : from, sy + j));
            }
        }
    }
}

/* A screen in the middle, and its first and last column up to the edges. */
static void plain(int screen, int w) {
    const int left = (w - PC_SCREEN_W) / 2;
    wide_column(screen, 0, 0, WIDE_H, 0, 0, left);
    wide_column(screen, PC_SCREEN_W - 1, 0, WIDE_H, left + PC_SCREEN_W, 0, w - left - PC_SCREEN_W);
    wide_copy(screen, 0, 0, PC_SCREEN_W, WIDE_H, left, 0);
    if (screen == 1) {
        wide_zone(left, 0, PC_SCREEN_W, WIDE_H, 0, 0, PC_SCREEN_W, WIDE_H, true);
    }
}

/* ------------------------------------------------------------- the film */

enum { SUNSET, FIELDS, TOWNS, STARTERS, SEA };
#define SUNSET_LOGO 4         /* INTRO_SCENE1_WAIT_GAMEFREAK: the name of its makers */
#define TOWNS_OVER 7          /* INTRO_SCENE3_APPEAR_RIVAL: from now on on the touch screen */
#define TOWNS_FACES 12        /* INTRO_SCENE3_APPEAR_ENTEI: their pictures end at the edges */

#define BAND_Y 52             /* of the two bands with the starters, on each screen */
#define BAND_H 88

static void film(int scene, int w, PcPicture *out) {
    enum { O = PC_BG_ONCE, M = PC_BG_MIRROR, E = PC_BG_EDGE, A = PC_BG_MAP, L = PC_BG_LAND };
    static const uint8_t how[5][2][4] = {
        { { O, M, M, M }, { O, O, M, M } },
        { { A, L, A, A }, { A, A, A, A } },
        { { O, O, O, O }, { E, E, E, E } },
        { { O, O, E, E }, { O, O, E, E } },
        { { M, M, M, M }, { M, M, M, M } },
    };
    static const uint8_t none[4] = { O, O, O, O };
    const int step = scene >> 4, middle = (w - PC_SCREEN_W) / 2;
    scene = (scene & 15) > SEA ? SEA : scene & 15;
    pc_ppu_ask_wide(how[scene][0], scene == TOWNS && step >= TOWNS_FACES ? none : how[scene][1]);
    const bool towns = scene == TOWNS && step < TOWNS_OVER;
    if (towns && r3d_screen() == 0) {
        out->world = true;
        out->side_layers = 0;
        return;
    }
    if (scene == STARTERS) {
        const int gap = (WIDE_H - 2 * BAND_H) / 3, lower = 2 * gap + BAND_H + 1, three = r3d_screen();
        wide_fill(0, 0, w, WIDE_H, wide_pixel(0, 0, 0));
        landscape(0, middle, BAND_Y, BAND_H, gap, w);
        landscape(1, middle, BAND_Y, BAND_H, lower, w);
        wide_show(out);
        if (three >= 0) {     /* what flies about is not in the framebuffer */
            wide_screen(out, three, 0, BAND_Y, PC_SCREEN_W, BAND_H, middle, three == 0 ? gap : lower);
        }
    } else if (scene == SUNSET && step < SUNSET_LOGO && !one_colour(0)) {   /* whose game it is, and the notice */
        wide_fill(0, 0, w, WIDE_H, wide_pixel(0, 0, 0));
        wide_copy(0, 0, 56, PC_SCREEN_W, 72, middle, 36);
        wide_copy(1, 0, 84, PC_SCREEN_W, 44, middle, 122);
        wide_show(out);
    } else {
        const int screen = scene == FIELDS || towns ? 0 : 1;
        landscape(screen, scene == SEA ? 0 : middle, 0, WIDE_H, 0, w);   /* what sits by the sea is cut at the left */
        wide_show(out);
    }
    wide_zone(0, 0, w, WIDE_H, 0, 0, PC_SCREEN_W, WIDE_H, true);
}

/* ------------------------------------------------------------ the title */

/* A line of the game's letters on the canvas; those that are white get a dark
 * edge, as they are before the clouds now. */
static void letters(const uint32_t *layer, int sx, int sy, int w, int h, int x, int y, bool edge) {
    for (int pass = edge ? 0 : 1; pass < 2; pass++) {
        for (int j = 0; j < h; j++) {
            for (int i = 0; i < w; i++) {
                const uint32_t p = layer[(sy + j) * PC_SCREEN_W + sx + i];
                if (p != 0 && pass == 0) {
                    wide_dot(x + i + 1, y + j, WIDE_INK), wide_dot(x + i - 1, y + j, WIDE_INK);
                    wide_dot(x + i, y + j + 1, WIDE_INK), wide_dot(x + i, y + j - 1, WIDE_INK);
                } else if (p != 0) {
                    wide_dot(x + i, y + j, p);
                }
            }
        }
    }
}

/* The great bird of the touch screen is the picture, further to the right, and
 * the name of the game stands before it at the left. */
static void logo(int w, PcPicture *out) {
    static uint32_t s_layer[PC_SCREEN_W * PC_SCREEN_H];
    enum { NAME = 2, MAKER = 1, X = 16, Y = 14, W = 234, H = 144, MAKER_X = 96, MAKER_Y = 176, AT = 300, START = 3, START_X = 70, START_Y = 144, START_W = 116 };
    int alpha;

    const float width = (float)w, k = 0.66f;
    out->side_layers = 0;
    out->world = out->touch_world = true;
    out->beside = 54;
    wide_fill(0, 0, WIDE_W, WIDE_H, 0);
    pc_ppu_background(1, NAME, s_layer, &alpha);
    for (int y = 0; y < PC_SCREEN_H; y++) {
        for (int x = 0; x < PC_SCREEN_W; x++) {
            const uint32_t p = s_layer[y * PC_SCREEN_W + x];
            wide_dot(x, y, p == 0 ? 0 : (p & 0xFFFFFF) | (uint32_t)(alpha * 255 / 16) << 24);
        }
    }
    pc_ppu_background(1, MAKER, s_layer, &alpha);
    letters(s_layer, MAKER_X, MAKER_Y, PC_SCREEN_W - MAKER_X, PC_SCREEN_H - MAKER_Y, AT, MAKER_Y, true);
    pc_ppu_background(0, START, s_layer, &alpha);
    letters(s_layer, START_X, START_Y, START_W, 16, AT, START_Y, false);
    pc_ppu_leave_out(1u << START);  /* where it was, it would be over the wings */
    wide_show(out);
    PcPiece *all = &out->piece[out->count - 1];
    PcPiece *name = &out->piece[out->count++], *maker = all;
    *name = *all;
    *maker = (PcPiece){ PC_PIECE_CANVAS, AT, MAKER_Y, PC_SCREEN_W - MAKER_X, PC_SCREEN_H - MAKER_Y, width - (PC_SCREEN_W - MAKER_X) - 2, MAKER_Y,
        PC_SCREEN_W - MAKER_X, PC_SCREEN_H - MAKER_Y, 0, 1, false, 0 };
    name->sx = X, name->sy = Y, name->sw = W, name->sh = H;
    name->w = W * k, name->h = H * k, name->x = 5, name->y = (WIDE_H - H * k) / 2 - 20;
    out->piece[out->count++] = (PcPiece){ PC_PIECE_CANVAS, AT, START_Y, START_W, 16, name->x + (name->w - START_W) / 2, name->y + name->h + 8, START_W, 16, 0, 1, false, 0 };
    /* a click anywhere: behind all, as the pieces are asked from the last one on */
    wide_zone(0, 0, WIDE_W, WIDE_H, 0, 0, PC_SCREEN_W, WIDE_H, true);
    PcPiece *click = &out->piece[out->count++];
    *click = (PcPiece){ PC_PIECE_CANVAS, 600, 0, 1, 1, 0, 0, width, WIDE_H, 0, 0, false, 0 };
}

/* --------------------------------------------------------------- Oak */

/* enum OakSpeechMainState */
enum { UNDERSTOOD = 23, UNDERSTOOD_END = 33, SPEECH = 44, GENDER = 63, GENDER_END = 72, NAME = 93, NAME_END = 101, SPEECH_END = 126 };

#define BALL_X 70             /* the ball on the touch screen: its left half */
#define BALL_Y 36
#define BALL_W 58
#define BALL_H 124

static uint32_t s_ball[BALL_H][BALL_W], s_ball_ground;

static uint32_t ground(int screen, int y) {
    return wide_pixel(screen, 1, y);
}

/* How bright the touch screen is, of 256, where the top one is at 256. */
static int light(void) {
    const int a = ground(0, 20) >> 8 & 255, b = ground(1, 20) >> 8 & 255;
    return a == 0 || b >= a ? 256 : b * 256 / a;
}

static bool is_ball(int x, int y, uint32_t p);
static bool s_no_ball;        /* `before` leaves out the ball too, which is elsewhere */

/* A part of a screen without its ground, over what is there; as the touch
 * screen comes and goes alone, it is only seen in part then. */
static void before(int screen, int sx, int sy, int w, int h, int x, int y) {
    const int much = screen == 1 ? light() : 256;
    for (int j = 0; j < h; j++) {
        const uint32_t none = ground(screen, sy + j);
        for (int i = 0; i < w; i++) {
            const uint32_t p = wide_pixel(screen, sx + i, sy + j);
            if (p == none || (screen == 1 && s_no_ball && is_ball(sx + i, sy + j, p))) {
                continue;
            }
            const uint32_t *canvas = wide_canvas();
            const uint32_t under = x + i >= 0 && x + i < WIDE_W && y + j >= 0 && y + j < WIDE_ROWS ? canvas[(y + j) * WIDE_W + x + i] : 0;
            uint32_t c = 0xFF000000u;
            for (int k = 0; k < 24; k += 8) {
                const uint32_t v = (p >> k & 255) + (under >> k & 255) * (uint32_t)(256 - much) / 256;
                c |= (v > 255 ? 255 : v) << k;
            }
            wide_dot(x + i, y + j, c);
        }
    }
}

/* What `before` would show there is only the ball behind the buttons. */
static bool is_ball(int x, int y, uint32_t p) {
    const int i = x - BALL_X < BALL_W ? x - BALL_X : 2 * BALL_W - 1 - (x - BALL_X), j = y - BALL_Y;
    if (i < 0 || i >= BALL_W || j < 0 || j >= BALL_H || s_ball[j][i] == 0) {
        return false;
    }
    const int full = s_ball_ground & 255, now = ground(1, 100) & 255;
    for (int k = 0; k < 24; k += 8) {
        const int by = (int)(p >> k & 255) - (int)(s_ball[j][i] >> k & 255) * now / (full == 0 ? 1 : full);
        if (by > 10 || by < -10) {
            return false;
        }
    }
    return true;
}

static bool menu_there(void) {
    return wide_pixel(1, 60, 35) != ground(1, 35);
}

static void ball(int middle) {
    if (!menu_there() && light() == 256 && ground(1, 100) != 0xFF000000u && (s_ball_ground == 0 || (ground(1, 100) & 255) >= (s_ball_ground & 255) || (ground(1, 100) >> 8 & 255) >= (s_ball_ground >> 8 & 255))) {
        s_ball_ground = ground(1, 100);
        for (int y = 0; y < BALL_H; y++) {
            for (int x = 0; x < BALL_W; x++) {
                const uint32_t p = wide_pixel(1, BALL_X + x, BALL_Y + y);
                s_ball[y][x] = p == ground(1, BALL_Y + y) ? 0 : p;
            }
        }
    }
    const int is = ground(1, 100) >> 8 & 255, was = s_ball_ground >> 8 & 255, much = was == 0 || is >= was ? 256 : is * 256 / was;
    for (int y = 0; y < BALL_H; y++) {
        for (int x = 0; x < BALL_W; x++) {
            if (s_ball[y][x] != 0) {
                wide_dot(middle - BALL_W + x, BALL_Y + y, faded(s_ball[y][x], much));
                wide_dot(middle + BALL_W - 1 - x, BALL_Y + y, faded(s_ball[y][x], much));
            }
        }
    }
}

static void oak(int state, int w, PcPicture *out) {
    const int left = (w - PC_SCREEN_W) / 2, more = (w - 341) / 3 > 0 ? (w - 341) / 3 : 0;
    const bool speech = state >= SPEECH;
    for (int y = 0; y < WIDE_H; y++) {
        wide_fill(0, y, w, 1, ground(speech || y < 96 ? 0 : 1, y));
    }
    if (speech) {             /* the top screen; what one chooses from stands at his sides */
        wide_copy(0, 0, 0, PC_SCREEN_W, WIDE_H, left, 0);
        if ((state >= GENDER && state <= GENDER_END) || (state >= NAME && state <= NAME_END)) {
            enum { TOP = 33, ROWS = 142, UP = 31 };
            before(1, 0, TOP, 128, ROWS, more - 6, TOP - UP);
            before(1, 128, TOP, 128, ROWS, w - 128 + 6 - more, TOP - UP);
            wide_zone(more - 6, TOP - UP, 128, ROWS, 0, TOP, 128, ROWS, true);
            wide_zone(w - 128 + 6 - more, TOP - UP, 128, ROWS, 128, TOP, 128, ROWS, true);
        } else {
            wide_zone(0, 0, w, WIDE_H, 180, 152, 60, 32, false);
        }
    } else if (state >= UNDERSTOOD && state <= UNDERSTOOD_END) {
        before(1, 0, 0, PC_SCREEN_W, WIDE_H, left, 0);
        before(0, 0, 0, PC_SCREEN_W, WIDE_H, left, 0);
        wide_zone(left, 0, PC_SCREEN_W, WIDE_H, 0, 0, PC_SCREEN_W, WIDE_H, true);
    } else {
        const bool menu = menu_there();
        enum { END = 12, WORDS = 102 };
        const int buttons = w - 2 * END - WORDS - 6 - 2 * more, words = more - (menu ? 14 : 0);
        ball(buttons + END + WORDS / 2);
        before(0, 0, 0, PC_SCREEN_W, WIDE_H, words, 0);
        if (menu) {           /* the three without the plain ends of their insides */
            s_no_ball = true;
            for (int i = 0; i < 3; i++) {
                const int y = 22 + 56 * i;
                before(1, 48, y, END, 38, buttons, y);
                before(1, 80, y, WORDS, 38, buttons + END, y);
                before(1, 216 - END, y, END, 38, buttons + END + WORDS, y);
                wide_zone(buttons, y, 2 * END + WORDS, 38, 60, y + 6, 140, 20, false);
            }
            s_no_ball = false;
        } else {
            before(1, 164, 144, 92, 44, w - 92, 144);
            wide_zone(w - 92, 144, 92, 48, 180, 152, 60, 32, false);
        }
    }
    wide_show(out);
}

/* ------------------------------------------------- the first Pokemon */

/* The machine of the touch screen is the picture. What the Professor says is at
 * the usual place, and the Pokemon in the ball has a small window. */
static void starter(int w, PcPicture *out) {
    enum { X = 88, Y = 56, SIZE = 80, AT = 8 };
    const int left = (w - PC_SCREEN_W) / 2;
    int coloured = 0;
    out->world = out->touch_world = true;
    out->side_layers = 0;
    pc_ppu_leave_out(1u << 1 | 1u << 2);   /* the help, which would be under the words */
    for (int y = Y; y < Y + SIZE; y += 2) {
        for (int x = X; x < X + SIZE; x += 2) {   /* all but the Pokemon is grey */
            const uint32_t p = wide_pixel(0, x, y);
            const int r = p & 255, g = p >> 8 & 255, b = p >> 16 & 255;
            coloured += r - g > 40 || g - r > 40 || b - g > 40 || g - b > 40;
        }
    }
    if (coloured > 12) {
        wide_fill(AT - 3, AT - 3, SIZE + 6, SIZE + 6, wide_pixel(0, 4, 160));   /* as the frame of the words */
        wide_fill(AT - 2, AT - 2, SIZE + 4, SIZE + 4, wide_pixel(0, 14, 160));
        wide_copy(0, X, Y, SIZE, SIZE, AT, AT);
        wide_round(AT - 3, AT - 3, SIZE + 6, SIZE + 6);
    }
    if (!one_colour(0)) {     /* it gets white before the machine does */
        wide_copy(0, 2, 145, 252, 46, left + 2, 145);
        wide_round(left + 2, 145, 252, 46);
    }
    wide_zone(0, 0, w, WIDE_H, 0, 0, 1, 1, false);   /* beside the machine: nothing is there */
    wide_zone(left, 0, PC_SCREEN_W, WIDE_H, 0, 0, PC_SCREEN_W, WIDE_H, true);
    wide_show(out);
}

/* ---------------------------------------------------------------------- */

bool pc_wide_title(PcSituation at, float width, PcPicture *out) {
    const int w = wide_edge(width);
    if (width < WIDE_LEAST) {
        return false;
    }
    if (++s_now.age > 3) {
        s_now.part = PC_TITLE_OTHER;
    }
    out->world = false;
    wide_start(width);
    if (at == PC_AT_OAK) {
        oak(s_now.part == PC_TITLE_OAK ? s_now.step : SPEECH_END, w, out);
        return true;
    }
    if (at == PC_AT_STARTER) {
        if (r3d_screen() != 1) {
            return false;
        }
        starter(w, out);
        return true;
    }
    switch (s_now.part) {
    case PC_TITLE_FILM:
        film(s_now.step, w, out);
        return true;
    case PC_TITLE_LOGO:
        if (r3d_screen() != 1) {   /* the bird is only on the touch screen itself */
            return false;
        }
        logo(w, out);
        return true;
    default:
        break;
    }
    const bool top = !one_colour(0), touch = !one_colour(1);
    if (top && touch) {
        return false;
    }
    plain(top ? 0 : 1, w);
    wide_show(out);
    return true;
}
