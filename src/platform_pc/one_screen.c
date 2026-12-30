/*
 * one_screen.c - see one_screen.h: what goes where, for each thing the game shows.
 */
#include "one_screen.h"

#include <string.h>

#include "battle_wide.h"
#include "mega.h"
#include "platform_pc.h"
#include "render3d.h"
#include "situation.h"
#include "weather_pc.h"
#include "wide_any.h"
#include "wide_battle.h"
#include "wide_big.h"
#include "wide_menu.h"
#include "wide_title.h"
#include "wide_ui.h"

#define H 192.0f

static PcPicture *s_out;
static float      s_w;       /* the picture's width */

static PcPiece *add(int screen, float sx, float sy, float sw, float sh, float x, float y, float w) {
    if (s_out->count == PC_PIECES) {
        return &s_out->piece[PC_PIECES - 1];
    }
    PcPiece *p = &s_out->piece[s_out->count++];
    *p = (PcPiece){ screen, sx, sy, sw, sh, x, y, w, w * sh / sw, 0, 1, false };
    return p;
}

static bool s_none;          /* there is no arrangement for what is shown now */
static int  s_wait;          /* ...yet: for so many frames it may be one that is only coming */

void pc_picture_wait(int frames) {
    s_wait = frames > s_wait ? frames : s_wait;
}

/* Below, the look for pictures that are not wide (4:3): the DS screens
 * themselves. A wide one never has them. */
static bool too_wide(void) {
    s_none = s_none || s_w >= WIDE_LEAST;
    return s_w >= WIDE_LEAST;
}

/* A whole screen as a window over what is behind. */
static void window(int screen, float x, float y, float w) {
    if (too_wide()) {
        return;
    }
    PcPiece *p = add(screen, 0, 0, 256, 192, x, y, w);
    p->round = 3;
    p->shadow = true;
}

static bool empty_top(void) {
    const uint32_t *fb = pc_gfx_framebuffer(PC_SCREEN_TOP);
    for (int i = 0; i < 256 * 192; i += 97) {
        if (fb[i] != fb[0]) return false;
    }
    return r3d_screen() != 0;
}

/* The two screens side by side: `main` the larger one. */
static void two(int main, float share) {
    if (too_wide()) {
        return;
    }
    const float gap = 5, room = s_w - 3 * gap;
    float a = room * share, b = room - a, most = (H - 2 * gap) * 256 / 192;
    a = a > most ? most : a;
    b = b > a ? a : b;
    float left = (s_w - a - b - gap) / 2, ya = (H - a * 0.75f) / 2;
    /* the touch screen at the right, as one plays with the mouse there */
    if (main == 0) {
        window(0, left, ya, a);
        window(1, left + a + gap, ya + a * 0.75f - b * 0.75f, b);
    } else {
        window(0, left, ya + (a - b) * 0.375f, b);
        window(1, left + b + gap, ya, a);
    }
    s_out->dim = 0.5f;
}

/* The touch screen, and above it the only part of the top one that says something. */
static void list_below(float sy, float sh) {
    if (too_wide()) {
        return;
    }
    const float w = (H - 3) * 256 / (192 + sh), x = (s_w - w) / 2;
    s_out->world = false;
    s_out->dim = 0.5f;
    window(1, x, 1 + sh * w / 256, w);
    add(0, 0, sy, 256, sh, x, 1, w)->round = 3;
}

typedef struct {
    short x, y, w, h;         /* on the touch screen */
    short cursor_x, cursor_y; /* where the upper left corner of the red cursor is on it */
    float wide;               /* in the row: how wide, of 100 */
    short part_x, part_w;     /* only this part of it is shown; w 0: all */
    bool inner;               /* without its border, which is drawn here */
} Button;

/* The cursor of the D-pad: red corners around a button. */
static bool chosen(const Button *b) {
    const uint32_t *fb = pc_gfx_framebuffer(PC_SCREEN_BOTTOM);
    int red = 0;
    for (int y = b->cursor_y; y < b->cursor_y + 8; y++) {
        for (int x = b->cursor_x; x < b->cursor_x + 8; x++) {
            red += x >= 0 && y >= 0 && x < 256 && y < 192 && (fb[y * 256 + x] & 0xFFFFFF) == 0x0000FF;
        }
    }
    return red >= 10;
}

/* A rounded box a little larger than what comes in front of it. */
static void border(float x, float y, float w, float h, float by, unsigned colour) {
    PcPiece *p = add(-1, 0, 0, 1, 1, x - by, y - by, w + 2 * by);
    p->h = h + 2 * by;
    p->round = 3 + by;
    p->colour = colour;
}

/* The small Pokemon next to the word FIGHT: is it before it? */
static bool icon_at_left(void) {
    const uint32_t *fb = pc_gfx_framebuffer(PC_SCREEN_BOTTOM);
    int other = 0;
    for (int y = 72; y < 94; y++) {
        for (int x = 86; x < 104; x++) {
            uint32_t red = fb[y * 256 + x] & 255, green = fb[y * 256 + x] >> 8 & 255;
            other += green > 85 || red < 110;
        }
    }
    return other > 20;
}

/* Buttons side by side over the text box of the battle. */
/* The word in the middle like those of the others, and whose turn it is before
 * it, smaller. The colours change at the same height in all three parts. */
static void fight(float x, float y, float scale, float h) {
    const float w = 68 * scale, small = 0.72f;
    PcPiece *plate = add(1, 196, 67, 20, 32, x, y, w);
    plate->h = h;
    plate->round = 3;
    add(1, 109, 67, 39, 32, x + (68 - 39) / 2.0f * scale, y, 39 * scale);
    add(1, icon_at_left() ? 84 : 152, 67, 21, 32, x + 0.5f * scale, y + h * (1 - small) / 2, 21 * scale * small);
}

static const Button k_command[4];
static void row(const Button *b, int n) {
    if (too_wide()) {
        return;
    }
    const float gap = 3, room = (s_w > 360 ? 360 : s_w) - gap * (float)(n + 1);
    float all = 0;
    for (int i = 0; i < n; i++) {
        all += b[i].wide;
    }
    PcPiece *plate = add(-1, 0, 0, 1, 1, 0, 144, s_w);
    const float space = b->inner ? gap * 2 : gap;
    float x = (s_w - room * all / 100 - space * (float)(n - 1)) / 2;
    plate->h = 48;
    plate->colour = 0x2A2622;
    for (int i = 0; i < n; i++) {
        float w = room * b->wide / 100, sw = b->part_w ? b->part_w : b->w, h = w * b->h / sw;
        if (h > 40) {
            h = 40;
        }
        float real = h * sw / b->h, at = x + (w - real) / 2, y = 144 + (48 - h) / 2;
        if (chosen(b)) {
            border(at, y, real, h, b->inner ? 4 : 2, 0x2828FF);
        }
        if (b->inner) {
            border(at, y, real, h, 2, 0x4A4242);
            border(at, y, real, h, 1.2f, 0xFFFFFF);
        }
        if (b == k_command) {
            fight(at, y, real / sw, h);
        } else {
            add(1, b->x + b->part_x, b->y, sw, b->h, at, y, real)->round = b->inner ? 3 : 4;
        }
        x += w + space;
        b++;
    }
}

/* The middle of the four, all the same size and with the word in the middle: on
 * the touch screen FIGHT is large and RUN goes over the edge. */
static const Button k_command[4] = {
    { 81, 67, 68, 32, 0, 24, 23, 0, 0, true }, { 182, 153, 68, 32, 247, 182, 23, 0, 0, true },
    { 6, 153, 68, 32, 0, 182, 23, 0, 0, true }, { 93, 160, 68, 32, 85, 149, 23, 0, 0, true },
};
static const Button k_moves[] = {
    { 3, 26, 122, 54, 0, 24, 23 }, { 131, 26, 122, 54, 128, 24, 23 }, { 3, 90, 122, 54, 0, 88, 23 }, { 131, 90, 122, 54, 128, 88, 23 },
    { 9, 153, 238, 39, 4, 150, 8, 92, 54 },
};

static const Button k_targets[] = {
    { 3, 10, 115, 68, 0, 7, 23 }, { 139, 10, 115, 68, 136, 7, 23 }, { 3, 90, 115, 52, 0, 87, 23 }, { 139, 90, 115, 52, 136, 87, 23 },
    { 9, 153, 238, 39, 4, 150, 8, 92, 54 },
};

/* Of a triple battle, in the order of the places on the field. */
static const Button k_targets_of_three[] = {
    { 3, 10, 74, 68, 0, 7, 15 }, { 91, 10, 74, 68, 88, 7, 15 }, { 179, 10, 74, 68, 176, 7, 15 },
    { 3, 90, 74, 52, 0, 87, 15 }, { 91, 90, 74, 52, 88, 87, 15 }, { 179, 90, 74, 52, 176, 87, 15 },
    { 9, 153, 238, 39, 4, 150, 10, 92, 54 },
};

/* YES and NO above the right end of the text box. */
static void yes_no(void) {
    for (int i = 0; i < 2; i++) {
        PcPiece *p = add(1, 60, 50 + 48 * (float)i, 136, 44, s_w / 2 + 38, 84 + 30 * (float)i, 86);
        p->round = 4;
        p->shadow = true;
    }
}

/* The black above and below an egg, over the whole width. */
static void black_bars(void) {
    const uint32_t *fb = pc_gfx_framebuffer(PC_SCREEN_TOP);
    int above = 0, below = 0;
    for (int y = 0; y < 192; y++) {
        const uint32_t *row = fb + 256 * y;
        const bool black = ((row[0] | row[64] | row[128] | row[192] | row[255]) & 0xFFFFFF) == 0;
        above += black && above == y;
        below = black ? below + 1 : 0;
    }
    if (above > 0) {
        add(-1, 0, 0, 1, 1, 0, 0, s_w)->h = (float)above;
    }
    if (below > 0 && below < 192) {
        add(-1, 0, 0, 1, 1, 0, (float)(192 - below), s_w)->h = (float)below;
    }
}

/* All goes on at the sides, see battle_wide.h. */
static void battle(void) {
    s_out->side_layers = 1 << 2 | 1 << 3 | 1 << 4 | PC_BATTLE_WIDE | PC_BATTLE_BOX;
}

bool g_pc_viewfinder;

static void choose(float width, PcPicture *out) {
    static PcSituation s_last;
    static int s_gap;
    PcSituation at = pc_situation();
    /* between two menus of a battle the game shows none for a moment */
    if (at == PC_AT_BATTLE_WATCH && s_last >= PC_AT_BATTLE_COMMAND && s_last <= PC_AT_BATTLE_TARGET && s_gap++ < 5) {
        if (width >= WIDE_LEAST) {   /* the touch screen has already something else */
            memset(out, 0, sizeof *out);
            s_out = out;
            s_w = width;
            out->world = true;
            battle();
            if (pc_wide_battle_up()) {
                wide_again(out);
            }
            return;
        }
        at = s_last;
    } else {
        s_gap = at == PC_AT_BATTLE_WATCH ? s_gap : 0;
        s_last = at;
    }
    memset(out, 0, sizeof *out);
    if (at < PC_AT_BATTLE_COMMAND || at > PC_AT_BATTLE_TARGET) {
        pc_wide_battle(at, 0, width, out);   /* the row is gone */
    }
    s_out = out;
    s_w = width;
    out->world = true;
    out->side_layers = PcWeather_SideLayers();
    if (pc_wide_menu(at, pc_situation_page(), width, out)) {
        return;
    }
    switch (at) {
    case PC_AT_FIELD:
        if (pc_gfx_mouse_awake()) {   /* what opens the menu, for the mouse */
            PcPiece *p = add(1, 52, 1, 58, 14, s_w - 64, 4, 60);
            p->round = 3;
            p->shadow = true;
        }
        break;
    case PC_AT_FIELD_TALK:
    case PC_AT_FIELD_BUSY:
        if (g_pc_viewfinder && s_w >= WIDE_LEAST) {
            pc_wide_viewfinder(width, out);
        }
        break;
    case PC_AT_FIELD_MENU: {
        const bool wide = s_w >= WIDE_LEAST;   /* dot for dot */
        PcPiece *p = wide ? add(1, 3, 0, 162, 188, (float)(int)(s_w - 166), 2, 162) : add(1, 3, 0, 162, 188, s_w - 156, 6, 150);
        p->round = 3;
        p->shadow = true;
        out->side_layers = 0xE;   /* the band with the help */
        break;
    }
    case PC_AT_FIELD_CHOICE:
        if (pc_situation_page() == 1) {
            yes_no();
            break;
        }
        window(1, s_w - 146, 28, 140);
        break;
    case PC_AT_SHOP:       /* what the item does */
        list_below(141, 51);
        break;
    case PC_AT_FIELD_TOOL:
        if (s_w >= WIDE_LEAST) {
            switch (pc_situation_page()) {
            case 1:
                pc_wide_dowsing(width, out);
                break;
            case 2:
                pc_wide_number(width, out);
                break;
            case 4:
                pc_wide_photo(width, out);
                break;
            default:
                if (pc_situation_textbox()) {        /* smaller, above the text */
                    window(1, s_w - 194, 2, 144);
                } else {
                    pc_wide_tool(width, out);
                }
                break;
            }
            break;
        }
        window(1, s_w - 150, 30, 144);
        break;
    case PC_AT_SAVE:
        out->side_layers = 0xE;
        window(1, s_w - 150, 30, 144);
        break;
    case PC_AT_BATTLE_WATCH:
        if (pc_situation_page() == 1) {
            out->side_layers = 0;
            pc_wide_battle_new(width, out);
            break;
        }
        battle();
        break;
    case PC_AT_BATTLE_COMMAND:
        battle();
        if (!pc_wide_battle(at, pc_situation_page(), width, out)) {
            row(k_command, 4);
        }
        break;
    case PC_AT_BATTLE_MOVES:
        battle();
        if (PcMegaMenu_IsOffered()) {   /* what START does */
            PcPiece *p = add(0, (256 - s_w) / 2, 145, s_w, 46, 3, 113, s_w * 0.6f);   /* the text box: it goes over the whole width */
            p->round = 3;
            p->shadow = true;
        }
        if (!pc_wide_battle(at, 0, width, out)) {
            row(k_moves, 5);
        }
        break;
    case PC_AT_BATTLE_TARGET:
        battle();
        if (!pc_wide_battle(at, 0, width, out)) {
            if (g_pc_battle_menu.triple) {
                row(k_targets_of_three, 7);
            } else {
                row(k_targets, 5);
            }
        }
        break;
    case PC_AT_BATTLE_YESNO:   /* two wide buttons, above the question */
        battle();
        if (pc_wide_battle_answers(width, out)) {
            break;
        }
        for (int i = 0; i < 2; i++) {
            PcPiece *p = add(1, 38, 40 + 72 * (float)i, 180, 56, s_w - 110, 72 + 36 * (float)i, 104);
            p->round = 5;
            p->shadow = true;
        }
        break;
    case PC_AT_BATTLE_BAG:
    case PC_AT_BATTLE_PARTY:
        battle();
        out->dim = 0.5f;
        window(1, (s_w - 240) / 2, 6, 240);
        break;
    case PC_AT_OAK:
    case PC_AT_STARTER:
        if (pc_wide_title(at, width, out)) {
            break;
        }
        out->world = false;
        two(1, 0.6f);
        break;
    case PC_AT_TITLE:      /* its pictures go on from one screen to the other */
        if (pc_wide_title(at, width, out)) {
            break;
        }
        out->world = false;
        if (empty_top()) {   /* the menu to go on or start anew */
            window(1, (s_w - 240) / 2, 6, 240);
            break;
        }
        two(0, 0.5f);
        break;
    case PC_AT_TRADE:
        if (!pc_wide_trade(pc_situation_page(), width, out)) {
            out->world = false;
            two(1, 0.6f);
        }
        break;
    case PC_AT_EVOLUTION:  /* the text box of a battle */
    case PC_AT_HATCH:
        battle();
        if (at == PC_AT_HATCH) {
            black_bars();
        }
        if (pc_situation_page() == 1) {
            yes_no();
        }
        break;
    case PC_AT_CUTSCENE:       /* a flat one goes on beside itself */
        if (s_w >= WIDE_LEAST && pc_situation_page() == 1) {
            pc_wide_credits(width, out);
        } else if (s_w >= WIDE_LEAST && r3d_on() && r3d_screen() != 0) {
            if (pc_screen_plain(0) == 0) {
                pc_wide_one(0, width, out);
            } else {
                pc_wide_any(width, out);
            }
        }
        break;
    case PC_AT_BATTLE_REPLAY: {   /* the end of the button that stops it, above */
        battle();
        PcPiece *p = add(1, 60, 152, 136, 40, s_w - 74, 4, 70);
        p->round = 4;
        p->shadow = true;
        break;
    }
    case PC_AT_PARTY:      /* the item that the chosen one holds */
        list_below(144, 45);
        break;
    case PC_AT_BAG:        /* what the item does */
    case PC_AT_OPTIONS:    /* the frame of the text boxes */
    case PC_AT_NAMING:     /* whose name it is */
        list_below(144, 48);
        break;
    case PC_AT_SUMMARY:
    case PC_AT_BOX:
    case PC_AT_TRAINER_CARD:
        if (pc_wide_big(at, pc_situation_page(), width, out)) {
            break;
        }
        out->world = false;
        two(1, 0.54f);
        break;
    default:
        if (pc_wide_big(at, pc_situation_page(), width, out)) {
            break;
        }
        out->world = false;
        two(1, 0.6f);
        break;
    }
    if (pc_battle_wide_in_transition() && at <= PC_AT_FIELD_BUSY) {   /* bands, blocks and balls that lead into a battle */
        out->side_layers = 0x1E | PC_WIDE_SPRITES;
    }
}

static unsigned s_serial;

unsigned pc_picture_serial(void) {
    return s_serial;
}

/* These fade by themselves: the 3D picture is as dark as it should be, and the
 * others put together screens that come one after the other. */
static bool fades_itself(PcSituation at, const PcPicture *p) {
    return p->world || at == PC_AT_TITLE || at == PC_AT_OAK || at == PC_AT_STARTER || at == PC_AT_BATTLE_WATCH || at == PC_AT_CUTSCENE;
}

/* The touch screen alone goes dark while its menu changes: what is of it over the
 * world comes and goes, instead of black boxes. */
static void over_the_world(PcPicture *p) {
    const int top = pc_screen_faded(0), touch = pc_screen_faded(1), by = top < 0 ? touch - top : touch;
    const bool gone = (pc_screen_plain(1) & 0xFFFFFF) == 0 && pc_screen_plain(1) != 0;
    for (int i = 0; i < p->count && (gone || by < 0); i++) {
        p->piece[i].alpha *= gone || by < -16 ? 0 : (float)(16 + by) / 16;
    }
    p->count = gone ? 0 : p->count;
}

/* Black or white over all, of 16. */
static void veil(int by, unsigned colour) {
    PcPiece *p = add(-1, 0, 0, 1, 1, 0, 0, s_w);
    p->h = H;
    p->colour = colour;
    p->alpha = (float)by / 16;
}

/* The two screens of a menu fade, open and close one after the other, and their
 * pages cannot be told in the dark. As one picture they do it together: the last
 * good picture gets as dark as the game is; what comes is seen when both screens
 * are there. For something without an arrangement of its own: wide_any.c. */
void pc_one_screen(float width, PcPicture *out) {
    enum { STILL = 12, COME = 5, HALF = 24, NEW = 6 };
    static PcSituation s_at;
    static int s_kept_of = -1, s_waited, s_a, s_b, s_still, s_coming;
    static unsigned s_layers, s_colour;
    static int s_lit;
    static bool s_hidden, s_both, s_flat, s_alone[PC_AT_COUNT];
    const PcSituation at = pc_situation();
    const int a = pc_screen_faded(0), b = pc_screen_faded(1);
    uint32_t colour;

    s_serial++;
    s_none = false;
    s_wait = 0;
    s_still = a == s_a && b == s_b ? s_still + 1 : 0;
    const int by = s_still >= STILL ? 0 : a * a > b * b ? a : b;   /* it stays so: it does not fade */
    s_a = a, s_b = b;
    if (width < WIDE_LEAST) {
        choose(width, out);
        return;
    }
    if (pc_screens_empty(&colour)) {
        s_flat = true;
        memset(out, 0, sizeof *out);
        pc_wide_nothing(colour, width, out);
        s_kept_of = -1;
        s_waited = 0;
        s_lit = by * by == 256 || !s_hidden ? 0 : s_lit;
        s_hidden = true;
        s_colour = colour & 0xFFFFFF;
        return;
    }
    choose(width, out);
    const bool own = !s_none && fades_itself(at, out);
    if (!own && at != s_at) {     /* another application: what is still there is not from it */
        s_kept_of = -1;
        s_hidden = true;
        s_colour = 0;
        s_lit = 0;
    }
    s_at = at;
    const bool fading = !own && by != 0;
    /* one screen comes before the other, or goes; unless it is always so there */
    const bool one = !own && !(at == PC_AT_OTHER && pc_situation_page() != 0) && (pc_screen_plain(0) != 0 || pc_screen_plain(1) != 0);
    const bool half = one && !s_alone[at] && (s_hidden || (s_both && s_kept_of == (int)at)) && s_waited < HALF;
    /* what the game draws at the sides is there from the next frame on */
    const bool layers = out->world && (s_flat || (at <= PC_AT_SAVE && out->side_layers != s_layers));
    s_flat = !out->world;
    s_layers = out->side_layers;
    if (out->world && at <= PC_AT_SAVE) {
        over_the_world(out);
    }
    if (layers && !s_hidden) {
        out->kept = s_kept_of >= 0;
        out->count = out->kept ? 0 : out->count;
        return;
    }
    /* what an application just opened shows before it is dark for the first time
     * is not from it */
    s_lit = !s_hidden || own ? 0 : by != 0 ? NEW : s_lit < NEW ? s_lit + 1 : NEW;
    const bool early = !own && s_hidden && s_lit < NEW;
    if (fading || half || early || (s_wait > 0 && s_waited < s_wait) || (layers && s_hidden)) {
        s_waited++;
        if (!layers) {
            memset(out, 0, sizeof *out);
        }
        if (s_kept_of != (int)at || by * by >= 15 * 15) {
            s_kept_of = -1;       /* it is gone: the next one comes */
            out->world = false;
            pc_wide_nothing(s_hidden ? s_colour : by > 0 ? 0xFFFFFF : 0, width, out);
            s_colour = s_hidden ? s_colour : by > 0 ? 0xFFFFFF : 0;
            s_hidden = true;
            return;
        }
        out->kept = true;
        out->dim = 1;
        veil(by < 0 ? -by : by, by > 0 ? 0xFFFFFF : 0);
        return;
    }
    s_alone[at] = s_alone[at] || (one && s_waited >= HALF);
    s_both = !one;
    s_waited = s_wait > 0 ? s_waited : 0;
    if (s_none || s_wait > 0) {
        memset(out, 0, sizeof *out);
        pc_wide_any(width, out);
    }
    s_coming = own ? 0 : s_hidden ? COME : s_coming;
    s_hidden = false;
    if (s_coming > 0) {
        veil(16 * s_coming-- / (COME + 1), s_colour);
    } else if (by == 0 || !own) {
        out->good = true;
        s_kept_of = at;
    }
}
