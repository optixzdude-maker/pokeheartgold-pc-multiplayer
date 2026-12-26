/*
 * new_evolutions.h - evolutions into and of the Pokemon of expansion.pak (PC only).
 */
#ifndef PHG_NEW_EVOLUTIONS_H
#define PHG_NEW_EVOLUTIONS_H

#include "party.h"
#include "pokemon_types_def.h"

/* As GetMonEvolution. FALSE: the game's own list decides. */
BOOL pc_expansion_evolution(Party *party, Pokemon *mon, int context, int usedItem, int *method, u16 *target);
/* Gives a Pokemon that evolved the form that goes with it; its species is set. */
void PcEvolution_SetForm(Pokemon *mon, int oldSpecies, int oldForm, int newSpecies);

#endif /* PHG_NEW_EVOLUTIONS_H */
