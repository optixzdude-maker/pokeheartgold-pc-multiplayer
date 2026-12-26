/*
 * characters.h - who the player looks like: Red, Lucas or Dawn in place of
 * Ethan or Lyra. Only looks: the save, its name and what people say stay.
 *
 * The pictures are not in this repository. get-characters.bat / .sh puts them
 * in the folder "characters" next to the game (docs/pc_port/CHARACTERS.md).
 */
#ifndef PHG_CHARACTERS_H
#define PHG_CHARACTERS_H

#include <stdbool.h>
#include <stdint.h>

enum { PC_CHARACTER_ORIGINAL, PC_CHARACTER_RED, PC_CHARACTER_LUCAS, PC_CHARACTER_DAWN, PC_CHARACTERS };

/* Reads the pictures; before the variables are saved for a soft reset. */
void        pc_characters_load(void);
bool        pc_character_exists(int character);
/* The one chosen in the Player tab, if its pictures are there. */
int         pc_character(void);
const char *pc_character_name(int character);   /* config_pc.c */

/* Sprite numbers of map objects: ours for one of the player's (SPRITE_HERO...),
 * unchanged when there is none; and back, to compare it with the game's. */
uint32_t    pc_character_sprite(int character, uint32_t sprite);
uint32_t    pc_character_base_sprite(uint32_t sprite);
int         pc_character_of_sprite(uint32_t sprite);
/* Member of the archive of models with the pictures of our sprite. */
int         pc_character_model(uint32_t sprite);
/* Our files, looked up before those of the ROM (expansion.c). */
const void *pc_character_member(int narcId, int32_t member, uint32_t *size);
/* The trainer class whose battle pictures are his, or `trainerClass`. */
int         pc_character_class(int character, int trainerClass);
/* The back picture for the class, -1: as the game does. */
int         pc_character_backpic(int trainerClass);
/* The frame that looks at us, 32 x 32 in the screen's format (0: transparent),
 * for the Player tab. PC_CHARACTER_ORIGINAL: Ethan, or Lyra with `girl`. */
bool        pc_character_portrait(int character, bool girl, int step, uint32_t out[32 * 32]);

#endif /* PHG_CHARACTERS_H */
