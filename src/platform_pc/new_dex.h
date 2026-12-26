/*
 * new_dex.h - the Pokedex for the species of expansion.pak (PC only).
 *
 * Seen and caught are kept in the save where the WiFi history has countries that
 * do not exist. That part is zero in every save, and the original game does
 * nothing with it.
 */
#ifndef PHG_NEW_DEX_H
#define PHG_NEW_DEX_H

#include "global.h"

#include "heap.h"
#include "pokemon_types_def.h"

#define PC_DEX_ENTRIES 1100 /* room for all species in the lists of the application */

BOOL PcDex_IsNew(int species);
BOOL PcDex_Has(int species, BOOL caught);
void PcDex_Set(int species, BOOL caught);
/* The number after the last of the Johto (256) or national (493) list. */
int PcDex_Number(int species, BOOL national);
/* A table or a list of species of the Pokedex's archive with the new ones added:
 * takes the ROM's, `size` bytes, frees it and gives another. */
void *PcDex_Extend(void *data, int member, u32 *size, enum HeapID heapID);

/* The areas of the Pokedex, given by a map of each, where the pack puts a species:
 * added to a list of area numbers that ends with 0. `byPlace`: all maps that have
 * the name of the area's map belong to it. */
void PcDex_AddAreas(s32 **areas, s32 *count, int species, const u16 *areaMaps, int areaCount, BOOL byPlace, enum HeapID heapID);

#endif /* PHG_NEW_DEX_H */
