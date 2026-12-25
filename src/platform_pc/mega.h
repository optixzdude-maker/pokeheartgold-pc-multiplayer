/*
 * mega.h - Mega Evolution in battle (PC only, needs expansion.pak).
 */
#ifndef PHG_MEGA_H
#define PHG_MEGA_H

#include "battle/battle.h"

/* Added to the number of the chosen move in the answer of the move menu. */
#define MEGA_CHOICE 0x40

/* The move menu of a player: call when it opens, then every frame while it waits.
 * PcMegaMenu_Answer adds the choice to the answer. */
void PcMegaMenu_Open(BattleSystem *battleSystem, int battlerId, int monIndex);
void PcMegaMenu_Update(BattleSystem *battleSystem);
u32 PcMegaMenu_Answer(int battlerId, u32 input);

/* The machine that runs the battle. A choice, taken out of the answer: */
u8 PcMega_TakeChoice(BattleContext *ctx, int battlerId, u8 input);
/* Before an action of the turn. TRUE: a script was started, call again after it. */
BOOL PcMega_BeforeAction(BattleSystem *battleSystem, BattleContext *ctx);

/* Every machine, when the battle ends: back to the usual forms. */
void PcMega_RevertAll(BattleSystem *battleSystem);

#endif /* PHG_MEGA_H */
