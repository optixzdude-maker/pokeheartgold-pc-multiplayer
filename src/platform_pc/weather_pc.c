/*
 * weather_pc.c - see weather_pc.h.
 *
 * Nothing here is simulated step by step: where each drop and flake is follows
 * from a clock that counts the frames of the DS and from its number. So it has
 * the same speed when frames are left out, and when the game runs faster.
 *
 * Rain is made of three groups, all on the pixels of the DS:
 *   far     short and dim, many
 *   drops   each falls on a place of the world and splashes there: a small crown
 *           on the ground, a ring on water (these two are drawn in the scene, so
 *           that people and houses hide them), two pixels on trees and roofs
 *   near    long, bright and fast, few
 */
#include "weather_pc.h"

#include <string.h>

#include "constants/weather.h"

#include "field/map_load_manager_internal.h"

#include "field_terrain.h"
#include "metatile_behavior.h"
#include "platform_pc.h"
#include "render3d.h"

#define SIDE R3D_SIDE
#define ALL_W R3D_LAYER_W
#define H 192

typedef struct {
    int   far, drops, near;       /* how many */
    float slant;                  /* pixels to the left for each one down */
    float speed;
    float tint[3], grey;          /* the light over the scene */
    BOOL  thunder;
} Rain;

static const Rain k_rain[3] = {
    { 150, 260, 24, 0.23f, 0.94f, { 0.82f, 0.88f, 0.97f }, 0.14f, FALSE },
    { 200, 340, 34, 0.28f, 1.00f, { 0.74f, 0.80f, 0.92f }, 0.21f, FALSE },
    { 280, 480, 50, 0.36f, 1.12f, { 0.70f, 0.77f, 0.90f }, 0.24f, TRUE },
};

#define MAX_DROPS 480
#define FALL      28              /* frames until a drop is down */
#define PERIOD    48              /* and until the next one in its place */
#define SPLASH    14
#define CLOCK     (PERIOD * 5000)   /* it starts anew: numbers stay exact */
/* The places of the drops repeat after so much of the world: more than one sees. */
#define TILE_X    576
#define TILE_Z    400

enum { HIT_NONE, HIT_GROUND, HIT_WATER, HIT_HIGH };

typedef struct {
    u32   turn;                   /* which drop of this place it is */
    int   ix, iz;                 /* the repeat of the tile */
    float x, y, z;
    u8    kind;
} Hit;

static int      s_weather;        /* 0: none */
static int      s_mist;           /* the same for mist */
static BOOL     s_going;
static float    s_strength;       /* 0..1 */
static u64      s_last;           /* frame of the last step of the task */
static u32      s_clock;
static Hit      s_hit[MAX_DROPS];
static u32      s_air[H][ALL_W];
static float    s_scroll[2];      /* pixels that the world moved on the screen */
static float    s_seen[3];        /* where the camera looked */
static BOOL     s_seen_known;

static u32 Mix(u32 a, u32 b) {
    u32 h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu;
    h = (h ^ h >> 15) * 0x2C1B3C6Du;
    h = (h ^ h >> 12) * 0x297A2D39u;
    return h ^ h >> 15;
}

static float Part(u32 h) {        /* 0..1 */
    return (float)(h & 0xFFFF) / 65536.0f;
}

static const Rain *RainOf(int weather) {
    return weather >= WEATHER_RAIN && weather <= WEATHER_THUNDERSTORM ? &k_rain[weather - WEATHER_RAIN] : NULL;
}

/* How much of thing `i` of `n` is there: they come and go one after the other. */
static float Share(int i, int n) {
    float a = (s_strength * 1.25f - (float)i / (float)n) * 4.0f;
    return a < 0 ? 0 : a > 1 ? 1 : a;
}

/* ------------------------------------------------- the game's side */

static BOOL Draw(const R3dScene *scene, float side, R3dWeather *out);

static bool DrawWeather(const R3dScene *scene, float side, R3dWeather *out) {
    return Draw(scene, side, out);
}

BOOL PcWeather_Draws(void) {
    return r3d_on();
}

/* What is where a drop comes down. Asked once for each. */
static void Land(FieldSystem *fieldSystem, Hit *hit, float near) {
    int x = (int)hit->x / 16, z = (int)hit->z / 16;
    u8 from;
    hit->kind = HIT_NONE;
    if (hit->x < 0 || hit->z < 0 || fieldSystem->mapLoadManager == NULL || !MapLoadManager_IsTileReady(fieldSystem->mapLoadManager, x, z)) {
        return;
    }
    u8 behavior = GetMetatileBehavior(fieldSystem, x, z);
    BOOL water = MetatileBehavior_IsSurfableWater(behavior) || MetatileBehavior_IsPuddle(behavior) || MetatileBehavior_IsShallowWater(behavior);
    fx32 height = FieldSystem_GetTerrainHeight(fieldSystem, (fx32)(near * FX32_ONE), (fx32)(hit->x * FX32_ONE), (fx32)(hit->z * FX32_ONE), &from);
    hit->y = from == CALCULATED_HEIGHT_SOURCE_NONE ? near : (float)height / FX32_ONE;
    hit->kind = water ? HIT_WATER : FieldSystem_CheckTileCollision(fieldSystem, x, z) ? HIT_HIGH : HIT_GROUND;
}

static void PlaceDrops(FieldSystem *fieldSystem, int count) {
    const VecFx32 *target = &NNS_G3dGlb.camTarget;
    float cx = (float)target->x / FX32_ONE, cz = (float)target->z / FX32_ONE, cy = (float)target->y / FX32_ONE;
    for (int i = 0; i < count; i++) {
        Hit *hit = &s_hit[i];
        u32 turn = (s_clock + Mix((u32)i, 1) % PERIOD) / PERIOD, place = Mix((u32)i, turn + 100);
        float x = Part(place) * TILE_X, z = Part(place >> 16) * TILE_Z;
        int ix = (int)__builtin_floorf((cx - x) / TILE_X + 0.5f), iz = (int)__builtin_floorf((cz - 20 - z) / TILE_Z + 0.5f);
        if (hit->kind != HIT_NONE && hit->turn == turn && hit->ix == ix && hit->iz == iz) {
            continue;
        }
        *hit = (Hit){ turn, ix, iz, __builtin_floorf(x + (float)ix * TILE_X) + 0.5f, cy, __builtin_floorf(z + (float)iz * TILE_Z) + 0.5f, HIT_NONE };
        Land(fieldSystem, hit, cy);
    }
}

void PcWeather_Run(FieldSystem *fieldSystem, int weather, BOOL going, BOOL full) {
    u64 now = pc_os_vblank_count();
    if (s_weather != weather) {
        s_weather = weather;
        s_strength = 0;
        s_last = now;
        s_seen_known = FALSE;
        memset(s_hit, 0, sizeof s_hit);
        r3d_set_weather(DrawWeather);
    }
    u32 passed = now - s_last > 16 ? 16 : (u32)(now - s_last);
    s_last = now;
    s_clock = (s_clock + passed) % CLOCK;
    s_going = going;
    s_strength += (going ? -1.0f : 1.0f) * (float)passed / 110.0f;
    s_strength = full || s_strength > 1 ? 1 : s_strength < 0 ? 0 : s_strength;
    const Rain *rain = RainOf(weather);
    if (rain != NULL && PcWeather_Draws()) {
        PlaceDrops(fieldSystem, rain->drops);
    }
}

void PcWeather_Mist(int weather, BOOL there) {
    s_mist = there ? weather : 0;
}

unsigned PcWeather_SideLayers(void) {
    return s_mist != 0 ? 1 << 2 : 0;
}

void PcWeather_End(int weather) {
    if (weather == s_mist) {
        s_mist = 0;
    }
    if (weather == s_weather) {
        s_weather = 0;
        s_strength = 0;
    }
}

/* ------------------------------------------------------- the pixels */

static int s_from, s_to;          /* the columns of s_air that are seen */

/* Over what is there; alpha 0..1. x, y: DS pixels, 0 at the left of its picture. */
static inline void Dot(int x, int y, u32 colour, float alpha) {
    x += SIDE;
    if (y < 0 || y >= H || x < s_from || x >= s_to || alpha <= 0) {
        return;
    }
    u32 old = s_air[y][x], a = (u32)(alpha * 255), keep = 255 - a, sum = 0;
    for (int k = 0; k < 24; k += 8) {
        sum |= ((colour >> k & 255) * a / 255 + (old >> k & 255) * keep / 255) << k;
    }
    s_air[y][x] = sum | (a + (old >> 24) * keep / 255) << 24;
}

#define RGB8(r, g, b) ((u32)(r) | (u32)(g) << 8 | (u32)(b) << 16)

/* A falling drop with its head at x, y; its end is fainter. */
static void Streak(float x, float y, int length, float slant, u32 colour, float alpha) {
    int bottom = (int)__builtin_floorf(y);
    for (int i = 0; i < length; i++) {
        float a = i * 3 < length ? 1.0f : i * 3 < length * 2 ? 0.72f : 0.4f;
        Dot((int)__builtin_floorf(x + (float)i * slant), bottom - i, colour, alpha * a);
    }
}

static float Wrap(float v, float size) {
    v = __builtin_fmodf(v, size);
    return v < 0 ? v + size : v;
}

/* Drops or flakes that only pass by. They move `follow` times as much as the
 * world when the camera does. Returns the turn, for another place each time. */
static u32 Passing(int i, u32 seed, float clock, float speed, float follow, float below, float *x, float *y) {
    u32 h = Mix((u32)i, seed);
    float size = H + below, way = Part(h) * size + clock * speed + s_scroll[1] * follow;
    float turn = __builtin_floorf(way / size);
    *y = way - turn * size;
    *x = Part(Mix(h, (u32)(s32)turn)) * ALL_W + s_scroll[0] * follow;
    return h;
}

static float Across(float x) {
    return Wrap(x + SIDE, ALL_W) - SIDE;
}

/* The point of the world on the screen, in DS pixels. */
static BOOL Project(const R3dScene *scene, float x, float y, float z, float *sx, float *sy) {
    float eye[4] = { 0, 0, 0, 1 }, clip[4] = { 0, 0, 0, 0 };
    for (int k = 0; k < 3; k++) {
        eye[k] = x * scene->view[0][k] + y * scene->view[1][k] + z * scene->view[2][k] + scene->view[3][k];
    }
    for (int k = 0; k < 4; k++) {
        for (int j = 0; j < 4; j++) {
            clip[k] += eye[j] * scene->proj[j][k];
        }
    }
    if (clip[3] <= 0.01f) {
        return FALSE;
    }
    *sx = 128 + 128 * clip[0] / clip[3];
    *sy = 96 - 96 * clip[1] / clip[3];
    return TRUE;
}

/* How far the world moved since the last picture. */
static void Follow(const R3dScene *scene) {
    float a[2], b[2];
    if (s_seen_known && Project(scene, s_seen[0], s_seen[1], s_seen[2], &a[0], &a[1])
        && Project(scene, scene->target[0], scene->target[1], scene->target[2], &b[0], &b[1])) {
        float dx = a[0] - b[0], dy = a[1] - b[1];
        if (__builtin_fabsf(dx) < 64 && __builtin_fabsf(dy) < 64) {
            s_scroll[0] += dx;
            s_scroll[1] += dy;
        }
    }
    memcpy(s_seen, scene->target, sizeof s_seen);
    s_seen_known = TRUE;
}

static void DrawRain(const R3dScene *scene, const Rain *rain, u32 clock, R3dWeather *out) {
    static R3dSplash s_splashes[MAX_DROPS];
    const u32 pale = RGB8(196, 214, 236), bright = RGB8(222, 236, 250);
    float x, y;
    out->splash = s_splashes;
    out->splash_alpha = 0.8f;
    for (int i = 0; i < rain->far; i++) {
        u32 h = Passing(i, 11, (float)clock, (5.0f + 1.5f * Part(Mix((u32)i, 12))) * rain->speed, 1.0f, 12, &x, &y);
        Streak(Across(x - y * rain->slant), y, 4 + (int)(h >> 28 & 3), rain->slant, pale, 0.46f * Share(i, rain->far));
    }
    for (int i = 0; i < rain->drops; i++) {
        const Hit *hit = &s_hit[i];
        u32 h = Mix((u32)i, 1), at = clock + h % PERIOD, age = at % PERIOD;
        float share = Share(i, rain->drops);
        if (hit->kind == HIT_NONE || hit->turn != at / PERIOD || age > FALL + SPLASH || share <= 0
            || !Project(scene, hit->x, hit->y, hit->z, &x, &y)) {
            continue;
        }
        float above = hit->kind == HIT_HIGH ? 10 + (float)(h >> 8 & 31) : 0;   /* trees and roofs stand on their place */
        if (age <= FALL) {
            float high = (float)(FALL - age) * (7.0f + 2.5f * Part(h >> 4)) * rain->speed + above;
            Streak(x + high * rain->slant, y - high, 8 + (int)(h >> 14 & 3) + (int)(rain->speed * 2), rain->slant, bright, 0.72f * share);
        } else if (hit->kind == HIT_HIGH) {
            int k = (int)(age - FALL), px = (int)__builtin_floorf(x + above * rain->slant), py = (int)__builtin_floorf(y - above);
            if (k < 6) {
                Dot(px - 1 - k / 3, py - 1 - k / 3, bright, 0.6f * share);
                Dot(px + 1 + k / 3, py - 1 - k / 3, bright, 0.6f * share);
            }
        } else if (share > 0.5f) {
            R3dSplash *splash = &s_splashes[out->splashes++];
            splash->pos[0] = hit->x, splash->pos[1] = hit->y, splash->pos[2] = hit->z;
            splash->ring = hit->kind == HIT_WATER;
            splash->frame = (u8)((age - FALL - 1) * R3D_SPLASH_FRAMES / SPLASH);
        }
    }
    for (int i = 0; i < rain->near; i++) {
        u32 h = Passing(i, 21, (float)clock, (12.0f + 3.0f * Part(Mix((u32)i, 22))) * rain->speed, 1.2f, 30, &x, &y);
        Streak(Across(x - y * rain->slant), y, 17 + (int)(h >> 26 & 7), rain->slant, bright, 0.78f * Share(i, rain->near));
    }
}

/* Two short flashes that light the scene up, now and then. */
static float Thunder(u32 clock) {
    const u32 every = 660;
    u32 h = Mix(clock / every, 77), at = clock % every, from = 60 + h % 480;
    if (at < from || at >= from + 44) {
        return 0;
    }
    float t = (float)(at - from), one = t < 3 ? t / 3 : 1 - (t - 3) / 9, two = t < 14 ? 0 : 1 - (t - 14) / 30;
    one = one < 0 ? 0 : one * 0.6f;
    return one > two ? one : two;
}

static void DrawSnow(BOOL blizzard, float clock) {
    static const struct { int count; float speed, wind, follow, alpha; } k_layer[3] = {
        { 120, 0.45f, 0.25f, 1.0f, 0.75f }, { 70, 0.75f, 0.42f, 1.08f, 0.90f }, { 24, 1.15f, 0.65f, 1.2f, 0.95f },
    };
    const float fast = blizzard ? 2.6f : 1, wind = blizzard ? 7.0f : 1;
    for (int k = 0; k < 3; k++) {
        int count = k_layer[k].count * (blizzard ? 3 : 1);
        for (int i = 0; i < count; i++) {
            float x, y, alpha = k_layer[k].alpha * Share(i, count);
            u32 h = Passing(i, 31 + (u32)k, clock, k_layer[k].speed * fast * (0.8f + 0.4f * Part(Mix((u32)i, 40))), k_layer[k].follow, 6, &x, &y);
            x -= clock * k_layer[k].wind * wind;
            x += __builtin_sinf(clock * (0.02f + 0.015f * Part(h >> 7)) + Part(h >> 9) * 6.28f) * (3.0f + 3.0f * (float)k);
            int px = (int)__builtin_floorf(Across(x)), py = (int)__builtin_floorf(y) - 3;
            const u32 white = RGB8(255, 255, 255), shade = RGB8(206, 220, 240);
            /* far: two pixels wide; then a cross; near: a square on its corner, like the game's own */
            if (k == 0) {
                Dot(px, py, white, alpha);
                if (h >> 30 != 0) Dot(px + 1, py, white, alpha * 0.8f);
                continue;
            }
            for (int dy = -k; dy <= k; dy++) {
                int half = k - (dy < 0 ? -dy : dy);
                for (int dx = -half; dx <= half; dx++) {
                    Dot(px + dx, py + dy, dy == k || (dy > 0 && dx == half) ? shade : white, alpha);
                }
            }
        }
    }
}

/* Ice crystals that twinkle where they are. */
static void DrawDust(u32 clock) {
    for (int i = 0; i < 70; i++) {
        u32 h = Mix((u32)i, 51), at = clock + h % 64, turn = at / 64, age = at % 64 / 4, place = Mix((u32)i, turn + 900);
        static const u32 k_colour[4] = { RGB8(255, 255, 255), RGB8(255, 250, 206), RGB8(214, 240, 255), RGB8(255, 255, 255) };
        if (age > 6) {
            continue;
        }
        int x = (int)__builtin_floorf(Across(Part(place) * ALL_W + s_scroll[0])), y = (int)__builtin_floorf(Wrap(Part(place >> 16) * (H + 16) + s_scroll[1], H + 16)) - 8;
        int big = age < 4 ? (int)age : 6 - (int)age;
        u32 colour = k_colour[place >> 14 & 3];
        float alpha = Share(i, 70);
        big = big > 1 + (int)(h >> 20 & 3) ? 1 + (int)(h >> 20 & 3) : big;
        Dot(x, y, colour, alpha);
        for (int d = 1; d <= big; d++) {
            float a = alpha * (d == 1 ? 0.9f : 0.5f);
            Dot(x - d, y, colour, a);
            Dot(x + d, y, colour, a);
            Dot(x, y - d, colour, a);
            Dot(x, y + d, colour, a);
        }
    }
}

static BOOL Draw(const R3dScene *scene, float side, R3dWeather *out) {
    if (s_weather == 0 || s_strength <= 0) {
        return FALSE;
    }
    /* between two steps of the task: the game does 30 a second */
    u64 since = pc_os_vblank_count() - s_last;
    u32 clock = s_clock + (since > 2 ? 2 : (u32)since);
    const Rain *rain = RainOf(s_weather);
    memset(s_air, 0, sizeof s_air);
    memset(out, 0, sizeof *out);
    out->air = s_air[0];
    out->tint[0] = out->tint[1] = out->tint[2] = 1;
    s_from = SIDE - (int)side - 1;
    s_from = s_from < 0 ? 0 : s_from;
    s_to = ALL_W - s_from;
    Follow(scene);
    if (rain != NULL) {
        for (int k = 0; k < 3; k++) {
            out->tint[k] = 1 + (rain->tint[k] - 1) * s_strength;
        }
        out->grey = rain->grey * s_strength;
        out->flash = rain->thunder && !s_going ? Thunder(clock) * s_strength : 0;
        out->step = clock / 3;
        DrawRain(scene, rain, clock, out);
    } else if (s_weather == WEATHER_DIAMOND_DUST) {
        DrawDust(clock);
    } else {
        DrawSnow(s_weather == WEATHER_BLIZZARD, (float)clock);
    }
    return TRUE;
}
