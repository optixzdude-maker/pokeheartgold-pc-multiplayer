/*
 * expansion.h - Pokemon beyond the 493 of the game: generations 5 to 9 and
 * the Mega Evolutions, with their moves and items (PC only).
 *
 * Their data is in expansion.pak next to the executable, built by
 * tools/expansion/build_pack.py: extra members for the archives of the ROM,
 * found before those of the ROM. Without the file the game is the original.
 * Species numbers: 1-493 and 494-507 as in the game, 544-1075 generations 5
 * to 9, 1076 and up Mega Evolutions, Primal Reversions and other forms.
 */
#ifndef PHG_EXPANSION_H
#define PHG_EXPANSION_H

#include "global.h"

#include "pokemon_types_def.h"

#define EXPANSION_FIRST 544
#define EXPANSION_LAST  1075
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
/* In hectograms and decimetres, 0: not ours. */
u32 pc_expansion_weight(int species);
u32 pc_expansion_height(int species);
/* Its cry, as in a wave archive, NULL: not ours. */
const void *pc_expansion_cry(int species);
/* A new species for a wild encounter on a map, 0: leave the game's own. Every
 * map has a few of them, always the same ones. */
int pc_expansion_wild(int map, int level, BOOL water, u32 random, int *form);
/* Whether it is one of those of this map at this level. */
BOOL pc_expansion_is_wild(int map, int level, BOOL water, int species);
/* One like it for a trainer, 0: none. Always the same for that trainer. */
int pc_expansion_for_trainer(int trainer, int slot, int level, int species, int *form);
/* A Pokemon of the original game that goes with this one, about as strong and of one of
 * its types, for a trainer who has too few. Without the pack, too. */
int pc_expansion_companion(int trainer, int slot, int species);
/* Stops with a message if the save holds Pokemon of a pack that is not there. */
struct SaveData;
void pc_expansion_check_save(struct SaveData *save);
/* Pairs of level and move: all that a new species learns, or the moves of later
 * generations that an older one does. NULL: none. */
const u16 *pc_expansion_learnset(int resolvedSpecies, u32 *size);
/* Triples of method, parameter and target (form << 11 | species). */
const u16 *pc_expansion_evolutions(int resolvedSpecies, u32 *size);
/* An ability of the species whose number does not fit the byte of the original
 * data: the whole number of the one that has these low bits. */
int pc_expansion_ability(int resolvedSpecies, int low);
/* ItemData of the pack, NULL: one of the ROM's. */
const void *pc_expansion_item(int item);
/* The script of a move's side effect past the ROM's list, 0: none. */
/* The hidden ability, 0: none. */
int pc_expansion_hidden(int resolvedSpecies);
/* One wild Pokemon in ten gets it. */
void pc_expansion_hide_ability(Pokemon *mon, u32 random);
int pc_expansion_side_effect(int index);
/* Words of a script command only hg-engine has. */
int pc_expansion_command_size(int command);
/* What a move is, MOVE_KIND_ bits. */
#define MOVE_KIND_SOUND   (1 << 0)
#define MOVE_KIND_PUNCH   (1 << 1)
#define MOVE_KIND_BITE    (1 << 2)
#define MOVE_KIND_PULSE   (1 << 3)
#define MOVE_KIND_SLICE   (1 << 4)
#define MOVE_KIND_POWDER  (1 << 5)
#define MOVE_KIND_BALL    (1 << 6)
#define MOVE_KIND_WIND    (1 << 7)
#define MOVE_KIND_HEALING (1 << 8)
int pc_expansion_move_kind(int move);
/* A legendary Pokemon that lives on this map, by number; FALSE after the last. */
BOOL pc_expansion_legend(int map, int index, int *species, int *level);
/* What hatches from its egg, 0: not ours. */
int pc_expansion_baby(int species);

/* An older species that became a Fairy: its types, FALSE: none. */
BOOL pc_expansion_form_by_gender(int species);
BOOL pc_expansion_types(int species, u8 *type1, u8 *type2);
/* Charm, Sweet Kiss and Moonlight are Fairy moves with the pack. */
BOOL pc_expansion_fairy_move(int move);

/* The form a stone gives a species of that form in battle, 0: none. */
int pc_expansion_mega_form(int species, int item, int form);
BOOL pc_expansion_is_mega(int species, int form);
/* The form it had before; its own if it is no Mega Evolution. */
int pc_expansion_unmega_form(int species, int form);
#define MEGA_WITHOUT_STONE 0xFFFF /* as the stone of Mega Rayquaza */
/* A form that ends with the battle: Aegislash, Mimikyu, Eiscue. */
BOOL pc_expansion_battle_form(int species, int form);
/* Primal Kyogre and Groudon change by themselves. */
BOOL pc_expansion_is_primal(int species, int form);
/* One of the items of the pack. */
BOOL pc_expansion_is_stone(int item);
/* The stones by number; 0 after the last. */
int pc_expansion_stone(int index);

#endif /* PHG_EXPANSION_H */
