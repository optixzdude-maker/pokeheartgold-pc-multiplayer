/*
 * new_trainers.h - Pokemon of expansion.pak and Mega Stones for the computer's
 * trainers (PC only).
 */
#ifndef PHG_NEW_TRAINERS_H
#define PHG_NEW_TRAINERS_H

#include "party.h"

/* After a trainer's party was made: three Pokemon at least, a little stronger, new ones.
 * The same trainer always gets the same. */
void PcTrainers_Change(Party *party, int trainerId, int trainerClass);
/* And they think a little more: the flags for trainer_ai.c. */
u32 PcTrainers_AiFlags(int trainerId, int level, u32 flags);

/* Rivals, leaders, the Elite Four, champions, Red. */
BOOL PcTrainers_IsBoss(int trainerClass);

#endif /* PHG_NEW_TRAINERS_H */
