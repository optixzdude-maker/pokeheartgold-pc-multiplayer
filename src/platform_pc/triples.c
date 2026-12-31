/*
 * triples.c - where the six Pokemon of a triple battle stand, and the camera
 * that looks at them, as in Black and White.
 *
 * The tables of the DS game (gBattlerPokepicPositions and others) end with the
 * battler types of a double battle; types 6 and 7 are the third places. All of a
 * side stand next to each other, as far apart as the picture has room. The camera
 * turns to the one it is about: the places are those on the screen as it looks
 * now, so that all animations find them there. It moves between the animations,
 * never during one.
 */
#include "battle/battle_anim_ball.h"
#include "battle/battle_controller_opponent.h"
#include "battle/battle_system.h"
#include "constants/battle.h"

#include "battle_wide.h"
#include "pokepic.h"

#define ONE         256  /* from one place to the next */
#define OWN_X       72   /* the own one in the middle, on the DS */
#define OWN_APART   46
#define OWN_GOES    14   /* pixels, while the camera goes to the next one */
#define FOE_X       188  /* the enemy, or the middle of them */
#define FOE_APART   56
#define MOVE_FRAMES 18
#define WAIT_FRAMES 50   /* for the ball, the fall, of one before the camera leaves it */

typedef struct {
    int own, foe; /* -ONE left, 0 the middle, ONE right */
} Look;

/* From BATTLER_TYPE_PLAYER_SIDE_SLOT_1 on. */
static const struct {
    s16 place, y, z;
} sPlaces[] = {
    { -1, 108, -512 }, { 1,  48, -100 },
    { 0,  112, -256 }, { 0,  44, -370 },
    { 1,  116, 0    }, { -1, 48, -640 },
};

static BOOL sOn;
static Look sFrom, sTo, sNow;
static int sStep;      /* of MOVE_FRAMES */
static int sHome;      /* the battler type of the own Pokemon that is chosen for */
static BOOL sBegun;    /* somebody has chosen: from here on it moves */
static int sWait, sWaited;
static Look sFirst;    /* how it looked at the start */

static void TellCamera(void);

void PcTriple_Set(BOOL on) {
    sOn = on;
    TellCamera();
}

BOOL PcTriple_On(void) {
    return sOn;
}

static int PlaceOf(int battlerType) {
    return sPlaces[battlerType - BATTLER_TYPE_PLAYER_SIDE_SLOT_1].place * ONE;
}

static int ScreenX(int battlerType) {
    if (battlerType & BATTLER_TYPE_IS_ENEMY) {
        return FOE_X + (PlaceOf(battlerType) - sNow.foe) * FOE_APART / ONE;
    }
    int more = pc_battle_wide_side() * 2 / 5; /* there is room to the left */
    return OWN_X - more + (PlaceOf(battlerType) * (OWN_APART + more) - sNow.own * OWN_GOES) / ONE;
}

static BOOL HasPlace(int battlerType) {
    return battlerType >= BATTLER_TYPE_PLAYER_SIDE_SLOT_3 || (sOn && battlerType >= BATTLER_TYPE_PLAYER_SIDE_SLOT_1);
}

void PcTriple_GetPicPosition(int battlerType, int *x, int *y) {
    BOOL has = HasPlace(battlerType);
    *x = has ? ScreenX(battlerType) : gBattlerSlideInTargetX[battlerType][0];
    *y = has ? sPlaces[battlerType - BATTLER_TYPE_PLAYER_SIDE_SLOT_1].y : gBattlerPokepicPositions[0][battlerType][1];
}

int PcTriple_GetPicZ(int battlerType) {
    return HasPlace(battlerType) ? sPlaces[battlerType - BATTLER_TYPE_PLAYER_SIDE_SLOT_1].z : gBattlerPokepicPositions[0][battlerType][2];
}

int PcTriple_GetTrainerX(int battlerType) {
    return 58 + sPlaces[battlerType - BATTLER_TYPE_PLAYER_SIDE_SLOT_1].place * 36;
}

/* The background goes with the enemies. */
static int Scroll(void) {
    return (sNow.foe - sFirst.foe) * FOE_APART / ONE;
}

static void TellCamera(void) {
    PcBattleCamera camera = { sOn, 0, 0, 0 };
    if (sOn) {
        camera.own = (float)(sNow.own - sFirst.own) / ONE;
        camera.foe = (float)(sNow.foe - sFirst.foe) / ONE;
        camera.scroll = Scroll();
    }
    pc_battle_wide_set_camera(&camera);
}

static Pokepic *PicOf(BattleSystem *battleSystem, int battlerId) {
    Pokepic *pokepic = OpponentData_GetPokepic(BattleSystem_GetOpponentData(battleSystem, battlerId));
    return pokepic != NULL && Pokepic_IsActive(pokepic) && pokepic->polygonId == battlerId ? pokepic : NULL;
}

/* The middle of the enemies that are there. */
static int MiddleOfFoes(BattleSystem *battleSystem) {
    int sum = 0, count = 0;
    for (int i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
        int type = BattleSystem_GetBattlerType(battleSystem, i);
        if ((type & BATTLER_TYPE_IS_ENEMY) && !BattleSystem_IsPlaceEmpty(battleSystem, i) && (!sBegun || PicOf(battleSystem, i) != NULL)) {
            sum += PlaceOf(type);
            count++;
        }
    }
    return count > 0 ? sum / count : 0;
}

void PcTriple_Begin(BattleSystem *battleSystem) {
    sBegun = FALSE;
    sHome = BATTLER_TYPE_PLAYER_SIDE_SLOT_2;
    for (int i = BattleSystem_GetMaxBattlers(battleSystem) - 1; i >= 0; i--) {
        int type = BattleSystem_GetBattlerType(battleSystem, i);
        if (!(type & BATTLER_TYPE_IS_ENEMY) && OpponentData_GetInputMode(BattleSystem_GetOpponentData(battleSystem, i)) == 0) {
            sHome = type;
        }
    }
    sTo.own = PlaceOf(sHome);
    sTo.foe = MiddleOfFoes(battleSystem);
    sFrom = sNow = sFirst = sTo;
    sStep = MOVE_FRAMES;
    sWait = sWaited = 0;
    TellCamera();
}

static void LookAt(int own, int foe) {
    if (own != sTo.own || foe != sTo.foe) {
        sFrom = sNow;
        sTo.own = own;
        sTo.foe = foe;
        sStep = 0;
    }
}

void PcTriple_Frame(BattleSystem *battleSystem) {
    int before[BATTLER_MAX], count = BattleSystem_GetMaxBattlers(battleSystem), scroll = Scroll();
    if (sWait > 0) {
        sWait--;
    }
    if (sStep >= MOVE_FRAMES) {
        return;
    }
    for (int i = 0; i < count; i++) {
        before[i] = ScreenX(BattleSystem_GetBattlerType(battleSystem, i));
    }
    sStep++;
    float t = (float)sStep / MOVE_FRAMES;
    t = t * t * (3 - 2 * t);
    sNow.own = sFrom.own + (int)((float)(sTo.own - sFrom.own) * t);
    sNow.foe = sFrom.foe + (int)((float)(sTo.foe - sFrom.foe) * t);
    if (sStep == MOVE_FRAMES) {
        sNow = sTo;
    }
    TellCamera();
    for (int i = 0; i < count; i++) {
        Pokepic *pokepic = PicOf(battleSystem, i);
        int by = ScreenX(BattleSystem_GetBattlerType(battleSystem, i)) - before[i];
        if (pokepic != NULL && by != 0) {
            Pokepic_AddAttr(pokepic, POKEPIC_X, by);
        }
    }
    BattleTerrain *ground = BattleSystem_GetBattleTerrain(battleSystem, 1); /* that of the enemies goes with them */
    if (ground->sprite != NULL && scroll != Scroll()) {
        s16 x, y;
        ManagedSprite_GetPositionXY(ground->sprite, &x, &y);
        ManagedSprite_SetPositionXY(ground->sprite, x + scroll - Scroll(), y);
    }
}

BOOL PcTriple_Ready(BattleSystem *battleSystem, int battlerId, int what, int attacker, int defender) {
    int type = BattleSystem_GetBattlerType(battleSystem, battlerId);
    int middle = MiddleOfFoes(battleSystem), own = PlaceOf(sHome), foe = middle;

    if (what == PC_TRIPLE_CHOOSE) {
        sBegun = TRUE;
        sHome = type;
        LookAt(PlaceOf(type), middle);
        return TRUE;
    }
    if (!sBegun) {
        return TRUE;
    }
    if (what == PC_TRIPLE_ANIM) {
        type = BattleSystem_GetBattlerType(battleSystem, attacker);
        int other = BattleSystem_GetBattlerType(battleSystem, defender);
        if (!(type & BATTLER_TYPE_IS_ENEMY) && (other & BATTLER_TYPE_IS_ENEMY)) {
            own = PlaceOf(type);
            foe = (middle + PlaceOf(other)) / 2;
        } else if ((type & BATTLER_TYPE_IS_ENEMY) && !(other & BATTLER_TYPE_IS_ENEMY)) {
            own = PlaceOf(other);
            foe = PlaceOf(type) * 3 / 4;
        } else if (type & BATTLER_TYPE_IS_ENEMY) {
            foe = PlaceOf(type) * 3 / 4;
        } else {
            own = PlaceOf(type);
        }
    } else if (type & BATTLER_TYPE_IS_ENEMY) {
        foe = PlaceOf(type) * 3 / 4;
    } else {
        own = PlaceOf(type);
    }
    if (sStep >= MOVE_FRAMES && sWait > 0 && (own != sTo.own || foe != sTo.foe) && what == PC_TRIPLE_SHOW) {
        return TRUE; /* two at the same time: the camera stays with the first one */
    }
    LookAt(own, foe);
    if (what == PC_TRIPLE_MESSAGE) {
        return TRUE; /* it goes there while the text appears */
    }
    if (sStep < MOVE_FRAMES && ++sWaited < MOVE_FRAMES * 3) {
        return FALSE;
    }
    sWaited = 0;
    sWait = what == PC_TRIPLE_SHOW ? WAIT_FRAMES : 0;
    return TRUE;
}
