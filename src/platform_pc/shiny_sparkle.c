/*
 * shiny_sparkle.c - see shiny_sparkle.h.
 *
 * Nothing is kept from one frame to the next: where the stars are and how big
 * follows from the time and the object's id, around where its picture is now.
 * They are plain polygons that face the camera, so both kinds of graphics draw
 * them as any other, without light, fog or shadow.
 */
#include "shiny_sparkle.h"

#include <nnsys/g3d.h>

#include "global.h"

#include "constants/sprites.h"

#include "field/field_follow_mon.h"
#include "field/map_object_billboard_motion.h"
#include "field/map_object_render.h"

#include "billboard_lists.h"
#include "expansion.h"
#include "field_sun.h"
#include "field_system.h"
#include "follow_mon.h"
#include "map_object.h"
#include "system.h"

#include "nitro/gpu3d_pc.h"

#define CYCLE      84   /* 1/60 s from one burst to the next */
#define APART      9    /* from one star to the next */
#define LIFE       32   /* of one star */
#define STARS      5
#define STARS_BIG  7
#define NEARER     FX32_CONST(5)   /* than the picture: in front of the body and the grass */
#define POLYGON_ID 62
#define PARAM_SHAPE 1   /* FOLLOW_MON_PARAM_SHAPE */

static u32 Hash(u32 n) {
    n = (n ^ 61) ^ (n >> 16);
    n *= 9;
    n ^= n >> 4;
    n *= 0x27D4EB2D;
    return n ^ (n >> 15);
}

static BOOL IsPokemon(LocalMapObject *object) {
    u32 sprite = MapObject_GetSpriteID(object), id = MapObject_GetID(object);
    if (id >= PC_REMOTE_PLAYER_ID && id < PC_REMOTE_MON_ID) {
        return FALSE;
    }
    return (sprite >= SPRITE_FOLLOWER_MON_BULBASAUR && sprite <= SPRITE_FOLLOWER_MON_ARCEUS_DARK)
        || (sprite >= SPRITE_FOLLOWER_MON_BULBASAUR + EXPANSION_OFFSET && sprite != MAP_OBJECT_GFX_ID_INVALID);
}

static void BeginQuads(void) {
    pc_g3_flush();   /* the last of the G3_... commands */
    pc_g3_write(0x04000500, 1);   /* BEGIN_VTXS */
}

static void Corner(GXRgb color, fx32 x, fx32 y, fx32 z) {
    pc_g3_write(0x04000480, color);   /* COLOR */
    pc_g3_write(0x0400048C, (u16)x | (u32)(u16)y << 16);   /* VTX_16 */
    pc_g3_write(0x0400048C, (u16)z);
}

/* Four points, of which the inner corners are at `inner`. */
static void Star(fx32 tip, fx32 inner, fx32 z, GXRgb middle, GXRgb corner, GXRgb end) {
    static const s8 way[4][2] = { { 0, 1 }, { -1, 0 }, { 0, -1 }, { 1, 0 } };   /* counterclockwise */
    BeginQuads();
    for (int i = 0; i < 4; i++) {
        fx32 x = way[i][0], y = way[i][1];
        Corner(middle, 0, 0, z);
        Corner(corner, (x + y) * inner, (y - x) * inner, z);
        Corner(end, x * tip, y * tip, z);
        Corner(corner, (x - y) * inner, (y + x) * inner, z);
    }
    pc_g3_write(0x04000504, 0);   /* END_VTXS */
}

/* One of the DS's pixels, where the camera sees `depth` away. */
static fx32 PixelAt(fx32 depth) {
    return FX_Div(depth, NNS_G3dGlb.projMtx._11) / 96;
}

static void Bar(fx32 x, fx32 y, fx32 z, GXRgb color) {
    BeginQuads();
    Corner(color, -x, -y, z);
    Corner(color, x, -y, z);
    Corner(color, x, y, z);
    Corner(color, -x, y, z);
    pc_g3_write(0x04000504, 0);   /* END_VTXS */
}

/* At the size of the DS the points would be ragged: a cross of whole pixels,
 * `points` long on each side of the one in the middle, white inside. */
static void PixelStar(int points, fx32 pixel) {
    const GXRgb white = GX_RGB(31, 31, 31), yellow = GX_RGB(31, 30, 12);
    /* almost solid: the DS draws dark edges around what is quite solid */
    const int misc = 0x800;   /* and what is nearer stays in front */
    fx32 half = pixel * 7 / 16, tip = points * pixel + half, inner = points / 2 * pixel + half;
    G3_PolygonAttr(GX_LIGHTMASK_NONE, GX_POLYGONMODE_MODULATE, GX_CULL_NONE, POLYGON_ID, 30, misc);
    if (points >= 3) {
        Bar(pixel + half, pixel + half, 0, yellow);
    }
    Bar(half, tip, 0, yellow);
    Bar(tip, half, 0, yellow);
    G3_PolygonAttr(GX_LIGHTMASK_NONE, GX_POLYGONMODE_MODULATE, GX_CULL_NONE, POLYGON_ID - 1, 30, misc);
    Bar(half, inner, FX32_CONST(1), white);
    Bar(inner, half, FX32_CONST(1), white);
}

static fx32 WholePixels(fx32 at, fx32 pixel) {   /* to the middle of one */
    return (at >= 0 ? at / pixel : -((-at + pixel - 1) / pixel)) * pixel + pixel / 2;
}

static void DrawAround(const VecFx32 *position, BOOL big, u32 id) {
    const MtxFx43 *view = &NNS_G3dGlb.cameraMtx;
    u32 now = gSystem.vblankCounter + (id * 37) % CYCLE;
    u32 burst = now / CYCLE;
    int count = big ? STARS_BIG : STARS;
    u32 turn = Hash(burst * 1031 + id);
    VecFx32 feet;
    feet.x = FX_Mul(position->x, view->_00) + FX_Mul(position->y, view->_10) + FX_Mul(position->z, view->_20) + view->_30;
    feet.y = FX_Mul(position->x, view->_01) + FX_Mul(position->y, view->_11) + FX_Mul(position->z, view->_21) + view->_31;
    feet.z = FX_Mul(position->x, view->_02) + FX_Mul(position->y, view->_12) + FX_Mul(position->z, view->_22) + view->_32;
    for (int i = 0; i < count; i++) {
        u32 random = Hash(burst * 64 + i * 8191 + id * 131071);
        int age = (int)(now % CYCLE) - i * (big ? APART - 2 : APART) - (int)(random % 5);
        if (age <= 0 || age >= LIFE) {
            continue;
        }
        fx32 size = FX_SinIdx((u16)(age * 0x8000 / LIFE));
        /* every star on another side of the body */
        u16 angle = (u16)(turn + i * 0x10000 * 2 / count + (random >> 8) % 0x1800);
        fx32 far = FX32_CONST(0.7) + (fx32)((random >> 20) % FX32_CONST(0.4));
        fx32 x = FX_Mul(FX_Mul(FX_CosIdx(angle), far), big ? FX32_CONST(19) : FX32_CONST(11));
        fx32 y = FX_Mul(FX_Mul(FX_SinIdx(angle), far), big ? FX32_CONST(17) : FX32_CONST(9)) + (big ? FX32_CONST(23) : FX32_CONST(14));
        fx32 radius = FX_Mul(size, (big ? FX32_CONST(3.9) : FX32_CONST(3.1)) + (fx32)((random >> 4) % FX32_CONST(1.7)));
        fx32 pixel = PixelAt(-(feet.z + NEARER));
        x += feet.x;
        y += feet.y;
        if (pixel <= 0) {
            continue;   /* behind the camera */
        }
        if (!r3d_on()) {
            x = WholePixels(x, pixel);
            y = WholePixels(y, pixel);
        }
        G3_PushMtx();
        G3_Identity();
        G3_Translate(x, y, feet.z + NEARER);
        if (r3d_on()) {
            G3_PolygonAttr(GX_LIGHTMASK_NONE, GX_POLYGONMODE_MODULATE, GX_CULL_NONE, POLYGON_ID, 31, 0);
            Star(radius, FX_Mul(radius, FX32_CONST(0.24)), 0, GX_RGB(31, 31, 31), GX_RGB(31, 31, 18), GX_RGB(31, 28, 6));
            G3_PolygonAttr(GX_LIGHTMASK_NONE, GX_POLYGONMODE_MODULATE, GX_CULL_NONE, POLYGON_ID, 8 + size * 10 / FX32_ONE, 0);
            Star(FX_Mul(radius, FX32_CONST(1.4)), FX_Mul(radius, FX32_CONST(0.45)), -FX32_CONST(1), GX_RGB(31, 31, 16), GX_RGB(31, 28, 9), GX_RGB(31, 26, 5));
        } else {
            PixelStar((radius * 4 / 3 + pixel / 4) / pixel, pixel);
        }
        G3_PopMtx(1);
    }
}

void PcSparkle_Draw(FieldSystem *fieldSystem) {
    LocalMapObject *object = NULL;
    s32 index = 0;
    int before = -1;
    if (fieldSystem->mapObjectManager == NULL) {
        return;
    }
    while (MapObjectManager_GetNextObjectWithFlagFromIndex(fieldSystem->mapObjectManager, &object, &index, MAPOBJECTFLAG_ACTIVE) == TRUE) {
        BillboardObject *billboard;
        if (!MapObject_IsShinyPokemon(object) || !IsPokemon(object) || MapObject_TestFlagsBits(object, MAPOBJECTFLAG_INVISIBLE)
            || MapObject_IsBillboardPending(object) || (billboard = MapObject_GetBillboard(object)) == NULL || !BillboardObject_IsVisible(billboard)) {
            continue;
        }
        if (before < 0) {
            before = PcField_Draw(PC_DRAW_OTHER);
            G3_MtxMode(GX_MTXMODE_POSITION_VECTOR);
            G3_TexImageParam(GX_TEXFMT_NONE, GX_TEXGEN_NONE, 0, 0, 0, 0, 0, 0);
        }
        DrawAround(BillboardObject_GetPosition(billboard), (MapObject_GetParam(object, PARAM_SHAPE) >> 8 & 0xF) != 0, MapObject_GetID(object));
    }
    if (before >= 0) {
        PcField_Draw(before);
    }
}
