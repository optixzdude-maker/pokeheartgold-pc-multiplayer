#ifndef POKEHEARTGOLD_OVERLAY_07_H
#define POKEHEARTGOLD_OVERLAY_07_H

#include "battle/battle.h"

void BallThrow_SetBallAnimation(BallThrow *data, s32 ballAnim);
BOOL BallThrow_IsBallAnimationPlaying(BallThrow *data, s32 ballAnim_Unused); // IsBallAnimationPlaying?
BallThrow *BallThrow_New(BallThrowParams *ballParams);                      // unkBallData_Init?
void BallThrow_Delete(BallThrow *data);                                      // unkBallData_Destroy?
s32 BallThrow_GetMode(BallThrow *data);

// The move animation system

typedef struct BattleAnimSystem BattleAnimSystem;
typedef struct BattleAnimBattlerSprites BattleAnimBattlerSprites;
struct MoveAnimData;

// The battle background's graphics (BG3), restored after a move background
typedef struct BattleAnimBgGraphics {
    NarcId narcId;
    int charMember;
    int paletteMember;
    int screenMember;
    int palettePos;
    int paletteCount;
} BattleAnimBgGraphics;

// What the battle passes to BattleAnimSystem_StartMove besides the move packet
typedef struct BattleAnimSetup {
    SpriteSystem *spriteSystem;
    BgConfig *bgConfig;
    PaletteData *paletteData;
    MonPicData *picData[BATTLER_MAX];
    u8 battlerTypes[BATTLER_MAX];
    Pokepic *pokepics[BATTLER_MAX];
    u32 battleType;
    u16 species[BATTLER_MAX];
    u8 genders[BATTLER_MAX];
    u8 shiny[BATTLER_MAX];
    u8 forms[BATTLER_MAX];
    u32 personalities[BATTLER_MAX];
    u32 moveEffectFlags[BATTLER_MAX];
    NarcId scriptNarc;
    BattleAnimBgGraphics battleBg;
    SOUND_CHATOT *chatotCry;
    u8 *battleBgTiles;
    u16 *battleBgPalette;
} BattleAnimSetup; // size: 0x90

BattleAnimSystem *BattleAnimSystem_New(enum HeapID heapId);
BOOL BattleAnimSystem_Delete(BattleAnimSystem *system);
BOOL BattleAnimSystem_StartMove(BattleAnimSystem *system, struct MoveAnimData *animData, u16 move, BattleAnimSetup *setup);
BOOL BattleAnimSystem_Execute(BattleAnimSystem *system);
BOOL BattleAnimSystem_IsActive(BattleAnimSystem *system);
BOOL BattleAnimSystem_EndMove(BattleAnimSystem *system);
enum HeapID BattleAnimSystem_GetHeapID(BattleAnimSystem *system);
BattleAnimBattlerSprites *BattleAnimBattlerSprites_New(BattleSystem *battleSystem, enum HeapID heapId, int battler);
BattleAnimBattlerSprites *BattleAnimBattlerSprites_NewAll(BattleSystem *battleSystem, enum HeapID heapId);
void BattleAnimBattlerSprites_Free(BattleAnimBattlerSprites *sprites);
void BattleAnimBattlerSprites_Free2(BattleAnimBattlerSprites *sprites, int battler);

#endif // POKEHEARTGOLD_OVERLAY_07_H
