/* wide_any.c - see wide_any.h. */
#include "wide_any.h"

#include "platform_pc.h"
#include "render3d.h"
#include "situation.h"
#include "wide_menu_parts.h"

/* ------------------------------------------------------------- the screens */

static uint16_t reg(uint32_t at) {
    return *(const volatile uint16_t *)(uintptr_t)at;
}

/* The engine (0 the one with the 3D picture) whose picture is on that screen. */
static int engine_of(int screen) {
    const int main_on_top = reg(0x04000304) >> 15 & 1;
    return (screen == 0) == main_on_top ? 0 : 1;
}

int pc_screen_faded(int screen) {
    const uint16_t bright = reg(0x0400006C + 0x1000u * (uint32_t)engine_of(screen));
    const int by = (bright & 31) > 16 ? 16 : bright & 31, palettes = pc_situation_palettes_faded(engine_of(screen));
    const int whole = bright >> 14 == 1 ? by : bright >> 14 == 2 ? -by : 0;
    return whole * whole >= palettes * palettes ? whole : palettes;
}

static bool all_faded(int screen) {
    return (reg(0x0400006C + 0x1000u * (uint32_t)engine_of(screen)) & 31) >= 16;
}

uint32_t pc_screen_plain(int screen) {
    const uint32_t *fb = pc_gfx_framebuffer(screen == 0 ? PC_SCREEN_TOP : PC_SCREEN_BOTTOM);
    if (r3d_screen() == screen && !all_faded(screen)) {
        return 0;
    }
    for (int i = 1; i < PC_SCREEN_W * PC_SCREEN_H; i++) {
        if (fb[i] != fb[0]) {
            return 0;
        }
    }
    return fb[0] | 0xFF000000u;
}

bool pc_screens_empty(uint32_t *colour) {
    const uint32_t top = pc_screen_plain(0), touch = top == 0 ? 0 : pc_screen_plain(1), black = 0xFF000000u;
    *colour = top == touch ? top : black;
    return top != 0 && touch != 0;
}

void pc_wide_nothing(uint32_t colour, float width, PcPicture *out) {
    out->world = false;
    out->dim = 1;
    out->count = 1;
    out->piece[0] = (PcPiece){ -1, 0, 0, 1, 1, 0, 0, width, WIDE_H, 0, 1, false, colour & 0xFFFFFF };
}

/* -------------------------------------------------------- what goes on beside */

static uint32_t dot(int x, int y) {
    return x < 0 || y < 0 || x >= WIDE_W || y >= WIDE_ROWS ? 0 : wide_canvas()[y * WIDE_W + x];
}

/* The canvas along a line from its end at `from` inwards (step 1 or -1): after
 * how many dots it repeats, in all of the `lines` beside each other; 0: it does not. */
static int repeats(int from, int step, int line, int lines, bool upright) {
    static const char k_periods[] = { 1, 2, 4, 8, 16, 32 };
    for (int i = 0; i < WIDE_N(k_periods); i++) {
        const int by = k_periods[i], long_ = by < 8 ? 16 : 2 * by;
        bool same = true;
        for (int j = line; j < line + lines && same; j++) {
            for (int k = 0; k < long_ && same; k++) {
                const int a = from + step * k, b = from + step * (k + by);
                same = upright ? dot(j, a) == dot(j, b) : dot(a, j) == dot(b, j);
            }
        }
        if (same) {
            return by;
        }
    }
    return 0;
}

/* The colour that most of the first 8 dots of all those lines have. */
static uint32_t mostly(int from, int step, int line, int to, bool upright) {
    static uint16_t s_many[0x8000];
    uint32_t best = 0;
    int most = 0;
    for (int pass = 0; pass < 2; pass++) {
        for (int j = line; j < to; j++) {
            for (int k = 0; k < 8; k++) {
                const uint32_t c = upright ? dot(j, from + step * k) : dot(from + step * k, j);
                uint16_t *many = &s_many[(c >> 3 & 31) | (c >> 11 & 31) << 5 | (c >> 19 & 31) << 10];
                *many = pass ? 0 : *many + 1;
                if (*many > most) {
                    best = c, most = *many;
                }
            }
        }
    }
    return best;
}

/* From the end at `from`, `count` dots outwards, for the lines from..to. */
static void side(int from, int step, int count, int line, int to, bool upright) {
    const uint32_t plain = count > 0 ? mostly(from, step, line, to, upright) : 0;
    for (; line < to && count > 0; line += 8) {
        const int lines = to - line < 8 ? to - line : 8, by = repeats(from, step, line, lines, upright);
        for (int j = line; j < line + lines; j++) {
            for (int k = 1; k <= count; k++) {
                const int in = by == 0 ? 0 : from + step * ((by - k % by) % by), at = from - step * k;
                const uint32_t c = by == 0 ? plain : upright ? dot(j, in) : dot(in, j);
                wide_dot(upright ? j : at, upright ? at : j, c);
            }
        }
    }
}

void wide_go_on(int x, int y, int w, int h, int to_w, int to_h) {
    side(y, 1, y, x, x + w, true);
    side(y + h - 1, -1, to_h - y - h, x, x + w, true);
    side(x, 1, x, 0, to_h, false);
    side(x + w - 1, -1, to_w - x - w, 0, to_h, false);
}

/* --------------------------------------------------------------- the sheets */

void pc_wide_one(int screen, float width, PcPicture *out) {
    const int w = wide_edge(width), left = (w - PC_SCREEN_W) / 2;
    out->world = false;
    out->count = 0;
    wide_start(width);
    wide_copy(screen, 0, 0, PC_SCREEN_W, WIDE_H, left, 0);
    wide_go_on(left, 0, PC_SCREEN_W, WIDE_H, w, WIDE_H);
    if (screen == 1) {
        wide_zone(left, 0, PC_SCREEN_W, WIDE_H, 0, 0, PC_SCREEN_W, WIDE_H, true);
    } else {                      /* a click anywhere, as on an empty touch screen */
        wide_zone(0, 0, w, WIDE_H, 0, 0, PC_SCREEN_W, WIDE_H, true);
    }
    wide_show(out);
    if (r3d_screen() == screen) {
        wide_screen(out, screen, 0, 0, PC_SCREEN_W, WIDE_H, left, 0);
    }
}

static uint32_t darker(uint32_t colour, int of4) {
    uint32_t c = 0xFF000000u;
    for (int k = 0; k < 24; k += 8) {
        c |= ((colour >> k & 255) * (uint32_t)of4 / 4) << k;
    }
    return c;
}

/* The ground of the touch screen: the colour that is on most of it, and the same
 * one as before until another is on much more. */
static uint32_t common_colour(void) {
    static uint16_t s_many[0x8000];
    static uint32_t s_colour;
    const uint32_t *fb = pc_gfx_framebuffer(PC_SCREEN_BOTTOM);
    int best = 0, was = 0;
    uint32_t colour = 0;
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < PC_SCREEN_W * PC_SCREEN_H; i++) {
            const uint32_t p = fb[i];
            const int k = (int)((p >> 3 & 31) | (p >> 11 & 31) << 5 | (p >> 19 & 31) << 10);
            if (pass == 1) {
                s_many[k] = 0;
            } else if (++s_many[k] > best) {
                best = s_many[k], colour = p;
            }
        }
        if (pass == 0) {
            was = s_many[(s_colour >> 3 & 31) | (s_colour >> 11 & 31) << 5 | (s_colour >> 19 & 31) << 10];
        }
    }
    s_colour = best > was + was / 2 ? colour : s_colour;
    return s_colour;
}

/* Which screens show something: 1 the top one, 2 the touch screen, 3 both. They
 * do not fade at the same time, and the sheet must not change with that. */
static int shown(void) {
    static int s_shown = 3, s_other = 3, s_frames;
    static uint32_t s_serial;
    const bool anew = pc_picture_serial() != s_serial + 1;
    int now = 0;
    bool sure = true;
    s_serial = pc_picture_serial();
    for (int i = 0; i < 2; i++) {
        const int by = pc_screen_faded(i);
        if (pc_screen_plain(i) == 0) {
            now |= 1 << i;
        } else if (by == 16 || by == -16) {
            sure = false;
        }
    }
    s_frames = now == s_other ? s_frames + 1 : 0;
    s_other = now;
    if (now == 3 || (sure && (anew || (now & s_shown) == 0)) || s_frames > 30) {
        s_shown = now;
    } else if (anew) {
        s_shown = 3;
    }
    return s_shown;
}

void pc_wide_any(float width, PcPicture *out) {
    const int page = pc_situation() == PC_AT_OTHER ? pc_situation_page() : 0;
    int on = page == 1 ? 2 : shown();
    if (page == 2) {
        static int s_one = 1;
        s_one = pc_screen_plain(0) == 0 && pc_screen_plain(1) == 0 ? s_one : pc_screen_plain(0) == 0 ? 1 : 2;
        on = s_one;
    }
    if (on != 3) {
        pc_wide_one(on == 1 ? 0 : 1, width, out);
        return;
    }
    int rows;
    wide_start_for(width, 2 * PC_SCREEN_W + 2, WIDE_H, &rows);
    const int w = wide_edge(width * (float)rows / WIDE_H), y = (rows - PC_SCREEN_H) / 2;
    const int left = (w - 2 * PC_SCREEN_W - 2) / 2, second = left + PC_SCREEN_W + 2;
    const uint32_t ground = common_colour(), line = darker(ground, 2);
    out->world = false;
    out->count = 0;
    /* both on one ground, which is above and below them in a darker tone */
    wide_fill(0, 0, w, rows, darker(ground, 3));
    wide_fill(0, y - 1, w, PC_SCREEN_H + 2, line);
    wide_copy(0, 0, 0, PC_SCREEN_W, PC_SCREEN_H, left, y);
    wide_copy(1, 0, 0, PC_SCREEN_W, PC_SCREEN_H, second, y);
    wide_zone(second, y, PC_SCREEN_W, PC_SCREEN_H, 0, 0, PC_SCREEN_W, PC_SCREEN_H, true);
    wide_show(out);
    if (r3d_screen() >= 0) {
        wide_screen(out, r3d_screen(), 0, 0, PC_SCREEN_W, PC_SCREEN_H, r3d_screen() == 0 ? left : second, y);
    }
}

/* The path of both screens beside each other, with its edge only at the outside. */
void pc_wide_credits(float width, PcPicture *out) {
    enum { EDGE = 40, PATH = PC_SCREEN_W - 2 * EDGE, AGAIN = 80 };   /* what stands at the edge comes again after so many rows */
    int rows;
    wide_start_for(width, 2 * (EDGE + PATH), PC_SCREEN_H, &rows);
    const int w = wide_edge(width * (float)rows / WIDE_H), left = (w - 2 * (EDGE + PATH)) / 2, y0 = (rows - PC_SCREEN_H) / 2;
    const uint32_t path = common_colour();
    out->world = false;
    out->count = 0;
    for (int x = 0; x < w; x++) {
        const int at = x - left < 0 ? 0 : x - left >= 2 * (EDGE + PATH) ? 2 * (EDGE + PATH) - 1 : x - left;
        const int screen = at >= EDGE + PATH, from = screen ? at - PATH : at;
        const bool edge = from < EDGE || from >= PC_SCREEN_W - EDGE;
        for (int y = 0; y < rows; y++) {
            int from_y = y - y0;
            const bool seam = screen ? from < EDGE + 4 : from >= PC_SCREEN_W - EDGE - 4;
            if (!edge && (seam || from_y < 0 || from_y >= PC_SCREEN_H)) {
                wide_dot(x, y, path);
                continue;
            }
            from_y += from_y < 0 ? AGAIN : from_y >= PC_SCREEN_H ? -AGAIN : 0;
            wide_dot(x, y, wide_pixel(screen, from, from_y));
        }
    }
    wide_zone(0, 0, w, rows, 0, 0, PC_SCREEN_W, PC_SCREEN_H, true);
    wide_show(out);
}
