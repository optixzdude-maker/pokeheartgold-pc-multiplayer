/*
 * mega.h - Mega Evolution in battle (PC only, needs expansion.pak).
 */
#ifndef PHG_MEGA_H
#define PHG_MEGA_H

#include "battle/battle.h"

/* Added to the number of the chosen move in the answer of the move menu. */
#define MEGA_CHOICE 0x40 /* 0x50, 0x60, 0x70: the others of powers.h */

/* The move menu of a player: call when it opens, then every frame while it waits.
 * PcMegaMenu_Answer adds the choice to the answer. */
void PcMegaMenu_Open(BattleSystem *battleSystem, int battlerId, int monIndex);
/* What START does is said in the text box. */
BOOL PcMegaMenu_IsOffered(void);
void PcMegaMenu_Update(BattleSystem *battleSystem);
u32 PcMegaMenu_Answer(int battlerId, u32 input);

/* The machine that runs the battle. A choice, taken out of the answer (a computer
 * trainer always wants to): */
u8 PcMega_TakeChoice(BattleSystem *battleSystem, BattleContext *ctx, int battlerId, u8 input);
BOOL PcMega_IsComputer(BattleSystem *battleSystem, int battlerId);
/* Before an action of the turn. TRUE: a script was started, call again after it. */
BOOL PcMega_BeforeAction(BattleSystem *battleSystem, BattleContext *ctx);

/* Another form for the rest of the battle, with its stats, types and ability. */
void PcMega_ChangeForm(BattleSystem *battleSystem, BattleContext *ctx, int battlerId, int form);

/* Every machine, when the battle ends: back to the usual forms. */
void PcMega_RevertAll(BattleSystem *battleSystem);

#endif /* PHG_MEGA_H */
