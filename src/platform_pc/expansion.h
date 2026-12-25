/*
 * expansion.h - Pokemon beyond the 493 of the game: generations 5 and 6 and
 * the Mega Evolutions (PC only).
 *
 * Their data is in expansion.pak next to the executable, built by
 * tools/expansion/build_pack.py: extra members for the archives of the ROM,
 * found before those of the ROM. Without the file the game is the original.
 * Species numbers: 1-493 and 494-507 as in the game, 544-771 generations 5 and
 * 6, 1076-1125 Mega Evolutions and Primal Reversions, other forms above.
 */
#ifndef PHG_EXPANSION_H
#define PHG_EXPANSION_H

#include "global.h"

#define EXPANSION_FIRST 544
#define EXPANSION_LAST  771
#define EXPANSION_MEGA_FIRST 1076
#define EXPANSION_MEGA_LAST  1125
#define EXPANSION_OFFSET     2000   /* icons and models: 2000 + species */

/* Reads the pack; called once before the game starts. */
void pc_expansion_load(void);
/* Identifies the pack, 0: none. Players must have the same. */
u32 pc_expansion_id(void);

/* A member of an archive (NarcId), or NULL if it is the ROM's. */
const void *pc_expansion_member(int narcId, s32 member, u32 *size);
/* A message of a bank, ended by 0xFFFF; `length` counts the end. */
const u16 *pc_expansion_text(int bank, u32 num, u32 *length);

/* One of ours, a form included. */
BOOL pc_expansion_has(int species);
/* A species that exists: the game's own or, with the pack, one of the new. */
BOOL pc_species_exists(int species);
/* The number of a form's own data; `species` itself for form 0 or an unknown one. */
int pc_expansion_form(int species, int form);
/* How many forms ours adds to a species, 0: none. */
int pc_expansion_form_count(int species);
/* The icon's palette, -1: not ours. */
int pc_expansion_icon_palette(int species);
/* In hectograms, 0: not ours. */
u32 pc_expansion_weight(int species);
/* Its cry, as in a wave archive, NULL: not ours. */
const void *pc_expansion_cry(int species);
/* A new species for a wild encounter on a map, 0: leave the game's own. Every
 * map has a few of them, always the same ones. */
int pc_expansion_wild(int map, int level, BOOL water, u32 random);
/* Stops with a message if the save holds Pokemon of a pack that is not there. */
struct SaveData;
void pc_expansion_check_save(struct SaveData *save);
/* What hatches from its egg, 0: not ours. */
int pc_expansion_baby(int species);

/* An older species that became a Fairy: its types, FALSE: none. */
BOOL pc_expansion_types(int species, u8 *type1, u8 *type2);
/* Charm, Sweet Kiss and Moonlight are Fairy moves with the pack. */
BOOL pc_expansion_fairy_move(int move);

/* The form a stone gives a species of that form in battle, 0: none. */
int pc_expansion_mega_form(int species, int item, int form);
BOOL pc_expansion_is_mega(int species, int form);
/* The form it had before; its own if it is no Mega Evolution. */
int pc_expansion_unmega_form(int species, int form);
/* A Mega Stone, all others ordinary items. */
BOOL pc_expansion_is_stone(int item);
/* The stones by number; 0 after the last. */
int pc_expansion_stone(int index);

#endif /* PHG_EXPANSION_H */
