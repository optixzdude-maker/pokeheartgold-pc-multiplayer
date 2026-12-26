/*
 * new_evolutions.h - evolutions into and of the Pokemon of expansion.pak (PC only).
 */
#ifndef PHG_NEW_EVOLUTIONS_H
#define PHG_NEW_EVOLUTIONS_H

#include "battle/battle.h"

#include "party.h"
#include "pokemon_types_def.h"

/* As GetMonEvolution. FALSE: the game's own list decides. */
BOOL pc_expansion_evolution(Party *party, Pokemon *mon, int context, int usedItem, int *method, u16 *target);
/* Gives a Pokemon that evolved the form that goes with it; its species is set. */
void PcEvolution_SetForm(Pokemon *mon, int oldSpecies, int oldForm, int newSpecies);

/* What some of them count. A step on the field: */
void PcEvolution_OnStep(Party *party);
/* On every machine, by what is printed in a battle: */
void PcEvolution_OnAttack(BattleSystem *battleSystem, int battlerId, int monIndex, int moveNo);
void PcEvolution_OnMessage(BattleSystem *battleSystem, const BattleMessage *msg);
void PcEvolution_OnBattleEnd(BattleSystem *battleSystem);

#endif /* PHG_NEW_EVOLUTIONS_H */
