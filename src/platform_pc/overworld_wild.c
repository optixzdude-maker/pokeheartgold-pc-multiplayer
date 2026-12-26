/*
 * overworld_wild.c - see overworld_wild.h.
 *
 * As the figures of the other players (mp_field.c), they are map objects that
 * are only a picture: nothing collides with them and they are not saved. They
 * move only while our player is free to move, and no object pointer is kept
 * from one frame to the next, since the game deletes and rebuilds its objects
 * on its own: a missing one is created again from its entry here.
 *
 * Online each player's game makes those around its player and tells the others
 * every step, so all see the same ones. Who touches one says so, gets the
 * battle, and it is gone for everybody.
 */
#include "overworld_wild.h"

#include "global.h"

#include "constants/global_fieldmap.h"
#include "constants/maps.h"
#include "constants/field/map_load.h"
#include "constants/movements.h"
#include "constants/species.h"

#include "field_system.h"
#include "field_terrain.h"
#include "field/encounter_check.h"
#include "field/map_object_models.h"
#include "field/map_object_render.h"
#include "follow_mon.h"
#include "map_header.h"
#include "map_matrix.h"
#include "map_object.h"
#include "map_object_movement_commands.h"
#include "map_object_movement_utilities.h"
#include "metatile_behavior.h"
#include "party.h"
#include "player_avatar.h"
#include "player_data.h"
#include "pokemon.h"
#include "script_pokemon_util.h"
#include "sys_flags.h"

#include "expansion.h"
#include "mp/mp_client.h"
#include "mp/mp_link.h"
#include "platform_pc.h"

#include <stdlib.h>
#include <string.h>

#define NEAR_US      5     /* so many around our player, whoever made them */
#define SPAWN_MIN    4     /* tiles from our player */
#define SPAWN_X      8
#define SPAWN_Z      7
#define HIDE_TILES   13
#define SHOW_TILES   11
#define TRY_EVERY    30    /* frames */
#define LIFE         2400  /* frames, half of it by chance */
#define RECREATE     4     /* frames between removing an object and creating one with its id */
#define GRACE        75    /* frames without touching after a battle or a door */
#define REPEAT       240   /* frames: tell the others again, also who just came */
#define FORGET       1200  /* frames without news of one that another game made */
#define MOVE_SLOWER  4     /* movement commands, one per direction */
#define MOVE_WALK    12
#define MOVE_FAST    16

enum { WANDERS, COMES, FLEES };
enum { SAYS_HERE = 1, SAYS_GONE, SAYS_TAKEN };

typedef struct {
    u32 serial;        /* 0: free; the maker's id in the top byte */
    u8 kind;
    u8 owner;          /* player id */
    BOOL mine;
    u16 map;
    u16 x, z;
    fx32 y;
    u8 dir;
    u8 move;           /* of the last step */
    BOOL water;
    int age, wait, untilTold, steps;
    int objectWait;
    /* what it is */
    u16 species, item;
    u8 form, gender, shiny, level;
    u32 pid, ivs;
    Pokemon mon;       /* if mine */
} Wild;

static Wild sWild[PC_WILD_MONS];
static int sTry, sGrace;
static u32 sCounter, sSeed;

static u32 Random(u32 n) {   /* not the game's numbers: they stay as they would be */
    if (sSeed == 0) {
        sSeed = (u32)OS_GetTick() | 1;
    }
    sSeed ^= sSeed << 13;
    sSeed ^= sSeed >> 17;
    sSeed ^= sSeed << 5;
    return sSeed % n;
}

static BOOL Logging(void) {
    static int on = -1;
    if (on < 0) {
        on = getenv("PHG_TEST_WILD_LOG") != NULL;
    }
    return on;
}

static BOOL IsOn(FieldSystem *fieldSystem) {
    SaveVarsFlags *flags;
    if (!pc_visible_encounters()) {
        return FALSE;
    }
    flags = Save_VarsFlags_Get(fieldSystem->saveData);
    return !Save_VarsFlags_CheckHaveFollower(flags) && !Save_VarsFlags_CheckSafariSysFlag(flags) && !Save_VarsFlags_CheckBugContestFlag(flags)
        && !Save_VarsFlags_CheckPalParkSysFlag(flags);
}

/* On a bicycle nobody sees them: too fast to go around them. The game's own
 * encounters are back for that time. */
static BOOL AreHidden(FieldSystem *fieldSystem) {
    return fieldSystem->playerAvatar != NULL && PlayerAvatar_GetState(fieldSystem->playerAvatar) == PLAYER_STATE_CYCLING;
}

BOOL PcWild_IsActive(FieldSystem *fieldSystem) {
    return IsOn(fieldSystem) && !AreHidden(fieldSystem);
}

/* --------------------------------------------------------------- online */

static u8 OthersOnline(int *me) {
    MpPlayer players[MP_CLIENT_PLAYERS];
    u8 mask = 0;
    if (mp_client_state() != MP_ONLINE) {
        *me = 0;
        return 0;
    }
    *me = mp_client_players(players);
    for (int i = 0; i < MP_CLIENT_PLAYERS; i++) {
        mask |= (players[i].online && i != *me) << i;
    }
    return mask;
}

typedef struct {
    u8 says;
    u8 dir, move, water;
    u32 serial;
    u16 map, x, z, species, item;
    u8 form, gender, shiny, level;
    s32 y;
    u32 pid, ivs;
} News;

static void Tell(const Wild *w, int says) {
    int me;
    u8 others = OthersOnline(&me);
    News news = { 0 };
    if (others == 0) {
        return;
    }
    news.says = says;
    news.serial = w->serial;
    news.map = w->map;
    news.x = w->x;
    news.z = w->z;
    news.y = w->y;
    news.dir = w->dir;
    news.move = w->move;
    news.water = w->water;
    news.species = w->species;
    news.item = w->item;
    news.form = w->form;
    news.gender = w->gender;
    news.shiny = w->shiny;
    news.level = w->level;
    news.pid = w->pid;
    news.ivs = w->ivs;
    pc_mp_link_send_wild(others, &news, sizeof news);
}

static Wild *Find(u32 serial) {
    for (int i = 0; i < PC_WILD_MONS; i++) {
        if (sWild[i].serial == serial) {
            return &sWild[i];
        }
    }
    return NULL;
}

void PcWild_Hear(int from, const u8 *data, int size) {
    News news;
    Wild *w;
    if (size != (int)sizeof news) {
        return;
    }
    memcpy(&news, data, sizeof news);
    if (news.serial == 0) {
        return;
    }
    w = Find(news.serial);
    if (news.says != SAYS_HERE) {
        if (w != NULL) {
            w->serial = 0;   /* its object goes in the next update */
            w->objectWait = RECREATE;
        }
        return;
    }
    if (w != NULL && w->mine) {
        return;
    }
    if (w == NULL) {
        if (!pc_species_exists(news.species) || news.map >= MAP_ID_MAX || (w = Find(0)) == NULL) {
            return;
        }
        int objectWait = w->objectWait;
        memset(w, 0, sizeof *w);
        w->objectWait = objectWait;
        w->serial = news.serial;
        w->owner = from;
        w->species = news.species;
        w->item = news.item;
        w->form = news.form;
        w->gender = news.gender;
        w->shiny = news.shiny != 0;
        w->level = news.level < 1 ? 1 : news.level > 100 ? 100 : news.level;
        w->pid = news.pid;
        w->ivs = news.ivs;
        w->water = news.water != 0;
    }
    w->map = news.map;
    w->x = news.x;
    w->z = news.z;
    w->y = news.y;
    w->dir = news.dir & 3;
    w->move = news.move & ~3;
    w->age = 0;
}

/* -------------------------------------------------------------- objects */

static LocalMapObject *ObjectOf(FieldSystem *fieldSystem, const Wild *w) {
    return MapObjectManager_GetFirstActiveObjectByID(fieldSystem->mapObjectManager, PC_WILD_MON_ID + (int)(w - sWild));
}

static int Distance(FieldSystem *fieldSystem, int x, int z) {
    int dx = abs(x - (int)PlayerAvatar_GetXCoord(fieldSystem->playerAvatar)), dz = abs(z - (int)PlayerAvatar_GetZCoord(fieldSystem->playerAvatar));
    return dx > dz ? dx : dz;
}

static BOOL IsHere(FieldSystem *fieldSystem, const Wild *w, int tiles) {
    int map = fieldSystem->location->mapId;
    if (w->map != map && !(MapHeader_MapIsOnMainMatrix(w->map) && MapHeader_MapIsOnMainMatrix(map))) {
        return FALSE;
    }
    return Distance(fieldSystem, w->x, w->z) <= tiles;
}

static void Place(LocalMapObject *object, const Wild *w) {
    VecFx32 position;
    SetPositionToTileCenter(w->x, w->z, &position);
    position.y = w->y;
    MapObject_SetPositionFromVectorAndDirection(object, &position, w->dir);
}

static void CreateObject(FieldSystem *fieldSystem, Wild *w) {
    int form = w->form <= OverworldModelLookupFormCount(w->species) ? w->form : 0;
    LocalMapObject *object = MapObject_Create(fieldSystem->mapObjectManager, w->x, w->z, w->dir, FollowMon_GetSpriteID(w->species, form, w->gender), 0, MAP_NOTHING);
    if (object == NULL) {
        w->objectWait = 60;   /* no room on this map */
        return;
    }
    MapObject_SetID(object, PC_WILD_MON_ID + (int)(w - sWild));
    MapObject_SetXRange(object, -1);
    MapObject_SetYRange(object, -1);
    MapObject_SetFlagsBits(object, (MapObjectFlagBits)(MAPOBJECTFLAG_UNK13 | MAPOBJECTFLAG_KEEP | MAPOBJECTFLAG_UNK19));
    MapObject_ClearFlagsBits(object, (MapObjectFlagBits)(MAPOBJECTFLAG_UNK8 | MAPOBJECTFLAG_UNK7));
    MapObject_SetFlag29(object, TRUE);
    Place(object, w);
    MapObject_SetParam(object, 0, 2);
    FollowMon_SetObjectParams(object, w->species, form, w->shiny);
    FollowMonBillboard_ResetPalette(object);
}

static BOOL IsFree(LocalMapObject *object) {
    return MapObject_AreBitsSetForMovementScriptInit(object) && MapObject_ClearHeldMovementIfActive(object);
}

static int DirectionTo(int dx, int dz) {
    return abs(dx) > abs(dz) ? (dx > 0 ? DIR_EAST : DIR_WEST) : dz > 0 ? DIR_SOUTH : DIR_NORTH;
}

/* ----------------------------------------------------------------- ours */

static BOOL TileSuits(FieldSystem *fieldSystem, int x, int z, BOOL *water) {
    u8 behavior;
    if (x < 0 || z < 0 || MapMatrix_GetMapHeader(fieldSystem->mapMatrix, x / 32, z / 32) != fieldSystem->location->mapId
        || FieldSystem_CheckTileCollision(fieldSystem, x, z)) {
        return FALSE;
    }
    behavior = GetMetatileBehavior(fieldSystem, x, z);
    *water = MetatileBehavior_IsSurfableWater(behavior);
    return FieldSystem_CanGenerateStepEncounter(fieldSystem, behavior);
}

static BOOL IsTaken(FieldSystem *fieldSystem, int x, int z) {
    if (MapObjectManager_GetFirstObjectWithXAndZ(fieldSystem->mapObjectManager, x, z, TRUE) != NULL) {
        return TRUE;
    }
    for (int i = 0; i < PC_WILD_MONS; i++) {
        if (sWild[i].serial != 0 && sWild[i].x == x && sWild[i].z == z) {
            return TRUE;
        }
    }
    return FALSE;
}

static BOOL OnPlayer(FieldSystem *fieldSystem, int x, int z) {
    return Distance(fieldSystem, x, z) == 0;
}

static BOOL Step(FieldSystem *fieldSystem, Wild *w, LocalMapObject *object, int dir, int move) {
    int x = w->x + (dir == DIR_EAST) - (dir == DIR_WEST), z = w->z + (dir == DIR_SOUTH) - (dir == DIR_NORTH);
    BOOL water = FALSE;
    s8 slope = 0;
    VecFx32 position;
    MapObject_CopyPositionVector(object, &position);
    if (OnPlayer(fieldSystem, x, z)) {
        if (w->kind != COMES || sGrace > 0 || MetatileBehavior_IsSurfableWater(GetMetatileBehavior(fieldSystem, x, z)) != w->water) {
            return FALSE;
        }
    } else if (!TileSuits(fieldSystem, x, z, &water) || water != w->water || IsTaken(fieldSystem, x, z)
        || FieldSystem_CheckCollisionAndHeight(fieldSystem, &position, x, z, &slope)) {
        return FALSE;
    }
    w->x = x;
    w->z = z;
    w->dir = dir;
    w->move = move;
    MapObject_SetHeldMovement(object, move + dir);
    return TRUE;
}

static void Decide(FieldSystem *fieldSystem, Wild *w, LocalMapObject *object) {
    int dx = (int)PlayerAvatar_GetXCoord(fieldSystem->playerAvatar) - w->x, dz = (int)PlayerAvatar_GetZCoord(fieldSystem->playerAvatar) - w->z;
    int far = abs(dx) + abs(dz), dir;
    BOOL stepped = FALSE;

    w->y = MapObject_GetPositionVectorYCoord(object);
    if (w->kind == COMES && far <= 7 && far > 0 && w->steps < 14 && sGrace == 0) {
        dir = DirectionTo(dx, dz);
        stepped = Step(fieldSystem, w, object, dir, MOVE_WALK);
        if (!stepped && dx != 0 && dz != 0) {   /* around a corner */
            dir = dir == DIR_EAST || dir == DIR_WEST ? (dz > 0 ? DIR_SOUTH : DIR_NORTH) : dx > 0 ? DIR_EAST : DIR_WEST;
            stepped = Step(fieldSystem, w, object, dir, MOVE_WALK);
        }
        w->steps++;
        w->wait = Random(5) == 0 ? 20 : 2;
    } else if (w->kind == FLEES && far <= 4 && w->steps < 20) {
        dir = GetOppositeDirection(DirectionTo(dx, dz));
        stepped = Step(fieldSystem, w, object, dir, MOVE_FAST) || Step(fieldSystem, w, object, (dir + 2) & 3, MOVE_FAST) || Step(fieldSystem, w, object, Random(4), MOVE_FAST);
        w->steps++;
        w->wait = stepped ? 0 : 15;
    } else {
        if (w->steps >= 14 && Random(12) == 0) {
            w->steps = 0;   /* rested */
        }
        dir = Random(4);
        if (Random(3) != 0) {
            stepped = Step(fieldSystem, w, object, dir, w->kind == WANDERS ? MOVE_SLOWER : MOVE_WALK);
        }
        w->wait = 20 + Random(80);
    }
    if (!stepped && w->dir != dir) {
        w->dir = dir;
        MapObject_SetHeldMovement(object, MOVEMENT_FACE_UP + dir);
        stepped = TRUE;
    }
    if (stepped) {
        Tell(w, SAYS_HERE);
        w->untilTold = REPEAT;
    }
}

static void Remove(Wild *w, LocalMapObject *object) {
    if (Logging()) {
        pc_log("wild: %d gone", (int)(w - sWild));
    }
    if (w->mine) {
        Tell(w, SAYS_GONE);
    }
    if (object != NULL) {
        MapObject_Remove(object);
    }
    w->serial = 0;
    w->objectWait = RECREATE;
}

static void TryNew(FieldSystem *fieldSystem) {
    Wild *w = NULL;
    VecFx32 position;
    BOOL water;
    int near = 0, x = 0, z = 0, i, me, places = 0, legend, level;

    for (i = 0; i < PC_WILD_MONS; i++) {
        if (sWild[i].serial != 0) {
            near += IsHere(fieldSystem, &sWild[i], SHOW_TILES);
        } else if (w == NULL && sWild[i].objectWait == 0) {
            w = &sWild[i];
        }
    }
    if (getenv("PHG_TEST_NO_ENCOUNTERS") != NULL || w == NULL || near >= NEAR_US || !MapHeader_HasWildEncounters(fieldSystem->location->mapId)) {
        return;
    }
    /* a tile at random, and how much grass there is */
    for (i = 0; i < 40; i++) {
        int tx = (int)PlayerAvatar_GetXCoord(fieldSystem->playerAvatar) + (int)Random(2 * SPAWN_X + 1) - SPAWN_X;
        int tz = (int)PlayerAvatar_GetZCoord(fieldSystem->playerAvatar) + (int)Random(2 * SPAWN_Z + 1) - SPAWN_Z;
        if (TileSuits(fieldSystem, tx, tz, &water)) {
            places++;
            if (Distance(fieldSystem, tx, tz) >= SPAWN_MIN && !IsTaken(fieldSystem, tx, tz)) {
                x = tx;
                z = tz;
            }
        }
    }
    if (x == 0 || near >= 1 + places / 5) {
        return;
    }
    SetPositionToTileCenter(x, z, &position);
    position.y = MapObject_GetPositionVectorYCoord(PlayerAvatar_GetMapObject(fieldSystem->playerAvatar));
    if (!FieldSystem_SnapToTerrainHeight(fieldSystem, &position) || !PcEncounter_Make(fieldSystem, x, z, &w->mon)) {
        return;
    }
    w->species = GetMonData(&w->mon, MON_DATA_SPECIES, NULL);
    for (i = 0; pc_expansion_legend(fieldSystem->location->mapId, i, &legend, &level); i++) {
        for (int k = 0; k < PC_WILD_MONS && legend == w->species; k++) {
            if (sWild[k].serial != 0 && sWild[k].species == legend) {
                return;   /* there is only one */
            }
        }
    }
    TileSuits(fieldSystem, x, z, &w->water);
    OthersOnline(&me);
    if (++sCounter >= 0xFFFFFF) {
        sCounter = 1;
    }
    w->serial = (u32)(me + 1) << 24 | sCounter;
    w->mine = TRUE;
    w->owner = me;
    i = Random(4);
    w->kind = i == 0 ? COMES : i == 1 ? FLEES : WANDERS;
    w->map = fieldSystem->location->mapId;
    w->x = x;
    w->z = z;
    w->y = position.y;
    w->dir = Random(4);
    w->move = MOVE_WALK;
    w->age = Random(LIFE / 2);
    w->wait = 60;
    w->steps = 0;
    w->untilTold = 0;
    w->item = GetMonData(&w->mon, MON_DATA_HELD_ITEM, NULL);
    w->form = GetMonData(&w->mon, MON_DATA_FORM, NULL);
    w->gender = GetMonData(&w->mon, MON_DATA_GENDER, NULL);
    w->shiny = MonIsShiny(&w->mon);
    w->level = GetMonData(&w->mon, MON_DATA_LEVEL, NULL);
    w->pid = GetMonData(&w->mon, MON_DATA_PERSONALITY, NULL);
    w->ivs = GetMonData(&w->mon, MON_DATA_COMBINED_IVS, NULL);
    if (Logging()) {
        pc_log("wild: %d species %d form %d level %d shiny %d kind %d at %d,%d map %d water %d", (int)(w - sWild), w->species, w->form, w->level, w->shiny, w->kind, x, z,
            w->map, w->water);
    }
}

/* --------------------------------------------------------------- update */

/* One that another game moves: do as it says. */
static void Follow(Wild *w, LocalMapObject *object) {
    int dx = w->x - (int)MapObject_GetXCoord(object), dz = w->z - (int)MapObject_GetZCoord(object), length = abs(dx) + abs(dz);
    if (length > 3) {
        Place(object, w);
    } else if (length > 0) {
        MapObject_SetHeldMovement(object, (length > 1 ? MOVE_FAST : w->move >= MOVE_SLOWER && w->move <= MOVE_FAST ? w->move : MOVE_WALK) + DirectionTo(dx, dz));
    } else if (MapObject_GetFacingDirection(object) != w->dir) {
        MapObject_SetHeldMovement(object, MOVEMENT_FACE_UP + w->dir);
    }
}

void PcWild_Update(FieldSystem *fieldSystem) {
    BOOL ready = fieldSystem->runningFieldMap && fieldSystem->playerAvatar != NULL && fieldSystem->mapObjectManager != NULL && fieldSystem->mapLoadManager != NULL;
    BOOL free = ready && FieldSystem_IsPlayerMovementAllowed(fieldSystem) && fieldSystem->mapLoadType == MAP_LOAD_TYPE_OVERWORLD;
    BOOL active = IsOn(fieldSystem), hidden = AreHidden(fieldSystem);
    int me;
    u8 others = OthersOnline(&me);

    if (!ready || hidden) {
        sGrace = GRACE;
    }
    for (int i = 0; i < PC_WILD_MONS; i++) {
        Wild *w = &sWild[i];
        if (w->serial != 0 && w->mine && --w->untilTold <= 0) {
            w->untilTold = REPEAT;
            Tell(w, SAYS_HERE);
        }
        if (w->serial != 0 && !w->mine && (++w->age > FORGET || !(others >> w->owner & 1))) {
            w->serial = 0;
            w->objectWait = RECREATE;
        }
        if (!free) {
            continue;
        }
        LocalMapObject *object = ObjectOf(fieldSystem, w);
        if (w->serial == 0) {
            if (object != NULL) {
                MapObject_Remove(object);
                w->objectWait = RECREATE;
            } else if (w->objectWait > 0) {
                w->objectWait--;
            }
            continue;
        }
        if (!active || (w->mine && (++w->age > LIFE || !IsHere(fieldSystem, w, HIDE_TILES)))) {
            Remove(w, object);
            continue;
        }
        if (hidden || !IsHere(fieldSystem, w, HIDE_TILES)) {   /* only here: the other players still see it */
            if (object != NULL) {
                MapObject_Remove(object);
                w->objectWait = RECREATE;
            }
            continue;
        }
        if (object == NULL) {
            if (w->objectWait > 0) {
                w->objectWait--;
            } else if (IsHere(fieldSystem, w, SHOW_TILES) && !OnPlayer(fieldSystem, w->x, w->z)) {
                CreateObject(fieldSystem, w);
            }
            continue;
        }
        if (!IsFree(object)) {
            continue;
        }
        if (!w->mine) {
            Follow(w, object);
        } else if (w->wait > 0) {
            w->wait--;
        } else {
            Decide(fieldSystem, w, object);
        }
    }
    if (free) {
        sGrace -= sGrace > 0;
        if (active && !hidden && ++sTry >= TRY_EVERY) {
            sTry = 0;
            TryNew(fieldSystem);
        }
    }
}

/* --------------------------------------------------------------- battle */

/* One that another game made becomes ours: the same Pokemon, met by our player. */
static void MakeFromNews(FieldSystem *fieldSystem, Wild *w) {
    u32 otId = PlayerProfile_GetTrainerID(Save_PlayerData_GetProfile(fieldSystem->saveData)), pid = w->pid;
    if (w->shiny) {   /* for our number, with the gender that was seen */
        for (u32 i = 0; i < 0x10000; i++) {
            u32 high = ((pid >> 16) + i) & 0xFFFF;
            u32 p = high << 16 | (high ^ (otId >> 16) ^ (otId & 0xFFFF) ^ (pid & 7));
            if (GetGenderBySpeciesAndPersonality(w->species, p) == w->gender) {
                pid = p;
                break;
            }
        }
    }
    CreateMonWithFixedIVs(&w->mon, w->species, w->level, w->ivs, pid);
    SetMonData(&w->mon, MON_DATA_OT_ID, &otId);
    SetMonData(&w->mon, MON_DATA_HELD_ITEM, &w->item);
    if (w->form != 0) {
        SetMonData(&w->mon, MON_DATA_FORM, &w->form);
        UpdateMonAbility(&w->mon);
        for (int i = 0; i < MAX_MON_MOVES; i++) {
            u16 none = 0;
            SetMonData(&w->mon, MON_DATA_MOVE1 + i, &none);
        }
        InitBoxMonMoveset(Mon_GetBoxMon(&w->mon));
        CalcMonLevelAndStats(&w->mon);
    }
}

BOOL PcWild_TryBattle(FieldSystem *fieldSystem) {
    LocalMapObject *player = PlayerAvatar_GetMapObject(fieldSystem->playerAvatar);
    int x = MapObject_GetXCoord(player), z = MapObject_GetZCoord(player);
    int oldX = MapObject_GetPreviousXCoord(player), oldZ = MapObject_GetPreviousZCoord(player);

    if (sGrace > 0 || !PcWild_IsActive(fieldSystem)) {
        return FALSE;
    }
    for (int i = 0; i < PC_WILD_MONS; i++) {
        Wild *w = &sWild[i];
        LocalMapObject *object;
        if (w->serial == 0 || !IsHere(fieldSystem, w, 2) || (object = ObjectOf(fieldSystem, w)) == NULL) {
            continue;
        }
        int wx = MapObject_GetXCoord(object), wz = MapObject_GetZCoord(object);
        BOOL passed = wx == oldX && wz == oldZ && (int)MapObject_GetPreviousXCoord(object) == x && (int)MapObject_GetPreviousZCoord(object) == z;
        if (!(wx == x && wz == z) && !passed) {
            continue;
        }
        if (abs(MapObject_GetPositionVectorYCoord(object) - MapObject_GetPositionVectorYCoord(player)) > MAP_TILE_SIZE) {
            continue;   /* on or under a bridge */
        }
        if (!w->mine) {
            MakeFromNews(fieldSystem, w);
        }
        Tell(w, SAYS_TAKEN);
        if (Logging()) {
            pc_log("wild: %d touched, species %d level %d mine %d shiny %d %d gender %d %d", i, w->species, w->level, w->mine, w->shiny, MonIsShiny(&w->mon), w->gender,
                (int)GetMonData(&w->mon, MON_DATA_GENDER, NULL));
        }
        w->serial = 0;
        w->objectWait = RECREATE;
        MapObject_Remove(object);
        sGrace = GRACE;
        PcEncounter_Start(fieldSystem, &w->mon);
        return TRUE;
    }
    return FALSE;
}
