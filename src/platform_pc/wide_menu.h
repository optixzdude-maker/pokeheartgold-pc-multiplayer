/* wide_menu.h - the menus of the field and of the party and the bag, made for
 * the one wide picture (wide_ui.h). The game's own menu goes on below, unseen;
 * what its pixels do not tell, it notes here. */
#ifndef PHG_WIDE_MENU_H
#define PHG_WIDE_MENU_H

#include <stdbool.h>
#include <stdint.h>

#include "one_screen.h"
#include "situation.h"

/* The arrangement is the one of the wide picture: the D-pad goes by it. */
bool pc_wide_menus(void);

/* Draws the menu of that situation. False: there is none made for it. */
bool pc_wide_menu(PcSituation at, int page, float width, PcPicture *out);

/* The two answers to a question in a battle. False: not wide enough. */
bool pc_wide_battle_answers(float width, PcPicture *out);

/* At the sides of the Pokedex page of a Pokemon caught for the first time: its
 * ground goes on there, but not what stands on it. */
void pc_wide_battle_new(float width, PcPicture *out);

/* Six items on a page, in the bag, the shop and the bag of a battle: three in a
 * row and two rows, where the DS has two in a row and three rows. */
typedef struct {
    int      page;            /* the bag: 0 the items, 1 moving one, 2 what to do with it, 3 how many to throw away, 4 to sell */
    bool     move;            /* the top screen tells about the move of a TM */
    uint16_t name[6][24];     /* the game's characters, up to 0xFFFF */
    bool     action[5];       /* which of the choices there are */
} PcItemMenu;
extern PcItemMenu g_pc_item_menu;

/* The bag of a battle. */
typedef struct {
    bool     plain;           /* a message, or the lesson in catching: as on the DS */
    uint16_t about[3][48];    /* what the chosen item does */
} PcBattleBag;
extern PcBattleBag g_pc_battle_bag;

/* A list to choose from in the field: the middle of each button. */
typedef struct {
    int count;
    struct { int x, y; } at[8];
} PcChoice;
extern PcChoice g_pc_choice;

/* Whose name is asked for; empty while something else is written there. */
typedef struct {
    uint16_t question[64];
} PcNaming;
extern PcNaming g_pc_naming;

/* The small YES and NO: where they are on the touch screen. */
typedef struct {
    bool there, row;          /* row: side by side now, LEFT and RIGHT choose */
    int  x, y, w, h;          /* of YES; NO is as far below as it is high */
} PcYesNo;
extern PcYesNo g_pc_yes_no;

/* A text of the game into lines. */
void pc_wide_lines(uint16_t to[3][48], const uint16_t *from, int size);
/* A text of the game as one line. */
void pc_wide_line(uint16_t *to, int most, const uint16_t *from, int size);
/* A name of the game (its characters, without colours) into `to`. */
void pc_wide_name(uint16_t to[24], const uint16_t *from, int size);

#endif /* PHG_WIDE_MENU_H */
