/* wide_big.h - the big menus (summary, box, Pokedex...) made for the one wide
 * picture: both DS screens put together into one, with the game's own menu going
 * on below, unseen. The game's menus say here which part of them is open. */
#ifndef PHG_WIDE_BIG_H
#define PHG_WIDE_BIG_H

#include <stdbool.h>
#include <stdint.h>

#include "one_screen.h"
#include "situation.h"

typedef struct {
    struct {
        int page;             /* enum PokemonSummaryPage */
        int state;            /* enum PokemonSummaryState */
        int kind;             /* enum PokemonSummaryMonDataType */
        int mode;             /* enum PokemonSummaryMode */
        bool athlete;         /* the Pokeathlon's stars are on the page of the ribbons */
    } summary;
    struct {
        uint16_t item[32];    /* the item whose description the top screen shows */
        uint16_t text[256];
    } box;
    struct {
        int state;            /* the number of its PokedexApp_MainSeq_.. */
        uint16_t text[256];   /* about the chosen Pokemon; empty: not caught */
    } dex;
    struct {
        uint16_t name[48];    /* of the place on the map; empty: none */
        uint16_t text[128];   /* about it */
        bool wall;            /* the map one looks at in a Pokemon Center, not the one of Fly */
        bool moving;          /* a page goes or comes: a part of the screens after the other */
    } gear;
    struct {
        bool message;         /* the text box is over the lower part of the touch screen */
    } relearner;
    struct {
        int scene;            /* which part of a trade is shown, 0-6 */
    } trade;
    struct {
        bool reading;         /* the mailbox shows a letter on the top screen */
    } mail;
    struct {
        uint16_t text[256];   /* about the chosen Apricorn; empty: none */
    } apricorn;
    struct {
        bool lesson;          /* the top screen explains the game instead of showing the Coins */
    } flip;
} PcBigMenus;

extern PcBigMenus g_pc_big;

/* The big menus have their wide arrangement now. */
bool pc_wide_big_on(void);
/* Draws the menu of that situation. False: there is none made for it. */
bool pc_wide_big(PcSituation at, int page, float width, PcPicture *out);

/* Each in a file of its own. */
bool pc_wide_summary(float width, PcPicture *out);
bool pc_wide_box(float width, PcPicture *out);
bool pc_wide_dex(float width, PcPicture *out);
bool pc_wide_card(float width, PcPicture *out);
bool pc_wide_gear(int page, float width, PcPicture *out);
bool pc_wide_fly_map(float width, PcPicture *out);
bool pc_wide_relearner(float width, PcPicture *out);
bool pc_wide_trade(int page, float width, PcPicture *out);
bool pc_wide_mail(int page, float width, PcPicture *out);
bool pc_wide_apricorn(int page, float width, PcPicture *out);
bool pc_wide_flip(float width, PcPicture *out);
bool pc_wide_unown(int page, float width, PcPicture *out);
void pc_wide_dowsing(float width, PcPicture *out);
bool pc_wide_album(float width, PcPicture *out);
bool pc_wide_signature(float width, PcPicture *out);
void pc_wide_viewfinder(float width, PcPicture *out);
void pc_wide_number(float width, PcPicture *out);
void pc_wide_photo(float width, PcPicture *out);
void pc_wide_tool(float width, PcPicture *out);

/* A part of a DS screen as it is; what is from the touch screen can be clicked. */
void wide_big_part(int screen, int sx, int sy, int w, int h, int x, int y);
/* The same, without what is around it: from its edges inwards the pixels of these
 * colours stay as they are on the canvas, up to the first other one. */
void wide_big_cut(int screen, int sx, int sy, int w, int h, int x, int y, bool (*around)(uint32_t pixel));

#endif /* PHG_WIDE_BIG_H */
