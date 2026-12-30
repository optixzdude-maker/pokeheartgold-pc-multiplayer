/*
 * situation.h - what the game is showing on its two screens right now.
 *
 * The game code marks it (pc_situation_run / _field / _battle ... below) and
 * pc_situation() puts the marks together: only integers are kept, never a
 * pointer into the game, so it can be asked at any time.
 */
#ifndef PHG_SITUATION_H
#define PHG_SITUATION_H

#include <stdbool.h>

typedef enum {
    PC_AT_OTHER,            /* an application without a name of its own. page 1: the top screen is only a
                               decoration, 2: only one screen at a time shows something */
    PC_AT_FIELD,            /* walking, no menu */
    PC_AT_FIELD_MENU,       /* the X menu is open on the touch screen */
    PC_AT_FIELD_TALK,       /* a message box is open. page 1: the touch screen is the empty green one of the choices */
    PC_AT_FIELD_BUSY,       /* a script, warp or cutscene runs without a message box. page as above */
    PC_AT_FIELD_CHOICE,     /* YES/NO (page 1) or a list (page 2) on the touch screen */
    PC_AT_FIELD_TOOL,       /* page 1 dowsing machine, 2 number entry, 3 link-play screens, 4 photo */
    PC_AT_SHOP,             /* touch mart, over the field. page 0 list, 1 quantity, 2 confirm */
    PC_AT_SAVE,             /* save report, over the field */
    PC_AT_BATTLE_WATCH,     /* nothing to choose: messages and animations. page 1: the Pokedex page of a new Pokemon */
    PC_AT_BATTLE_COMMAND,   /* FIGHT / BAG / RUN / POKEMON. page 1: only FIGHT is offered, 2: Pal Park */
    PC_AT_BATTLE_MOVES,
    PC_AT_BATTLE_TARGET,
    PC_AT_BATTLE_BAG,       /* page 0 pockets, 1 item list, 2 use item */
    PC_AT_BATTLE_PARTY,     /* page: BATTLE_PARTY_PAGE_* of battle_party_menu.c (0 list, 1 the one chosen...) */
    PC_AT_BATTLE_YESNO,     /* two big buttons */
    PC_AT_BATTLE_REPLAY,    /* the STOP button of a recorded battle */
    PC_AT_BAG,
    PC_AT_PARTY,
    PC_AT_SUMMARY,
    PC_AT_POKEDEX,
    PC_AT_POKEGEAR,         /* page 0 frame/configure, 1 map, 2 phone, 3 radio */
    PC_AT_FLY_MAP,          /* Fly, and the Town Map item */
    PC_AT_BOX,
    PC_AT_TRAINER_CARD,
    PC_AT_OPTIONS,
    PC_AT_NAMING,
    PC_AT_EVOLUTION,        /* page 1: two answers on the touch screen, about a move */
    PC_AT_HATCH,            /* page 1: YES/NO on the touch screen, a nickname? */
    PC_AT_TRADE,            /* page 0 the Pokemon on their way, 1 both players choose */
    PC_AT_TITLE,            /* intro, title, main menu, start-up screens */
    PC_AT_OAK,              /* Oak's speech of a new game */
    PC_AT_STARTER,          /* choosing the first Pokemon */
    PC_AT_MAIL,             /* page 1 a letter to read or write, 2 its words, 3 the mailbox, 0 between them */
    PC_AT_RELEARNER,
    PC_AT_APRICORN,         /* page 1 the Apricorn box, 2 a Pokemon drinks Aprijuice, 0 between them */
    PC_AT_ALBUM,            /* the photo album */
    PC_AT_UNOWN,            /* Ruins of Alph puzzle, page 1: Unown report */
    PC_AT_VOLTORB_FLIP,
    PC_AT_CUTSCENE,         /* train, ship, legends, hall of fame, page 1 credits */
    PC_AT_COUNT
} PcSituation;

#define PC_AT_HOLD    (-1)  /* pc_situation_run: only a frame around others, keeps what was shown */
#define PC_AT_UNKNOWN (-2)  /* pc_situation_run: not in the table */

/* What is shown now. Between two applications (black screen) it stays at the
 * last one until the next one runs. */
PcSituation pc_situation(void);
/* Which part of it, see the comments above; 0 when there are none. */
int pc_situation_page(void);
/* "BATTLE_MOVES", for logs. PHG_TEST_SITUATION=1 logs every change. */
const char *pc_situation_name(PcSituation situation);
void pc_situation_log(unsigned frame);

/* --- Marks, called by the game --------------------------------------------- */
void pc_situation_frame(void);                      /* the main loop runs its application */
void pc_situation_run(int situation, int page, int starting); /* an application starts its frame... */
void pc_situation_ran(void);                        /* ...and is through with it */
void pc_situation_page_now(int page);               /* which part of it the running application shows, each frame */
void pc_situation_show(PcSituation situation);      /* a scene which is not an application, each frame */
void pc_situation_field(int menu, int textbox, int task);
bool pc_situation_textbox(void);     /* a text box is open in the field */
void pc_situation_field_app(int bottomScreenAppId); /* enum BottomScreenAppId, 100: photo */
void pc_situation_field_page(int page);             /* choice menu: 1 YES/NO, 2 list; touch mart: screen */
void pc_situation_battle(PcSituation situation, int page);
void pc_situation_battle_over(PcSituation situation, int page); /* bag or party in front; PC_AT_OTHER: closed */
/* palette.c lets the colours of a buffer (enum PaletteBufferId) go to `rgb`: by
 * how much of 16 now, for which of its 16 palettes. -1: the fades are over. */
void pc_situation_palettes(int buffer, unsigned palettes, int by, unsigned rgb);
/* How far the palettes of an engine (0 main, 1 sub) are from their own colours:
 * -16 black .. 0 .. 16 white. */
int  pc_situation_palettes_faded(int engine);

#endif
