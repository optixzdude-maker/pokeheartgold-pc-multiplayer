/* wide_menu_parts.h - what the wide_menu*.c files share. */
#ifndef PHG_WIDE_MENU_PARTS_H
#define PHG_WIDE_MENU_PARTS_H

#include "platform_pc.h"
#include "wide_menu.h"
#include "wide_ui.h"

#define WIDE_N(a) ((int)(sizeof(a) / sizeof(a)[0]))

/* The picture's width in whole pixels, so that nothing stays open at the right. */
int  wide_edge(float width);
/* Rows of a DS screen over w pixels: the column `at` as often as it takes. */
void wide_stretch(int screen, int sy, int h, int at, int y, int w);
/* One column of it over w pixels. */
void wide_column(int screen, int sx, int sy, int h, int x, int y, int w);
/* The four corners of a small round button copied from another background. */
void wide_corners(int x, int y, int w, int h, uint32_t colour);
/* YES and NO side by side, NO ends at `right`. Returns where YES begins. */
int  wide_yes_no(int right, int y, int gap);

/* How bright what is drawn here must be: `now` is a pixel of the DS that is
 * `full` when nothing fades. */
void     wide_light(uint32_t now, uint32_t full);
uint32_t wide_lit(uint32_t colour);

/* The page has just changed, and the DS screens will only show it in a moment:
 * nothing is to be drawn then. Each frame, once. */
bool wide_page_new(int page);

/* wide_menu_battle.c */
void wide_battle_bag(int page, float width, PcPicture *out);
void wide_battle_party(int page, float width, PcPicture *out);

/* wide_menu_field.c */
void wide_choice(int page, float width, PcPicture *out);
void wide_save(float width, PcPicture *out);
void wide_options(float width, PcPicture *out);
bool wide_naming(float width, PcPicture *out);

/* wide_menu_items.c */
void wide_items(PcSituation at, int page, float width, PcPicture *out);

/* wide_menu_party.c */
void wide_party(float width, PcPicture *out);
extern int s_wide_w;
/* The touch screen as it is, in the middle with room for `side` pixels at its
 * right. Returns where it begins. */
int  wide_beside(int *side);
/* What is known of the Pokemon the cursor is on, w wide from y on. When that is
 * not at the top there is room for its `moves` or for what it holds. */
void wide_chosen_card(int x, int w, int y, bool moves, uint32_t ink, uint32_t shadow);
/* Pixels of a picture of the game, 0 where it is clear. */
void wide_picture(const uint32_t *pixels, int w, int h, int x, int y);
/* Words in at most so many lines 15 apart, in the middle of w. Returns how many. */
int  wide_words(int x, int y, int w, int lines, const uint16_t *text, uint32_t ink, uint32_t shadow);

#endif /* PHG_WIDE_MENU_PARTS_H */
