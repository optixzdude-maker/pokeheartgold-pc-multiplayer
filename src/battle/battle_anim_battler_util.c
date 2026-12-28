#include "battle/battle_anim_battler_util.h"

#include "global.h"

#include "constants/battle.h"

#include "battle/battle_anim_internal.h"
#include "battle/battle_system.h"

#include "heap.h"
#include "particle_system_internal.h"

int BattleAnimUtil_GetBattlerType(BattleAnimSystem *system, int battler) {
    return BattleAnimSystem_GetBattlerType(system, battler);
}

int BattleAnimUtil_GetBattlerSide(BattleAnimSystem *system, int battler) {
    int side;
    switch (BattleAnimSystem_GetBattlerType(system, battler)) {
    case BATTLER_TYPE_SOLO_PLAYER:
    case BATTLER_TYPE_PLAYER_SIDE_SLOT_1:
    case BATTLER_TYPE_PLAYER_SIDE_SLOT_2:
        side = BATTLE_ANIM_SIDE_PLAYER;
        break;
    case BATTLER_TYPE_SOLO_ENEMY:
    case BATTLER_TYPE_ENEMY_SIDE_SLOT_1:
    case BATTLER_TYPE_ENEMY_SIDE_SLOT_2:
        side = BATTLE_ANIM_SIDE_ENEMY;
        break;
#ifdef PLATFORM_PC
    case BATTLER_TYPE_PLAYER_SIDE_SLOT_3:
        side = BATTLE_ANIM_SIDE_PLAYER;
        break;
    case BATTLER_TYPE_ENEMY_SIDE_SLOT_3:
    default: // nobody there
        side = BATTLE_ANIM_SIDE_ENEMY;
        break;
#endif
    }
    return side;
}

#ifdef PLATFORM_PC
static BOOL BattleAnimTriple_IsOut(BattleAnimSystem *system, int battler) {
    return BattleAnimSystem_GetBattlerPokepic(system, battler) != NULL;
}

// A battler that fainted keeps the pointer to its picture; the next Pokemon to come out may have it, at another place.
void BattleAnimTriple_DropOldPics(Pokepic *pokepics[BATTLER_MAX]) {
    for (int i = 0; i < BATTLER_MAX; i++) {
        if (pokepics[i] != NULL && (!Pokepic_IsActive(pokepics[i]) || pokepics[i]->polygonId != i)) {
            pokepics[i] = NULL;
        }
    }
}

int BattleAnimTriple_GetTableType(int battlerType) {
    return battlerType >= BATTLER_TYPE_PLAYER_SIDE_SLOT_3 && battlerType < BATTLER_TYPE_MAX ? battlerType - 2 : battlerType;
}

// Of a side the one further to the right stands in front.
static BOOL BattleAnimTriple_IsLeftOf(int battlerType, int otherType) {
    int x, y, otherX;
    PcTriple_GetPicPosition(battlerType, &x, &y);
    PcTriple_GetPicPosition(otherType, &otherX, &y);
    return x < otherX;
}

// As sBattleAnimBattlerSpritePriorities, with a third one between them.
int BattleAnimTriple_GetDrawPriority(int battlerType) {
    int priority = 10;
    for (int type = BATTLER_TYPE_PLAYER_SIDE_SLOT_1 + (battlerType & BATTLER_TYPE_IS_ENEMY); type < BATTLER_TYPE_MAX; type += 2) {
        if (BattleAnimTriple_IsLeftOf(battlerType, type)) {
            priority += 5;
        }
    }
    return priority;
}

// The animations copy two Pokemon of each side: those that the move is about, then those that are out.
int BattleAnimTriple_GetSlotBattler(BattleAnimSystem *system, BOOL enemy, int slot) {
    int found[2] = { 0, 0 };
    int foundType[2] = { 0, 0 };
    int count = 0;
    for (int rank = 0; rank < 3; rank++) {
        for (int type = BATTLER_TYPE_PLAYER_SIDE_SLOT_1 + (enemy ? 1 : 0); type < BATTLER_TYPE_MAX && count < 2; type += 2) {
            for (int i = 0; i < BATTLER_MAX; i++) {
                if (BattleAnimSystem_GetBattlerType(system, i) != type) {
                    continue;
                }
                BOOL inMove = i == BattleAnimSystem_GetAttacker(system) || i == BattleAnimSystem_GetDefender(system);
                if (rank == (!BattleAnimTriple_IsOut(system, i) ? 2 : inMove ? 0 : 1)) {
                    foundType[count] = type;
                    found[count++] = i;
                }
                break;
            }
        }
    }
    if (count == 2 && foundType[0] > foundType[1]) {
        slot ^= 1;
    }
    return found[slot];
}

// How many pixels battlerType stands away from the place that tableType has in a double battle.
void BattleAnimTriple_GetOffset(int battlerType, int tableType, int *dx, int *dy) {
    PcTriple_GetPicPosition(battlerType, dx, dy);
    *dx -= gBattleAnimBattlerTypePositions.positions[tableType].x;
    *dy -= gBattleAnimBattlerTypePositions.positions[tableType].y;
}

// The particle camera sees 8 units over the 192 lines, at z = 0 (from 4 units away).
#define PARTICLE_UNITS_PER_PIXEL (8 * FX32_ONE / 192)
#define PARTICLE_CAMERA_Z        (4 * FX32_ONE)

void BattleAnimTriple_MovePosition(int battlerType, VecFx32 *pos) {
    int dx, dy;
    BattleAnimTriple_GetOffset(battlerType, BattleAnimTriple_GetTableType(battlerType), &dx, &dy);
    pos->x += dx * PARTICLE_UNITS_PER_PIXEL;
    pos->y -= dy * PARTICLE_UNITS_PER_PIXEL;
}

// axis points from the place of battlerA to that of battlerB in a double battle, and is as long as they are apart:
// turns and stretches it to where they stand.
void BattleAnimTriple_TurnAxis(BattleAnimSystem *system, int battlerA, int battlerB, VecFx16 *axis) {
    int tableTypeA, tableTypeB, xA, yA, xB, yB;
    BattleAnimUtil_GetPairTypes(system, battlerA, battlerB, &tableTypeA, &tableTypeB);
    if (tableTypeA == tableTypeB || tableTypeA > BATTLER_TYPE_ENEMY_SIDE_SLOT_2 || tableTypeB > BATTLER_TYPE_ENEMY_SIDE_SLOT_2) {
        return;
    }
    PcTriple_GetPicPosition(BattleAnimSystem_GetBattlerType(system, battlerA), &xA, &yA);
    PcTriple_GetPicPosition(BattleAnimSystem_GetBattlerType(system, battlerB), &xB, &yB);
    s64 toX = xB - xA;
    s64 toY = yA - yB;
    s64 fromX = gBattleAnimBattlerTypePositions.positions[tableTypeB].x - gBattleAnimBattlerTypePositions.positions[tableTypeA].x;
    s64 fromY = gBattleAnimBattlerTypePositions.positions[tableTypeA].y - gBattleAnimBattlerTypePositions.positions[tableTypeB].y;
    s64 length = fromX * fromX + fromY * fromY;
    s64 cos = toX * fromX + toY * fromY;
    s64 sin = toY * fromX - toX * fromY;
    s64 x = (axis->x * cos - axis->y * sin) / length;
    s64 y = (axis->x * sin + axis->y * cos) / length;
    axis->x = x > 0x7FFF ? 0x7FFF : x < -0x7FFF ? -0x7FFF : x;
    axis->y = y > 0x7FFF ? 0x7FFF : y < -0x7FFF ? -0x7FFF : y;
}
#endif

static int BattleAnimUtil_FindBattlerByType(BattleAnimSystem *system, int battlerType) {
    int i;
    for (i = 0; i < BATTLER_MAX; i++) {
        int type = BattleAnimSystem_GetBattlerType(system, i);
        if (type != battlerType) {
            continue;
        }
        return i;
    }
    return 0;
}

int BattleAnimUtil_GetPartnerBattler(BattleAnimSystem *system, int battler) {
    int i;
    u32 battlerType = BattleAnimSystem_GetBattlerType(system, battler);
    if (battlerType <= BATTLER_TYPE_SOLO_ENEMY) {
        return battlerType;
    }
#ifdef PLATFORM_PC
    if (PcTriple_On()) {
        // Of two partners the one that the move is about, else the first that is out.
        int attacker = BattleAnimSystem_GetAttacker(system);
        int other = battler == attacker ? BattleAnimSystem_GetDefender(system) : attacker;
        int partner = battler;
        if (other != battler && BattleAnimUtil_GetBattlerSide(system, other) == BattleAnimUtil_GetBattlerSide(system, battler) && BattleAnimTriple_IsOut(system, other)) {
            return other;
        }
        for (i = 0; i < BATTLER_MAX; i++) {
            int type = BattleAnimSystem_GetBattlerType(system, i);
            if (i == battler || type >= BATTLER_TYPE_MAX || (type & BATTLER_TYPE_IS_ENEMY) != (battlerType & BATTLER_TYPE_IS_ENEMY)) {
                continue;
            }
            if (BattleAnimTriple_IsOut(system, i)) {
                return i;
            }
            if (partner == battler) {
                partner = i;
            }
        }
        return partner;
    }
#endif
    for (i = 0; i < BATTLER_MAX; i++) {
        int type = BattleAnimSystem_GetBattlerType(system, i);
        switch (battlerType) {
        case BATTLER_TYPE_PLAYER_SIDE_SLOT_1:
            if (type == BATTLER_TYPE_PLAYER_SIDE_SLOT_2) {
                return i;
            }
            break;
        case BATTLER_TYPE_PLAYER_SIDE_SLOT_2:
            if (type == BATTLER_TYPE_PLAYER_SIDE_SLOT_1) {
                return i;
            }
            break;
        case BATTLER_TYPE_ENEMY_SIDE_SLOT_1:
            if (type == BATTLER_TYPE_ENEMY_SIDE_SLOT_2) {
                return i;
            }
            break;
        case BATTLER_TYPE_ENEMY_SIDE_SLOT_2:
            if (type == BATTLER_TYPE_ENEMY_SIDE_SLOT_1) {
                return i;
            }
            break;
        }
    }
    GF_ASSERT(FALSE);
    return battlerType;
}

void BattleAnimUtil_GetPairTypes(BattleAnimSystem *system, int battlerA, int battlerB, int *typeA, int *typeB) {
    *typeA = BattleAnimSystem_GetBattlerType(system, battlerA);
    *typeB = BattleAnimSystem_GetBattlerType(system, battlerB);
#ifdef PLATFORM_PC
    if (PcTriple_On()) {
        int realA = *typeA;
        int realB = *typeB;
        *typeA = BattleAnimTriple_GetTableType(realA);
        *typeB = BattleAnimTriple_GetTableType(realB);
        if (realA != realB && (realA & BATTLER_TYPE_IS_ENEMY) == (realB & BATTLER_TYPE_IS_ENEMY)) {
            BOOL enemy = realA & BATTLER_TYPE_IS_ENEMY;
            int left = enemy ? BATTLER_TYPE_ENEMY_SIDE_SLOT_2 : BATTLER_TYPE_PLAYER_SIDE_SLOT_1;
            int right = enemy ? BATTLER_TYPE_ENEMY_SIDE_SLOT_1 : BATTLER_TYPE_PLAYER_SIDE_SLOT_2;
            BOOL isLeft = BattleAnimTriple_IsLeftOf(realA, realB);
            *typeA = isLeft ? left : right;
            *typeB = isLeft ? right : left;
        }
    }
#endif
}

int BattleAnimUtil_GetTypeBesidePartner(BattleAnimSystem *system, int battler) {
#ifdef PLATFORM_PC
    if (PcTriple_On()) {
        int type, partnerType;
        BattleAnimUtil_GetPairTypes(system, battler, BattleAnimUtil_GetPartnerBattler(system, battler), &type, &partnerType);
        return type;
    }
#endif
    return BattleAnimSystem_GetBattlerType(system, battler);
}

int BattleAnimUtil_GetOpposingBattlerType(int battlerType) {
    switch (battlerType) {
    case BATTLER_TYPE_SOLO_PLAYER:
        return BATTLER_TYPE_SOLO_ENEMY;
    case BATTLER_TYPE_SOLO_ENEMY:
        return BATTLER_TYPE_SOLO_PLAYER;
    case BATTLER_TYPE_PLAYER_SIDE_SLOT_1:
        return BATTLER_TYPE_ENEMY_SIDE_SLOT_1;
    case BATTLER_TYPE_ENEMY_SIDE_SLOT_1:
        return BATTLER_TYPE_PLAYER_SIDE_SLOT_1;
    case BATTLER_TYPE_PLAYER_SIDE_SLOT_2:
        return BATTLER_TYPE_ENEMY_SIDE_SLOT_2;
    case BATTLER_TYPE_ENEMY_SIDE_SLOT_2:
        return BATTLER_TYPE_PLAYER_SIDE_SLOT_2;
#ifdef PLATFORM_PC
    case BATTLER_TYPE_PLAYER_SIDE_SLOT_3:
        return BATTLER_TYPE_ENEMY_SIDE_SLOT_3;
    case BATTLER_TYPE_ENEMY_SIDE_SLOT_3:
        return BATTLER_TYPE_PLAYER_SIDE_SLOT_3;
#endif
    default:
        GF_ASSERT(FALSE);
        return BATTLER_TYPE_SOLO_PLAYER;
    }
}

void BattleAnimUtil_GetBattlerTypePosition(int battlerType, int unused, BattleAnimPosition *pos) {
    BattleAnimBattlerTypePositions table = gBattleAnimBattlerTypePositions;
#ifdef PLATFORM_PC
    if (PcTriple_On() && battlerType >= BATTLER_TYPE_PLAYER_SIDE_SLOT_1) {
        int x, y;
        PcTriple_GetPicPosition(battlerType, &x, &y);
        pos->x = x;
        pos->y = y;
        return;
    }
#endif
    *pos = table.positions[battlerType];
}

void BattleAnimUtil_GetBattlerPosition(BattleAnimSystem *system, int battler, BattleAnimPosition *pos) {
    int battlerType = BattleAnimUtil_GetBattlerType(system, battler);
    BOOL isContest = BattleAnimSystem_IsContest(system);
    BattleAnimUtil_GetBattlerTypePosition(battlerType, isContest, pos);
}

#ifdef PLATFORM_PC
static void BattleAnimTriple_GetEmitterPosition(int battlerType, VecFx32 *pos, int perspective, int kind) {
    int tableType = BattleAnimTriple_GetTableType(battlerType);
    int index = perspective + kind * 2;
    int dx, dy;
    s64 scale = PARTICLE_UNITS_PER_PIXEL;

    BattleAnimTriple_GetOffset(battlerType, tableType, &dx, &dy);
    *pos = gBattleAnimEmitterPositions.positions[tableType][index];
    if (index == 0 && (battlerType & BATTLER_TYPE_IS_ENEMY)) { // here the table has the two enemies the wrong way round
        int otherType = tableType == BATTLER_TYPE_ENEMY_SIDE_SLOT_1 ? BATTLER_TYPE_ENEMY_SIDE_SLOT_2 : BATTLER_TYPE_ENEMY_SIDE_SLOT_1;
        pos->x = gBattleAnimEmitterPositions.positions[otherType][index].x;
        pos->y = gBattleAnimEmitterPositions.positions[otherType][index].y;
    }
    if (kind == 10) {
        // What the camera looks at, for an effect in the middle of the screen: the other way round. Looking 4 units
        // to the side moves the picture by less than 3.
        scale = -scale * 4 / 3;
    } else if (perspective == CAMERA_PERSPECTIVE_TYPE_PERSPECTIVE) {
        scale = scale * (PARTICLE_CAMERA_Z - pos->z) / PARTICLE_CAMERA_Z;
    }
    pos->x += dx * scale;
    pos->y -= dy * scale;
}
#endif

static void BattleAnimUtil_GetEmitterPosition(int battlerType, VecFx32 *pos, int unused, int perspective, int kind) {
#ifdef PLATFORM_PC
    if (PcTriple_On() && battlerType >= BATTLER_TYPE_PLAYER_SIDE_SLOT_1) {
        BattleAnimTriple_GetEmitterPosition(battlerType, pos, perspective, kind);
        return;
    }
#endif
    BattleAnimEmitterPositions table = gBattleAnimEmitterPositions;
    VecFx32 *positions = table.positions[battlerType];
    int index = perspective + kind * 2;
    fx32 z = positions[index].z;
    fx32 y = positions[index].y;
    fx32 x = positions[index].x;
    pos->x = x;
    pos->y = y;
    pos->z = z;
}

// BattleAnimUtil_GetEmitterPosition with a fixed kind
#define EMITTER_POSITION_FUNC(name, kind)                                               \
    void name(int battlerType, VecFx32 *pos, int unused, int perspective) {             \
        BattleAnimUtil_GetEmitterPosition(battlerType, pos, unused, perspective, kind); \
    }

// ... of a battler, for the current particle system's perspective type
#define BATTLER_EMITTER_POSITION_FUNC(name, func)                                                                                 \
    void name(BattleAnimSystem *system, int battler, VecFx32 *pos) {                                                              \
        int perspective = ParticleSystem_GetPerspectiveType((ParticleSystem *)BattleAnimSystem_GetCurrentParticleSystem(system)); \
        int battlerType = BattleAnimUtil_GetBattlerType(system, battler);                                                         \
        BOOL isContest = BattleAnimSystem_IsContest(system);                                                                      \
        func(battlerType, pos, isContest, perspective);                                                                           \
    }

EMITTER_POSITION_FUNC(BattleAnimUtil_GetEmitterPositionKind0, 0)
EMITTER_POSITION_FUNC(BattleAnimUtil_GetEmitterPositionKind1, 1)
EMITTER_POSITION_FUNC(BattleAnimUtil_GetEmitterPositionKind2, 2)
EMITTER_POSITION_FUNC(BattleAnimUtil_GetEmitterPositionKind3, 3)
EMITTER_POSITION_FUNC(BattleAnimUtil_GetEmitterPositionKind4, 4)
EMITTER_POSITION_FUNC(BattleAnimUtil_GetEmitterPositionKind5, 5)
EMITTER_POSITION_FUNC(BattleAnimUtil_GetEmitterPositionKind6, 6)
EMITTER_POSITION_FUNC(BattleAnimUtil_GetEmitterPositionKind7, 7)
EMITTER_POSITION_FUNC(BattleAnimUtil_GetEmitterPositionKind8, 8)
EMITTER_POSITION_FUNC(BattleAnimUtil_GetEmitterPositionKind9, 9)
EMITTER_POSITION_FUNC(BattleAnimUtil_GetEmitterPositionKind10, 10)
EMITTER_POSITION_FUNC(BattleAnimUtil_GetEmitterPositionKind11, 11)

BATTLER_EMITTER_POSITION_FUNC(BattleAnimUtil_GetBattlerEmitterPositionKind0, BattleAnimUtil_GetEmitterPositionKind0)
BATTLER_EMITTER_POSITION_FUNC(BattleAnimUtil_GetBattlerEmitterPositionKind1, BattleAnimUtil_GetEmitterPositionKind1)
BATTLER_EMITTER_POSITION_FUNC(BattleAnimUtil_GetBattlerEmitterPositionKind2, BattleAnimUtil_GetEmitterPositionKind2)
BATTLER_EMITTER_POSITION_FUNC(BattleAnimUtil_GetBattlerEmitterPositionKind3, BattleAnimUtil_GetEmitterPositionKind3)
BATTLER_EMITTER_POSITION_FUNC(BattleAnimUtil_GetBattlerEmitterPositionKind4, BattleAnimUtil_GetEmitterPositionKind4)
BATTLER_EMITTER_POSITION_FUNC(BattleAnimUtil_GetBattlerEmitterPositionKind5, BattleAnimUtil_GetEmitterPositionKind5)
BATTLER_EMITTER_POSITION_FUNC(BattleAnimUtil_GetBattlerEmitterPositionKind6, BattleAnimUtil_GetEmitterPositionKind6)
BATTLER_EMITTER_POSITION_FUNC(BattleAnimUtil_GetBattlerEmitterPositionKind7, BattleAnimUtil_GetEmitterPositionKind7)
BATTLER_EMITTER_POSITION_FUNC(BattleAnimUtil_GetBattlerEmitterPositionKind8, BattleAnimUtil_GetEmitterPositionKind8)
BATTLER_EMITTER_POSITION_FUNC(BattleAnimUtil_GetBattlerEmitterPositionKind9, BattleAnimUtil_GetEmitterPositionKind9)
BATTLER_EMITTER_POSITION_FUNC(BattleAnimUtil_GetBattlerEmitterPositionKind10, BattleAnimUtil_GetEmitterPositionKind10)
BATTLER_EMITTER_POSITION_FUNC(BattleAnimUtil_GetBattlerEmitterPositionKind11, BattleAnimUtil_GetEmitterPositionKind11)

void BattleAnimUtil_GetEmitterHighPosition(VecFx32 *pos) {
    pos->x = 0;
    pos->y = 0x68D0;
    pos->z = 0;
}

void BattleAnimUtil_GetEmitterPositionKind0Alt(int battlerType, VecFx32 *pos, int unused, int perspective) {
    BattleAnimUtil_GetEmitterPositionKind0(battlerType, pos, unused, perspective);
}

void BattleAnimUtil_GetCameraUp(BOOL flipped, VecFx32 *up) {
    if (!flipped) {
        ParticleSystem_GetDefaultCameraUp(up);
    } else {
        *up = gBattleAnimFlippedCameraUp;
    }
}

void BattleAnimUtil_SetBlendWithBattleBg(BattleAnimSystem *system, int eva, int evb) {
    if (eva == -1) {
        eva = 26;
    }
    if (evb == -1) {
        evb = 5;
    }
    int plane2 = (1 << BattleAnimSystem_GetBgMaskLayer(system, BATTLE_ANIM_BG_BATTLE)) | GX_BLEND_PLANEMASK_BG0;
    G2_SetBlendAlpha(GX_BLEND_PLANEMASK_NONE, plane2, eva, evb);
}

void BattleAnimUtil_SetBlendWithMask(BattleAnimSystem *system, int plane2, int eva, int evb) {
    if (eva == -1) {
        eva = 26;
    }
    if (evb == -1) {
        evb = 5;
    }
    G2_SetBlendAlpha(GX_BLEND_PLANEMASK_NONE, plane2, eva, evb);
}

void BattleAnimUtil_SetBlendBgOverBattleBg(BattleAnimSystem *system, int eva, int evb) {
    if (eva == -1) {
        eva = 26;
    }
    if (evb == -1) {
        evb = 5;
    }
    int plane2 = (1 << BattleAnimSystem_GetBgMaskLayer(system, BATTLE_ANIM_BG_BATTLE)) | GX_BLEND_PLANEMASK_BG0 | GX_BLEND_PLANEMASK_OBJ;
    int plane1 = 1 << BattleAnimSystem_GetBgMaskLayer(system, BATTLE_ANIM_BG_EFFECT);
    G2_SetBlendAlpha(plane1, plane2, eva, evb);
}

void BattleAnimUtil_SetWindowInsidePlanes(BattleAnimSystem *system, int window, BOOL effect) {
    if (window == 0) {
        G2_SetWnd0InsidePlane((1 << BattleAnimSystem_GetBgMaskLayer(system, BATTLE_ANIM_BG_BATTLE)) | (1 << BattleAnimSystem_GetBgMaskLayer(system, BATTLE_ANIM_BG_WINDOW)) | (1 << BattleAnimSystem_GetBgMaskLayer(system, BATTLE_ANIM_BG_EFFECT)) | GX_WND_PLANEMASK_BG0 | GX_WND_PLANEMASK_OBJ, effect);
    } else {
        G2_SetWnd1InsidePlane((1 << BattleAnimSystem_GetBgMaskLayer(system, BATTLE_ANIM_BG_BATTLE)) | (1 << BattleAnimSystem_GetBgMaskLayer(system, BATTLE_ANIM_BG_WINDOW)) | (1 << BattleAnimSystem_GetBgMaskLayer(system, BATTLE_ANIM_BG_EFFECT)) | GX_WND_PLANEMASK_BG0 | GX_WND_PLANEMASK_OBJ, effect);
    }
    G2_SetWndOutsidePlane((1 << BattleAnimSystem_GetBgMaskLayer(system, BATTLE_ANIM_BG_WINDOW)) | (1 << BattleAnimSystem_GetBgMaskLayer(system, BATTLE_ANIM_BG_EFFECT)) | GX_WND_PLANEMASK_BG0 | GX_WND_PLANEMASK_OBJ, TRUE);
}

void BattleAnimUtil_GetPicPosition(Pokepic *pokepic, s16 *pos) {
    if (pokepic == NULL) {
        pos[0] = 0;
        pos[1] = 0;
        return;
    }
    if (!Pokepic_IsActive(pokepic)) {
        pos[0] = 0;
        pos[1] = 0;
        return;
    }
    pos[0] = Pokepic_GetAttr(pokepic, POKEPIC_X);
    pos[1] = Pokepic_GetAttr(pokepic, POKEPIC_Y);
}

static void BattleAnimUtil_GetSpritePosition(ManagedSprite *sprite, s16 *pos) {
    ManagedSprite_GetPositionXY(sprite, &pos[0], &pos[1]);
}

void BattleAnimUtil_InitCommonWork(BattleAnimSystem *system, BattleAnimCommonWork *work) {
    work->state[0] = 0;
    work->state[1] = 0;
    work->state[2] = 0;
    work->state[3] = 0;
    work->system = system;
    work->spriteSystem = BattleAnimSystem_GetSpriteSystem(system);
    work->battlerSpriteManager = BattleAnimSystem_GetBattlerSpriteManager(system);
    work->spriteManager = BattleAnimSystem_GetFirstSpriteManager(system);
    work->bgConfig = BattleAnimSystem_GetBgConfig(system);
    work->paletteData = BattleAnimSystem_GetPaletteData(system);
}

#ifdef PLATFORM_PC
static void BattleAnimTriple_CollectPic(BattleAnimSystem *system, int battler, BattleAnimTarget *targets, int *count) {
    Pokepic *pokepic = BattleAnimSystem_GetBattlerPokepic(system, battler);
    for (int i = 0; i < *count; i++) {
        if (targets[i].battler == battler) {
            return;
        }
    }
    if (pokepic != NULL) {
        targets[*count].pokepic = pokepic;
        targets[*count].battler = battler;
        BattleAnimUtil_GetPicPosition(pokepic, targets[*count].pos);
        (*count)++;
    }
}

// Both partners of battler, or the first one.
static void BattleAnimTriple_CollectPartners(BattleAnimSystem *system, int battler, BOOL both, BattleAnimTarget *targets, int *count) {
    int partner = BattleAnimUtil_GetPartnerBattler(system, battler);
    if (partner == battler) {
        return;
    }
    BattleAnimTriple_CollectPic(system, partner, targets, count);
    for (int i = 0; both && i < BATTLER_MAX; i++) {
        int type = BattleAnimSystem_GetBattlerType(system, i);
        if (i != battler && type < BATTLER_TYPE_MAX && BattleAnimUtil_GetBattlerSide(system, i) == BattleAnimUtil_GetBattlerSide(system, battler)) {
            BattleAnimTriple_CollectPic(system, i, targets, count);
        }
    }
}

static void BattleAnimTriple_CollectPicsByFlags(BattleAnimSystem *system, u32 flags, BOOL both, BattleAnimTarget *targets, int *count) {
    int attacker = BattleAnimSystem_GetAttacker(system);
    int defender = BattleAnimSystem_GetDefender(system);

    *count = 0;
    if (flags & (BATTLE_ANIM_ROLE_ALL | BATTLE_ANIM_ROLE_ALL_BUT_ATTACKER)) {
        if (flags & BATTLE_ANIM_ROLE_ALL) {
            BattleAnimTriple_CollectPic(system, attacker, targets, count);
        }
        for (int i = 0; i < BATTLER_MAX; i++) {
            if (i != attacker) {
                BattleAnimTriple_CollectPic(system, i, targets, count);
            }
        }
        return;
    }
    if (flags & BATTLE_ANIM_ROLE_ATTACKER) {
        BattleAnimTriple_CollectPic(system, attacker, targets, count);
    }
    if (flags & BATTLE_ANIM_ROLE_ATTACKER_PARTNER) {
        BattleAnimTriple_CollectPartners(system, attacker, both, targets, count);
    }
    if (flags & BATTLE_ANIM_ROLE_DEFENDER) {
        BattleAnimTriple_CollectPic(system, defender, targets, count);
    }
    if (flags & BATTLE_ANIM_ROLE_DEFENDER_PARTNER) {
        BattleAnimTriple_CollectPartners(system, defender, both, targets, count);
    }
}
#endif

// For targets with room for BATTLER_MAX: with both partners in a triple battle.
void BattleAnimUtil_CollectAllPicsByFlags(BattleAnimSystem *system, u32 flags, BattleAnimTarget *targets, int *count) {
#ifdef PLATFORM_PC
    if (PcTriple_On()) {
        BattleAnimTriple_CollectPicsByFlags(system, flags, TRUE, targets, count);
        return;
    }
#endif
    BattleAnimUtil_CollectPicsByFlags(system, flags, targets, count);
}

void BattleAnimUtil_CollectPicsByFlags(BattleAnimSystem *system, u32 flags, BattleAnimTarget *targets, int *count) {
    u32 attacker;
    u32 partner;
    u32 opponent;
    u32 opponentPartner;

#ifdef PLATFORM_PC
    if (PcTriple_On()) {
        BattleAnimTriple_CollectPicsByFlags(system, flags, FALSE, targets, count);
        return;
    }
#endif
    *count = 0;
    if ((flags & BATTLE_ANIM_ROLE_ALL) == BATTLE_ANIM_ROLE_ALL) {
        attacker = BattleAnimSystem_GetAttacker(system);
        targets[*count].pokepic = BattleAnimSystem_GetBattlerPokepic(system, attacker);
        if (targets[*count].pokepic != NULL) {
            targets[*count].battler = attacker;
            BattleAnimUtil_GetPicPosition(targets[*count].pokepic, targets[*count].pos);
            (*count)++;
        }

        partner = BattleAnimUtil_GetPartnerBattler(system, attacker);
        targets[*count].pokepic = BattleAnimSystem_GetBattlerPokepic(system, partner);
        if (targets[*count].pokepic != NULL) {
            targets[*count].battler = partner;
            BattleAnimUtil_GetPicPosition(targets[*count].pokepic, targets[*count].pos);
            (*count)++;
        }

        opponent = BattleAnimUtil_FindBattlerByType(system, BattleAnimUtil_GetOpposingBattlerType(BattleAnimSystem_GetBattlerType(system, attacker)));
        targets[*count].pokepic = BattleAnimSystem_GetBattlerPokepic(system, opponent);
        if (targets[*count].pokepic != NULL) {
            targets[*count].battler = opponent;
            BattleAnimUtil_GetPicPosition(targets[*count].pokepic, targets[*count].pos);
            (*count)++;
        }

        opponentPartner = BattleAnimUtil_GetPartnerBattler(system, opponent);
        targets[*count].pokepic = BattleAnimSystem_GetBattlerPokepic(system, opponentPartner);
        if (targets[*count].pokepic != NULL) {
            targets[*count].battler = opponentPartner;
            BattleAnimUtil_GetPicPosition(targets[*count].pokepic, targets[*count].pos);
            (*count)++;
        }
        return;
    }

    if ((flags & BATTLE_ANIM_ROLE_ALL_BUT_ATTACKER) == BATTLE_ANIM_ROLE_ALL_BUT_ATTACKER) {
        attacker = BattleAnimSystem_GetAttacker(system);
        partner = BattleAnimUtil_GetPartnerBattler(system, attacker);
        if (partner != attacker) {
            targets[*count].pokepic = BattleAnimSystem_GetBattlerPokepic(system, partner);
            if (targets[*count].pokepic != NULL) {
                targets[*count].battler = partner;
                BattleAnimUtil_GetPicPosition(targets[*count].pokepic, targets[*count].pos);
                (*count)++;
            }
        }

        opponent = BattleAnimUtil_FindBattlerByType(system, BattleAnimUtil_GetOpposingBattlerType(BattleAnimSystem_GetBattlerType(system, attacker)));
        if (opponent != attacker) {
            targets[*count].pokepic = BattleAnimSystem_GetBattlerPokepic(system, opponent);
            if (targets[*count].pokepic != NULL) {
                targets[*count].battler = opponent;
                BattleAnimUtil_GetPicPosition(targets[*count].pokepic, targets[*count].pos);
                (*count)++;
            }
        }

        opponentPartner = BattleAnimUtil_GetPartnerBattler(system, opponent);
        if (opponentPartner != attacker) {
            targets[*count].pokepic = BattleAnimSystem_GetBattlerPokepic(system, opponentPartner);
            if (targets[*count].pokepic != NULL) {
                targets[*count].battler = opponentPartner;
                BattleAnimUtil_GetPicPosition(targets[*count].pokepic, targets[*count].pos);
                (*count)++;
            }
        }
        return;
    }

    if ((flags & BATTLE_ANIM_ROLE_ATTACKER) == BATTLE_ANIM_ROLE_ATTACKER) {
        targets[*count].pokepic = BattleAnimSystem_GetBattlerPokepic(system, BattleAnimSystem_GetAttacker(system));
        if (targets[*count].pokepic != NULL) {
            targets[*count].battler = BattleAnimSystem_GetAttacker(system);
            BattleAnimUtil_GetPicPosition(targets[*count].pokepic, targets[*count].pos);
            (*count)++;
        }
    }

    if (BattleAnimSystem_IsDoubleBattle(system) == TRUE && (flags & BATTLE_ANIM_ROLE_ATTACKER_PARTNER) == BATTLE_ANIM_ROLE_ATTACKER_PARTNER) {
        targets[*count].pokepic = BattleAnimSystem_GetBattlerPokepic(system, BattleAnimUtil_GetPartnerBattler(system, BattleAnimSystem_GetAttacker(system)));
        if (targets[*count].pokepic != NULL) {
            targets[*count].battler = BattleAnimUtil_GetPartnerBattler(system, BattleAnimSystem_GetAttacker(system));
            BattleAnimUtil_GetPicPosition(targets[*count].pokepic, targets[*count].pos);
            (*count)++;
        }
    }

    if ((flags & BATTLE_ANIM_ROLE_DEFENDER) == BATTLE_ANIM_ROLE_DEFENDER) {
        targets[*count].pokepic = BattleAnimSystem_GetBattlerPokepic(system, BattleAnimSystem_GetDefender(system));
        if (targets[*count].pokepic != NULL) {
            targets[*count].battler = BattleAnimSystem_GetDefender(system);
            BattleAnimUtil_GetPicPosition(targets[*count].pokepic, targets[*count].pos);
            (*count)++;
        }
    }

    if (BattleAnimSystem_IsDoubleBattle(system) == TRUE && (flags & BATTLE_ANIM_ROLE_DEFENDER_PARTNER) == BATTLE_ANIM_ROLE_DEFENDER_PARTNER) {
        targets[*count].pokepic = BattleAnimSystem_GetBattlerPokepic(system, BattleAnimUtil_GetPartnerBattler(system, BattleAnimSystem_GetDefender(system)));
        if (targets[*count].pokepic != NULL) {
            targets[*count].battler = BattleAnimUtil_GetPartnerBattler(system, BattleAnimSystem_GetDefender(system));
            BattleAnimUtil_GetPicPosition(targets[*count].pokepic, targets[*count].pos);
            (*count)++;
        }
    }
}

// flags 0x02, 0x04, 0x08, 0x10: one more of the effect sprites 0..3
void BattleAnimUtil_CollectSpritesByFlags(BattleAnimSystem *system, u32 flags, BattleAnimTarget *targets, int *count) {
    *count = 0;
    if ((flags & BATTLE_ANIM_ROLE_ATTACKER) == BATTLE_ANIM_ROLE_ATTACKER) {
        targets[*count].sprite = BattleAnimSystem_GetBattlerSprite(system, *count);
        BattleAnimUtil_GetSpritePosition(targets[*count].sprite, targets[*count].pos);
        (*count)++;
    }
    if ((flags & BATTLE_ANIM_ROLE_ATTACKER_PARTNER) == BATTLE_ANIM_ROLE_ATTACKER_PARTNER) {
        targets[*count].sprite = BattleAnimSystem_GetBattlerSprite(system, *count);
        BattleAnimUtil_GetSpritePosition(targets[*count].sprite, targets[*count].pos);
        (*count)++;
    }
    if ((flags & BATTLE_ANIM_ROLE_DEFENDER) == BATTLE_ANIM_ROLE_DEFENDER) {
        targets[*count].sprite = BattleAnimSystem_GetBattlerSprite(system, *count);
        BattleAnimUtil_GetSpritePosition(targets[*count].sprite, targets[*count].pos);
        (*count)++;
    }
    if ((flags & BATTLE_ANIM_ROLE_DEFENDER_PARTNER) == BATTLE_ANIM_ROLE_DEFENDER_PARTNER) {
        targets[*count].sprite = BattleAnimSystem_GetBattlerSprite(system, *count);
        BattleAnimUtil_GetSpritePosition(targets[*count].sprite, targets[*count].pos);
        (*count)++;
    }
}

void *BattleAnimUtil_AllocWork(BattleAnimSystem *system, u32 size) {
    void *work;
    GF_ASSERT(system != NULL);
    work = Heap_Alloc(BattleAnimSystem_GetHeapID(system), size);
    GF_ASSERT(work != NULL);
    memset(work, 0, size);
    return work;
}

void BattleAnimUtil_FreeWork(void *work) {
    GF_ASSERT(work != NULL);
    Heap_Free(work);
}
