/* wide_title.h - what comes before the game in one wide picture: the first
 * screens, the film, the title, the menu to go on, Professor Oak's speech and
 * the choice of the first Pokemon. The game says here which part is running. */
#ifndef PHG_WIDE_TITLE_H
#define PHG_WIDE_TITLE_H

#include <stdbool.h>

#include "one_screen.h"
#include "situation.h"

typedef enum {
    PC_TITLE_OTHER,
    PC_TITLE_FILM,            /* `step`: which of its scenes, from 0 on, and 16 times how far it is */
    PC_TITLE_LOGO,
    PC_TITLE_OAK,             /* `step`: enum OakSpeechMainState */
} PcTitlePart;

/* Called by the game in each frame of that part. */
void pc_title_mark(PcTitlePart part, int step);

/* Draws it. False: there is no wide arrangement for it. */
bool pc_wide_title(PcSituation at, float width, PcPicture *out);

#endif /* PHG_WIDE_TITLE_H */
