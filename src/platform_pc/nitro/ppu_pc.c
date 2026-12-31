/*
 * ppu_pc.c - software renderer of the two DS 2D engines (milestone 4).
 *
 * Reads the same state as the DS hardware: I/O registers (engine A at
 * 0x04000000, B at 0x04001000), palettes, OAM and VRAM at their native
 * addresses, plus the hidden extended palettes (vram_pc.c). Each frame is
 * drawn scanline by scanline so that H-Blank DMA (mi_dma_pc.c) and the
 * H-Blank interrupt can change registers between lines, as the game's
 * raster effects expect.
 *
 * Implemented (GBATEK "DS Video"):
 *   - DISPCNT display modes 0 (off), 1 (graphics), 2 (VRAM display);
 *     forced blank; screen swap (POWCNT1 bit 15); engine power bits;
 *   - BG modes 0-5: text BGs (4/8 bpp, 4 sizes, flips, extended palettes),
 *     affine BGs, extended affine BGs (16-bit tile maps, 256-colour and
 *     direct-colour bitmaps), wrap-around, BG mosaic;
 *   - OBJ: 128 sprites, normal/affine/double size, 4/8 bpp, 1D/2D tile
 *     mapping and boundaries, bitmap sprites, extended palettes,
 *     semi-transparent and OBJ-window sprites, priorities, mosaic;
 *   - windows 0/1/OBJ, blending (alpha, brighten, darken), master brightness.
 *   - display capture (DISPCAPCNT) into VRAM banks A-D;
 *   - the 3D layer (BG0 of engine A in 3D mode, gpu3d_pc.c).
 * Not yet: large-bitmap mode 6 (the game never uses it).
 */
#include "nitro_pc.h"
#include "ppu_pc.h"
#include "vram_pc.h"
#include "gpu3d_pc.h"
#include "render3d.h"
#include "battle_wide.h"
#include "battle_world.h"

#include <string.h>

#define W 256
#define H 192

/* Layer ids used for windows / blending bit masks. */
enum { L_BG0, L_BG1, L_BG2, L_BG3, L_OBJ, L_BD };

typedef struct {
    int       id;             /* 0 = engine A, 1 = engine B */
    uintptr_t reg;            /* I/O base */
    uintptr_t bg_vram, obj_vram;
    u32       bg_mask, obj_mask;
    const u16 *bg_pal, *obj_pal;
    const u16 *oam;
    u16       bg_ext[0x4000];
    u16       obj_ext[0x1000];
    s32       ref_x[2], ref_y[2];         /* affine BG2/BG3 internal reference points */
    s32       last_x[2], last_y[2];       /* register values seen, to detect writes */
} Engine;

static Engine s_eng[2];

/* One scanline of a layer: bit 15 set = opaque pixel. */
#define SIDE  R3D_SIDE      /* more pixels at each side, for one wide picture */
#define ALL_W R3D_LAYER_W
typedef struct {
    u16 bg[4][ALL_W];        /* the screen starts at SIDE */
    u16 obj[ALL_W];
    u8  obj_prio[ALL_W];
    u8  obj_flags[ALL_W];     /* bit0 semi-transparent, bit1 bitmap, bits 4-7 bitmap alpha */
    u8  obj_win[W];
    u8  bg0_alpha[W];     /* 3D layer alpha (BG0 of engine A in 3D mode) */
    BOOL bg0_is_3d;
} Line;

#define OPAQUE 0x8000

static inline u16 r16(uintptr_t a) { return *(const volatile u16 *)a; }
static inline u32 r32(uintptr_t a) { return *(const volatile u32 *)a; }
static inline u8  v8(const Engine *e, BOOL obj, u32 off) {
    return *(const u8 *)((obj ? e->obj_vram : e->bg_vram) + (off & (obj ? e->obj_mask : e->bg_mask)));
}
static inline u16 v16(const Engine *e, BOOL obj, u32 off) {
    return *(const u16 *)((obj ? e->obj_vram : e->bg_vram) + (off & (obj ? e->obj_mask : e->bg_mask) & ~1u));
}

static void engine_setup(Engine *e, int id) {
    e->id = id;
    e->reg = id == 0 ? 0x04000000 : 0x04001000;
    e->bg_vram = id == 0 ? 0x06000000 : 0x06200000;
    e->bg_mask = id == 0 ? 0x7FFFF : 0x1FFFF;
    e->obj_vram = id == 0 ? 0x06400000 : 0x06600000;
    e->obj_mask = id == 0 ? 0x3FFFF : 0x1FFFF;
    e->bg_pal = (const u16 *)(uintptr_t)(id == 0 ? 0x05000000 : 0x05000400);
    e->obj_pal = (const u16 *)(uintptr_t)(id == 0 ? 0x05000200 : 0x05000600);
    e->oam = (const u16 *)(uintptr_t)(id == 0 ? 0x07000000 : 0x07000400);
}

/* ---------------------------------------------------------------- BGs */

/* Kind of each BG for each BG mode: 0 none, 1 text, 2 affine, 3 extended. */
static const u8 s_bg_kind[8][4] = {
    { 1, 1, 1, 1 }, { 1, 1, 1, 2 }, { 1, 1, 2, 2 }, { 1, 1, 1, 3 },
    { 1, 1, 2, 3 }, { 1, 1, 3, 3 }, { 1, 0, 0, 0 }, { 0, 0, 0, 0 },
};

/* How far a text BG is scrolled; the place of a triple battle goes with its camera. */
static u32 scrolled(const Engine *e, int bg) {
    return (r16(e->reg + 0x10 + 4 * bg) + (e->id == 0 && bg == 3 ? (u32)pc_battle_wide_scroll() : 0)) & 0x1FF;
}

static void draw_text_bg(const Engine *e, u32 dispcnt, int bg, int line, u16 *out, int x0, int x1) {
    u16 cnt = r16(e->reg + 0x08 + 2 * bg);
    u32 hofs = scrolled(e, bg);
    u32 vofs = r16(e->reg + 0x12 + 4 * bg) & 0x1FF;
    u32 size = cnt >> 14;
    u32 wmask = (size & 1) ? 511 : 255, hmask = (size & 2) ? 511 : 255;
    u32 char_base = ((cnt >> 2) & 15) * 0x4000 + (e->id == 0 ? ((dispcnt >> 24) & 7) * 0x10000 : 0);
    u32 scr_base = ((cnt >> 8) & 31) * 0x800 + (e->id == 0 ? ((dispcnt >> 27) & 7) * 0x10000 : 0);
    BOOL bpp8 = (cnt >> 7) & 1;
    BOOL ext = bpp8 && (dispcnt & (1u << 30));
    int slot = bg;
    if (bg < 2 && (cnt & 0x2000)) {
        slot += 2;
    }
    u32 mos_h = 1;
    if (cnt & 0x40) {
        u16 mosaic = r16(e->reg + 0x4C);
        mos_h = (mosaic & 15) + 1;
        line -= line % ((mosaic >> 4 & 15) + 1);
    }
    u32 py = ((u32)line + vofs) & hmask;
    for (int x = x0; x < x1; x++) {
        int sxp = x - (int)((u32)(x + 256) % mos_h);
        u32 px = ((u32)sxp + hofs) & wmask;
        u32 block = 0;
        if (size == 1) block = px >> 8;
        else if (size == 2) block = py >> 8;
        else if (size == 3) block = (px >> 8) + (py >> 8) * 2;
        u16 entry = v16(e, FALSE, scr_base + block * 0x800 + ((py & 255) >> 3) * 64 + ((px & 255) >> 3) * 2);
        u32 tx = px & 7, ty = py & 7;
        if (entry & 0x400) tx = 7 - tx;
        if (entry & 0x800) ty = 7 - ty;
        u32 tile = entry & 0x3FF, pal = entry >> 12;
        u16 c;
        if (bpp8) {
            u8 idx = v8(e, FALSE, char_base + tile * 64 + ty * 8 + tx);
            if (idx == 0) { out[x] = 0; continue; }
            c = ext ? e->bg_ext[slot * 0x1000 + pal * 256 + idx] : e->bg_pal[idx];
        } else {
            u8 b = v8(e, FALSE, char_base + tile * 32 + ty * 4 + tx / 2);
            u8 idx = (tx & 1) ? b >> 4 : b & 15;
            if (idx == 0) { out[x] = 0; continue; }
            c = e->bg_pal[pal * 16 + idx];
        }
        out[x] = (c & 0x7FFF) | OPAQUE;
    }
}

/* Affine and extended BGs (BG2 / BG3). */
static void draw_affine_bg(Engine *e, u32 dispcnt, int bg, int kind, int line, u16 *out, int left, int right) {
    int k = bg - 2;
    u16 cnt = r16(e->reg + 0x08 + 2 * bg);
    uintptr_t p = e->reg + 0x20 + 0x10 * k;
    s32 pa = (s16)r16(p), pc = (s16)r16(p + 4);
    s32 x0 = e->ref_x[k], y0 = e->ref_y[k];
    BOOL wrap = (cnt >> 13) & 1;
    u32 size = cnt >> 14;
    u32 char_base = ((cnt >> 2) & 15) * 0x4000 + (e->id == 0 ? ((dispcnt >> 24) & 7) * 0x10000 : 0);
    u32 scr_base = ((cnt >> 8) & 31) * 0x800 + (e->id == 0 ? ((dispcnt >> 27) & 7) * 0x10000 : 0);
    (void)line;

    int mode;   /* 0 affine (8-bit map), 1 ext tiles (16-bit map), 2 bitmap 256, 3 direct */
    u32 bw, bh;
    if (kind == 2) {
        mode = 0;
        bw = bh = 128u << size;
    } else if (!(cnt & 0x80)) {
        mode = 1;
        bw = bh = 128u << size;
    } else {
        mode = (cnt & 4) ? 3 : 2;
        static const u16 dims[4][2] = { { 128, 128 }, { 256, 256 }, { 512, 256 }, { 512, 512 } };
        bw = dims[size][0];
        bh = dims[size][1];
    }
    u32 bmp_base = ((cnt >> 8) & 31) * 0x4000;
    BOOL ext = (dispcnt & (1u << 30)) != 0;
    BOOL mirror = mode == 3 && pc_wide_sprites_side() > 0;   /* a picture of the screen: at the sides it goes on mirrored */

    for (int x = left; x < right; x++) {
        s32 tx = (x0 + pa * x) >> 8, ty = (y0 + pc * x) >> 8;
        if (mirror && (x < 0 || x >= W)) {
            tx = tx < 0 ? -1 - tx : tx >= W ? 2 * W - 1 - tx : tx;
        }
        if (wrap) {
            tx &= (s32)bw - 1;
            ty &= (s32)bh - 1;
        } else if (tx < 0 || ty < 0 || (u32)tx >= bw || (u32)ty >= bh) {
            out[x] = 0;
            continue;
        }
        u16 c;
        if (mode == 0) {
            u8 tile = v8(e, FALSE, scr_base + (ty >> 3) * (bw >> 3) + (tx >> 3));
            u8 idx = v8(e, FALSE, char_base + tile * 64 + (ty & 7) * 8 + (tx & 7));
            if (idx == 0) { out[x] = 0; continue; }
            c = e->bg_pal[idx];
        } else if (mode == 1) {
            u16 entry = v16(e, FALSE, scr_base + ((ty >> 3) * (bw >> 3) + (tx >> 3)) * 2);
            u32 px = tx & 7, py = ty & 7;
            if (entry & 0x400) px = 7 - px;
            if (entry & 0x800) py = 7 - py;
            u8 idx = v8(e, FALSE, char_base + (entry & 0x3FF) * 64 + py * 8 + px);
            if (idx == 0) { out[x] = 0; continue; }
            c = ext ? e->bg_ext[bg * 0x1000 + (entry >> 12) * 256 + idx] : e->bg_pal[idx];
        } else if (mode == 2) {
            u8 idx = v8(e, FALSE, bmp_base + ty * bw + tx);
            if (idx == 0) { out[x] = 0; continue; }
            c = e->bg_pal[idx];
        } else {
            c = v16(e, FALSE, bmp_base + (ty * bw + tx) * 2);
            if (!(c & 0x8000)) { out[x] = 0; continue; }
        }
        out[x] = (c & 0x7FFF) | OPAQUE;
    }
}

/* ---------------------------------------------------------------- OBJ */

static const u8 s_obj_size[3][4][2] = {
    { { 8, 8 }, { 16, 16 }, { 32, 32 }, { 64, 64 } },
    { { 16, 8 }, { 32, 8 }, { 32, 16 }, { 64, 32 } },
    { { 8, 16 }, { 8, 32 }, { 16, 32 }, { 32, 64 } },
};

/* pc_ppu_ask_wide: the sides of both engines are drawn too. */
static int  s_ask_wide;       /* for so many frames, as not each one is shown */
static BOOL s_wide_on, s_wide_known, s_wide_line_done;
static u8   s_wide_bg[2][4];
static unsigned s_left_out;
static int  s_left_out_for;

static inline BOOL sprites_wide(void) {
    return s_wide_on || pc_wide_sprites_side() > 0;
}

static int s_dock[128];   /* in a wide battle: how far each sprite goes to the side */

static void draw_objs(const Engine *e, u32 dispcnt, int line, Line *l, int side) {
    const BOOL wide = side > 0 && sprites_wide(), battle = side > 0 && pc_battle_wide_side() > 0;
    u16 mosaic = r16(e->reg + 0x4C);
    int mos_h = (mosaic >> 8 & 15) + 1, mos_v = (mosaic >> 12 & 15) + 1;
    for (int i = 0; i < 128; i++) {
        const u16 *o = e->oam + i * 4;
        u16 a0 = o[0], a1 = o[1], a2 = o[2];
        BOOL affine = (a0 >> 8) & 1;
        if (!affine && (a0 & 0x200)) {
            continue;   /* disabled */
        }
        int shape = (a0 >> 14) & 3;
        if (shape == 3) {
            continue;
        }
        int mode = (a0 >> 10) & 3;
        int w = s_obj_size[shape][a1 >> 14][0], h = s_obj_size[shape][a1 >> 14][1];
        int bw = w, bh = h;
        if (affine && (a0 & 0x200)) {
            bw *= 2;
            bh *= 2;
        }
        int dy = (line - (a0 & 0xFF)) & 0xFF;
        if (dy >= bh) {
            continue;
        }
        int x = a1 & 0x1FF;
        if (x >= (wide ? 384 : 256)) {   /* no sprite is wider than 128 */
            x -= 512;
        }
        x += battle ? s_dock[i] : 0;
        /* Mosaic (attribute 0 bit 12): blocks on a grid of the screen, not of
         * the sprite; one cut by the sprite's edge shows its first pixel. */
        BOOL mos = (a0 >> 12) & 1;
        if (mos) {
            dy -= line % mos_v;
            dy = dy < 0 ? 0 : dy;
        }
        s32 pa = 0, pb = 0, pc = 0, pd = 0;
        if (affine) {
            const u16 *g = e->oam + ((a1 >> 9) & 31) * 16;
            pa = (s16)g[3];
            pb = (s16)g[7];
            pc = (s16)g[11];
            pd = (s16)g[15];
        }
        BOOL bpp8 = (a0 >> 13) & 1;
        u32 tile = a2 & 0x3FF;
        int prio = (a2 >> 10) & 3;
        int pal = a2 >> 12;
        for (int col = 0; col < bw; col++) {
            int sx = x + col, bx = col;
            if (sx < -side || sx >= W + side) {
                continue;
            }
            if (mos) {
                bx -= (sx + 256) % mos_h;
                bx = bx < 0 ? 0 : bx;
            }
            int tx, ty;
            if (affine) {
                int ix = bx - bw / 2, iy = dy - bh / 2;
                tx = ((pa * ix + pb * iy) >> 8) + w / 2;
                ty = ((pc * ix + pd * iy) >> 8) + h / 2;
                if (tx < 0 || ty < 0 || tx >= w || ty >= h) {
                    continue;
                }
            } else {
                tx = (a1 & 0x1000) ? w - 1 - bx : bx;
                ty = (a1 & 0x2000) ? h - 1 - dy : dy;
            }
            u16 c;
            if (mode == 3) {   /* bitmap sprite */
                u32 addr;
                if (dispcnt & (1u << 6)) {
                    addr = tile * ((dispcnt & (1u << 22)) ? 256 : 128) + (ty * w + tx) * 2;
                } else if (dispcnt & (1u << 5)) {
                    addr = (tile & 0x1F) * 0x10 + (tile & 0x3E0) * 0x80 + (ty * 256 + tx) * 2;
                } else {
                    addr = (tile & 0x0F) * 0x10 + (tile & 0x3F0) * 0x80 + (ty * 128 + tx) * 2;
                }
                c = v16(e, TRUE, addr);
                if (!(c & 0x8000) || pal == 0) {
                    continue;
                }
            } else {
                u32 tile_index, base;
                if (dispcnt & (1u << 4)) {   /* 1D mapping */
                    base = tile * (32u << ((dispcnt >> 20) & 3));
                    tile_index = (ty >> 3) * (w >> 3) + (tx >> 3);
                    base += tile_index * (bpp8 ? 64 : 32);
                } else {                     /* 2D: 32 x 32 tiles of 32 bytes */
                    base = tile * 32 + (ty >> 3) * 1024 + (tx >> 3) * (bpp8 ? 64 : 32);
                }
                u8 idx;
                if (bpp8) {
                    idx = v8(e, TRUE, base + (ty & 7) * 8 + (tx & 7));
                } else {
                    u8 b = v8(e, TRUE, base + (ty & 7) * 4 + (tx & 7) / 2);
                    idx = (tx & 1) ? b >> 4 : b & 15;
                }
                if (idx == 0) {
                    continue;
                }
                if (mode == 2) {
                    if (sx >= 0 && sx < W) l->obj_win[sx] = 1;
                    continue;
                }
                if (bpp8) {
                    c = (dispcnt & (1u << 31)) ? e->obj_ext[pal * 256 + idx] : e->obj_pal[idx];
                } else {
                    c = e->obj_pal[pal * 16 + idx];
                }
            }
            if ((l->obj[SIDE + sx] & OPAQUE) && l->obj_prio[SIDE + sx] <= prio) {
                continue;   /* a lower-numbered sprite of higher or equal priority wins */
            }
            l->obj[SIDE + sx] = (c & 0x7FFF) | OPAQUE;
            l->obj_prio[SIDE + sx] = (u8)prio;
            l->obj_flags[SIDE + sx] = (u8)((mode == 1 ? 1 : 0) | (mode == 3 ? 2 | (pal << 4) : 0));
        }
    }
}

/* ------------------------------------------------------------ compose */

static inline u16 blend(u16 a, u16 b, int eva, int evb) {
    int r = ((a & 31) * eva + (b & 31) * evb) >> 4;
    int g = ((a >> 5 & 31) * eva + (b >> 5 & 31) * evb) >> 4;
    int bl = ((a >> 10 & 31) * eva + (b >> 10 & 31) * evb) >> 4;
    return (u16)((r > 31 ? 31 : r) | (g > 31 ? 31 : g) << 5 | (bl > 31 ? 31 : bl) << 10);
}

static inline u16 brighten(u16 a, int evy) {
    int r = a & 31, g = a >> 5 & 31, b = a >> 10 & 31;
    r += ((31 - r) * evy) >> 4;
    g += ((31 - g) * evy) >> 4;
    b += ((31 - b) * evy) >> 4;
    return (u16)(r | g << 5 | b << 10);
}

static inline u16 darken(u16 a, int evy) {
    int r = a & 31, g = a >> 5 & 31, b = a >> 10 & 31;
    r -= (r * evy) >> 4;
    g -= (g * evy) >> 4;
    b -= (b * evy) >> 4;
    return (u16)(r | g << 5 | b << 10);
}

static inline BOOL in_range(int v, int lo, int hi) {
    return lo <= hi ? (v >= lo && v < hi) : (v >= lo || v < hi);
}

/* The remastered graphics are on for this frame: the 3D layer is left out of
 * the lines, and what goes around it is kept here. */
static BOOL s_split;
static BOOL s_line_split;      /* the 3D layer is in this line */
static R3dLayers s_layers;

/* The 2D layers around the 3D one, when it is there and solid: see R3dLayers.
 * A pixel is the colour in the low 24 bits plus the high 8 bits (of 255) times
 * the 3D colour; s_by_alpha: from the colour to the 3D one, by its alpha. */
static u8 s_by_alpha;

static inline u32 rgb8(u16 c, int of16) {
    u32 r = (c & 31) * 255 * of16 / (31 * 16), g = (c >> 5 & 31) * 255 * of16 / (31 * 16), b = (c >> 10 & 31) * 255 * of16 / (31 * 16);
    return r | g << 8 | b << 16;
}

static u32 around_3d(int top, int bot, u16 ctop, u16 cbot, u8 mask, u16 bldcnt, int effect, int eva, int evb, int evy, u8 obj) {
    BOOL second = (bldcnt >> (8 + bot)) & 1, first = (bldcnt >> top) & 1;
    s_by_alpha = 0;
    if (top == L_BG0) {
        if ((mask & 0x20) && second) {   /* by its own alpha: see compose_line() */
            s_by_alpha = 1;
            return rgb8(cbot, 16) | 0xFF000000u;
        }
        if (!(mask & 0x20) || !first || effect < 2) return 0xFF000000u;
        return (effect == 2 ? rgb8(0x7FFF, evy) : 0) | (u32)((16 - evy) * 255 / 16) << 24;
    }
    if (bot != L_BG0 || !(mask & 0x20)) return rgb8(ctop, 16);
    if (top == L_OBJ && (obj & 3) && second) {
        int a = obj & 2 ? (obj >> 4) + 1 : eva, b = obj & 2 ? 16 - a : evb;
        return rgb8(ctop, a) | (u32)(b * 255 / 16) << 24;
    }
    if (first && effect == 1 && second) return rgb8(ctop, eva) | (u32)(evb * 255 / 16) << 24;
    if (first && effect == 2) return rgb8(brighten(ctop, evy), 16);
    if (first && effect == 3) return rgb8(darken(ctop, evy), 16);
    return rgb8(ctop, 16);
}

static void compose_line(const Engine *e, u32 dispcnt, int line, const Line *l, const BOOL bg_on[4], u16 *out, u32 *over, int x0, int x1) {
    u16 bgcnt[4];
    for (int i = 0; i < 4; i++) {
        bgcnt[i] = r16(e->reg + 0x08 + 2 * i);
    }
    u16 bldcnt = r16(e->reg + 0x50), bldalpha = r16(e->reg + 0x52);
    int effect = (bldcnt >> 6) & 3;
    int eva = bldalpha & 31, evb = (bldalpha >> 8) & 31;
    int evy = r16(e->reg + 0x54) & 31;
    eva = eva > 16 ? 16 : eva;
    evb = evb > 16 ? 16 : evb;
    evy = evy > 16 ? 16 : evy;
    u16 backdrop = e->bg_pal[0] & 0x7FFF;

    BOOL win0 = (dispcnt >> 13) & 1, win1 = (dispcnt >> 14) & 1, winobj = (dispcnt >> 15) & 1;
    BOOL any_win = win0 || win1 || winobj;
    u16 win0h = r16(e->reg + 0x40), win1h = r16(e->reg + 0x42);
    u16 win0v = r16(e->reg + 0x44), win1v = r16(e->reg + 0x46);
    u16 winin = r16(e->reg + 0x48), winout = r16(e->reg + 0x4A);
    BOOL in_w0v = win0 && in_range(line, win0v >> 8, win0v & 0xFF);
    BOOL in_w1v = win1 && in_range(line, win1v >> 8, win1v & 0xFF);

    const int last = sprites_wide() ? W - 1 : W;   /* the DS leaves out the last column of a whole window */
    for (int at = x0; at < x1; at++) {
        const int x = at < 0 ? 0 : at >= W ? W - 1 : at;   /* windows go on as at the edge */
        u8 mask = 0x3F;
        if (any_win) {
            /* 255, the last one that can be said, means the edge there */
            if (in_w0v && in_range(x, win0h >> 8, (win0h & 0xFF) + (at >= last && (win0h & 0xFF) == 255))) {
                mask = winin & 0x3F;
            } else if (in_w1v && in_range(x, win1h >> 8, (win1h & 0xFF) + (at >= last && (win1h & 0xFF) == 255))) {
                mask = (winin >> 8) & 0x3F;
            } else if (winobj && l->obj_win[x]) {
                mask = (winout >> 8) & 0x3F;
            } else {
                mask = winout & 0x3F;
            }
        }
        /* The two front-most opaque layers. */
        int top = L_BD, bot = L_BD;
        u16 ctop = backdrop, cbot = backdrop;
        int found = 0;
        for (int prio = 0; prio < 4 && found < 2; prio++) {
            if ((mask & 0x10) && (l->obj[SIDE + at] & OPAQUE) && l->obj_prio[SIDE + at] == prio) {
                if (found == 0) { top = L_OBJ; ctop = l->obj[SIDE + at] & 0x7FFF; }
                else { bot = L_OBJ; cbot = l->obj[SIDE + at] & 0x7FFF; }
                found++;
            }
            for (int bg = 0; bg < 4 && found < 2; bg++) {
                if (!bg_on[bg] || (bgcnt[bg] & 3) != prio || !(mask & (1 << bg)) || !(l->bg[bg][SIDE + at] & OPAQUE)) {
                    continue;
                }
                if (found == 0) { top = bg; ctop = l->bg[bg][SIDE + at] & 0x7FFF; }
                else { bot = bg; cbot = l->bg[bg][SIDE + at] & 0x7FFF; }
                found++;
            }
        }
        if (over != NULL) {
            over[SIDE + at] = around_3d(top, bot, ctop, cbot, mask, bldcnt, effect, eva, evb, evy, l->obj_flags[SIDE + at]);
            s_layers.rest[line][SIDE + at] = s_by_alpha ? 0xFF000000u : 0;
            continue;
        }
        u16 c = ctop;
        if (mask & 0x20) {
            BOOL bot_is_2nd = (bldcnt >> (8 + bot)) & 1;
            if (top == L_BG0 && l->bg0_is_3d && bot_is_2nd) {
                /* The 3D layer blends with its own per-pixel alpha, never with
                 * BLDALPHA: a solid pixel stays as it is. */
                int a = l->bg0_alpha[x] + 1;
                if (a < 32) {
                    c = blend(ctop, cbot, a / 2, 16 - a / 2);
                }
            } else if (top == L_OBJ && (l->obj_flags[SIDE + at] & 3) && bot_is_2nd) {
                if (l->obj_flags[SIDE + at] & 2) {
                    int a = (l->obj_flags[SIDE + at] >> 4) + 1;
                    c = blend(ctop, cbot, a, 16 - a);
                } else {
                    c = blend(ctop, cbot, eva, evb);
                }
            } else if ((bldcnt >> top) & 1) {
                if (effect == 1 && bot_is_2nd) {
                    c = blend(ctop, cbot, eva, evb);
                } else if (effect == 2) {
                    c = brighten(ctop, evy);
                } else if (effect == 3) {
                    c = darken(ctop, evy);
                }
            }
        }
        out[at] = c;
    }
}

/* ---------------------------------------------------------- H-Blank */

typedef struct {
    BOOL      active;
    uintptr_t src, dest;
    u32       ctrl;
} HDma;

static void hdma_begin(HDma dma[4]) {
    for (u32 i = 0; i < 4; i++) {
        const PcDmaHBlank *ch = pc_dma_hblank_channel(i);
        dma[i].active = ch != NULL;
        if (ch != NULL) {
            dma[i].src = ch->src;
            dma[i].dest = ch->dest;
            dma[i].ctrl = ch->ctrl;
        }
    }
}

static void hdma_step(HDma dma[4]) {
    for (int i = 0; i < 4; i++) {
        if (!dma[i].active) {
            continue;
        }
        u32 ctrl = dma[i].ctrl, count = ctrl & 0x1FFFFF;
        int unit = (ctrl >> 26) & 1 ? 4 : 2;
        int smode = (ctrl >> 23) & 3, dmode = (ctrl >> 21) & 3;
        intptr_t sstep = smode == 0 ? unit : smode == 1 ? -unit : 0;
        intptr_t dstep = (dmode == 0 || dmode == 3) ? unit : dmode == 1 ? -unit : 0;
        uintptr_t d = dma[i].dest;
        for (u32 n = 0; n < count; n++) {
            if (unit == 4) {
                *(volatile u32 *)d = *(const volatile u32 *)dma[i].src;
            } else {
                *(volatile u16 *)d = *(const volatile u16 *)dma[i].src;
            }
            dma[i].src += sstep;
            d += dstep;
        }
        if (dmode != 3) {
            dma[i].dest = d;
        }
        if (!((ctrl >> 25) & 1)) {   /* not repeating: one transfer only */
            dma[i].active = FALSE;
        }
    }
}

/* ------------------------------------------------------------- frame */

static inline u32 to_rgba(u16 c) {
    u32 r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
    r = (r << 3) | (r >> 2);
    g = (g << 3) | (g >> 2);
    b = (b << 3) | (b >> 2);
    return r | (g << 8) | (b << 16) | 0xFF000000u;
}

static u16 master_bright(u16 c, u16 mb) {
    int mode = mb >> 14, f = mb & 31;
    f = f > 16 ? 16 : f;
    if (mode == 1) return brighten(c, f);
    if (mode == 2) return darken(c, f);
    return c;
}

/* Reloads an affine reference point when the game (or an H-Blank DMA)
 * wrote BGxX/BGxY since the last line, as the hardware does. */
static void affine_reload(Engine *e, BOOL frame_start) {
    for (int k = 0; k < 2; k++) {
        s32 x = (s32)(r32(e->reg + 0x28 + 0x10 * k) << 4) >> 4;
        s32 y = (s32)(r32(e->reg + 0x2C + 0x10 * k) << 4) >> 4;
        if (frame_start || x != e->last_x[k]) {
            e->ref_x[k] = x;
            e->last_x[k] = x;
        }
        if (frame_start || y != e->last_y[k]) {
            e->ref_y[k] = y;
            e->last_y[k] = y;
        }
    }
}

static void affine_advance(Engine *e) {
    for (int k = 0; k < 2; k++) {
        uintptr_t p = e->reg + 0x20 + 0x10 * k;
        e->ref_x[k] += (s16)r16(p + 2);   /* PB */
        e->ref_y[k] += (s16)r16(p + 6);   /* PD */
    }
}

static u16 s_lines[2][H][W];

/*
 * Display capture (DISPCAPCNT, GBATEK "DS Display Capture"): while bit 31 is
 * set at the start of a frame, engine A's picture (source A: BG+OBJ+3D
 * before master brightness, or the 3D layer alone) and/or a VRAM bank
 * (source B) are written, optionally blended, into VRAM bank A-D; bit 31
 * clears when the frame is done. Used by the wild-encounter transition,
 * the field motion blur and the legendary cut-scenes.
 */
typedef struct {
    BOOL on;
    int  mode, src_a, src_b, dest, w, h, eva, evb;
    u32  wofs, rofs;   /* in halfwords */
} Capture;
static Capture s_cap;

static void capture_begin(void) {
    static const int k_w[4] = { 128, 256, 256, 256 }, k_h[4] = { 128, 64, 128, 192 };
    u32 c = r32(0x04000064);
    s_cap.on = (c >> 31) & 1;
    if (!s_cap.on) {
        return;
    }
    s_cap.eva = c & 0x1F;
    s_cap.evb = (c >> 8) & 0x1F;
    if (s_cap.eva > 16) s_cap.eva = 16;
    if (s_cap.evb > 16) s_cap.evb = 16;
    s_cap.dest = (c >> 16) & 3;
    s_cap.wofs = ((c >> 18) & 3) * 0x4000u;
    s_cap.w = k_w[(c >> 20) & 3];
    s_cap.h = k_h[(c >> 20) & 3];
    s_cap.src_a = (c >> 24) & 1;
    s_cap.src_b = (c >> 25) & 1;
    s_cap.rofs = ((c >> 26) & 3) * 0x4000u;
    s_cap.mode = (c >> 29) & 3;
}

static void capture_end(void) {
    if (s_cap.on) {
        *(volatile u32 *)0x04000064 &= 0x7FFFFFFFu;
        s_cap.on = FALSE;
    }
}

/* A bank that is used for something else (VRAMCNT) cannot be captured into: the motion
 * blur of the rooms of the Elite Four would go on in the VS picture. */
static BOOL is_lcdc(int bank) {
    return (*(const volatile u8 *)(uintptr_t)(0x04000240 + bank) & 0x87) == 0x80;
}

static void capture_line(int line, const u16 *gfx, u32 dispcnt, int display) {
    static const u16 k_none[0x10000];
    const int from = (dispcnt >> 18) & 3;
    u16 *dst = (u16 *)pc_vram_lcdc_bank(s_cap.dest);
    const u16 *vram = is_lcdc(from) ? (const u16 *)pc_vram_lcdc_bank(from) : k_none;
    if (!is_lcdc(s_cap.dest) || dst == NULL || vram == NULL) {
        return;
    }
    const u16 *c3 = s_cap.src_a ? pc_gpu3d_line_color(line) : NULL;
    const u8 *a3 = s_cap.src_a ? pc_gpu3d_line_alpha(line) : NULL;
    u32 rofs = display == 2 ? 0 : s_cap.rofs;   /* ignored in VRAM display mode */
    u32 row = (u32)line * (u32)s_cap.w;
    for (int x = 0; x < s_cap.w; x++) {
        u16 a = c3 != NULL ? (u16)((c3[x] & 0x7FFF) | (a3[x] != 0 ? 0x8000 : 0)) : (u16)(gfx[x] | 0x8000);
        u16 b = s_cap.src_b ? 0 : vram[(rofs + row + x) & 0xFFFF];   /* main-memory FIFO: unused */
        u16 v;
        switch (s_cap.mode) {
        case 0:  v = a; break;
        case 1:  v = b; break;
        default: {
            int fa = (a >> 15) ? s_cap.eva : 0, fb = (b >> 15) ? s_cap.evb : 0;
            v = 0;
            for (int s = 0; s < 15; s += 5) {
                int ch = (((a >> s) & 31) * fa + ((b >> s) & 31) * fb + 8) >> 4;
                v |= (u16)((ch > 31 ? 31 : ch) << s);
            }
            if (fa != 0 || fb != 0) {
                v |= 0x8000;
            }
            break;
        }
        }
        dst[(s_cap.wofs + row + x) & 0xFFFF] = v;
    }
}

static void render_graphics(Engine *e, u32 dispcnt, int line, u16 *out);


static void render_line(Engine *e, int line, u16 *out) {
    u32 dispcnt = r32(e->reg);
    u32 powcnt = r16(0x04000304);
    BOOL powered = e->id == 0 ? (powcnt >> 1) & 1 : (powcnt >> 9) & 1;
    int display = (dispcnt >> 16) & 3;
    if (e->id == 1) {
        display &= 1;
    }
    if (!powered) {
        memset(out, 0, W * sizeof *out);
        return;
    }
    BOOL capture = e->id == 0 && s_cap.on && line < s_cap.h;
    static u16 gfx[W];
    if (capture || (display == 1 && !(dispcnt & 0x80))) {
        if (dispcnt & 0x80) {
            for (int x = 0; x < W; x++) gfx[x] = 0x7FFF;   /* forced blank: white */
        } else {
            render_graphics(e, dispcnt, line, gfx);
        }
    }
    if (display == 0 || (dispcnt & 0x80)) {
        for (int x = 0; x < W; x++) out[x] = 0x7FFF;   /* white */
    } else if (display == 1) {
        memcpy(out, gfx, sizeof gfx);
    } else if (display == 2) {
        const u16 *bank = (const u16 *)pc_vram_lcdc_bank((dispcnt >> 18) & 3);
        memcpy(out, bank + line * W, W * sizeof *out);
    } else {
        memset(out, 0, W * sizeof *out);   /* main-memory display: not used by the game */
    }
    if (capture) {
        capture_line(line, gfx, dispcnt, display);   /* after the display read */
    }
}

static u16 s_side_line[H][ALL_W];
static u16 s_wide_lines[2][H][ALL_W];
static u32 s_wide_picture[2][H][ALL_W];

/* A background of a picture without 3D, at the sides of its 256 pixels. */
static void wide_bg(const Engine *e, int bg, int how, u16 *out) {
    int hofs = r16(e->reg + 0x10 + 4 * bg) & 0x1FF;
    const int land = 384;         /* of the 512 pixels of the map: the picture on it */
    if (how == PC_BG_ONCE) {
        hofs = ((hofs + 128) & 255) - 128;
    }
    for (int i = 0; i < SIDE; i++) {
        const int left = -1 - i, right = W + i;
        if (how == PC_BG_MIRROR) {
            out[left] = out[i], out[right] = out[W - 1 - i];
        } else if (how == PC_BG_EDGE) {
            out[left] = out[0], out[right] = out[W - 1];
        } else if (how == PC_BG_ONCE) {
            if (left + hofs < 0 || left + hofs >= W) out[left] = 0;
            if (right + hofs < 0 || right + hofs >= W) out[right] = 0;
        } else if (how == PC_BG_LAND) {
            if (left + hofs < 0) out[left] = out[-1 - left - 2 * hofs];
            if (right + hofs >= land) out[right] = out[2 * (land - hofs) - 1 - right];
        }
    }
}

/* ------------------------------------------------- a battle, as wide as the picture */

/* The colours of a text background, 512 x 256, as numbers of the palette. */
static void whole_bg(const Engine *e, u32 map, u32 chars, BOOL bpp8, BOOL wide, u8 *out) {
    for (u32 y = 0; y < 256; y++) {
        for (u32 x = 0; x < 512; x += 8) {
            u16 entry = v16(e, FALSE, map + (wide ? x >> 8 : 0) * 0x800 + (y >> 3) * 64 + ((x & 255) >> 3) * 2);
            u32 row = entry & 0x800 ? 7 - (y & 7) : y & 7, at = chars + (entry & 0x3FF) * (bpp8 ? 64 : 32) + row * (bpp8 ? 8 : 4);
            for (u32 i = 0; i < 8; i++) {
                u32 tx = entry & 0x400 ? 7 - i : i;
                u8 c = bpp8 ? v8(e, FALSE, at + tx) : v8(e, FALSE, at + tx / 2) >> (tx & 1) * 4 & 15;
                *out++ = bpp8 || c == 0 ? c : (u8)((entry >> 12) * 16 + c);
            }
        }
    }
}

/* The world is where the background of the battle was (battle_world.h). What is over
 * it is put together two times, with a black and with a white background: that says
 * how much of it is seen. */
static BOOL s_world_on;

static void world_line(const Engine *e, u32 dispcnt, int line, Line *l, const BOOL bg_on[4], int side) {
    static u32 over[ALL_W], rest[ALL_W];
    static u16 white[ALL_W];
    memcpy(over, s_layers.over[line], sizeof over);
    memcpy(rest, s_layers.rest[line], sizeof rest);
    for (int x = -side; x < W + side; x++) l->bg[3][SIDE + x] = 0x7FFF | OPAQUE;
    compose_line(e, dispcnt, line, l, bg_on, NULL, s_layers.over[line], -side, W + side);
    for (int x = -side; x < W + side; x++) {
        int by = (int)(s_layers.over[line][SIDE + x] >> 8 & 255) - (int)(over[SIDE + x] >> 8 & 255);
        s_layers.world[line][SIDE + x] = (u32)(by < 0 ? 0 : by) << 8;
    }
    memcpy(s_layers.over[line], over, sizeof over);
    memcpy(s_layers.rest[line], rest, sizeof rest);
    BOOL kept = l->bg0_is_3d;     /* as if there was no 3D picture */
    static u16 none[ALL_W];
    memcpy(none, l->bg[0], sizeof none);
    memset(l->bg[0], 0, sizeof none);
    compose_line(e, dispcnt, line, l, bg_on, white + SIDE, NULL, -side, W + side);
    for (int x = -side; x < W + side; x++) l->bg[3][SIDE + x] = OPAQUE;
    u16 black[ALL_W];
    compose_line(e, dispcnt, line, l, bg_on, black + SIDE, NULL, -side, W + side);
    for (int x = -side; x < W + side; x++) {
        int by = (white[SIDE + x] >> 5 & 31) - (black[SIDE + x] >> 5 & 31);
        s_layers.world[line][SIDE + x] |= (u32)(by < 0 ? 0 : by * 255 / 31);
    }
    memcpy(l->bg[0], none, sizeof none);
    l->bg0_is_3d = kept;
}

static void battle_begin(const Engine *e, u32 dispcnt) {
    static u8 s_map[2][0x1000], s_chars[2][0x10000], s_picture[512 * 256];
    for (int i = 0; i < 128; i++) {
        const u16 *o = e->oam + i * 4;
        int y = o[0] & 0xFF;
        BOOL hidden = (o[0] & 0x300) == 0x200;
        u32 at = (u32)(o[2] & 0x3FF) * (32u << ((dispcnt >> 20) & 3));
        s_dock[i] = hidden ? 0 : pc_battle_wide_dock(at, y >= H ? y - 256 : y);
    }
    for (int bg = 2; bg < 4; bg++) {
        u16 cnt = r16(e->reg + 0x08 + 2 * bg);
        if (!((dispcnt >> (8 + bg)) & 1) || !pc_battle_wide_wanted(bg)) {
            continue;
        }
        BOOL bpp8 = (cnt >> 7) & 1, wide = (cnt >> 14) & 1;   /* hatching has a map of 256 */
        u32 map_size = wide ? 0x1000 : 0x800;
        u32 chars = ((cnt >> 2) & 15) * 0x4000 + ((dispcnt >> 24) & 7) * 0x10000, map = ((cnt >> 8) & 31) * 0x800 + ((dispcnt >> 27) & 7) * 0x10000;
        u32 size = bpp8 ? 0x10000 : 0x8000;
        if (chars + size > e->bg_mask + 1 || map + map_size > e->bg_mask + 1) {
            size = 0;
            continue;
        }
        const u8 *now_map = (const u8 *)(e->bg_vram + map), *now_chars = (const u8 *)(e->bg_vram + chars);
        if (pc_battle_wide_at(bg, -1, 0) >= 0 && memcmp(now_map, s_map[bg - 2], map_size) == 0 && memcmp(now_chars, s_chars[bg - 2], size) == 0) {
            continue;
        }
        memcpy(s_map[bg - 2], now_map, map_size);
        memcpy(s_chars[bg - 2], now_chars, size);
        whole_bg(e, map, chars, bpp8, wide, s_picture);
        pc_battle_wide_finish(bg, s_picture);
    }
}

/* What the background shows where its map has nothing for it: at the sides, and
 * in between when it shakes. */
static void battle_bg(const Engine *e, int bg, int line, u16 *out, int side) {
    int hofs = (int)scrolled(e, bg), y = (line + r16(e->reg + 0x12 + 4 * bg)) & 0x1FF;
    y &= r16(e->reg + 0x08 + 2 * bg) & 0x8000 ? 0x1FF : 0xFF;
    hofs = hofs >= 256 ? hofs - 512 : hofs;
    for (int x = -side; x < W + side; x++) {
        int c = pc_battle_wide_at(bg, x + hofs, y);
        if (c >= 0) {
            out[x] = c == 0 ? 0 : (e->bg_pal[c] & 0x7FFF) | OPAQUE;
        }
    }
}

/* The text box, two columns of tiles at the left and three at the right of its
 * text: those go to the edges, with the text. */
#define BOX_TOP   144
#define BOX_TEXT  16
#define BOX_RIGHT 232
static void battle_box(const Engine *e, int line, u16 *out, int side) {
    int y = (line + r16(e->reg + 0x16)) & 0xFF;
    if (y < BOX_TOP || y >= H || !(out[8] & OPAQUE) || !(out[W - 8] & OPAQUE)) {
        return;
    }
    u16 row[W], fill = 0;
    memcpy(row, out, sizeof row);
    BOOL frame = y < BOX_TOP + 8 || y >= H - 8;
    for (int x = BOX_TEXT, votes = 0; x < BOX_RIGHT; x++) {   /* the colour of most of it: the paper */
        if (votes == 0) fill = row[x];
        votes += row[x] == fill ? 1 : -1;
    }
    for (int x = -side; x < W + side; x++) {
        if (x < BOX_RIGHT - side) {
            out[x] = row[x + side];
        } else if (x >= BOX_RIGHT + side) {
            out[x] = row[x - side];
        } else {
            out[x] = frame ? row[BOX_RIGHT - 8 + ((x + side) & 7)] : fill;
        }
    }
}

#define side_of(e, bg) (side > 0 && (s_wide_on || ((r3d_side_layers() | 1) >> (bg) & 1)))

static void render_graphics(Engine *e, u32 dispcnt, int line, u16 *out) {
    static Line l;
    memset(&l, 0, sizeof l);
    int mode = dispcnt & 7;
    int side = s_split && e->id == 0 ? (int)r3d_side() + 2 : 0;
    side = side > SIDE ? SIDE : side;
    s_wide_on = s_ask_wide > 0 && !(s_split && e->id == 0);
    side = s_wide_on ? SIDE : side;
    BOOL bg_on[4];
    for (int bg = 0; bg < 4; bg++) {
        int kind = s_bg_kind[mode][bg];
        bg_on[bg] = kind != 0 && ((dispcnt >> (8 + bg)) & 1) && !(s_split && e->id == 0 && s_left_out_for > 0 && (s_left_out >> bg & 1));
        if (!bg_on[bg]) {
            continue;
        }
        if (bg == 0 && e->id == 0 && (dispcnt & 8)) {   /* 3D layer */
            if (s_split) {
                l.bg0_is_3d = TRUE;
                continue;
            }
            const u16 *c3 = pc_gpu3d_line_color(line);
            const u8 *a3 = pc_gpu3d_line_alpha(line);
            int hofs = r16(e->reg + 0x10) & 0x1FF;
            if (hofs >= 256) hofs -= 512;
            l.bg0_is_3d = TRUE;
            for (int x = 0; x < W; x++) {
                int sx = x + hofs;
                if (sx < 0 || sx >= W || a3[sx] == 0) {
                    l.bg[0][SIDE + x] = 0;
                    continue;
                }
                l.bg[0][SIDE + x] = (c3[sx] & 0x7FFF) | OPAQUE;
                l.bg0_alpha[x] = a3[sx];
            }
            continue;
        }
        if (kind == 1) {
            draw_text_bg(e, dispcnt, bg, line, l.bg[bg] + SIDE, side_of(e, bg) ? -side : 0, side_of(e, bg) ? W + side : W);
            if (s_wide_on) {
                wide_bg(e, bg, s_wide_bg[e->id][bg], l.bg[bg] + SIDE);
            } else if (side > 0 && pc_battle_wide_side() > 0) {
                if (bg == 2 && pc_battle_wide_stats_open()) {
                    int by = pc_battle_wide_side();
                    memmove(l.bg[2] + SIDE + by - side, l.bg[2] + SIDE - side, (size_t)(W + 2 * side - by) * sizeof(u16));
                } else if (bg >= 2) {
                    battle_bg(e, bg, line, l.bg[bg] + SIDE, side);
                    if (bg == 3 && s_world_on) {
                        for (int x = 0; x < ALL_W; x++) l.bg[3][x] = OPAQUE;
                    }
                } else if (r3d_side_layers() & PC_BATTLE_BOX) {
                    battle_box(e, line, l.bg[bg] + SIDE, pc_battle_wide_side());
                }
            }
        } else {
            draw_affine_bg(e, dispcnt, bg, kind, line, l.bg[bg] + SIDE, side_of(e, bg) ? -side : 0, side_of(e, bg) ? W + side : W);
        }
        if (side > 0 && bg == 1 && (r3d_side_layers() & (PC_BATTLE_BOX | PC_BATTLE_WIDE)) == PC_BATTLE_BOX) {   /* a trade */
            battle_box(e, line, l.bg[bg] + SIDE, side - 2);
        }
        if (side > 0 && bg == 2 && (r3d_side_layers() & PC_WIDE_SKY) && r16(e->reg + 0x20) == 0x100) {
            u16 *at = l.bg[2] + SIDE;
            for (int x = 1; x <= side; x++) {
                at[-x] = at[0], at[W - 1 + x] = at[W - 1];
            }
        }
        if (side > 0 && bg == 3 && kind == 1 && (r3d_side_layers() & PC_WIDE_LARGER)) {
            const int wide = W + 2 * (side - 2);
            u16 small[W];
            draw_text_bg(e, dispcnt, bg, H / 2 + ((2 * line + 1 - H) * W - (2 * line < H ? 2 * wide - 1 : 0)) / (2 * wide), small, 0, W);
            for (int x = -side; x < W + side; x++) {
                int from = ((2 * (x + side - 2) + 1) * W) / (2 * wide);
                l.bg[3][SIDE + x] = small[from < 0 ? 0 : from >= W ? W - 1 : from];
            }
        }
    }
    if (dispcnt & (1u << 12)) {
        draw_objs(e, dispcnt, line, &l, side_of(e, 4) ? side : 0);
    }
    compose_line(e, dispcnt, line, &l, bg_on, out, NULL, 0, W);
    if (s_wide_on) {
        compose_line(e, dispcnt, line, &l, bg_on, s_wide_lines[e->id][line] + SIDE, NULL, -SIDE, W + SIDE);
        s_wide_line_done = TRUE;
        s_wide_on = FALSE;
    } else if (side > 0) {
        compose_line(e, dispcnt, line, &l, bg_on, s_side_line[line] + SIDE, NULL, -side, 0);
        compose_line(e, dispcnt, line, &l, bg_on, s_side_line[line] + SIDE, NULL, W, W + side);
    }
    if (l.bg0_is_3d && s_split) {
        int hofs = r16(e->reg + 0x10) & 0x1FF;
        s_layers.hofs[line] = (float)(hofs >= 256 ? hofs - 512 : hofs);
        for (int x = -side; x < W + side; x++) l.bg[0][SIDE + x] = OPAQUE;
        compose_line(e, dispcnt, line, &l, bg_on, NULL, s_layers.over[line], -side, W + side);
        s_line_split = TRUE;
        if (s_world_on) {
            world_line(e, dispcnt, line, &l, bg_on, side);
        }
    }
}

void pc_ppu_render_frame(void) {
    HDma dma[4];
    hdma_begin(dma);
    {
        u32 dispcnt_a = r32(0x04000000);
        BOOL has_3d = (dispcnt_a & 8) && (dispcnt_a & 0x100);
        capture_begin();
        pc_g3_flush();
        s_split = has_3d && !s_cap.on && r3d_on() && pc_gpu3d_submit(&s_layers);
        if (has_3d && !s_split) {
            pc_gpu3d_render();
        }
        if (!s_split) {
            r3d_cancel();
        }
    }
    for (int i = 0; i < 2; i++) {
        engine_setup(&s_eng[i], i);
        pc_vram_bg_ext_palettes(i, s_eng[i].bg_ext);
        pc_vram_obj_ext_palettes(i, s_eng[i].obj_ext);
        affine_reload(&s_eng[i], TRUE);
    }
    s_world_on = FALSE;
    if (s_split && pc_battle_wide_side() > 0) {
        const u32 dispcnt = r32(0x04000000);
        if ((dispcnt >> 11 & 1) && pc_battle_wide_is_place()) {
            u16 now[112];
            memcpy(now, s_eng[0].bg_pal, sizeof now);
            pc_battle_world_colours_now(now);
            s_world_on = pc_battle_world_behind();
        }
        battle_begin(&s_eng[0], dispcnt);
    }
    s_layers.has_world = s_world_on;
    for (int line = 0; line < H; line++) {
        pc_hw_set_vcount((u16)line);
        for (int i = 0; i < 2; i++) {
            affine_reload(&s_eng[i], FALSE);
            s_line_split = FALSE;
            s_wide_line_done = FALSE;
            render_line(&s_eng[i], line, s_lines[i][line]);
            if (s_ask_wide && !s_wide_line_done) {   /* one colour, or a picture that is not made of layers */
                u16 *to = s_wide_lines[i][line];
                for (int x = 0; x < ALL_W; x++) {
                    to[x] = s_lines[i][line][x < SIDE ? 0 : x >= W + SIDE ? W - 1 : x - SIDE];
                }
            }
            if (i == 0 && s_split) {
                /* below, the game leaves the background out: a text box hides it there */
                int last = r3d_side_last();
                for (int x = -SIDE; x < W + SIDE; x++) {
                    if (last > 0 && line > last && (x < 0 || x >= W)) {
                        s_layers.rest[line][SIDE + x] = s_layers.rest[last][SIDE + x];
                        s_layers.over[line][SIDE + x] = s_layers.over[last][SIDE + x];
                        continue;
                    }
                    u16 *lines = s_lines[0][line];
                    BOOL inside = x >= 0 && x < W;
                    int beside = x < 0 ? 0 : W - 1;
                    if (!s_line_split && pc_wide_sprites_side() > 0 && (x < 2 || x >= W - 2)) {
                        /* on the way into a battle, a picture of the screen: it goes on mirrored, but for
                         * the two columns at each edge, that have dark ones */
                        inside = FALSE;
                        beside = x < 2 ? 3 - x : 2 * W - 5 - x;
                    }
                    u32 c = rgb8(inside ? lines[x] : s_line_split ? s_side_line[line][SIDE + x] : lines[beside], 16);
                    if (s_line_split) {
                        s_layers.rest[line][SIDE + x] |= c;
                    } else {
                        s_layers.rest[line][SIDE + x] = s_layers.over[line][SIDE + x] = c;
                    }
                }
            }
            affine_advance(&s_eng[i]);
        }
        /* H-Blank after the line: DMA, then the interrupt if enabled. */
        hdma_step(dma);
        if (r16(0x04000004) & 0x10) {
            pc_nitro_os_dispatch_irq(OS_IE_H_BLANK);
        }
    }

    capture_end();

    /* Master brightness, then engine A goes to the top screen when
     * POWCNT1 bit 15 is set, otherwise to the bottom one. */
    BOOL a_on_top = (r16(0x04000304) >> 15) & 1;
    if (s_split) {
        u16 mb = r16(s_eng[0].reg + 0x6C);
        int by = mb & 31;
        s_layers.bright = (mb >> 14) % 3;
        s_layers.bright_by = (float)(by > 16 ? 16 : by) / 16.0f;
        s_layers.screen = a_on_top ? 0 : 1;
    }
    for (int i = 0; i < 2; i++) {
        u16 mb = r16(s_eng[i].reg + 0x6C);
        uint32_t *fb = pc_gfx_framebuffer((i == 0) == a_on_top ? PC_SCREEN_TOP : PC_SCREEN_BOTTOM);
        for (int line = 0; line < H; line++) {
            for (int x = 0; x < W; x++) {
                fb[line * W + x] = to_rgba(master_bright(s_lines[i][line][x], mb));
            }
            for (int x = 0; s_ask_wide && x < ALL_W; x++) {
                s_wide_picture[(i == 0) == a_on_top ? 0 : 1][line][x] = to_rgba(master_bright(s_wide_lines[i][line][x], mb));
            }
        }
    }
    s_wide_known = s_ask_wide > 0;
    s_ask_wide -= s_ask_wide > 0;
    s_left_out_for -= s_left_out_for > 0;
}

void pc_ppu_ask_wide(const u8 a[4], const u8 b[4]) {
    memcpy(s_wide_bg[0], a, 4);
    memcpy(s_wide_bg[1], b, 4);
    s_ask_wide = 8;
}

void pc_ppu_leave_out(unsigned bgs) {
    s_left_out = bgs;
    s_left_out_for = 8;
}

const u32 *pc_ppu_wide(int screen) {
    return s_wide_known ? s_wide_picture[screen][0] : NULL;
}

void pc_ppu_background(int engine, int bg, u32 *out, int *alpha) {
    static u16 line[W];
    const Engine *e = &s_eng[engine];
    const u32 dispcnt = r32(e->reg);
    const u16 mb = r16(e->reg + 0x6C), blend = r16(e->reg + 0x50);
    const BOOL there = dispcnt >> (8 + bg) & 1;
    *alpha = !there ? 0 : (blend >> 6 & 3) == 1 && (blend >> bg & 1) ? r16(e->reg + 0x52) & 31 : 16;
    *alpha = *alpha > 16 ? 16 : *alpha;
    for (int y = 0; y < H; y++) {
        if (there) {
            draw_text_bg(e, dispcnt, bg, y, line, 0, W);
        }
        for (int x = 0; x < W; x++) {
            out[y * W + x] = there && (line[x] & OPAQUE) ? to_rgba(master_bright(line[x] & 0x7FFF, mb)) : 0;
        }
    }
}
