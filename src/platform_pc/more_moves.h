/*
 * more_moves.h - the moves and abilities of later generations that need more than
 * a number changed: rooms, a third type, copies of a move, stolen items
 * (PC only, needs expansion.pak).
 */
#ifndef PHG_MORE_MOVES_H
#define PHG_MORE_MOVES_H

#include "battle/battle.h"

/* ---- called by new_moves.c and new_abilities.c */
/* The script command of the moves done here (OWN_MOVE in tools/expansion/battle_data.py). FALSE: it fails. */
BOOL PcMore_Move(BattleSystem *battleSystem, BattleContext *ctx);
/* It cannot work now. */
BOOL PcMore_Fails(BattleSystem *battleSystem, BattleContext *ctx);
/* What was put off until a script can run: 0 or the script. */
int PcMore_Pending(BattleSystem *battleSystem, BattleContext *ctx);
/* Shields that hurt who touched them, Cheek Pouch and the like: 0 or a script. */
int PcMore_Watch(BattleSystem *battleSystem, BattleContext *ctx);
int PcMore_Entry(BattleSystem *battleSystem, BattleContext *ctx, int battlerId);
int PcMore_HitTarget(BattleSystem *battleSystem, BattleContext *ctx, int attacker, int target, int moveType);
int PcMore_HitAttacker(BattleSystem *battleSystem, BattleContext *ctx, int attacker, int target);
int PcMore_TurnEndAbility(BattleSystem *battleSystem, BattleContext *ctx, int battlerId);
/* The end of the turn; TRUE: a script was started. */
BOOL PcMore_TurnEnd(BattleSystem *battleSystem, BattleContext *ctx);
/* The team is protected from this move. */
BOOL PcMore_Guarded(BattleSystem *battleSystem, BattleContext *ctx, int attacker, int target);
int PcMore_MoveType(BattleContext *ctx, int battlerId, int moveNo);
/* Changes a stat as soon as a script can run (or PcMore_Pending is asked for it); param as in statChangeParam. */
void PcMore_StatLater(BattleContext *ctx, int battlerId, int param);
/* Mirror Armor: this one's stat falls instead. */
void PcMore_Reflect(BattleContext *ctx, int battlerId, int stat, int change);
void PcMore_StatRaised(BattleSystem *battleSystem, BattleContext *ctx, int battlerId, int stat, int change);

/* ---- called by the engine */
/* Before the next action. TRUE: Dancer or Instruct make another move first. */
BOOL PcMore_ExtraMove(BattleSystem *battleSystem, BattleContext *ctx);
/* The third type, or -1. */
int PcMore_ThirdType(BattleContext *ctx, int battlerId);
void PcMore_ItemUsed(BattleContext *ctx, int battlerId, int item);
/* Every machine, for each message: Revival Blessing changes the party with its text. */
void PcMore_OnMessage(BattleSystem *battleSystem, const BattleMessage *msg);
/* Illusion: the Pokemon that is shown for this one, or NULL. */
Pokemon *PcMore_Shown(BattleSystem *battleSystem, BattleContext *ctx, int battlerId);
int PcMore_IllusionOf(BattleSystem *battleSystem, int battlerId, int index);
int PcMore_ShownIndex(BattleContext *ctx, int battlerId);

#endif /* PHG_MORE_MOVES_H */
