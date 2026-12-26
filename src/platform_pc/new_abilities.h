/*
 * new_abilities.h - what the abilities of generations 5 to 9 do in battle
 * (PC only). Those without a use in new_abilities.c have a name and a text but no effect yet.
 */
#ifndef PHG_NEW_ABILITIES_H
#define PHG_NEW_ABILITIES_H

#include "battle/battle.h"

#include "expansion_ids.h"

/* The type a move takes from its user's ability, 0: its own. */
int PcAbility_MoveType(BattleContext *ctx, int battlerId, int moveNo);
/* An ability that acts like an older one, as that one. */
int PcAbility_Alias(int ability);
/* The ability as it is; GetBattlerAbility gives the older one it acts like. */
/* Neutralizing Gas is there */
BOOL PcAbility_IsGassed(BattleContext *ctx, int battlerId);
/* a foe keeps it from eating berries */
BOOL PcAbility_IsUnnerved(BattleContext *ctx, int battlerId);
int PcAbility_Of(BattleContext *ctx, int battlerId);
/* Changes the numbers of the damage formula. */
typedef struct {
    u16 *power, *atk, *def, *spAtk, *spDef;
} PcDamage;
void PcAbility_Damage(BattleSystem *battleSystem, BattleContext *ctx, int attacker, int target, int moveNo, int moveType, u32 fieldCondition, PcDamage *d);
/* The last factor, once the effectiveness is known. */
int PcAbility_FinalDamage(BattleSystem *battleSystem, BattleContext *ctx, int attacker, int target, int moveNo, int moveType, int damage, u32 moveStatus);
int PcAbility_Priority(BattleContext *ctx, int battlerId, int moveNo);
BOOL PcAbility_DoublesSpeed(BattleContext *ctx, int battlerId, int ability, u32 fieldCondition);
/* Protosynthesis and Quark Drive, if speed is its best */
int PcAbility_Speed(BattleContext *ctx, int battlerId, int speed);
/* The move of now touches its target: Long Reach never does. */
BOOL PcAbility_Touches(BattleContext *ctx);
/* A move that does nothing to this target: the script that says so, 0: none. */
int PcAbility_Immunity(BattleSystem *battleSystem, BattleContext *ctx, int attacker, int target, int moveType);
int PcAbility_OnEntry(BattleSystem *battleSystem, BattleContext *ctx);
BOOL PcAbility_OnHit(BattleSystem *battleSystem, BattleContext *ctx, int *script);
BOOL PcAbility_TurnEnd(BattleSystem *battleSystem, BattleContext *ctx, int battlerId, int *script);
/* A change of a stat, after Contrary; may be 0: Mirror Armor and the like. */
int PcAbility_StatChange(BattleSystem *battleSystem, BattleContext *ctx, int stat, int change);
/* Before a move: Protean, Stance Change. */
BOOL PcAbility_BeforeMove(BattleSystem *battleSystem, BattleContext *ctx);
/* Before damage: Disguise, Ice Face. */
BOOL PcAbility_TakeHit(BattleSystem *battleSystem, BattleContext *ctx);
void PcAbility_SwitchOut(BattleSystem *battleSystem, BattleContext *ctx, int battlerId);
/* Flower Veil, its own or its partner's, keeps this one's stats up. */
BOOL PcAbility_IsVeiled(BattleContext *ctx, int battlerId);
/* Stalwart, Propeller Tail: nobody can draw its moves. */
BOOL PcAbility_KeepsTarget(BattleContext *ctx, int battlerId);
BOOL PcAbility_BlocksStatus(BattleContext *ctx, int battlerId, int status);

#endif /* PHG_NEW_ABILITIES_H */
