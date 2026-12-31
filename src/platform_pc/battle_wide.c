/* battle_wide.c - see battle_wide.h. */
#include "battle_wide.h"

#include <math.h>
#include <stddef.h>

#include "battle_world.h"
#include "render3d.h"

#define W       256
#define COLUMNS PC_WIDE_COLUMNS

/* The backgrounds. Those of the places where one battles are drawn 512 pixels
 * wide, as they slide in; those of the moves are of two kinds: patterns that
 * scroll, and pictures of 256 pixels (and up to 8 more, as they shake) made to
 * be seen from one place. Each says here how it goes on. */
enum {
    AS_IS,          /* the map repeats */
    PLACE,          /* 512 columns: the other half is the same one mirrored */
    MIRROR,         /* the same, but of a picture of 256 */
    REPEAT,         /* every `a` columns, from column `b` on */
    RAYS,           /* lines from the point (a, b): they go on, and get wider */
    SPIKES,         /* an explosion around it: its spikes go on and end */
    ROUND,          /* circles around it: what is as far from it on its other side */
    SLOPE,          /* stripes that go up by a / 256 for each column */
    ARC,            /* circles of radius a whose highest point is in the middle */
};

typedef struct {
    int     member;             /* its tile map: 1000 * the file + the member */
    uint8_t how, margin;        /* up to `margin` more columns at each side */
    short   rows, a, b;         /* so many rows are drawn */
    uint8_t blunt;              /* SPIKES: how fast they end, in 1 / 10 */
} Rule;

static const Rule k_rules[] = {
    /* evolution, hatching */
    { 115001, ARC, 0, 192, 553, 0, 0 },
    /* where one battles */
    { 7002, PLACE, 0, 160, 0, 0, 0 },
    /* lines of speed */
    { 7056, RAYS, 0, 192, 200, 65, 0 }, { 7057, RAYS, 0, 192, 60, 120, 0 }, { 7058, RAYS, 0, 192, 128, 72, 0 },
    { 7143, RAYS, 0, 192, 200, 65, 0 }, { 7144, RAYS, 0, 192, 200, 65, 0 },
    /* fire */
    { 7060, ROUND, 8, 152, 192, 62, 4 }, { 7061, ROUND, 8, 152, 72, 136, 4 }, { 7062, ROUND, 8, 152, 72, 62, 4 },
    { 7080, ROUND, 8, 192, 192, 62, 4 }, { 7081, ROUND, 8, 192, 72, 136, 4 }, { 7082, ROUND, 8, 192, 72, 62, 4 },
    { 7086, ROUND, 0, 192, 64, 144, 4 }, { 7087, ROUND, 0, 192, 192, 72, 4 }, { 7088, ROUND, 0, 192, 192, 144, 4 },
    { 7090, ROUND, 8, 152, 192, 62, 4 }, { 7091, ROUND, 8, 152, 72, 136, 4 }, { 7092, ROUND, 8, 152, 72, 62, 4 },
    /* fists and blows */
    { 7096, SPIKES, 0, 192, 190, 70, 0 }, { 7097, SPIKES, 0, 192, 64, 118, 0 },
    { 7107, SPIKES, 8, 152, 128, 76, 25 }, { 7110, RAYS, 0, 178, 128, 94, 0 },
    { 7115, SPIKES, 8, 192, 192, 72, 4 }, { 7116, SPIKES, 8, 192, 72, 136, 4 },
    { 7117, SPIKES, 8, 192, 72, 62, 4 }, { 7147, ROUND, 0, 160, 192, 70, 4 }, { 7148, ROUND, 0, 160, 80, 140, 4 },
    { 7149, ROUND, 0, 160, 72, 70, 4 },
    /* lights */
    { 7151, RAYS, 8, 152, 192, 62, 0 }, { 7152, RAYS, 8, 152, 72, 136, 0 }, { 7153, RAYS, 8, 152, 72, 62, 0 },
    { 7161, RAYS, 8, 152, 72, 136, 0 }, { 7162, RAYS, 8, 152, 192, 62, 0 }, { 7163, RAYS, 8, 152, 192, 136, 0 },
    /* clouds, haze, sparks, space */
    { 7074, MIRROR, 0, 144, 0, 0, 0 }, { 7076, MIRROR, 0, 144, 0, 0, 0 }, { 7095, MIRROR, 0, 256, 0, 0, 0 },
    { 7158, MIRROR, 0, 256, 0, 0, 0 }, { 7122, MIRROR, 0, 192, 0, 0, 0 },
    /* a crack in the ground, whirlpools */
    { 7077, ROUND, 8, 152, 190, 76, 4 }, { 7078, ROUND, 8, 152, 66, 76, 4 }, { 7101, ROUND, 8, 160, 80, 64, 4 },
    { 7103, ROUND, 8, 160, 176, 64, 4 },
    /* waves */
    { 7085, REPEAT, 0, 192, 32, 32, 0 }, { 7100, REPEAT, 0, 192, 32, 32, 0 },
    /* a beam, a dome */
    { 7120, SLOPE, 0, 152, -102, 0, 0 }, { 7112, ARC, 0, 144, 592, 0, 0 },
    /* only 256 wide, they scroll up or down */
    { 7073, REPEAT, 0, 256, 256, 0, 0 }, { 7114, REPEAT, 0, 256, 256, 0, 0 }, { 7124, REPEAT, 0, 256, 256, 0, 0 },
    { 7126, REPEAT, 0, 256, 256, 0, 0 }, { 7136, REPEAT, 0, 256, 256, 0, 0 }, { 7156, REPEAT, 0, 256, 256, 0, 0 },
    { 7160, REPEAT, 0, 256, 256, 0, 0 },
};

static const Rule *s_rule[4];                      /* of what was loaded last into each layer */
static uint8_t     s_made[2][256][2 * COLUMNS];    /* of layers 2 and 3 */
static bool        s_is_made[2];

/* What is being finished: its first and last column, how far from the middle each
 * colour is, on average, and for ROUND where the other side fits best. */
static const uint8_t *s_in;
static const Rule    *s_r;
static int            s_first, s_last;
static float          s_rank[256];
static int            s_near, s_twice, s_down;

static int clamp(int v, int lo, int hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

static uint8_t in(int x, int y) {
    x = clamp(x, s_first, s_last);
    y = clamp(y, 0, s_r->rows - 1);
    return s_in[y * 512 + (x & 511)];
}

static void find_ranks(void) {
    float sum[256] = { 0 };
    int   count[256] = { 0 };
    for (int y = 0; y < s_r->rows; y++) {
        for (int x = 0; x < W; x++) {
            uint8_t c = in(x, y);
            sum[c] += hypotf((float)(x - s_r->a), (float)(y - s_r->b));
            count[c]++;
        }
    }
    for (int c = 0; c < 256; c++) {
        s_rank[c] = count[c] > 0 ? sum[c] / (float)count[c] : 0;
    }
}

/* The edge that is near the middle goes on with the picture mirrored: where do
 * the two fit best? */
static void find_other_side(void) {
    const int edge = s_r->a < W / 2 ? s_first : s_last;
    float best = 1e9f;
    s_near = edge;
    for (int twice = 2 * s_r->a - 40; twice <= 2 * s_r->a + 40; twice++) {
        for (int down = -12; down <= 12; down++) {
            float bad = 0;
            for (int y = 0; y < s_r->rows; y++) {
                for (int i = 0; i < 3; i++) {
                    int x = edge + (edge == s_first ? i : -i);
                    bad += fabsf(s_rank[in(x, y)] - s_rank[in(twice - x, y + down)]);
                }
            }
            if (bad < best) {
                best = bad, s_twice = twice, s_down = down;
            }
        }
    }
}

/* Spikes of the colours that are further inside get thinner, until they end. */
static uint8_t spike(int x, int y, int edge) {
    float dy = (float)(y - s_r->b), near = (float)(edge - s_r->a) / (float)(x - s_r->a);
    float at = (float)s_r->b + dy * near, wide = hypotf((float)(x - s_r->a), dy) * (1 - near) * (float)s_r->blunt / 10;
    uint8_t best = in(edge, (int)lroundf(at));
    wide = wide < 1 ? 1 : wide;
    for (int i = (int)ceilf(at - wide); i <= (int)floorf(at + wide); i++) {
        if (i >= 0 && i < s_r->rows) {
            uint8_t c = in(edge, i);
            best = s_rank[c] > s_rank[best] ? c : best;
        }
    }
    return best;
}

static uint8_t make(int x, int y) {
    const Rule *r = s_r;
    const int   edge = x < 0 ? s_first : s_last, mirrored = x < 0 ? -1 - x : 2 * W - 1 - x;
    if (x >= s_first && x <= s_last) {
        return in(x, y);
    }
    switch (r->how) {
    case PLACE: {
        /* the two columns in the middle of a mirrored picture are the same: one would
         * see where it is by the dots of its shades, so each row is a little beside.
         * Not the ground under the Pokemon (from colour 0x70 on), which is in it. */
        int     off = 1 + (int)((unsigned)(y * 2654435761u) >> 30);
        uint8_t c = s_in[y * 512 + (x & 511)], beside = s_in[y * 512 + ((x < 0 ? x - off : x + off) & 511)];
        return c >= 0x70 || beside >= 0x70 ? c : beside;
    }
    case MIRROR:
        return s_in[y * 512 + mirrored];
    case REPEAT:
        return in(r->b + ((x - r->b) % r->a + r->a) % r->a, y);
    case RAYS:
        return in(edge, (int)lroundf((float)r->b + (float)((y - r->b) * (edge - r->a)) / (float)(x - r->a)));
    case ROUND:
        return edge == s_near ? in(s_twice - x, y + s_down) : spike(x, y, edge);
    case SPIKES:
        return spike(x, y, edge);
    case SLOPE:
        return in(edge, y - (x - edge) * r->a / 256);
    case ARC: {
        float half = W / 2.0f, now = fabsf((float)x + 0.5f - half), radius = (float)r->a;
        float drop = sqrtf(radius * radius - half * half) - sqrtf(radius * radius - now * now);
        return in(edge, y - (int)lroundf(y > r->rows * 3 / 4 ? -drop : drop));
    }
    default:
        return in(x, y);
    }
}

int pc_battle_wide_side(void) {
    const int side = (int)ceilf(r3d_side());
    return !(r3d_side_layers() & PC_BATTLE_WIDE) || !r3d_on() ? 0 : side > 1 ? side : 1;   /* 4:3: one that is not seen */
}

int pc_wide_sprites_side(void) {
    return r3d_side_layers() & (PC_BATTLE_WIDE | PC_WIDE_SPRITES) ? (int)ceilf(r3d_side()) : 0;
}

static int s_transition;

void pc_battle_wide_transition(void) {
    s_transition = 4;
}

bool pc_battle_wide_in_transition(void) {
    return s_transition > 0 && s_transition-- > 0;
}

/* ------------------------------------------------------------- sprites */

static int (*s_id_at)(uint32_t offset);
static bool s_stats;

void pc_battle_wide_set_chars(int (*id_at)(uint32_t offset)) {
    s_id_at = id_at;
}

int pc_battle_wide_dock(uint32_t chars, int y) {
    const int side = pc_battle_wide_side();
    switch (s_id_at != NULL ? s_id_at(chars) : -1) {   /* battle_hp_bar.c, party_gauge.c */
    case 0xBF: case 0xC8: case 0xCB: case 0xFD: case 0xB9:   /* the player's boxes, their arrow */
    case 1000 + 0xC8:                                        /* the third of a triple battle */
        return side;
    case 0xBC:                                               /* the opponent's: the DS does not show its first 6 pixels */
        return 6 - side;
    case 0xC2: case 0xC5: case 1000 + 0xC2:
        return -side;
    case 20013: case 20014:                                  /* the grounds under both sides */
        return pc_battle_world_behind() ? 2048 : 0;
    case 20415:                                              /* the balls of both parties */
        return y < 74 ? -side : side;
    case 20021: case 20022: case -1:                         /* above the stats: whose they are; the text has no id */
        return s_stats ? side : 0;
    default:
        return 0;
    }
}

/* --------------------------------------------------------- backgrounds */

void pc_battle_wide_map(int narc, int member, int layer) {
    if (layer != 2 && layer != 3) {
        return;
    }
    s_stats = false;
    s_rule[layer] = NULL;
    for (unsigned i = 0; narc > 0 && i < sizeof k_rules / sizeof k_rules[0]; i++) {
        if (k_rules[i].member == 1000 * narc + member) {
            s_rule[layer] = &k_rules[i];
        }
    }
    s_is_made[layer - 2] = false;
}

void pc_battle_wide_stats(bool open) {
    s_stats = open;
    s_rule[2] = NULL;
}

bool pc_battle_wide_stats_open(void) {
    return s_stats;
}

bool pc_battle_wide_is_place(void) {
    return s_rule[3] != NULL && s_rule[3]->how == PLACE;
}

static PcBattleCamera s_camera;

void pc_battle_wide_set_camera(const PcBattleCamera *camera) {
    s_camera = *camera;
}

const PcBattleCamera *pc_battle_wide_camera(void) {
    return &s_camera;
}

int pc_battle_wide_scroll(void) {
    return pc_battle_wide_is_place() ? s_camera.scroll : 0;
}

bool pc_battle_wide_wanted(int layer) {
    return (layer == 2 || layer == 3) && s_rule[layer] != NULL;
}

void pc_battle_wide_finish(int layer, const uint8_t *picture) {
    s_in = picture;
    s_r = s_rule[layer];
    s_first = 0, s_last = W - 1;
    for (int y = 0; y < s_r->rows && s_r->margin > 0; y++) {   /* some have it only at one side */
        s_first = picture[y * 512 + 512 - s_r->margin] != 0 ? -s_r->margin : s_first;
        s_last = picture[y * 512 + W + s_r->margin - 1] != 0 ? W + s_r->margin - 1 : s_last;
    }
    if (s_r->how == SPIKES || s_r->how == ROUND) {
        find_ranks();
    }
    if (s_r->how == ROUND) {
        find_other_side();
    }
    for (int y = 0; y < 256; y++) {
        uint8_t *to = s_made[layer - 2][y];
        int row = y < s_r->rows || s_r->how == PLACE ? y : s_r->rows - 1;
        for (int i = 0; i < COLUMNS; i++) {
            to[i] = make(i - COLUMNS, row);
            to[COLUMNS + i] = make(W + i, row);
        }
    }
    s_is_made[layer - 2] = true;
}

int pc_battle_wide_at(int layer, int x, int y) {
    if ((layer != 2 && layer != 3) || !s_is_made[layer - 2] || y < 0 || y > 255 || s_rule[layer] == NULL) {
        return -1;
    }
    if (x >= -COLUMNS && x < 0) {
        return s_made[layer - 2][y][x + COLUMNS];
    }
    return x >= W && x < W + COLUMNS ? s_made[layer - 2][y][x - W + COLUMNS] : -1;
}
