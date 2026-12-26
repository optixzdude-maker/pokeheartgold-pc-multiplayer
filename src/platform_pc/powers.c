/*
 * powers.c - see powers.h.
 *
 * The machine that runs the battle keeps the state in BattleContext. The others
 * learn of it from the messages (numbers 3003 and on, in the pack): who used what,
 * how to draw them.
 */
#include "powers.h"

#include <stdio.h>

#include "constants/abilities.h"

#include "battle/battle_controller.h"
#include "battle/battle_controller_opponent.h"
#include "battle/battle_system.h"
#include "battle/battle_util.h"
#include "constants/battle.h"
#include "constants/battle_subscript.h"
#include "constants/move_effects.h"
#include "constants/moves.h"
#include "constants/pokemon.h"

#include "bag.h"
#include "expansion.h"
#include "expansion_ids.h"
#include "mega.h"
#include "new_evolutions.h"
#include "new_moves.h"
#include "new_trainers.h"
#include "party.h"
#include "pokemon.h"
#include "pokepic.h"
#include "save.h"

/* tools/expansion/build_pack.py; three of each: ours, a wild one, the foe's */
#define MESSAGE_FORM_CHANGE 721
#define MESSAGE_WHAT_WILL_DO 921 /* the command menu */
#define MESSAGE_TERASTAL    3003 /* for each type */
#define MESSAGE_DYNAMAX     3057
#define MESSAGE_DYNAMAX_END 3060
#define MESSAGE_Z_MOVE      3063

#define ITEM_FIRST_Z_CRYSTAL 776
#define ITEM_DYNAMAX_BAND    1077
#define ITEM_TERA_ORB        1833

#define TYPE_COUNT       18
#define DYNAMAX_TURNS    3
#define BOSS_LEVEL       30
#define UP_1(stat)       (15 + (stat) - 1)
#define DOWN_1(stat)     (22 + (stat) - 1)
#define SUBSCRIPT_HAIL      360
#define SUBSCRIPT_SUN       361
#define SUBSCRIPT_RAIN      362
#define SUBSCRIPT_SANDSTORM 363
#define SUBSCRIPT_TERRAIN   354

/* by type: Normal, Fighting, Flying, Poison, Ground, Rock, Bug, Ghost, Steel, Fairy, Fire, Water, Grass, Electric, Psychic, Ice, Dragon, Dark */
static const u16 sMaxMoves[TYPE_COUNT] = { MOVE_MAX_STRIKE, MOVE_MAX_KNUCKLE, MOVE_MAX_AIRSTREAM, MOVE_MAX_OOZE, MOVE_MAX_QUAKE, MOVE_MAX_ROCKFALL,
    MOVE_MAX_FLUTTERBY, MOVE_MAX_PHANTASM, MOVE_MAX_STEELSPIKE, MOVE_MAX_STARFALL, MOVE_MAX_FLARE, MOVE_MAX_GEYSER, MOVE_MAX_OVERGROWTH,
    MOVE_MAX_LIGHTNING, MOVE_MAX_MINDSTORM, MOVE_MAX_HAILSTORM, MOVE_MAX_WYRMWIND, MOVE_MAX_DARKNESS };
/* the physical ones, the special one is the next number */
static const u16 sZMoves[TYPE_COUNT] = { MOVE_BREAKNECK_BLITZ_PHYSICAL, MOVE_ALL_OUT_PUMMELING_PHYSICAL, MOVE_SUPERSONIC_SKYSTRIKE_PHYSICAL,
    MOVE_ACID_DOWNPOUR_PHYSICAL, MOVE_TECTONIC_RAGE_PHYSICAL, MOVE_CONTINENTAL_CRUSH_PHYSICAL, MOVE_SAVAGE_SPIN_OUT_PHYSICAL,
    MOVE_NEVER_ENDING_NIGHTMARE_PHYSICAL, MOVE_CORKSCREW_CRASH_PHYSICAL, MOVE_TWINKLE_TACKLE_PHYSICAL, MOVE_INFERNO_OVERDRIVE_PHYSICAL,
    MOVE_HYDRO_VORTEX_PHYSICAL, MOVE_BLOOM_DOOM_PHYSICAL, MOVE_GIGAVOLT_HAVOC_PHYSICAL, MOVE_SHATTERED_PSYCHE_PHYSICAL,
    MOVE_SUBZERO_SLAMMER_PHYSICAL, MOVE_DEVASTATING_DRAKE_PHYSICAL, MOVE_BLACK_HOLE_ECLIPSE_PHYSICAL };
/* hg-engine draws the same few sparks for all of them: a strong old move instead */
static const u16 sAnimations[TYPE_COUNT] = { MOVE_GIGA_IMPACT, MOVE_CLOSE_COMBAT, MOVE_BRAVE_BIRD, MOVE_GUNK_SHOT, MOVE_EARTHQUAKE, MOVE_STONE_EDGE,
    MOVE_BUG_BUZZ, MOVE_SHADOW_BALL, MOVE_FLASH_CANNON, MOVE_MOONBLAST, MOVE_FIRE_BLAST, MOVE_HYDRO_PUMP, MOVE_LEAF_STORM, MOVE_THUNDER,
    MOVE_PSYCHIC, MOVE_BLIZZARD, MOVE_DRACO_METEOR, MOVE_DARK_PULSE };
/* in the order of the items */
static const u8 sCrystalTypes[TYPE_COUNT] = { TYPE_NORMAL, TYPE_FIRE, TYPE_WATER, TYPE_ELECTRIC, TYPE_GRASS, TYPE_ICE, TYPE_FIGHTING, TYPE_POISON,
    TYPE_GROUND, TYPE_FLYING, TYPE_PSYCHIC, TYPE_BUG, TYPE_ROCK, TYPE_GHOST, TYPE_DRAGON, TYPE_DARK, TYPE_STEEL, TYPE_MYSTERY };
static const char *const sTypeNames[TYPE_COUNT] = { "NORMAL", "FIGHTING", "FLYING", "POISON", "GROUND", "ROCK", "BUG", "GHOST", "STEEL", "FAIRY", "FIRE",
    "WATER", "GRASS", "ELECTRIC", "PSYCHIC", "ICE", "DRAGON", "DARK" };
static const u16 sTypeColors[TYPE_COUNT] = { GX_RGB(31, 31, 31), GX_RGB(28, 8, 6), GX_RGB(18, 22, 31), GX_RGB(22, 8, 24), GX_RGB(28, 21, 10), GX_RGB(22, 18, 8),
    GX_RGB(20, 26, 4), GX_RGB(12, 8, 22), GX_RGB(22, 24, 27), GX_RGB(31, 18, 26), GX_RGB(31, 14, 4), GX_RGB(6, 16, 31), GX_RGB(8, 28, 8),
    GX_RGB(31, 28, 4), GX_RGB(31, 10, 20), GX_RGB(16, 30, 31), GX_RGB(12, 8, 31), GX_RGB(8, 6, 8) };

/* ------------------------------------------------------------ every machine */

static struct {
    u8 used[BATTLER_MAX]; /* it used the power of its trainer */
    u8 kind[BATTLER_MAX]; /* PC_POWER_TERASTAL or PC_POWER_DYNAMAX, now */
    u8 mon[BATTLER_MAX];  /* the place in the party of who that is */
    u8 type[BATTLER_MAX];
    s8 now[BATTLER_MAX];  /* the place of who fights, + 1; 0: not known */
} s_seen;

static int TeraType(u32 personality, int type1, int type2) {
    if ((personality >> 8) % 8 == 0) {
        return (personality >> 11) % TYPE_COUNT;
    }
    return personality & 1 ? type2 : type1;
}

static int TeraTypeOf(Pokemon *mon) {
    return TeraType(GetMonData(mon, MON_DATA_PERSONALITY, NULL), GetMonData(mon, MON_DATA_TYPE_1, NULL), GetMonData(mon, MON_DATA_TYPE_2, NULL));
}

static int CrystalType(int item) {
    return item >= ITEM_FIRST_Z_CRYSTAL && item < ITEM_FIRST_Z_CRYSTAL + TYPE_COUNT ? sCrystalTypes[item - ITEM_FIRST_Z_CRYSTAL] : -1;
}

BOOL PcPowers_SeenUsed(BattleSystem *battleSystem, int battlerId) {
    for (int i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
        if (s_seen.used[i] && BattleSystem_GetParty(battleSystem, i) == BattleSystem_GetParty(battleSystem, battlerId)) {
            return TRUE;
        }
    }
    return FALSE;
}

BOOL PcPowers_Offered(BattleSystem *battleSystem, int battlerId, int monIndex, int kind) {
    Pokemon *mon = BattleSystem_GetPartyMon(battleSystem, battlerId, monIndex);

    if (pc_expansion_id() == 0 || PcPowers_SeenUsed(battleSystem, battlerId)) {
        return FALSE;
    }
    switch (kind) {
    case PC_POWER_TERASTAL:
        return Bag_HasItem(Save_Bag_Get(SaveData_Get()), ITEM_TERA_ORB, 1, HEAP_ID_BATTLE);
    case PC_POWER_DYNAMAX:
        return Bag_HasItem(Save_Bag_Get(SaveData_Get()), ITEM_DYNAMAX_BAND, 1, HEAP_ID_BATTLE);
    case PC_POWER_Z_MOVE: {
        int type = CrystalType(GetMonData(mon, MON_DATA_HELD_ITEM, NULL));
        for (int i = 0; type >= 0 && i < MAX_MON_MOVES; i++) {
            int move = GetMonData(mon, MON_DATA_MOVE1 + i, NULL);
            if (move != 0 && (int)GetMoveAttr(move, MOVEATTR_TYPE) == type && GetMoveAttr(move, MOVEATTR_POWER) != 0) {
                return TRUE;
            }
        }
        return FALSE;
    }
    }
    return FALSE;
}

const char *PcPowers_MenuText(BattleSystem *battleSystem, int battlerId, int monIndex, int kind) {
    static char text[64];
    Pokemon *mon = BattleSystem_GetPartyMon(battleSystem, battlerId, monIndex);
    switch (kind) {
    case PC_POWER_MEGA:
        return "Mega Evolution is ready!";
    case PC_POWER_TERASTAL:
        snprintf(text, sizeof text, "Terastal (%s) is ready!", sTypeNames[TeraTypeOf(mon)]);
        return text;
    case PC_POWER_DYNAMAX:
        return "Dynamax is ready!";
    case PC_POWER_Z_MOVE:
        snprintf(text, sizeof text, "Z-Move (%s) is ready!", sTypeNames[CrystalType(GetMonData(mon, MON_DATA_HELD_ITEM, NULL))]);
        return text;
    }
    return "Choose a move.";
}

static void Show(BattleSystem *battleSystem, int battlerId) {
    Pokepic *pokepic = OpponentData_GetPokepic(BattleSystem_GetOpponentData(battleSystem, battlerId));
    BOOL now = s_seen.now[battlerId] == 0 || s_seen.now[battlerId] == s_seen.mon[battlerId] + 1;

    if (pokepic == NULL || !now) {
        return;
    }
    if (s_seen.kind[battlerId] == PC_POWER_TERASTAL) {
        Pokepic_StartPaletteFade(pokepic, 8, 8, 0, sTypeColors[s_seen.type[battlerId]]);
    } else if (s_seen.kind[battlerId] == PC_POWER_DYNAMAX) {
        Pokepic_SetAttr(pokepic, POKEPIC_AFFINEW, 256 * 3 / 2);
        Pokepic_SetAttr(pokepic, POKEPIC_AFFINEH, 256 * 3 / 2);
        Pokepic_StartPaletteFade(pokepic, 4, 4, 0, GX_RGB(28, 2, 10));
    }
}

void PcPowers_ShowAll(BattleSystem *battleSystem) {
    for (int i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
        if (s_seen.kind[i] != PC_POWER_NONE) {
            Show(battleSystem, i);
        }
    }
}

void PcPowers_OnSendOut(int battlerId, int monIndex) {
    if (s_seen.kind[battlerId] == PC_POWER_DYNAMAX) {
        s_seen.kind[battlerId] = PC_POWER_NONE;
    }
    s_seen.now[battlerId] = monIndex + 1;
}

void PcPowers_OnMessage(BattleSystem *battleSystem, const BattleMessage *msg) {
    int id = msg->id, battlerId = msg->param[0] & 0xFF, mon = (msg->param[0] >> 8) & 0xFF;

    if (pc_expansion_id() == 0) {
        return;
    }
    PcEvolution_OnMessage(battleSystem, msg);
    if (id == MESSAGE_WHAT_WILL_DO) {
        PcPowers_ShowAll(battleSystem);
        return;
    }
    if (id < MESSAGE_TERASTAL || id >= MESSAGE_Z_MOVE + 3 || battlerId >= BATTLER_MAX) {
        return;
    }
    if (id >= MESSAGE_DYNAMAX_END && id < MESSAGE_DYNAMAX_END + 3) {
        Pokepic *pokepic = OpponentData_GetPokepic(BattleSystem_GetOpponentData(battleSystem, battlerId));
        s_seen.kind[battlerId] = PC_POWER_NONE;
        if (pokepic != NULL) {
            Pokepic_SetAttr(pokepic, POKEPIC_AFFINEW, 256);
            Pokepic_SetAttr(pokepic, POKEPIC_AFFINEH, 256);
            Pokepic_StartPaletteFade(pokepic, 0, 0, 0, 0);
        }
        return;
    }
    s_seen.used[battlerId] = TRUE;
    s_seen.mon[battlerId] = mon;
    if (id < MESSAGE_DYNAMAX) {
        s_seen.kind[battlerId] = PC_POWER_TERASTAL;
        s_seen.type[battlerId] = (id - MESSAGE_TERASTAL) / 3;
    } else if (id < MESSAGE_DYNAMAX_END) {
        s_seen.kind[battlerId] = PC_POWER_DYNAMAX;
    }
    s_seen.now[battlerId] = mon + 1;
    Show(battleSystem, battlerId);
}

void PcPowers_BattleEnd(BattleSystem *battleSystem) {
    MI_CpuClear8(&s_seen, sizeof s_seen);
    PcEvolution_OnBattleEnd(battleSystem);
}

/* ------------------------------------------------------------ the battle itself */

static BattleMon *Mon(BattleContext *ctx, int battlerId) {
    return &ctx->battleMons[battlerId];
}

/* The type of a Terastallized Pokemon + 1, 0: it is none. */
static int Tera(BattleContext *ctx, int battlerId) {
    BattleSystem *battleSystem = ctx->pcSystem;
    if (battleSystem == NULL || pc_expansion_id() == 0) {
        return 0;
    }
    for (int i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) { /* in a double battle it may come back on the other place */
        if (ctx->teraType[i] != 0 && ctx->teraMon[i] == ctx->selectedMonIndex[battlerId]
            && BattleSystem_GetParty(battleSystem, i) == BattleSystem_GetParty(battleSystem, battlerId)) {
            return ctx->teraType[i];
        }
    }
    return 0;
}

static void RunScript(BattleContext *ctx, int script) {
    ReadBattleScriptFromNarc(ctx, NARC_a_0_0_1, script);
    ctx->commandNext = ctx->command;
    ctx->command = CONTROLLER_COMMAND_RUN_SCRIPT;
}

/* The change of form, with another message (and the same form). */
static void RunChange(BattleContext *ctx, int battlerId, int message) {
    ctx->battlerIdTemp = battlerId;
    RunScript(ctx, BATTLE_SUBSCRIPT_FORM_CHANGE);
    for (int i = 0; i < (int)NELEMS(ctx->battleScriptBuffer); i++) {
        if (ctx->battleScriptBuffer[i] == MESSAGE_FORM_CHANGE) {
            ctx->battleScriptBuffer[i] = message;
            break;
        }
    }
}

BOOL PcPowers_Used(BattleSystem *battleSystem, BattleContext *ctx, int battlerId) {
    for (int i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
        if (((ctx->powerUsed | ctx->megaDone) & (1 << i)) && BattleSystem_GetParty(battleSystem, i) == BattleSystem_GetParty(battleSystem, battlerId)) {
            return TRUE;
        }
    }
    return FALSE;
}

/* A leader or the like, whose last Pokemon this is. */
static BOOL BossWants(BattleSystem *battleSystem, BattleContext *ctx, int battlerId) {
    Party *party = BattleSystem_GetParty(battleSystem, battlerId);
    int alive = 0;
    if (!(BattleSystem_GetBattleType(battleSystem) & BATTLE_TYPE_TRAINER) || BattleSystem_GetOpponentData(battleSystem, battlerId) == NULL
        || !PcTrainers_IsBoss(battleSystem->trainers[battlerId].data.trainerClass) || Mon(ctx, battlerId)->level < BOSS_LEVEL) {
        return FALSE;
    }
    for (int i = 0; i < Party_GetCount(party); i++) {
        alive += GetMonData(Party_GetMonByIndex(party, i), MON_DATA_HP, NULL) != 0;
    }
    return alive <= 1;
}

BOOL PcPowers_Start(BattleSystem *battleSystem, BattleContext *ctx, int battlerId) {
    BattleMon *mon = Mon(ctx, battlerId);
    int kind = ctx->powerChosen[battlerId];

    if (kind == PC_POWER_Z_MOVE) {
        return FALSE; /* with the move */
    }
    ctx->powerChosen[battlerId] = PC_POWER_NONE;
    if (mon->hp == 0 || (mon->status2 & STATUS2_TRANSFORM) || pc_expansion_id() == 0 || PcPowers_Used(battleSystem, ctx, battlerId)) {
        return FALSE;
    }
    if (kind == PC_POWER_NONE && PcMega_IsComputer(battleSystem, battlerId) && BossWants(battleSystem, ctx, battlerId)) {
        kind = PC_POWER_TERASTAL;
    }
    if (kind == PC_POWER_TERASTAL) {
        int type = TeraTypeOf(BattleSystem_GetPartyMon(battleSystem, battlerId, ctx->selectedMonIndex[battlerId]));
        ctx->teraType[battlerId] = type + 1;
        ctx->teraMon[battlerId] = ctx->selectedMonIndex[battlerId];
        RunChange(ctx, battlerId, MESSAGE_TERASTAL + type * 3);
    } else if (kind == PC_POWER_DYNAMAX) {
        ctx->dynamaxTurns[battlerId] = DYNAMAX_TURNS;
        RunChange(ctx, battlerId, MESSAGE_DYNAMAX);
    } else {
        return FALSE;
    }
    ctx->powerUsed |= 1 << battlerId;
    PcPowers_Keep(ctx);
    return TRUE;
}

void PcPowers_Keep(BattleContext *ctx) {
    for (int i = 0; i < BATTLER_MAX; i++) {
        int tera = Mon(ctx, i)->hp != 0 ? Tera(ctx, i) : 0;
        if (tera != 0) {
            Mon(ctx, i)->type1 = Mon(ctx, i)->type2 = tera - 1;
            ctx->later[i].type3 = 0;
            ctx->later[i].typeChanged = TRUE; /* no Protean */
        }
        if (ctx->dynamaxTurns[i] != 0) {
            Mon(ctx, i)->status2 &= ~STATUS2_FLINCH;
        }
    }
}

void PcPowers_Loaded(BattleSystem *battleSystem, BattleContext *ctx, int battlerId, int monIndex) {
    ctx->dynamaxTurns[battlerId] = 0;
    ctx->powerChosen[battlerId] = PC_POWER_NONE;
    PcPowers_Keep(ctx);
}

int PcPowers_MoveType(BattleContext *ctx, int battlerId, int moveNo) {
    int tera = moveNo == MOVE_TERA_BLAST ? Tera(ctx, battlerId) : 0;
    return tera == 0 ? 0 : tera - 1;
}

int PcPowers_SameType(BattleContext *ctx, int battlerId, int moveType) {
    BattleMon *mon = Mon(ctx, battlerId);
    int tera = Tera(ctx, battlerId);
    BOOL adaptable = GetBattlerAbility(ctx, battlerId) == ABILITY_ADAPTABILITY, born;
    if (tera == 0) {
        return 0;
    }
    born = GetMonBaseStat_HandleAlternateForm(mon->species, mon->form, BASE_TYPE1) == moveType
        || GetMonBaseStat_HandleAlternateForm(mon->species, mon->form, BASE_TYPE2) == moveType;
    if (tera - 1 == moveType) {
        return born ? (adaptable ? 225 : 200) : adaptable ? 200 : 150;
    }
    return born ? 150 : 100;
}

int PcPowers_FinalDamage(BattleContext *ctx, int target, int damage) {
    return ctx->dynamaxTurns[target] != 0 && damage != 0 ? DamageDivide(damage, 2) : damage;
}

static int MaxPower(int type, int power) {
    BOOL weak = type == TYPE_FIGHTING || type == TYPE_POISON;
    if (power <= 1) {
        return weak ? 90 : 130; /* one that depends */
    }
    if (power >= 150) {
        return weak ? 100 : 150;
    }
    return power >= 110 ? (weak ? 95 : 140) : power >= 75 ? (weak ? 90 : 130) : power >= 65 ? (weak ? 85 : 120) : power >= 55 ? (weak ? 80 : 110)
        : power >= 45 ? (weak ? 75 : 100) : weak ? 70 : 90;
}

static int ZPower(int power) {
    if (power <= 1) {
        return 160;
    }
    return power >= 140 ? 200 : power >= 130 ? 195 : power >= 120 ? 190 : power >= 110 ? 185 : power >= 100 ? 180 : power >= 90 ? 175 : power >= 80 ? 160
        : power >= 70 ? 140 : power >= 60 ? 120 : 100;
}

/* Somebody to aim at, if the move had nobody or everybody. */
static void AimAtFoe(BattleSystem *battleSystem, BattleContext *ctx) {
    int attacker = ctx->battlerIdAttacker, target = ctx->battlerIdTarget;
    if (target == BATTLER_NONE || target == attacker || Mon(ctx, target)->hp == 0) {
        ctx->battlerIdTarget = Battler_GetRandomOpposingBattlerId(battleSystem, ctx, attacker);
    }
}

int PcPowers_Animation(int moveNo) {
    if (moveNo == MOVE_MAX_GUARD) {
        return MOVE_PROTECT;
    }
    for (int i = 0; i < TYPE_COUNT; i++) {
        if (moveNo == sMaxMoves[i] || moveNo == sZMoves[i] || moveNo == sZMoves[i] + 1) {
            return sAnimations[i];
        }
    }
    return moveNo;
}

BOOL PcPowers_BeforeMove(BattleSystem *battleSystem, BattleContext *ctx) {
    int attacker = ctx->battlerIdAttacker, moveNo = ctx->moveNoCur, target = ctx->battlerIdTarget;
    BattleMon *mon = Mon(ctx, attacker);
    MoveTbl *move = &ctx->trainerAIData.moveData[moveNo], *big;
    int type = ctx->moveType != 0 ? ctx->moveType : move->type;

    if (pc_expansion_id() == 0 || moveNo == MOVE_STRUGGLE || type >= TYPE_COUNT) {
        return FALSE;
    }
    PcPowers_Keep(ctx);
    if (target != BATTLER_NONE && target != attacker) {
        if (ctx->dynamaxTurns[target] != 0 && (move->effect == MOVE_EFFECT_FORCE_SWITCH || move->effect == MOVE_EFFECT_ONE_HIT_KO)) {
            ctx->moveStatusFlag |= MOVE_STATUS_FAILED;
            return FALSE;
        }
        if (Tera(ctx, target) != 0 && (moveNo == MOVE_SOAK || moveNo == MOVE_MAGIC_POWDER)) {
            ctx->moveStatusFlag |= MOVE_STATUS_FAILED;
            return FALSE;
        }
    }
    if (moveNo == MOVE_TERA_BLAST) {
        move->category = Tera(ctx, attacker) != 0 && mon->atk * mon->statChanges[STAT_ATK] > mon->spAtk * mon->statChanges[STAT_SPATK] ? CATEGORY_PHYSICAL : CATEGORY_SPECIAL;
    }
    if (ctx->dynamaxTurns[attacker] != 0) {
        if (move->power == 0) {
            ctx->moveNoCur = MOVE_MAX_GUARD;
            ctx->battlerIdTarget = attacker;
            ctx->moveType = 0;
            return FALSE;
        }
        big = &ctx->trainerAIData.moveData[sMaxMoves[type]];
        big->power = MaxPower(type, move->power);
        big->category = move->category;
        ctx->moveNoCur = sMaxMoves[type];
        ctx->maxEffect = TRUE;
        AimAtFoe(battleSystem, ctx);
        return FALSE;
    }
    if (ctx->powerChosen[attacker] != PC_POWER_Z_MOVE) {
        return FALSE;
    }
    if (move->power == 0 || CrystalType(mon->item) != move->type || (!ctx->zReady && PcPowers_Used(battleSystem, ctx, attacker))) {
        ctx->powerChosen[attacker] = PC_POWER_NONE;
        return FALSE;
    }
    if (!ctx->zReady) {
        ctx->zReady = TRUE;
        ctx->powerUsed |= 1 << attacker;
        RunChange(ctx, attacker, MESSAGE_Z_MOVE);
        return TRUE;
    }
    ctx->zReady = FALSE;
    ctx->powerChosen[attacker] = PC_POWER_NONE;
    type = move->type;
    ctx->moveNoCur = sZMoves[type] + (move->category == CATEGORY_SPECIAL);
    ctx->moveType = 0;
    big = &ctx->trainerAIData.moveData[ctx->moveNoCur];
    big->power = ZPower(move->power);
    big->category = move->category;
    AimAtFoe(battleSystem, ctx);
    return FALSE;
}

static BOOL Stat(BattleContext *ctx, int battlerId, int param, BOOL up, int *script) {
    int stat = up ? param - 14 : param - 21;
    if (Mon(ctx, battlerId)->hp == 0 || Mon(ctx, battlerId)->statChanges[stat] == (up ? 12 : 0)) {
        return FALSE;
    }
    ctx->statChangeParam = param;
    ctx->statChangeType = 2;
    ctx->battlerIdStatChange = battlerId;
    *script = BATTLE_SUBSCRIPT_UPDATE_STAT_STAGE;
    return TRUE;
}

static BOOL Weather(BattleContext *ctx, u32 now, int sub, int *script) {
    if (ctx->fieldCondition & now) {
        return FALSE;
    }
    *script = sub;
    return TRUE;
}

static BOOL SetTerrain(BattleContext *ctx, int terrain, int *script) {
    if (ctx->terrain == terrain) {
        return FALSE;
    }
    ctx->terrain = terrain;
    ctx->terrainTurns = 5;
    ctx->battlerIdTemp = ctx->battlerIdAttacker;
    ctx->statChangeType = 2;
    *script = SUBSCRIPT_TERRAIN;
    return TRUE;
}

BOOL PcPowers_OnHit(BattleSystem *battleSystem, BattleContext *ctx, int *script) {
    int user = ctx->battlerIdAttacker, foe = ctx->battlerIdTarget;
    if (!ctx->maxEffect || foe == BATTLER_NONE) {
        return FALSE;
    }
    ctx->maxEffect = FALSE;
    if ((ctx->moveStatusFlag & MOVE_STATUS_FAIL) || !(ctx->selfTurnData[foe].physicalDamage || ctx->selfTurnData[foe].specialDamage)) {
        return FALSE;
    }
    switch (ctx->moveNoCur) {
    case MOVE_MAX_STRIKE:
        return Stat(ctx, foe, DOWN_1(STAT_SPEED), FALSE, script);
    case MOVE_MAX_KNUCKLE:
        return Stat(ctx, user, UP_1(STAT_ATK), TRUE, script);
    case MOVE_MAX_AIRSTREAM:
        return Stat(ctx, user, UP_1(STAT_SPEED), TRUE, script);
    case MOVE_MAX_OOZE:
        return Stat(ctx, user, UP_1(STAT_SPATK), TRUE, script);
    case MOVE_MAX_QUAKE:
        return Stat(ctx, user, UP_1(STAT_SPDEF), TRUE, script);
    case MOVE_MAX_STEELSPIKE:
        return Stat(ctx, user, UP_1(STAT_DEF), TRUE, script);
    case MOVE_MAX_FLUTTERBY:
        return Stat(ctx, foe, DOWN_1(STAT_SPATK), FALSE, script);
    case MOVE_MAX_PHANTASM:
        return Stat(ctx, foe, DOWN_1(STAT_DEF), FALSE, script);
    case MOVE_MAX_WYRMWIND:
        return Stat(ctx, foe, DOWN_1(STAT_ATK), FALSE, script);
    case MOVE_MAX_DARKNESS:
        return Stat(ctx, foe, DOWN_1(STAT_SPDEF), FALSE, script);
    case MOVE_MAX_FLARE:
        return Weather(ctx, FIELD_CONDITION_SUN_ALL, SUBSCRIPT_SUN, script);
    case MOVE_MAX_GEYSER:
        return Weather(ctx, FIELD_CONDITION_RAIN_ALL, SUBSCRIPT_RAIN, script);
    case MOVE_MAX_ROCKFALL:
        return Weather(ctx, FIELD_CONDITION_SANDSTORM_ALL, SUBSCRIPT_SANDSTORM, script);
    case MOVE_MAX_HAILSTORM:
        return Weather(ctx, FIELD_CONDITION_HAIL_ALL, SUBSCRIPT_HAIL, script);
    case MOVE_MAX_LIGHTNING:
        return SetTerrain(ctx, PC_TERRAIN_ELECTRIC, script);
    case MOVE_MAX_OVERGROWTH:
        return SetTerrain(ctx, PC_TERRAIN_GRASSY, script);
    case MOVE_MAX_MINDSTORM:
        return SetTerrain(ctx, PC_TERRAIN_PSYCHIC, script);
    case MOVE_MAX_STARFALL:
        return SetTerrain(ctx, PC_TERRAIN_MISTY, script);
    }
    return FALSE;
}

BOOL PcPowers_TurnEnd(BattleSystem *battleSystem, BattleContext *ctx) {
    /* called again after each script; each battler counts once a turn */
    while (ctx->powerTurnEnd < BATTLER_MAX) {
        int i = ctx->powerTurnEnd++;
        if (ctx->dynamaxTurns[i] != 0 && --ctx->dynamaxTurns[i] == 0 && Mon(ctx, i)->hp != 0) {
            RunChange(ctx, i, MESSAGE_DYNAMAX_END);
            return TRUE;
        }
    }
    return FALSE;
}

void PcPowers_OnAttackMessage(BattleSystem *battleSystem, int battlerId, int monIndex, int moveNo) {
    if (pc_expansion_id() != 0) {
        PcEvolution_OnAttack(battleSystem, battlerId, monIndex, moveNo);
    }
}
