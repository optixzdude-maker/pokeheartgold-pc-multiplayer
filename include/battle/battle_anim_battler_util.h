#ifndef POKEHEARTGOLD_BATTLE_BATTLE_ANIM_BATTLER_UTIL_H
#define POKEHEARTGOLD_BATTLE_BATTLE_ANIM_BATTLER_UTIL_H

// Battle animation helpers shared by the effect functions (battler types and positions, emitter
// positions, blend/window setup, target collection, work allocation).

#include "overlay_07.h"

// BattleAnimUtil_GetBattlerSide
#define BATTLE_ANIM_SIDE_PLAYER 3
#define BATTLE_ANIM_SIDE_ENEMY  4

typedef struct BattleAnimPosition {
    s16 x;
    s16 y;
} BattleAnimPosition;

// Common head of the effect work structs (BattleAnimUtil_InitCommonWork)
typedef struct BattleAnimCommonWork {
    u8 state[4];
    BattleAnimSystem *system;
    SpriteSystem *spriteSystem;
    SpriteManager *battlerSpriteManager;
    SpriteManager *spriteManager;
    BgConfig *bgConfig;
    PaletteData *paletteData;
} BattleAnimCommonWork;

// Battler roles of the effect arguments (BattleAnimUtil_CollectPicsByFlags flags); the partners count in double
// battles only
#define BATTLE_ANIM_ROLE_ATTACKER         (1 << 1)
#define BATTLE_ANIM_ROLE_ATTACKER_PARTNER (1 << 2)
#define BATTLE_ANIM_ROLE_DEFENDER         (1 << 3)
#define BATTLE_ANIM_ROLE_DEFENDER_PARTNER (1 << 4)
#define BATTLE_ANIM_ROLE_ALL_BUT_ATTACKER (1 << 5)
#define BATTLE_ANIM_ROLE_ALL              (1 << 6)

// One target of an effect (BattleAnimUtil_CollectPicsByFlags / CollectSpritesByFlags)
typedef struct BattleAnimTarget {
    u32 unk_00;
    s16 pos[2];
    Pokepic *pokepic;
    ManagedSprite *sprite;
    int battler;
} BattleAnimTarget;

typedef struct BattleAnimBattlerTypePositions {
    BattleAnimPosition positions[6];
} BattleAnimBattlerTypePositions;

// [battler type][kind * 2 + particle perspective type]
typedef struct BattleAnimEmitterPositions {
    VecFx32 positions[8][24];
} BattleAnimEmitterPositions;

extern const VecFx32 gBattleAnimFlippedCameraUp;
extern const BattleAnimBattlerTypePositions gBattleAnimBattlerTypePositions;
extern const BattleAnimEmitterPositions gBattleAnimEmitterPositions;

int BattleAnimUtil_GetBattlerType(BattleAnimSystem *system, int battler);
int BattleAnimUtil_GetBattlerSide(BattleAnimSystem *system, int battler);
int BattleAnimUtil_GetPartnerBattler(BattleAnimSystem *system, int battler);
int BattleAnimUtil_GetOpposingBattlerType(int battlerType);
// The battler types for tables and checks that know two places per side. In a triple battle the two stand for two of
// the three: for battlers of one side the one on the left and the one on the right.
void BattleAnimUtil_GetPairTypes(BattleAnimSystem *system, int battlerA, int battlerB, int *typeA, int *typeB);
// The same for a battler and its partner: who of them is in front.
int BattleAnimUtil_GetTypeBesidePartner(BattleAnimSystem *system, int battler);
void BattleAnimUtil_GetBattlerTypePosition(int battlerType, int unused, BattleAnimPosition *pos);
void BattleAnimUtil_GetBattlerPosition(BattleAnimSystem *system, int battler, BattleAnimPosition *pos);
void BattleAnimUtil_GetEmitterPositionKind0(int battlerType, VecFx32 *pos, int unused, int perspective);
void BattleAnimUtil_GetEmitterPositionKind1(int battlerType, VecFx32 *pos, int unused, int perspective);
void BattleAnimUtil_GetEmitterPositionKind2(int battlerType, VecFx32 *pos, int unused, int perspective);
void BattleAnimUtil_GetEmitterPositionKind3(int battlerType, VecFx32 *pos, int unused, int perspective);
void BattleAnimUtil_GetEmitterPositionKind4(int battlerType, VecFx32 *pos, int unused, int perspective);
void BattleAnimUtil_GetEmitterPositionKind5(int battlerType, VecFx32 *pos, int unused, int perspective);
void BattleAnimUtil_GetEmitterPositionKind6(int battlerType, VecFx32 *pos, int unused, int perspective);
void BattleAnimUtil_GetEmitterPositionKind7(int battlerType, VecFx32 *pos, int unused, int perspective);
void BattleAnimUtil_GetEmitterPositionKind8(int battlerType, VecFx32 *pos, int unused, int perspective);
void BattleAnimUtil_GetEmitterPositionKind9(int battlerType, VecFx32 *pos, int unused, int perspective);
void BattleAnimUtil_GetEmitterPositionKind10(int battlerType, VecFx32 *pos, int unused, int perspective);
void BattleAnimUtil_GetEmitterPositionKind11(int battlerType, VecFx32 *pos, int unused, int perspective);
void BattleAnimUtil_GetBattlerEmitterPositionKind0(BattleAnimSystem *system, int battler, VecFx32 *pos);
void BattleAnimUtil_GetBattlerEmitterPositionKind1(BattleAnimSystem *system, int battler, VecFx32 *pos);
void BattleAnimUtil_GetBattlerEmitterPositionKind2(BattleAnimSystem *system, int battler, VecFx32 *pos);
void BattleAnimUtil_GetBattlerEmitterPositionKind3(BattleAnimSystem *system, int battler, VecFx32 *pos);
void BattleAnimUtil_GetBattlerEmitterPositionKind4(BattleAnimSystem *system, int battler, VecFx32 *pos);
void BattleAnimUtil_GetBattlerEmitterPositionKind5(BattleAnimSystem *system, int battler, VecFx32 *pos);
void BattleAnimUtil_GetBattlerEmitterPositionKind6(BattleAnimSystem *system, int battler, VecFx32 *pos);
void BattleAnimUtil_GetBattlerEmitterPositionKind7(BattleAnimSystem *system, int battler, VecFx32 *pos);
void BattleAnimUtil_GetBattlerEmitterPositionKind8(BattleAnimSystem *system, int battler, VecFx32 *pos);
void BattleAnimUtil_GetBattlerEmitterPositionKind9(BattleAnimSystem *system, int battler, VecFx32 *pos);
void BattleAnimUtil_GetBattlerEmitterPositionKind10(BattleAnimSystem *system, int battler, VecFx32 *pos);
void BattleAnimUtil_GetBattlerEmitterPositionKind11(BattleAnimSystem *system, int battler, VecFx32 *pos);
void BattleAnimUtil_GetEmitterHighPosition(VecFx32 *pos);
void BattleAnimUtil_GetEmitterPositionKind0Alt(int battlerType, VecFx32 *pos, int unused, int perspective);
void BattleAnimUtil_GetCameraUp(BOOL flipped, VecFx32 *up);
void BattleAnimUtil_SetBlendWithBattleBg(BattleAnimSystem *system, int eva, int evb);
void BattleAnimUtil_SetBlendWithMask(BattleAnimSystem *system, int plane2, int eva, int evb);
void BattleAnimUtil_SetBlendBgOverBattleBg(BattleAnimSystem *system, int eva, int evb);
void BattleAnimUtil_SetWindowInsidePlanes(BattleAnimSystem *system, int window, BOOL effect);
void BattleAnimUtil_GetPicPosition(Pokepic *pokepic, s16 *pos);
void BattleAnimUtil_InitCommonWork(BattleAnimSystem *system, BattleAnimCommonWork *work);
void BattleAnimUtil_CollectPicsByFlags(BattleAnimSystem *system, u32 flags, BattleAnimTarget *targets, int *count);
void BattleAnimUtil_CollectSpritesByFlags(BattleAnimSystem *system, u32 flags, BattleAnimTarget *targets, int *count);
void BattleAnimUtil_CollectAllPicsByFlags(BattleAnimSystem *system, u32 flags, BattleAnimTarget *targets, int *count);
void *BattleAnimUtil_AllocWork(BattleAnimSystem *system, u32 size);
void BattleAnimUtil_FreeWork(void *work);

enum HeapID BattleAnimSystem_GetHeapID(BattleAnimSystem *system);

#ifdef PLATFORM_PC
// Triple battles (PcTriple_On): the tables of the animations end with the battler types of a double battle, and the
// Pokemon stand at other places.
void BattleAnimTriple_DropOldPics(Pokepic *pokepics[BATTLER_MAX]);
int BattleAnimTriple_GetTableType(int battlerType);
int BattleAnimTriple_GetDrawPriority(int battlerType);
int BattleAnimTriple_GetSlotBattler(BattleAnimSystem *system, BOOL enemy, int slot);
void BattleAnimTriple_GetOffset(int battlerType, int tableType, int *dx, int *dy);
void BattleAnimTriple_MovePosition(int battlerType, VecFx32 *pos);
void BattleAnimTriple_TurnAxis(BattleAnimSystem *system, int battlerA, int battlerB, VecFx16 *axis);
#endif

#endif // POKEHEARTGOLD_BATTLE_BATTLE_ANIM_BATTLER_UTIL_H
