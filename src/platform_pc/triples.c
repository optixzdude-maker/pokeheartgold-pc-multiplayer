/*
 * triples.c - where the six Pokemon of a triple battle stand.
 *
 * The tables of the DS game (gBattlerPokepicPositions and others) end with the
 * battler types of a double battle; types 6 and 7 are the third places. In a
 * triple battle all three of a side stand closer together, from the back row at
 * the first place of the players (the third of the enemies) to the front row.
 */
#include "battle/battle_anim_ball.h"
#include "battle/battle_system.h"
#include "constants/battle.h"

typedef struct {
    s16 x, y, z;
} Place;

/* From BATTLER_TYPE_PLAYER_SIDE_SLOT_1 on. */
static const Place sPlaces[] = {
    { 28,  110, -512 }, { 222, 52, -100 },
    { 66,  115, -256 }, { 188, 46, -370 },
    { 104, 120, 0    }, { 154, 40, -640 },
};

static BOOL sOn;

void PcTriple_Set(BOOL on) {
    sOn = on;
}

BOOL PcTriple_On(void) {
    return sOn;
}

static const Place *FindPlace(int battlerType) {
    if (battlerType >= BATTLER_TYPE_PLAYER_SIDE_SLOT_3 || (sOn && battlerType >= BATTLER_TYPE_PLAYER_SIDE_SLOT_1)) {
        return &sPlaces[battlerType - BATTLER_TYPE_PLAYER_SIDE_SLOT_1];
    }
    return NULL;
}

void PcTriple_GetPicPosition(int battlerType, int *x, int *y) {
    const Place *place = FindPlace(battlerType);
    *x = place != NULL ? place->x : gBattlerSlideInTargetX[battlerType][0];
    *y = place != NULL ? place->y : gBattlerPokepicPositions[0][battlerType][1];
}

int PcTriple_GetPicZ(int battlerType) {
    const Place *place = FindPlace(battlerType);
    return place != NULL ? place->z : gBattlerPokepicPositions[0][battlerType][2];
}
