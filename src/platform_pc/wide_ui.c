/* wide_ui.c - see wide_ui.h. */
#include "wide_ui.h"

#include <string.h>

#include "platform_pc.h"
#include "ui_pc.h"

static uint32_t s_canvas[WIDE_W * WIDE_H];
static bool     s_dirty;
static float    s_width;
static struct { short x, y, w, h, tx, ty, tw, th; bool slide; } s_zone[40];
static int      s_zones;

int pc_wide_picture(void) {
    return pc_gfx_layout() == PC_LAYOUT_ONE ? (int)pc_gfx_picture_width() : 0;
}

void wide_start(float width) {
    if (s_dirty) {
        memset(s_canvas, 0, sizeof s_canvas);
        s_dirty = false;
    }
    s_width = width;
    s_zones = 0;
}

void wide_dot(int x, int y, uint32_t colour) {
    if (x >= 0 && y >= 0 && x < WIDE_W && y < WIDE_H) {
        s_canvas[y * WIDE_W + x] = colour;
    }
}

void wide_fill(int x0, int y0, int w, int h, uint32_t colour) {
    for (int y = y0; y < y0 + h; y++) {
        for (int x = x0; x < x0 + w; x++) {
            wide_dot(x, y, colour);
        }
    }
}

uint32_t wide_pixel(int screen, int x, int y) {
    if (x < 0 || y < 0 || x >= PC_SCREEN_W || y >= PC_SCREEN_H) {
        return 0;
    }
    return pc_gfx_framebuffer(screen == 0 ? PC_SCREEN_TOP : PC_SCREEN_BOTTOM)[y * PC_SCREEN_W + x] | 0xFF000000u;
}

void wide_copy(int screen, int sx, int sy, int w, int h, int x, int y) {
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            wide_dot(x + i, y + j, wide_pixel(screen, sx + i, sy + j));
        }
    }
}

static int lay_out(const WidePart *parts, int n, short *at) {
    int count = 0;
    for (int i = 0; i < n; i++) {
        int many = parts[i].times ? parts[i].times : parts[i].count;
        for (int k = 0; k < many && count < WIDE_W; k++) {
            at[count++] = (short)(parts[i].from + (parts[i].times ? 0 : k));
        }
    }
    return count;
}

void wide_parts(int screen, const WidePart *columns, int ncolumns, const WidePart *rows, int nrows, int x, int y) {
    short from_x[WIDE_W], from_y[WIDE_W];
    int w = lay_out(columns, ncolumns, from_x), h = lay_out(rows, nrows, from_y);
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            wide_dot(x + i, y + j, wide_pixel(screen, from_x[i], from_y[j]));
        }
    }
}

void wide_tile(int screen, int sx, int sy, int sw, int sh, int x0, int y0, int w, int h) {
    for (int y = y0; y < y0 + h; y++) {
        for (int x = x0; x < x0 + w; x++) {
            wide_dot(x, y, wide_pixel(screen, sx + x % sw, sy + y % sh));
        }
    }
}

void wide_round(int x, int y, int w, int h) {
    static const char cut[] = { 3, 1, 1 };
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < cut[j]; i++) {
            wide_dot(x + i, y + j, 0), wide_dot(x + w - 1 - i, y + j, 0);
            wide_dot(x + i, y + h - 1 - j, 0), wide_dot(x + w - 1 - i, y + h - 1 - j, 0);
        }
    }
}

static int run(int x, int y, const uint16_t *text, int closer, uint32_t ink, uint32_t shadow) {
    int from = x, total = 0, n = 0, i = 0;
    while (text[total] != 0xFFFF) {
        total++;
    }
    for (; n < total; n++) {
        /* `closer` pixels less in all, taken evenly */
        x += ui_glyph(ink != 0 ? s_canvas : NULL, WIDE_W, WIDE_H, x, y, text[n], ink, shadow);
        while (i < closer * (n + 1) / (total > 1 ? total - 1 : 1) && i < closer) {
            x--, i++;
        }
    }
    return x - from;
}

int wide_width_of(const uint16_t *text) {
    return run(0, 0, text, 0, 0, 0);
}

int wide_text(int x, int y, const uint16_t *text, int most, uint32_t ink, uint32_t shadow) {
    int w = wide_width_of(text);
    return run(x, y, text, most != 0 && w - 1 > most ? w - 1 - most : 0, ink, shadow);
}

const uint16_t *wide_ascii(const char *text) {
    static uint16_t s_text[4][64];
    static int s_next;
    uint16_t *to = s_text[s_next++ % 4];
    int n = 0;
    for (; text[n] != '\0' && n < 63; n++) {
        to[n] = ui_character(text[n]);
    }
    to[n] = 0xFFFF;
    return to;
}

void wide_cursor(int x, int y, int w, int h) {
    /* as the game's: arms of 9 x 4 pixels with a white edge at the inside */
    const uint32_t red = WIDE_RGB(255, 0, 0), white = WIDE_RGB(255, 255, 255);
    x -= 2, y -= 2, w += 4, h += 4;
    for (int c = 0; c < 4; c++) {
        for (int j = 0; j < 10; j++) {
            for (int i = 0; i < 10; i++) {
                if (i > 4 && j > 4) {
                    continue;
                }
                bool edge = i == 9 || j == 9 || (i == 4 && j >= 4) || (j == 4 && i >= 4);
                wide_dot(c & 1 ? x + w - 1 - i : x + i, c & 2 ? y + h - 1 - j : y + j, edge ? white : red);
            }
        }
    }
}

void wide_zone(int x, int y, int w, int h, int tx, int ty, int tw, int th, bool slide) {
    if (s_zones < (int)(sizeof s_zone / sizeof s_zone[0])) {
        s_zone[s_zones].x = (short)x, s_zone[s_zones].y = (short)y, s_zone[s_zones].w = (short)w, s_zone[s_zones].h = (short)h;
        s_zone[s_zones].tx = (short)tx, s_zone[s_zones].ty = (short)ty, s_zone[s_zones].tw = (short)tw, s_zone[s_zones].th = (short)th;
        s_zone[s_zones++].slide = slide;
    }
}

void wide_show(PcPicture *out) {
    s_dirty = true;
    if (out->count < PC_PIECES) {
        out->piece[out->count++] = (PcPiece){ PC_PIECE_CANVAS, 0, 0, s_width, WIDE_H, 0, 0, s_width, WIDE_H, 0, 1, false, 0 };
    }
}

const uint32_t *wide_canvas(void) {
    return s_canvas;
}

int wide_zone_at(float x, float y) {
    for (int i = s_zones - 1; i >= 0; i--) {
        if (x >= s_zone[i].x && y >= s_zone[i].y && x < s_zone[i].x + s_zone[i].w && y < s_zone[i].y + s_zone[i].h) {
            return i;
        }
    }
    return -1;
}

void wide_zone_touch(int zone, float x, float y, uint16_t *tx, uint16_t *ty) {
    if (zone < 0 || zone >= s_zones) {
        return;
    }
    float px = 0.5f, py = 0.5f;
    if (s_zone[zone].slide) {
        px = (x - s_zone[zone].x) / s_zone[zone].w, py = (y - s_zone[zone].y) / s_zone[zone].h;
        px = px < 0 ? 0 : px > 0.99f ? 0.99f : px, py = py < 0 ? 0 : py > 0.99f ? 0.99f : py;
    }
    *tx = (uint16_t)(s_zone[zone].tx + px * s_zone[zone].tw);
    *ty = (uint16_t)(s_zone[zone].ty + py * s_zone[zone].th);
}
