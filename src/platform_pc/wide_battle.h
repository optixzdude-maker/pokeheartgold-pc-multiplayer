/* wide_battle.h - the battle's menus made for the one wide picture: all choices
 * in one row over the text box, chosen with LEFT and RIGHT. battle_input.c tells
 * what there is to choose; the game's own menu goes on below, unseen. */
#ifndef PHG_WIDE_BATTLE_H
#define PHG_WIDE_BATTLE_H

#include <stdbool.h>
#include <stdint.h>

#include "one_screen.h"
#include "situation.h"

typedef struct {
    bool cursor;              /* the D-pad's cursor is there */
    int  chosen;              /* its button, as numbered by the game's menu */
    bool all;                 /* a move that hits several: all that `hit`, or cancel */
    struct {
        uint16_t name[24];    /* the game's characters, up to 0xFFFF */
        int      number;      /* 0: none */
        int      pp, most;
    } move[4];
    struct {
        uint16_t name[24];
        bool     there, hit;
    } target[6];              /* by the number of its button: 0 own left, 1 foe right, 2 own right, 3 foe left, 4 cancel */
    bool triple;              /* 0, 2, 4 own from the left, 5, 3, 1 foes from the left, 6 cancel */
    int  sliding;             /* the menu is still coming in */
} PcBattleMenu;

extern PcBattleMenu g_pc_battle_menu;

/* The battle's menus are in one row now: LEFT and RIGHT go through all. */
bool pc_wide_battle_row(void);

/* The row is over the text box now. */
bool pc_wide_battle_up(void);

/* Draws the menu of that situation. False: there is none made for it. */
bool pc_wide_battle(PcSituation at, int page, float width, PcPicture *out);

#endif /* PHG_WIDE_BATTLE_H */
