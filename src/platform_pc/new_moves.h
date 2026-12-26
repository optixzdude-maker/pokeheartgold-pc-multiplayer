/*
 * new_moves.h - what the moves of generations 5 to 9 need beyond their scripts
 * in expansion.pak (PC only).
 */
#ifndef PHG_NEW_MOVES_H
#define PHG_NEW_MOVES_H

#include "battle/battle.h"

#include "new_abilities.h"

/* as in hg-engine's scripts */
enum {
    PC_TERRAIN_NONE,
    PC_TERRAIN_GRASSY,
    PC_TERRAIN_MISTY,
    PC_TERRAIN_ELECTRIC,
    PC_TERRAIN_PSYCHIC,
};
#define PC_FIRST_NEW_COMMAND 1225

/* Runs a script command that only hg-engine has. */
BOOL PcMoves_Command(BattleSystem *battleSystem, BattleContext *ctx);
/* The type a move has now, 0: its own. */
int PcMoves_Type(BattleContext *ctx, int battlerId, int moveNo);
/* It cannot work now; called before the move's script. */
BOOL PcMoves_Fails(BattleSystem *battleSystem, BattleContext *ctx);
/* Changes the numbers of the damage formula. */
void PcMoves_Damage(BattleSystem *battleSystem, BattleContext *ctx, int attacker, int target, int moveNo, int moveType, u32 fieldCondition, PcDamage *d);
/* 1: always critical, 0: by chance. */
int PcMoves_AlwaysCritical(BattleContext *ctx, int attacker, int target);
/* As Thunder: never misses in the rain. */
BOOL PcMoves_HitsInRain(int effect);
/* Protect and all that came after it. */
BOOL PcMoves_IsProtect(BattleContext *ctx, int moveNo);
/* A move that takes a turn to charge. */
BOOL PcMoves_IsCharged(int effect);
int PcMoves_Priority(BattleContext *ctx, int battlerId, int moveNo);
BOOL PcMoves_IsGrounded(BattleContext *ctx, int battlerId);
/* The healing and the end of a terrain; TRUE: a script was started. */
BOOL PcMoves_TurnEnd(BattleSystem *battleSystem, BattleContext *ctx);
/* Sticky Web; TRUE: *script. */
BOOL PcMoves_OnEntry(BattleSystem *battleSystem, BattleContext *ctx, int *script);
/* Rapid Spin and Defog. */
void PcMoves_ClearHazards(BattleContext *ctx, int side);
/* The Pokemon left or came. */
void PcMoves_ResetBattler(BattleContext *ctx, int battlerId);
/* Terrains and abilities that keep a status away; `script` is that of the effect. */
BOOL PcMoves_BlocksEffect(BattleContext *ctx, int battlerId, int script);

#endif /* PHG_NEW_MOVES_H */
