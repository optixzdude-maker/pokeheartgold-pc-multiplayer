/* battle_world.c - see battle_world.h. */
#include "battle_world.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "battle_wide.h"
#include "platform_pc.h"

/* The camera of a battle. The feet of both sides are where the game draws them on
 * its 256 x 192 pixels: from this follows where they are on the ground. */
#define SLOPE     0.300f      /* tan of half the angle of what one sees */
#define DOWN      0.235f      /* the angle at which it looks down, radians */
#define ABOVE     29.0f       /* how high it is over the ground; a tile is 16 */
#define TURNED    0.10f       /* it looks a little to the east */
#define FOE_X     190
#define FOE_Y     89
#define OWN_X     72
#define OWN_Y     150

#define GO        22.0f       /* the camera of a triple battle: to the side for the next own Pokemon */
#define LOOK      0.17f       /* and turned for the next enemy */

#define FLY_IN    54          /* frames */
#define FLY_OUT   40

enum { OFF, IN, WAIT, BEHIND, OUT };

typedef struct {
    float   world[4][3];
    float   upright[4][3];    /* people and trees do not lean back when one stands before them */
    uint8_t leans, person, n;
} Kept;

typedef struct {
    float target[3], turn, down, far, slope;   /* far: how far away it is from the target */
} Camera;

static bool     s_wanted = true;
static int      s_phase;
static int      s_step, s_waited;
static bool     s_plain, s_seen_plain;     /* the colours of the background were those of the place once */
static R3dPoly *s_polys;
static Kept    *s_kept;
static uint16_t *s_order;
static int      s_count, s_room;
static R3dFrame s_frame;
static Camera   s_field, s_battle;
static float    s_ground, s_player[3];
static float    s_foe[3], s_own[3];
static uint16_t s_colours[112];
static bool     s_colours_known;
static float    s_by[3] = { 1, 1, 1 }, s_plus[3];

/* ------------------------------------------------------------- small things */

static float dot(const float *a, const float *b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static float mixed(float a, float b, float t) {
    return a + (b - a) * t;
}

static float smooth(float t) {
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return t * t * (3 - 2 * t);
}

/* right, up and back of a camera, as the rows of the game's matrices have them. */
static void axes(const Camera *c, float out[3][3]) {
    const float st = sinf(c->turn), ct = cosf(c->turn), sd = sinf(c->down), cd = cosf(c->down);
    const float back[3] = { -st * cd, sd, ct * cd }, right[3] = { ct, 0, st }, up[3] = { st * sd, cd, -ct * sd };
    memcpy(out[0], right, sizeof right);
    memcpy(out[1], up, sizeof up);
    memcpy(out[2], back, sizeof back);
}

/* Where on flat ground is what is seen at that pixel of the DS? From below the camera. */
static void on_ground(const Camera *c, float x, float y, float *out) {
    float a[3][3];
    axes(c, a);
    float ray[3];
    for (int i = 0; i < 3; i++) {
        ray[i] = -a[2][i] + a[0][i] * (x - 128) / 96 * SLOPE + a[1][i] * (96 - y) / 96 * SLOPE;
    }
    const float far = ABOVE / -ray[1];
    out[0] = ray[0] * far;
    out[1] = 0;
    out[2] = ray[2] * far;
}

/* ------------------------------------------------------------ what is kept */

static bool see_through(const R3dPoly *p) {
    const int alpha = p->attr >> 16 & 31, format = p->tex >> 26 & 7;
    return (alpha > 0 && alpha < 31) || format == 1 || format == 6;
}

/* A picture of four corners that leans back from its foot: the trees of the maps,
 * and all people. Upright, it is as high as it is long. */
static bool stand(const R3dPoly *p, Kept *k, float empty) {
    if (p->n != 4 || (p->tex >> 26 & 7) == 0 || (p->kind == R3D_MAP && !(p->tex >> 29 & 1))) {
        return false;
    }
    int a = 0;
    for (int i = 1; i < 4; i++) {
        if (k->world[i][1] + k->world[(i + 1) & 3][1] < k->world[a][1] + k->world[(a + 1) & 3][1] - 0.01f) a = i;
    }
    const float *f0 = k->world[a], *f1 = k->world[(a + 1) & 3], *t1 = k->world[(a + 2) & 3], *t0 = k->world[(a + 3) & 3];
    const float rise = t0[1] - f0[1], back = f0[2] - t0[2];
    if (fabsf(f0[1] - f1[1]) > 0.2f || fabsf(t0[1] - t1[1]) > 0.2f || fabsf(f0[2] - f1[2]) > 0.2f || fabsf(t0[2] - t1[2]) > 0.2f
        || rise < 6 || back < rise * 0.3f || back > rise * 2.5f) {
        return false;
    }
    const float tall = hypotf(rise, back);
    memcpy(k->upright, k->world, sizeof k->upright);
    empty = empty > 0.5f ? 0 : empty;
    for (int i = 0; i < 4; i++) {       /* what is empty below its foot goes into the ground */
        float *t = k->upright[(a + i) & 3];
        t[1] = f0[1] + (i < 2 ? 0 : tall) - tall * empty + 0.5f;
        t[2] = f0[2] - back * empty;
    }
    return true;
}

/* A map of the ground around the player, seen from above. */
#define CELL   8.0f
#define CELLS  96
static float s_floor[CELLS][CELLS], s_high[CELLS][CELLS];
static uint8_t s_what[CELLS][CELLS];     /* 1 water, 2 tall grass */
#define NOTHING -1e9f

static void onto_map(const float (*v)[3], int n, bool standing, int what) {
    float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f }, e1[3], e2[3], nrm[3], most = -1e9f;
    const float x0 = s_player[0] - CELL * CELLS / 2, z0 = s_player[2] - CELL * CELLS / 2;
    for (int i = 0; i < n; i++) {
        lo[0] = fminf(lo[0], v[i][0]), hi[0] = fmaxf(hi[0], v[i][0]);
        lo[1] = fminf(lo[1], v[i][2]), hi[1] = fmaxf(hi[1], v[i][2]);
        most = fmaxf(most, v[i][1]);
    }
    for (int i = 0; i < 3; i++) {
        e1[i] = v[1][i] - v[0][i];
        e2[i] = v[2][i] - v[0][i];
    }
    nrm[0] = e1[1] * e2[2] - e1[2] * e2[1], nrm[1] = e1[2] * e2[0] - e1[0] * e2[2], nrm[2] = e1[0] * e2[1] - e1[1] * e2[0];
    const float size = sqrtf(dot(nrm, nrm));
    const bool flat = !standing && size > 0 && fabsf(nrm[1]) > size * 0.7f;
    const int cx0 = (int)floorf((lo[0] - x0) / CELL), cx1 = (int)floorf((hi[0] - x0) / CELL);
    const int cz0 = (int)floorf((lo[1] - z0) / CELL), cz1 = (int)floorf((hi[1] - z0) / CELL);
    for (int z = cz0 < 0 ? 0 : cz0; z <= cz1 && z < CELLS; z++) {
        for (int x = cx0 < 0 ? 0 : cx0; x <= cx1 && x < CELLS; x++) {
            const float at[2] = { x0 + ((float)x + 0.5f) * CELL, z0 + ((float)z + 0.5f) * CELL };
            if (!flat) {
                s_high[z][x] = fmaxf(s_high[z][x], most);
                continue;
            }
            bool all = true, none = true;
            for (int i = 0; i < n; i++) {
                const float *a = v[i], *b = v[(i + 1) % n];
                const float side = (b[0] - a[0]) * (at[1] - a[2]) - (b[2] - a[2]) * (at[0] - a[0]);
                all = all && side >= 0, none = none && side <= 0;
            }
            if (!all && !none) {
                continue;
            }
            const float y = v[0][1] - (nrm[0] * (at[0] - v[0][0]) + nrm[2] * (at[1] - v[0][2])) / nrm[1];
            if (y > s_ground + 14) {
                s_high[z][x] = fmaxf(s_high[z][x], y);
            } else if (fabsf(y - s_ground) < fabsf(s_floor[z][x] - s_ground)) {
                s_floor[z][x] = y;
                s_what[z][x] = (uint8_t)what;
            }
        }
    }
}

/* How bad it is to battle there: `from` is the place below the camera. */
static float how_bad(const float *from) {
    const float x0 = s_player[0] - CELL * CELLS / 2, z0 = s_player[2] - CELL * CELLS / 2;
    float bad = 0, a[3][3];
    axes(&s_battle, a);
    const int here = s_what[CELLS / 2][CELLS / 2];
    const float ahead[2] = { a[0][2], -a[0][0] };   /* along the ground, x and z */
    const float to_own = s_own[0] * ahead[0] + s_own[2] * ahead[1], to_foe = s_foe[0] * ahead[0] + s_foe[2] * ahead[1];
    for (float d = to_own - 24; d < to_foe + 70; d += CELL) {
        const float half = d * SLOPE * 1.3f;
        for (float s = -half; s <= half; s += CELL) {
            const float x = from[0] + ahead[0] * d - ahead[1] * s, z = from[2] + ahead[1] * d + ahead[0] * s;
            const int cx = (int)floorf((x - x0) / CELL), cz = (int)floorf((z - z0) / CELL);
            const bool before = d < to_foe + 12;
            if (cx < 0 || cz < 0 || cx >= CELLS || cz >= CELLS || s_floor[cz][cx] == NOTHING) {
                bad += before ? 3 : 1;
                continue;
            }
            bad += d < to_foe + 28 && s_high[cz][cx] > s_ground + 6 ? (fabsf(s) < half * 0.6f ? 1.5f : 0.5f) : 0;   /* nor is a house cut in two */
            bad += before && s_what[cz][cx] != here ? (s_what[cz][cx] == 1 || here == 1 ? 1 : 0.9f) : 0;
            bad += before && fabsf(s_floor[cz][cx] - s_ground) > 3 ? 1 : 0;
        }
    }
    return bad;
}

static void find_place(void) {
    for (int z = 0; z < CELLS; z++) {
        for (int x = 0; x < CELLS; x++) s_floor[z][x] = s_high[z][x] = NOTHING;
    }
    for (int i = 0; i < s_count; i++) {
        if (s_polys[i].kind == R3D_MAP && !(s_polys[i].attr & R3D_BAKED)) {
            onto_map((const float (*)[3])(s_kept[i].leans ? s_kept[i].upright : s_kept[i].world), s_polys[i].n, s_kept[i].leans, s_polys[i].attr & R3D_WATER ? 1 : s_polys[i].attr & R3D_GRASS ? 2 : 0);
        }
    }
    s_battle = (Camera){ .turn = TURNED, .down = DOWN, .slope = SLOPE };
    on_ground(&s_battle, FOE_X, FOE_Y, s_foe);
    on_ground(&s_battle, OWN_X, OWN_Y, s_own);
    /* the player is about where the own Pokemon will be, if there is room */
    float best = 1e9f, from[3] = { 0, 0, 0 };
    for (int z = -10; z <= 10; z++) {
        for (int x = -11; x <= 11; x++) {
            const float at[3] = { s_player[0] - s_own[0] * 0.7f - s_foe[0] * 0.3f + (float)x * 8, 0,
                                  s_player[2] - s_own[2] * 0.7f - s_foe[2] * 0.3f + (float)z * 8 };
            const float bad = how_bad(at) + hypotf((float)x, (float)z) * 0.6f;
            if (bad < best) {
                best = bad;
                memcpy(from, at, sizeof from);
            }
        }
    }
    for (int i = 0; i < 3; i += 2) {
        s_foe[i] += from[i];
        s_own[i] += from[i];
    }
    s_foe[1] = s_own[1] = s_ground;
    /* it looks at what is between them */
    const float down = tanf(DOWN);
    s_battle.far = ABOVE / sinf(DOWN);
    s_battle.target[0] = from[0] + sinf(TURNED) * ABOVE / down;
    s_battle.target[1] = s_ground;
    s_battle.target[2] = from[2] - cosf(TURNED) * ABOVE / down;
}

/* Where tall grass is painted on the ground, it stands: rows of upright pictures. Each
 * shows what is painted there, so that it is the grass of the map, seen from the side;
 * only its upper edge is ours. */
#define TUFT_W    64
#define TUFT_H    16
#define TUFT_TEX  ((3u << 26) | (3u << 20) | (1u << 23) | (1u << 29) | 0xFFFFu)
#define TUFT_PAL  0x1FFFu
#define TUFT_HIGH 6             /* pixels, and units of the world */
#define PATCH     8.0f          /* the maps have grass in squares of so much */
#define PATCHES   72

static float chance(int a, int b) {
    uint32_t h = (uint32_t)a * 0x9E3779B1u ^ ((uint32_t)b + 0x7F4A7C15u) * 0x85EBCA6Bu;
    h = (h ^ h >> 15) * 0x2C1B3C6Du;
    return (float)((h ^ h >> 13) >> 8 & 0xFFFF) / 65536.0f;
}

/* The grass in the middle of a field of it is a picture without holes: false if this is
 * another one, of its edge. */
static bool tuft_picture(const R3dPoly *of) {
    static const uint8_t k_top[16] = { 3, 2, 2, 1, 0, 0, 1, 0, 0, 2, 1, 1, 0, 1, 2, 2 };
    static uint32_t out[TUFT_H][TUFT_W];
    const int w = 8 << (of->tex >> 20 & 7), h = 8 << (of->tex >> 23 & 7);
    uint32_t *px = r3d_kept_pixels(of->tex, of->pltt);
    bool whole = px != NULL;
    for (int i = 0; i < w * h && whole; i++) whole = px[i] >> 24 > 200;
    if (whole) {
        memset(out, 0, sizeof out);
        for (int x = 0; x < TUFT_W; x++) {
            const int top = k_top[(x + (x >> 4) * 5) & 15];
            for (int y = top; y < TUFT_H; y++) out[y][x] = px[y % h * w + x % w];
        }
        r3d_keep_picture(TUFT_TEX, TUFT_PAL, out[0]);
    }
    free(px);
    return whole;
}

static void add_tufts(void) {
    static short s_patch[PATCHES][PATCHES];     /* 1 + the polygon that is painted there */
    const int first = s_count;
    const float x0 = floorf(s_battle.target[0] / PATCH - PATCHES / 2) * PATCH, z0 = floorf((s_own[2] + 30) / PATCH - PATCHES + 1) * PATCH;
    bool pictured = false;
    float shift[2] = { 0, 0 };                  /* where the squares begin */
    memset(s_patch, 0, sizeof s_patch);
    for (int i = 0; i < first; i++) {
        const Kept *k = &s_kept[i];
        if (!(s_polys[i].attr & R3D_GRASS) || s_polys[i].kind != R3D_MAP) continue;
        float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f };
        bool flat = true;
        for (int v = 0; v < k->n; v++) {
            lo[0] = fminf(lo[0], k->world[v][0]), hi[0] = fmaxf(hi[0], k->world[v][0]);
            lo[1] = fminf(lo[1], k->world[v][2]), hi[1] = fmaxf(hi[1], k->world[v][2]);
            flat = flat && fabsf(k->world[v][1] - k->world[0][1]) < 0.5f;
        }
        if (!flat || i > 32000) continue;
        pictured = pictured || tuft_picture(&s_polys[i]);
        shift[0] = lo[0] - floorf(lo[0] / PATCH + 0.01f) * PATCH, shift[1] = lo[1] - floorf(lo[1] / PATCH + 0.01f) * PATCH;
        for (int z = (int)floorf((lo[1] - z0) / PATCH + 0.4f); z < (int)floorf((hi[1] - z0) / PATCH + 0.6f); z++) {
            for (int x = (int)floorf((lo[0] - x0) / PATCH + 0.4f); x < (int)floorf((hi[0] - x0) / PATCH + 0.6f); x++) {
                if (x >= 0 && z >= 0 && x < PATCHES && z < PATCHES) s_patch[z][x] = (short)(i + 1);
            }
        }
    }
    for (int z = 0; z < PATCHES && pictured; z++) {
        for (int x = 0; x < PATCHES; x++) {
            if (s_patch[z][x] == 0) continue;
            int n = 1;                          /* so many in one picture */
            while (n < 4 && x + n < PATCHES && s_patch[z][x + n] != 0) n++;
            if (s_count >= s_room - 1) return;
            const int from = s_patch[z][x] - 1, row = z + (int)(z0 / PATCH);
            R3dPoly *p = &s_polys[s_count];
            Kept *t = &s_kept[s_count];
            const float left = x0 + (float)x * PATCH + shift[0], at = z0 + ((float)z + 0.75f + 0.25f * chance(row, x)) * PATCH + shift[1];
            const float y = s_kept[from].world[0][1], high = TUFT_HIGH - 1 + 2 * chance(x, row);
            const float u = (float)((int)(left / PATCH) & 1) * 8 + (row & 1 ? 21 : 0);
            memset(t, 0, sizeof *t);
            *p = s_polys[from];
            p->attr = (p->attr & ~(R3D_GRASS | 0x3F0000C0u | 31u << 16)) | R3D_TUFT | 31u << 16 | 0xC0;
            p->tex = TUFT_TEX;
            p->pltt = TUFT_PAL;
            p->n = t->n = 4;
            t->leans = 1;
            for (int v = 0; v < 4; v++) {
                const bool right = v == 1 || v == 2, up = v >= 2;
                p->v[v] = s_polys[from].v[0];
                p->v[v].uv[0] = u + (right ? (float)n * PATCH : 0);
                p->v[v].uv[1] = up ? 0 : high + 0.5f;
                t->upright[v][0] = t->world[v][0] = left + (right ? (float)n * PATCH : 0);
                t->upright[v][2] = t->world[v][2] = at;
                t->world[v][1] = y - 1;                       /* they grow while the camera comes down */
                t->upright[v][1] = up ? y + high : y - 0.5f;
            }
            s_count++;
            x += n - 1;
        }
    }
}

static void let_go(void) {
    r3d_forget_kept();
    s_phase = OFF;
    s_count = 0;
}

void pc_battle_world_begin(bool plain) {
    const R3dFrame *f = r3d_shown();
    if ((s_phase == IN || s_phase == WAIT) && s_step > 0 && s_step < 10) {
        return;
    }
    if (!s_wanted || pc_gfx_layout() != PC_LAYOUT_ONE || f == NULL || f->scene.field <= 0 || f->count == 0) {
        let_go();
        return;
    }
    let_go();
    if (f->count + 4096 > s_room) {
        s_room = f->count + 6144;
        s_polys = realloc(s_polys, sizeof *s_polys * (size_t)s_room);
        s_kept = realloc(s_kept, sizeof *s_kept * (size_t)s_room);
        s_order = realloc(s_order, sizeof *s_order * (size_t)s_room);
        if (s_polys == NULL || s_kept == NULL || s_order == NULL) {
            pc_fatal("out of memory (battle)");
        }
    }
    const R3dScene *scene = &f->scene;
    s_frame = *f;
    memcpy(s_player, scene->target, sizeof s_player);
    s_ground = s_player[1];
    /* the camera of the overworld, in our words */
    const float back[3] = { scene->view[0][2], scene->view[1][2], scene->view[2][2] };
    float eye[3];
    for (int i = 0; i < 3; i++) {
        eye[i] = -dot(scene->view[3], scene->view[i]);
    }
    s_field.down = asinf(fmaxf(-1, fminf(1, back[1])));
    s_field.turn = atan2f(-back[0], back[2]);
    s_field.slope = scene->proj[1][1] > 0.01f ? 1 / scene->proj[1][1] : 0.2f;
    const float d[3] = { eye[0] - s_player[0], eye[1] - s_player[1], eye[2] - s_player[2] };
    s_field.far = fmaxf(dot(d, back), 10);
    for (int i = 0; i < 3; i++) {
        s_field.target[i] = eye[i] - back[i] * s_field.far;
    }
    int n = 0;
    for (int i = 0; i < f->count; i++) {
        const R3dPoly *p = &f->polys[i];
        if (p->kind == R3D_OTHER || p->kind == R3D_BLOB || (p->attr >> 4 & 3) == 3) {
            continue;
        }
        Kept *k = &s_kept[n];
        memset(k, 0, sizeof *k);
        for (int v = 0; v < p->n; v++) {
            const float at[3] = { p->v[v].pos[0] - scene->view[3][0], p->v[v].pos[1] - scene->view[3][1], p->v[v].pos[2] - scene->view[3][2] };
            for (int c = 0; c < 3; c++) k->world[v][c] = dot(at, scene->view[c]);
        }
        k->person = p->kind == R3D_SPRITE || p->kind == R3D_EFFECT;
        k->n = p->n;
        const float empty = r3d_keep_texture(p->tex, p->pltt);
        k->leans = (p->kind == R3D_SPRITE || p->kind == R3D_EFFECT || p->kind == R3D_MAP) && stand(p, k, empty);
        s_polys[n] = *p;
        n++;
    }
    s_count = n;
    find_place();
    add_tufts();
    s_frame.polys = s_polys;
    s_frame.order = s_order;
    s_frame.wbuffer = false;
    s_frame.disp3dcnt &= ~(1u << 7);     /* no fog */
    s_frame.clear_color = 0;
    s_frame.clear_depth = 1;
    s_frame.count = s_count;
    int at = 0;
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < s_count; i++) {
            if (see_through(&s_polys[i]) == (pass == 1)) s_order[at++] = (uint16_t)i;
        }
        if (pass == 0) s_frame.opaque = at;
    }
    s_frame.visible = at;
    s_plain = plain;
    s_seen_plain = false;
    s_colours_known = false;
    for (int i = 0; i < 3; i++) {
        s_by[i] = 1;
        s_plus[i] = 0;
    }
    s_step = s_waited = 0;
    s_phase = plain ? IN : WAIT;
}

void pc_battle_world_end(void) {
    if (s_phase == BEHIND || s_phase == WAIT) {
        s_phase = OUT;
        s_step = s_waited = 0;
    }
}

void pc_battle_world_frame(bool field, bool elsewhere) {
    if (s_phase == OFF) {
        return;
    }
    if (elsewhere) {
        let_go();
        return;
    }
    s_step++;
    if (s_phase == IN && s_step >= FLY_IN) {
        s_phase = WAIT;
    }
    /* the game may have thought better of it, or takes too long */
    if ((s_phase == WAIT && ++s_waited > 1200) || (s_phase == OUT && ((field && s_step >= FLY_OUT) || ++s_waited > 420))) {
        let_go();
    }
}

bool pc_battle_world_alone(void) {
    return s_phase == IN || s_phase == OUT || (s_phase == WAIT && s_plain);
}

bool pc_battle_world_behind(void) {
    return s_phase == BEHIND;
}

void pc_battle_world_set(bool wanted) {
    s_wanted = wanted;
}

bool pc_battle_world_wanted(void) {
    return s_wanted;
}

/* ----------------------------------------------------------- the light of moves */

void pc_battle_world_colours(const uint16_t *plain) {
    memcpy(s_colours, plain, sizeof s_colours);
    s_colours_known = true;
}

/* Each colour goes a part of the way to the same one: a line through all of them. */
void pc_battle_world_colours_now(const uint16_t *now) {
    if (s_phase == WAIT) {
        s_phase = BEHIND;
    }
    if (!s_colours_known) {
        return;
    }
    for (int c = 0; c < 3; c++) {
        float sx = 0, sy = 0, sxx = 0, sxy = 0;
        const float n = 111;
        for (int i = 1; i < 112; i++) {
            const float x = (float)(s_colours[i] >> 5 * c & 31), y = (float)(now[i] >> 5 * c & 31);
            sx += x, sy += y, sxx += x * x, sxy += x * y;
        }
        const float wide = n * sxx - sx * sx, slope = wide > 1 ? (n * sxy - sx * sy) / wide : sy >= sx ? 1 : sy / fmaxf(sx, 1);
        s_by[c] = fmaxf(0, fminf(slope, 1.5f));
        s_plus[c] = (sy - s_by[c] * sx) / n / 31;
        if (fabsf(s_by[c] - 1) < 0.04f && fabsf(s_plus[c]) < 0.03f) {
            s_by[c] = 1, s_plus[c] = 0;
        }
    }
    if (!s_seen_plain) {      /* at first the game shows one colour: we are there already */
        s_seen_plain = s_by[0] > 0.97f && s_by[1] > 0.97f && s_by[2] > 0.97f;
        for (int c = 0; c < 3; c++) {
            s_by[c] = 1;
            s_plus[c] = 0;
        }
    }
}

/* --------------------------------------------------------------- the picture */

const R3dFrame *pc_battle_world_scene(BattleWorldView *view) {
    if (s_phase == OFF || s_count == 0) {
        return NULL;
    }
    memset(view, 0, sizeof *view);
    float t = 1;
    if (s_phase == IN) {
        t = smooth((float)s_step / FLY_IN);
    } else if (s_phase == OUT) {
        t = 1 - smooth((float)s_step / FLY_OUT);
    }
    Camera c;
    for (int i = 0; i < 3; i++) {
        c.target[i] = mixed(s_field.target[i], s_battle.target[i], t);
    }
    c.turn = mixed(s_field.turn, s_battle.turn, t);
    c.down = mixed(s_field.down, s_battle.down, t);
    c.slope = mixed(s_field.slope, s_battle.slope, t);
    c.far = expf(mixed(logf(s_field.far), logf(s_battle.far), t));
    float a[3][3], eye[3];
    axes(&c, a);
    const float own = pc_battle_wide_camera()->own, foe = pc_battle_wide_camera()->foe;
    view->triple = pc_battle_wide_camera()->triple;
    if (own != 0 || foe != 0) {      /* the camera of a triple battle goes around the enemies to another own one */
        const float to_side = GO * own * t;
        for (int i = 0; i < 3; i++) c.target[i] += a[2][i] * c.far + a[0][i] * to_side;
        c.turn += (LOOK * foe - GO * own / 110) * t;
        axes(&c, a);
        for (int i = 0; i < 3; i++) c.target[i] -= a[2][i] * c.far;
    }
    R3dScene *scene = &s_frame.scene;
    for (int i = 0; i < 3; i++) {
        eye[i] = c.target[i] + a[2][i] * c.far;
    }
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < 3; i++) scene->view[i][j] = a[j][i];
        scene->view[3][j] = -dot(eye, a[j]);
    }
    const float near = 6, far = 6000;
    memset(scene->proj, 0, sizeof scene->proj);
    scene->proj[0][0] = 1 / (c.slope * 4 / 3);
    scene->proj[1][1] = 1 / c.slope;
    scene->proj[2][2] = -(far + near) / (far - near);
    scene->proj[2][3] = -1;
    scene->proj[3][2] = -2 * far * near / (far - near);
    memcpy(scene->target, c.target, sizeof scene->target);
    scene->extent = mixed(260, 330, t);

    if (view->triple && t == 1) {
        on_ground(&c, FOE_X, FOE_Y, s_foe);
        on_ground(&c, OWN_X, OWN_Y, s_own);
        s_foe[0] += eye[0], s_foe[2] += eye[2], s_own[0] += eye[0], s_own[2] += eye[2];
        s_foe[1] = s_own[1] = s_ground;
    }
    const float ahead[3] = { sinf(c.turn), 0, -cosf(c.turn) };
    const float to_foe = (s_foe[0] - eye[0]) * ahead[0] + (s_foe[2] - eye[2]) * ahead[2];
    for (int i = 0; i < s_count; i++) {
        const Kept *k = &s_kept[i];
        R3dPoly *p = &s_polys[i];
        const float lean = k->leans ? t : 0;
        p->n = k->n;
        for (int v = 0; v < p->n; v++) {
            float at[3];
            for (int j = 0; j < 3; j++) at[j] = k->leans ? mixed(k->world[v][j], k->upright[v][j], lean) : k->world[v][j];
            for (int j = 0; j < 3; j++) p->v[v].pos[j] = at[0] * scene->view[0][j] + at[1] * scene->view[1][j] + at[2] * scene->view[2][j] + scene->view[3][j];
            const float *e = p->v[v].pos;
            p->v[v].clip[0] = e[0] * scene->proj[0][0];
            p->v[v].clip[1] = e[1] * scene->proj[1][1];
            p->v[v].clip[2] = e[2] * scene->proj[2][2] + scene->proj[3][2];
            p->v[v].clip[3] = -e[2];
        }
        /* people who would stand among those who battle, or before them, are gone */
        if (k->person) {
            const float in_front = (k->world[0][0] - eye[0]) * ahead[0] + (k->world[0][2] - eye[2]) * ahead[2];
            const float from_player = hypotf(k->world[0][0] - s_player[0], k->world[0][2] - s_player[2]);
            p->n = t > 0.55f && (in_front < to_foe + 14 || from_player < (view->triple ? 70 : 34)) ? 0 : k->n;
        }
    }
    s_frame.serial++;
    memcpy(view->by, s_by, sizeof s_by);
    memcpy(view->plus, s_plus, sizeof s_plus);
    if (s_phase != BEHIND) {
        for (int i = 0; i < 3; i++) view->by[i] = 1, view->plus[i] = 0;
    }
    view->cut = t > 0.3f ? (to_foe + 10) * smooth((t - 0.3f) / 0.7f) : 0;
    view->cut_above = s_ground + 1.2f;
    view->haze = c.far * 1.6f;
    memcpy(view->feet[0], s_foe, sizeof s_foe);
    memcpy(view->feet[1], s_own, sizeof s_own);
    memcpy(view->ahead, ahead, sizeof ahead);
    for (int k = 0; k < 2; k++) {
        for (int i = 0; i < 3; i++) view->feet_far[k] += (view->feet[k][i] - eye[i]) * -a[2][i];
    }
    for (int i = 0; i < 4; i++) {       /* world to clip */
        const float w[4] = { i == 0, i == 1, i == 2, i == 3 };
        float e[4] = { 0, 0, 0, w[3] };
        for (int j = 0; j < 3; j++) e[j] = w[0] * scene->view[0][j] + w[1] * scene->view[1][j] + w[2] * scene->view[2][j] + w[3] * scene->view[3][j];
        view->to_clip[i * 4 + 0] = e[0] * scene->proj[0][0];
        view->to_clip[i * 4 + 1] = e[1] * scene->proj[1][1];
        view->to_clip[i * 4 + 2] = e[2] * scene->proj[2][2] + e[3] * scene->proj[3][2];
        view->to_clip[i * 4 + 3] = -e[2];
    }
    view->shadows = s_phase == BEHIND ? 1 : 0;
    view->flash = s_phase == IN && s_step < 20 ? 0.38f * fabsf(sinf((float)s_step * 3.14159f / 10)) : 0;
    return &s_frame;
}
