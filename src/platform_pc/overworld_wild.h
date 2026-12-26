/*
 * overworld_wild.h - wild Pokemon that walk about on the map (PC only).
 *
 * Instead of random encounters while walking, a few wild Pokemon are seen in
 * the grass, in caves and on the water. Each one is made by the game's own
 * encounter code when it appears; touching it starts the battle with it.
 * config.ini [options] visible_encounters turns it off.
 */
#ifndef PHG_OVERWORLD_WILD_H
#define PHG_OVERWORLD_WILD_H

#include "field_types_def.h"
#include "pokemon_types_def.h"

/* On, not a place with rules of its own (Safari Zone, contest, Pal Park), and
 * the player not on a bicycle, which hides them. There are no random
 * encounters while walking then. */
BOOL PcWild_IsActive(FieldSystem *fieldSystem);
/* Once per frame while the overworld exists, even behind a menu or a battle. */
void PcWild_Update(FieldSystem *fieldSystem);
/* The player stands still or ended a step: TRUE if a battle was started. */
BOOL PcWild_TryBattle(FieldSystem *fieldSystem);
/* From another player's game (mp_link.c). */
void PcWild_Hear(int from, const u8 *data, int size);

/* encounter_check.c: one that could be met on this tile now, FALSE: none this
 * time (Repel, an ability, by chance). */
BOOL PcEncounter_Make(FieldSystem *fieldSystem, int x, int z, Pokemon *out);
void PcEncounter_Start(FieldSystem *fieldSystem, Pokemon *mon);

#endif /* PHG_OVERWORLD_WILD_H */
