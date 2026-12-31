/* battle_wide.h - the battle in one wide picture (one_screen.h): what the game
 * draws for the 256 pixels of the DS is finished at both sides of them. All of
 * it is made from what is in video memory, while it is shown; nothing here
 * changes what the game does. nitro/ppu_pc.c asks it while it draws. */
#ifndef PHG_BATTLE_WIDE_H
#define PHG_BATTLE_WIDE_H

#include <stdbool.h>
#include <stdint.h>

/* Bits of r3d_set_side_layers besides 0-4. */
#define PC_BATTLE_WIDE (1u << 5)   /* the rules here */
#define PC_WIDE_SPRITES (1u << 7)  /* sprites further than 256 to the right are there */
#define PC_BATTLE_BOX  (1u << 6)   /* the text box, too, is as wide as the picture */
/* For a trade (wide_trade.c): */
#define PC_WIDE_SKY    (1u << 8)   /* layer 2: unless it is larger or smaller, its last column goes on */
#define PC_WIDE_LARGER (1u << 9)   /* layer 3 is made larger until it fills the picture */

/* The columns that are made at each side of the 256. */
#define PC_WIDE_COLUMNS 112

/* How many more pixels are seen at each side; 0: these rules are not used now. */
int pc_battle_wide_side(void);
int pc_wide_sprites_side(void);
/* The way from the field into a battle: called in each frame of it, and whether
 * it was called in the last ones. */
void pc_battle_wide_transition(void);
bool pc_battle_wide_in_transition(void);

/* The game loads a tile map (gf_gfx_loader.c): from the member of a file. */
void pc_battle_wide_map(int narc, int member, int layer);

/* Layer 3 shows the place where one battles, not something of a move. */
bool pc_battle_wide_is_place(void);

/* The camera of a triple battle (triples.c) looks at one own Pokemon and at some place
 * among the enemies: how many places further to the right than at the start, and how
 * many pixels the background goes with it. */
typedef struct {
    bool  triple;
    float own, foe;
    int   scroll;
} PcBattleCamera;
void pc_battle_wide_set_camera(const PcBattleCamera *camera);
const PcBattleCamera *pc_battle_wide_camera(void);
/* How far that place has moved. */
int pc_battle_wide_scroll(void);

/* The box with the stats of a Pokemon that grew, on layer 2, is open: it, too, is
 * at the right edge. */
void pc_battle_wide_stats(bool open);
bool pc_battle_wide_stats_open(void);

/* Whether the background of that layer must be finished: then `in` is needed,
 * 512 x 256 colours of the palette (0: clear). */
bool pc_battle_wide_wanted(int layer);
void pc_battle_wide_finish(int layer, const uint8_t *in);
/* The colour at x (-PC_WIDE_COLUMNS .. -1 or 256 .. 255 + PC_WIDE_COLUMNS) and
 * y (0 .. 255) of its map; -1: as the map has it. */
int  pc_battle_wide_at(int layer, int x, int y);

/* How much further to the right a sprite is: those at an edge of the DS picture
 * go to that of the wide one. `chars` is where its tiles are in the main screen's memory
 * for them; obj_char_transfer.c says the id of the tiles that are there, or -1. */
int  pc_battle_wide_dock(uint32_t chars, int y);
void pc_battle_wide_set_chars(int (*id_at)(uint32_t offset));

#endif /* PHG_BATTLE_WIDE_H */
