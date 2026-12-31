/* battle_world.h - battles where one stands: the last picture of the overworld is
 * kept as it is in three dimensions (its polygons and textures), and seen by a
 * camera near the ground it takes the place of the background of the battle.
 * On the way there and back the camera flies between the two.
 *
 * render3d.c draws it, nitro/ppu_pc.c leaves out the old background. Nothing here
 * changes what the game does. Only with remastered graphics. */
#ifndef PHG_BATTLE_WORLD_H
#define PHG_BATTLE_WORLD_H

#include <stdbool.h>
#include <stdint.h>

#include "render3d.h"

/* A battle begins in the overworld: keeps what is seen. `plain`: the way into it is
 * one of the common ones, then the camera's flight is shown instead. */
void pc_battle_world_begin(bool plain);
/* The battle ends: back to where one was. */
void pc_battle_world_end(void);
/* Once for each picture that is shown. `field`: the overworld is there again and
 * not dark; `elsewhere`: the game shows something else than it or a battle. */
void pc_battle_world_frame(bool field, bool elsewhere);

/* The kept world is all that is seen now. */
bool pc_battle_world_alone(void);
/* It is behind the battle: the game's own background and grounds are left out. */
bool pc_battle_world_behind(void);
/* The setting; it is on at first. */
void pc_battle_world_set(bool wanted);
bool pc_battle_world_wanted(void);

/* The colours that the background has (the first 112 of its palette) and those that
 * it has now: when a move makes it dark, so becomes the world. */
void pc_battle_world_colours(const uint16_t *plain);
void pc_battle_world_colours_now(const uint16_t *now);

/* For render3d.c. */
typedef struct {
    float by[3], plus[3];     /* the light of a move */
    float cut, cut_above;     /* what is higher than that and nearer than so much is left out */
    float feet[2][3];         /* where the two sides stand */
    float feet_far[2];        /* and how far away that is */
    float ahead[3];           /* where the camera looks, along the ground */
    float to_clip[16];        /* of the world, column vectors */
    float shadows;            /* 0..1: of those who battle */
    float flash;
    float haze;               /* the air is clear until there */
    bool  triple;             /* the enemies stand at both sides of the middle */
} BattleWorldView;
/* The world as it is seen now; NULL: there is none. The memory is that of this file. */
const R3dFrame *pc_battle_world_scene(BattleWorldView *view);

#endif /* PHG_BATTLE_WORLD_H */
