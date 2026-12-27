/*
 * autosave.h - saves after every battle (config.ini [options] autosave).
 */
#ifndef PHG_AUTOSAVE_H
#define PHG_AUTOSAVE_H

#include "field_types_def.h"

/* A battle ended: save as soon as the player can walk again. */
void pc_autosave_wanted(void);
/* A game begins, or another one is loaded. */
void pc_autosave_forget(void);
/* Each frame the player is free and nothing starts; resting: on a tile, not
 * between two - where the X menu opens. */
void pc_autosave_update(FieldSystem *fieldSystem, BOOL resting);

#endif /* PHG_AUTOSAVE_H */
