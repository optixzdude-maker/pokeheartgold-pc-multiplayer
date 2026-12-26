/*
 * powers.h - Terastal, Dynamax and Z-Moves in battle, beside mega.h (PC only,
 * needs expansion.pak).
 */
#ifndef PHG_POWERS_H
#define PHG_POWERS_H

#include "battle/battle.h"

/* What a trainer can use once in a battle, one of them. In the answer of the move
 * menu as (kind + 3) << 4: Mega Evolution is MEGA_CHOICE. */
enum {
    PC_POWER_NONE,
    PC_POWER_MEGA,
    PC_POWER_TERASTAL,
    PC_POWER_DYNAMAX,
    PC_POWER_Z_MOVE,
    PC_POWER_COUNT,
};

/* The move menu, on the machine of the player. */
/* Its trainer already used one, other than Mega Evolution. */
BOOL PcPowers_SeenUsed(BattleSystem *battleSystem, int battlerId);
BOOL PcPowers_Offered(BattleSystem *battleSystem, int battlerId, int monIndex, int kind);
/* The line of the menu for it. */
const char *PcPowers_MenuText(BattleSystem *battleSystem, int battlerId, int monIndex, int kind);

/* Every machine: what was printed tells it what happened. */
void PcPowers_OnMessage(BattleSystem *battleSystem, const BattleMessage *msg);
void PcPowers_OnAttackMessage(BattleSystem *battleSystem, int battlerId, int monIndex, int moveNo);
void PcPowers_OnSendOut(int battlerId, int monIndex);
/* The colour and the size that the animations took away. */
void PcPowers_ShowAll(BattleSystem *battleSystem);
void PcPowers_BattleEnd(BattleSystem *battleSystem);

/* The machine that runs the battle. */
/* The trainer already used one. */
BOOL PcPowers_Used(BattleSystem *battleSystem, BattleContext *ctx, int battlerId);
/* Terastal and Dynamax, before the first move of the turn; TRUE: a script was started. */
BOOL PcPowers_Start(BattleSystem *battleSystem, BattleContext *ctx, int battlerId);
/* Before each action. */
void PcPowers_Keep(BattleContext *ctx);
/* Before a move's script: makes it a Z-Move or Max Move. TRUE: a script was started,
 * call again after it. */
BOOL PcPowers_BeforeMove(BattleSystem *battleSystem, BattleContext *ctx);
/* Whose animation a Z-Move or Max Move has; the same number for the others. */
int PcPowers_Animation(int moveNo);
/* The battler came. */
void PcPowers_Loaded(BattleSystem *battleSystem, BattleContext *ctx, int battlerId, int monIndex);
/* The type of Tera Blast, 0: nothing special. */
int PcPowers_MoveType(BattleContext *ctx, int battlerId, int moveNo);
/* Same-type bonus in percent, 0: the usual rule. */
int PcPowers_SameType(BattleContext *ctx, int battlerId, int moveType);
int PcPowers_FinalDamage(BattleContext *ctx, int target, int damage);
/* The other effect of a Max Move; TRUE: *script. */
BOOL PcPowers_OnHit(BattleSystem *battleSystem, BattleContext *ctx, int *script);
/* The end of Dynamax; TRUE: a script was started. */
BOOL PcPowers_TurnEnd(BattleSystem *battleSystem, BattleContext *ctx);

#endif /* PHG_POWERS_H */
