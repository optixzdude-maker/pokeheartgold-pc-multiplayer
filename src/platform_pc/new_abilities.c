/*
 * new_abilities.c - see new_abilities.h.
 */
#include "new_abilities.h"

#include "battle/battle_controller.h"
#include "battle/battle_system.h"
#include "battle/battle_util.h"
#include "constants/abilities.h"
#include "constants/battle_subscript.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"

#include "expansion.h"
#include "mega.h"
#include "more_moves.h"
#include "new_moves.h"
#include "party.h"
#include "pokemon.h"

#define MOVE_FLAG_CONTACT 1
#define TYPE_FAIRY        TYPE_MYSTERY

/* side effects by number, as in a move's script: a stat by one or two stages */
#define UP_1(stat)   (15 + (stat) - 1)
#define DOWN_1(stat) (22 + (stat) - 1)
#define UP_2(stat)   (39 + (stat) - 1)
#define BY_ABILITY   3

/* hg-engine's scripts, in the pack */
#define SUBSCRIPT_PROTEAN       299
#define SUBSCRIPT_MUMMY         306
#define SUBSCRIPT_WEAK_ARMOR    307
#define SUBSCRIPT_SAP_SIPPER    308
#define SUBSCRIPT_DEFIANT       309
#define SUBSCRIPT_HEALER        310
#define SUBSCRIPT_MOODY         322
#define SUBSCRIPT_SPATK_ABSORB  323
#define SUBSCRIPT_IMPOSTER      326
#define SUBSCRIPT_PRIMAL        328
#define SUBSCRIPT_DISGUISE      332
#define SUBSCRIPT_COMPETITIVE   335
#define SUBSCRIPT_TERRAIN_START 354
#define SUBSCRIPT_DEF_ABSORB    378
#define SUBSCRIPT_NO_EFFECT     413 /* "It doesn't affect ...", by an ability */

#define SUBSCRIPT_ANGER_SHELL   451
#define SUBSCRIPT_HOSPITALITY   501
#define SUBSCRIPT_PERISH_BODY   514
/* OWN_SUBSCRIPTS in tools/expansion/battle_data.py */
#define SUBSCRIPT_CURSED_BODY   906
#define SUBSCRIPT_TOXIC_DEBRIS  907
#define SUBSCRIPT_SWAP          908
#define SUBSCRIPT_STRONG_WINDS  909

#define SPECIES_AEGISLASH  731
#define SPECIES_WISHIWASHI 796
#define SPECIES_MINIOR     824
#define SPECIES_MIMIKYU    828
#define SPECIES_EISCUE     925
#define SPECIES_MORPEKO    927
#define SPECIES_PALAFIN    1014
#define MINIOR_CORE        7

static BOOL In(const u16 *moves, int moveNo) {
    for (; *moves != 0; moves++) {
        if (*moves == moveNo) {
            return TRUE;
        }
    }
    return FALSE;
}

int PcAbility_Alias(int ability) {
    switch (ability) {
    case ABILITY_IRON_BARBS:
        return ABILITY_ROUGH_SKIN;
    case ABILITY_TURBOBLAZE:
    case ABILITY_TERAVOLT:
        return ABILITY_MOLD_BREAKER;
    case ABILITY_FULL_METAL_BODY:
    case ABILITY_MIRROR_ARMOR:
        return ABILITY_CLEAR_BODY;
    case ABILITY_PRISM_ARMOR:
        return ABILITY_SOLID_ROCK;
    case ABILITY_PASTEL_VEIL:
        return ABILITY_IMMUNITY;
    case ABILITY_SWEET_VEIL:
    case ABILITY_COMATOSE:
        return ABILITY_INSOMNIA;
    case ABILITY_WATER_BUBBLE:
    case ABILITY_THERMAL_EXCHANGE:
        return ABILITY_WATER_VEIL;
    case ABILITY_DESOLATE_LAND:
    case ABILITY_ORICHALCUM_PULSE:
        return ABILITY_DROUGHT;
    case ABILITY_PRIMORDIAL_SEA:
        return ABILITY_DRIZZLE;
    case ABILITY_EELEVATE:
        return ABILITY_LEVITATE;
    case ABILITY_MINDS_EYE:
        return ABILITY_SCRAPPY;
    }
    return ability;
}

BOOL PcAbility_IsGassed(BattleContext *ctx, int battlerId) {
    int ability = ctx->battleMons[battlerId].ability;
    if (pc_expansion_id() == 0) {
        return FALSE;
    }
    switch (ability) {
    case ABILITY_NEUTRALIZING_GAS:
    case ABILITY_MULTITYPE:
    case ABILITY_STANCE_CHANGE:
    case ABILITY_DISGUISE:
    case ABILITY_ICE_FACE:
    case ABILITY_SCHOOLING:
    case ABILITY_SHIELDS_DOWN:
    case ABILITY_ZERO_TO_HERO:
    case ABILITY_COMATOSE:
        return FALSE;
    }
    for (int i = 0; i < BATTLER_MAX; i++) {
        if (ctx->battleMons[i].ability == ABILITY_NEUTRALIZING_GAS && ctx->battleMons[i].hp != 0
            && !(ctx->battleMons[i].moveEffectFlags & MOVE_EFFECT_FLAG_ABILITY_SUPPRESSED)) {
            return TRUE;
        }
    }
    return FALSE;
}

BOOL PcAbility_IsUnnerved(BattleContext *ctx, int battlerId) {
    if (pc_expansion_id() == 0) {
        return FALSE;
    }
    for (int i = (battlerId + 1) & 1; i < BATTLER_MAX; i += 2) {
        int ability = PcAbility_Of(ctx, i);
        if (ctx->battleMons[i].hp != 0 && (ability == ABILITY_UNNERVE || ability == ABILITY_AS_ONE_GLASTRIER || ability == ABILITY_AS_ONE_SPECTRIER)) {
            return TRUE;
        }
    }
    return FALSE;
}

int PcAbility_Of(BattleContext *ctx, int battlerId) {
    const BattleMon *mon = &ctx->battleMons[battlerId];
    if ((mon->moveEffectFlags & MOVE_EFFECT_FLAG_ABILITY_SUPPRESSED) && mon->ability != ABILITY_MULTITYPE) {
        return ABILITY_NONE;
    }
    return PcAbility_IsGassed(ctx, battlerId) ? ABILITY_NONE : mon->ability;
}

/* of the target, unless the attacker looks past it */
static int TargetAbility(BattleContext *ctx, int attacker, int target) {
    BOOL ignores = GetBattlerAbility(ctx, attacker) == ABILITY_MOLD_BREAKER
        || (PcAbility_Of(ctx, attacker) == ABILITY_MYCELIUM_MIGHT && ctx->trainerAIData.moveData[ctx->moveNoCur].category == CATEGORY_STATUS);
    return attacker != target && ignores ? ABILITY_NONE : PcAbility_Of(ctx, target);
}

static BOOL OnField(BattleSystem *battleSystem, BattleContext *ctx, int ability) {
    for (int i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
        if (ctx->battleMons[i].hp != 0 && PcAbility_Of(ctx, i) == ability) {
            return TRUE;
        }
    }
    return FALSE;
}

/* `battlerId` itself does not count */
static BOOL HasAlly(BattleSystem *battleSystem, BattleContext *ctx, int battlerId, int ability) {
    for (int i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
        if (i != battlerId && ctx->battleMons[i].hp != 0 && BattleSystem_GetFieldSide(battleSystem, i) == BattleSystem_GetFieldSide(battleSystem, battlerId)
            && PcAbility_Of(ctx, i) == ability) {
            return TRUE;
        }
    }
    return FALSE;
}

static u32 Weather(BattleSystem *battleSystem, BattleContext *ctx) {
    return OnField(battleSystem, ctx, ABILITY_CLOUD_NINE) || OnField(battleSystem, ctx, ABILITY_AIR_LOCK) ? 0 : ctx->fieldCondition;
}

static BOOL Contact(BattleContext *ctx, int attacker, int moveNo) {
    return (ctx->trainerAIData.moveData[moveNo].flags & MOVE_FLAG_CONTACT) && PcAbility_Of(ctx, attacker) != ABILITY_LONG_REACH;
}

int PcAbility_MoveType(BattleContext *ctx, int battlerId, int moveNo) {
    static const u16 own[] = { MOVE_HIDDEN_POWER, MOVE_WEATHER_BALL, MOVE_NATURAL_GIFT, MOVE_JUDGMENT, MOVE_STRUGGLE, MOVE_TERRAIN_PULSE,
        MOVE_REVELATION_DANCE, MOVE_TECHNO_BLAST, MOVE_MULTI_ATTACK, 0 };
    const MoveTbl *move = &ctx->trainerAIData.moveData[moveNo];
    int ability = PcAbility_Of(ctx, battlerId);

    if (ability == ABILITY_LIQUID_VOICE && (pc_expansion_move_kind(moveNo) & MOVE_KIND_SOUND)) {
        return TYPE_WATER;
    }
    if (move->type != TYPE_NORMAL || move->power == 0 || In(own, moveNo)) {
        return 0;
    }
    switch (ability) {
    case ABILITY_REFRIGERATE:
        return TYPE_ICE;
    case ABILITY_PIXILATE:
        return TYPE_FAIRY;
    case ABILITY_AERILATE:
        return TYPE_FLYING;
    case ABILITY_GALVANIZE:
        return TYPE_ELECTRIC;
    case ABILITY_DRAGONIZE:
        return TYPE_DRAGON;
    }
    return 0;
}

/* Protosynthesis and Quark Drive: the best stat, 0: not now */
static int BestStat(BattleContext *ctx, int battlerId) {
    const BattleMon *mon = &ctx->battleMons[battlerId];
    int ability = PcAbility_Of(ctx, battlerId), best = STAT_ATK, value = mon->atk;
    if (!(ability == ABILITY_PROTOSYNTHESIS && (ctx->fieldCondition & FIELD_CONDITION_SUN_ALL))
        && !(ability == ABILITY_QUARK_DRIVE && ctx->terrain == PC_TERRAIN_ELECTRIC)) {
        return 0;
    }
    if (mon->def > value) {
        best = STAT_DEF;
        value = mon->def;
    }
    if (mon->spAtk > value) {
        best = STAT_SPATK;
        value = mon->spAtk;
    }
    if (mon->spDef > value) {
        best = STAT_SPDEF;
        value = mon->spDef;
    }
    return mon->speed > value ? STAT_SPEED : best;
}

static int Fainted(BattleSystem *battleSystem, int battlerId) {
    Party *party = BattleSystem_GetParty(battleSystem, battlerId);
    int n = 0;
    for (int i = 0; i < Party_GetCount(party); i++) {
        n += GetMonData(Party_GetMonByIndex(party, i), MON_DATA_HP, NULL) == 0;
    }
    return n;
}

void PcAbility_Damage(BattleSystem *battleSystem, BattleContext *ctx, int attacker, int target, int moveNo, int moveType, u32 fieldCondition, PcDamage *d) {
    const MoveTbl *move = &ctx->trainerAIData.moveData[moveNo];
    const BattleMon *mon = &ctx->battleMons[attacker];
    int kind = pc_expansion_move_kind(moveNo);
    int percent = 100;
    int mine = PcAbility_Of(ctx, attacker), its = TargetAbility(ctx, attacker, target);
    u32 weather = Weather(battleSystem, ctx);
    BOOL physical = move->category == CATEGORY_PHYSICAL;

    switch (mine) {
    case ABILITY_SHEER_FORCE: // the other half: no secondary effects (battle_util.c)
        percent = move->effectChance != 0 ? 130 : 100;
        break;
    case ABILITY_TOUGH_CLAWS:
        percent = Contact(ctx, attacker, moveNo) ? 130 : 100;
        break;
    case ABILITY_REFRIGERATE:
    case ABILITY_PIXILATE:
    case ABILITY_AERILATE:
    case ABILITY_GALVANIZE:
    case ABILITY_DRAGONIZE:
        percent = PcAbility_MoveType(ctx, attacker, moveNo) == moveType ? 120 : 100;
        break;
    case ABILITY_STRONG_JAW:
        percent = kind & MOVE_KIND_BITE ? 150 : 100;
        break;
    case ABILITY_MEGA_LAUNCHER:
        percent = kind & MOVE_KIND_PULSE ? 150 : 100;
        break;
    case ABILITY_SHARPNESS:
        percent = kind & MOVE_KIND_SLICE ? 150 : 100;
        break;
    case ABILITY_PUNK_ROCK:
        percent = kind & MOVE_KIND_SOUND ? 130 : 100;
        break;
    case ABILITY_SAND_FORCE:
        if ((weather & FIELD_CONDITION_SANDSTORM_ALL) && (moveType == TYPE_ROCK || moveType == TYPE_GROUND || moveType == TYPE_STEEL)) {
            percent = 130;
        }
        break;
    case ABILITY_PARENTAL_BOND: // the second, weaker hit is counted into the first
        percent = 125;
        break;
    case ABILITY_ANALYTIC:
        percent = BattleContext_IsActionDone(ctx, target) ? 130 : 100;
        break;
    case ABILITY_TOXIC_BOOST:
        percent = physical && (mon->status & STATUS_POISON_ALL) ? 150 : 100;
        break;
    case ABILITY_FLARE_BOOST:
        percent = !physical && (mon->status & STATUS_BURN) ? 150 : 100;
        break;
    case ABILITY_WATER_BUBBLE:
        percent = moveType == TYPE_WATER ? 200 : 100;
        break;
    case ABILITY_STEELWORKER:
    case ABILITY_STEELY_SPIRIT:
        percent = moveType == TYPE_STEEL ? 150 : 100;
        break;
    case ABILITY_ROCKY_PAYLOAD:
        percent = moveType == TYPE_ROCK ? 150 : 100;
        break;
    case ABILITY_DRAGONS_MAW:
        percent = moveType == TYPE_DRAGON ? 150 : 100;
        break;
    case ABILITY_FIRE_MANE:
        percent = moveType == TYPE_FIRE ? 150 : 100;
        break;
    case ABILITY_TRANSISTOR:
        percent = moveType == TYPE_ELECTRIC ? 130 : 100;
        break;
    case ABILITY_GORILLA_TACTICS:
        percent = physical ? 150 : 100;
        break;
    case ABILITY_ORICHALCUM_PULSE:
        percent = physical && (weather & FIELD_CONDITION_SUN_ALL) ? 133 : 100;
        break;
    case ABILITY_HADRON_ENGINE:
        percent = !physical && ctx->terrain == PC_TERRAIN_ELECTRIC ? 133 : 100;
        break;
    case ABILITY_SUPREME_OVERLORD: {
        int n = Fainted(battleSystem, attacker);
        percent = 100 + 10 * (n < 5 ? n : 5);
        break;
    }
    case ABILITY_MEGA_SOL:
        if (!(weather & FIELD_CONDITION_SUN_ALL)) {
            percent = moveType == TYPE_FIRE ? 150 : moveType == TYPE_WATER ? 50 : 100;
        }
        break;
    case ABILITY_STAKEOUT: // the target has just come in
        percent = ctx->totalTurns > 0 && (int)ctx->battleMons[target].moveEffectData.fakeOutCount == (int)ctx->totalTurns + 1 ? 200 : 100;
        break;
    case ABILITY_DEFEATIST:
        if (mon->hp <= (s32)mon->maxHp / 2) {
            *d->atk /= 2;
            *d->spAtk /= 2;
        }
        break;
    }
    if (BestStat(ctx, attacker) == (physical ? STAT_ATK : STAT_SPATK)) {
        percent = percent * 13 / 10;
    }
    if (HasAlly(battleSystem, ctx, attacker, ABILITY_POWER_SPOT) || (!physical && HasAlly(battleSystem, ctx, attacker, ABILITY_BATTERY))) {
        percent = percent * 13 / 10;
    }
    if (moveType == TYPE_STEEL && HasAlly(battleSystem, ctx, attacker, ABILITY_STEELY_SPIRIT)) {
        percent = percent * 3 / 2;
    }
    if ((physical && mine != ABILITY_TABLETS_OF_RUIN && OnField(battleSystem, ctx, ABILITY_TABLETS_OF_RUIN))
        || (!physical && mine != ABILITY_VESSEL_OF_RUIN && OnField(battleSystem, ctx, ABILITY_VESSEL_OF_RUIN))) {
        percent = percent * 3 / 4;
    }
    *d->power = *d->power * percent / 100;
    if ((moveType == TYPE_FAIRY && OnField(battleSystem, ctx, ABILITY_FAIRY_AURA)) || (moveType == TYPE_DARK && OnField(battleSystem, ctx, ABILITY_DARK_AURA))) {
        *d->power = OnField(battleSystem, ctx, ABILITY_AURA_BREAK) ? *d->power * 3 / 4 : *d->power * 4 / 3;
    }

    if (its == ABILITY_FUR_COAT) {
        *d->def *= 2;
    }
    if (its == ABILITY_GRASS_PELT && ctx->terrain == PC_TERRAIN_GRASSY) {
        *d->def = *d->def * 3 / 2;
    }
    if (BestStat(ctx, target) == STAT_DEF) {
        *d->def = *d->def * 13 / 10;
    }
    if (BestStat(ctx, target) == STAT_SPDEF) {
        *d->spDef = *d->spDef * 13 / 10;
    }
    if (its != ABILITY_SWORD_OF_RUIN && OnField(battleSystem, ctx, ABILITY_SWORD_OF_RUIN)) {
        *d->def = *d->def * 3 / 4;
    }
    if (its != ABILITY_BEADS_OF_RUIN && OnField(battleSystem, ctx, ABILITY_BEADS_OF_RUIN)) {
        *d->spDef = *d->spDef * 3 / 4;
    }
    if (*d->def == 0) {
        *d->def = 1;
    }
    if (*d->spDef == 0) {
        *d->spDef = 1;
    }
}

int PcAbility_FinalDamage(BattleSystem *battleSystem, BattleContext *ctx, int attacker, int target, int moveNo, int moveType, int damage, u32 moveStatus) {
    const BattleMon *mon = &ctx->battleMons[target];
    int kind = pc_expansion_move_kind(moveNo), its = TargetAbility(ctx, attacker, target);
    BOOL special = ctx->trainerAIData.moveData[moveNo].category == CATEGORY_SPECIAL;

    if (damage == 0 || ctx->trainerAIData.moveData[moveNo].power == 0) {
        return damage;
    }
    switch (its) {
    case ABILITY_MULTISCALE:
    case ABILITY_SHADOW_SHIELD:
        damage = mon->hp == (s32)mon->maxHp ? DamageDivide(damage, 2) : damage;
        break;
    case ABILITY_FLUFFY:
        damage = Contact(ctx, attacker, moveNo) ? DamageDivide(damage, 2) : damage;
        damage = moveType == TYPE_FIRE ? damage * 2 : damage;
        break;
    case ABILITY_ICE_SCALES:
        damage = special ? DamageDivide(damage, 2) : damage;
        break;
    case ABILITY_WATER_BUBBLE:
        damage = moveType == TYPE_FIRE ? DamageDivide(damage, 2) : damage;
        break;
    case ABILITY_AURA_GUARD:
        damage = Contact(ctx, attacker, moveNo) ? DamageDivide(damage, 2) : damage;
        break;
    case ABILITY_PURIFYING_SALT:
        damage = moveType == TYPE_GHOST ? DamageDivide(damage, 2) : damage;
        break;
    case ABILITY_PUNK_ROCK:
        damage = kind & MOVE_KIND_SOUND ? DamageDivide(damage, 2) : damage;
        break;
    }
    if (HasAlly(battleSystem, ctx, target, ABILITY_FRIEND_GUARD)) {
        damage = DamageDivide(damage * 3, 4);
    }
    if (PcAbility_Of(ctx, attacker) == ABILITY_INFILTRATOR && !(moveStatus & MOVE_STATUS_CRITICAL_HIT)
        && (ctx->fieldSideConditionFlags[BattleSystem_GetFieldSide(battleSystem, target)] & (special ? SIDE_CONDITION_LIGHT_SCREEN : SIDE_CONDITION_REFLECT))) {
        damage *= 2;
    }
    if ((moveType == TYPE_ELECTRIC || moveType == TYPE_ICE || moveType == TYPE_ROCK) && (mon->type1 == TYPE_FLYING || mon->type2 == TYPE_FLYING)
        && OnField(battleSystem, ctx, ABILITY_DELTA_STREAM)) {
        damage = DamageDivide(damage, 2);
    }
    if ((moveStatus & MOVE_STATUS_SUPER_EFFECTIVE)) {
        if (PcAbility_Of(ctx, attacker) == ABILITY_NEUROFORCE) {
            damage = damage * 5 / 4;
        }
        if (moveNo == MOVE_COLLISION_COURSE || moveNo == MOVE_ELECTRO_DRIFT) {
            damage = damage * 4 / 3;
        }
    }
    return damage;
}

int PcAbility_Priority(BattleContext *ctx, int battlerId, int moveNo) {
    const BattleMon *mon = &ctx->battleMons[battlerId];
    const MoveTbl *move = &ctx->trainerAIData.moveData[moveNo];
    int priority = PcMoves_Priority(ctx, battlerId, moveNo);
    switch (PcAbility_Of(ctx, battlerId)) {
    case ABILITY_PRANKSTER:
        return priority + (move->category == CATEGORY_STATUS);
    case ABILITY_GALE_WINGS:
        return priority + (move->type == TYPE_FLYING && mon->hp == (s32)mon->maxHp);
    case ABILITY_TRIAGE:
        return priority + (pc_expansion_move_kind(moveNo) & MOVE_KIND_HEALING ? 3 : 0);
    }
    return priority;
}

BOOL PcAbility_DoublesSpeed(BattleContext *ctx, int battlerId, int ability, u32 fieldCondition) {
    ability = PcAbility_Of(ctx, battlerId);
    return (ability == ABILITY_SAND_RUSH && (fieldCondition & FIELD_CONDITION_SANDSTORM_ALL)) || (ability == ABILITY_SLUSH_RUSH && (fieldCondition & FIELD_CONDITION_HAIL_ALL))
        || (ability == ABILITY_SURGE_SURFER && ctx->terrain == PC_TERRAIN_ELECTRIC);
}

int PcAbility_Speed(BattleContext *ctx, int battlerId, int speed) {
    return pc_expansion_id() != 0 && BestStat(ctx, battlerId) == STAT_SPEED ? speed * 3 / 2 : speed;
}

BOOL PcAbility_Touches(BattleContext *ctx) {
    return Contact(ctx, ctx->battlerIdAttacker, ctx->moveNoCur);
}

int PcAbility_Immunity(BattleSystem *battleSystem, BattleContext *ctx, int attacker, int target, int moveType) {
    int moveNo = ctx->moveNoCur, kind = pc_expansion_move_kind(moveNo), its = TargetAbility(ctx, attacker, target);
    const MoveTbl *move = &ctx->trainerAIData.moveData[moveNo];
    BOOL ally = BattleSystem_GetFieldSide(battleSystem, attacker) == BattleSystem_GetFieldSide(battleSystem, target);

    if (attacker == target || pc_expansion_id() == 0) {
        return 0;
    }
    if (!ally && move->priority + PcAbility_Priority(ctx, attacker, moveNo) > 0 && move->range != RANGE_FIELD && move->range != RANGE_OPPONENT_SIDE
        && GetBattlerAbility(ctx, attacker) != ABILITY_MOLD_BREAKER) {
        static const u16 dazzling[] = { ABILITY_DAZZLING, ABILITY_QUEENLY_MAJESTY, ABILITY_ARMOR_TAIL };
        for (int i = 0; i < (int)NELEMS(dazzling); i++) {
            if (its == dazzling[i] || HasAlly(battleSystem, ctx, target, dazzling[i])) {
                return SUBSCRIPT_NO_EFFECT;
            }
        }
    }
    if (ctx->battleStatus & BATTLE_STATUS_CHARGE_TURN) {
        return 0;
    }
    if (PcMore_Guarded(battleSystem, ctx, attacker, target)) {
        return SUBSCRIPT_NO_EFFECT;
    }
    if (!ally && PcAbility_Of(ctx, attacker) == ABILITY_PRANKSTER && move->category == CATEGORY_STATUS && move->range != RANGE_FIELD && move->range != RANGE_OPPONENT_SIDE
        && (ctx->battleMons[target].type1 == TYPE_DARK || ctx->battleMons[target].type2 == TYPE_DARK)) {
        return SUBSCRIPT_NO_EFFECT;
    }
    switch (its) {
    case ABILITY_SAP_SIPPER:
        return moveType == TYPE_GRASS && move->range != RANGE_FIELD && move->range != RANGE_USER_SIDE ? SUBSCRIPT_SAP_SIPPER : 0;
    case ABILITY_STORM_DRAIN:
        return moveType == TYPE_WATER && move->range != RANGE_FIELD ? SUBSCRIPT_SPATK_ABSORB : 0;
    case ABILITY_LIGHTNINGROD:
        return moveType == TYPE_ELECTRIC && move->range != RANGE_FIELD ? SUBSCRIPT_SPATK_ABSORB : 0;
    case ABILITY_WELL_BAKED_BODY:
        return moveType == TYPE_FIRE && move->range != RANGE_FIELD ? SUBSCRIPT_DEF_ABSORB : 0;
    case ABILITY_EARTH_EATER:
        if (moveType == TYPE_GROUND && move->power != 0) {
            ctx->hpCalc = DamageDivide(ctx->battleMons[target].maxHp, 4);
            return BATTLE_SUBSCRIPT_ABILITY_RESTORES_HP;
        }
        return 0;
    case ABILITY_WIND_RIDER:
        return (kind & MOVE_KIND_WIND) && move->power != 0 ? SUBSCRIPT_SAP_SIPPER : 0;
    case ABILITY_GOOD_AS_GOLD:
        return move->category == CATEGORY_STATUS && (move->range == RANGE_SINGLE_TARGET || move->range == RANGE_ADJACENT_OPPONENTS) ? SUBSCRIPT_NO_EFFECT : 0;
    case ABILITY_BULLETPROOF:
        return kind & MOVE_KIND_BALL ? SUBSCRIPT_NO_EFFECT : 0;
    case ABILITY_OVERCOAT:
        return kind & MOVE_KIND_POWDER ? SUBSCRIPT_NO_EFFECT : 0;
    case ABILITY_TELEPATHY:
        return ally && move->power != 0 ? SUBSCRIPT_NO_EFFECT : 0;
    }
    /* what later generations gave the types themselves */
    if ((kind & MOVE_KIND_POWDER) && moveNo > MOVE_SHADOW_FORCE && (ctx->battleMons[target].type1 == TYPE_GRASS || ctx->battleMons[target].type2 == TYPE_GRASS)) {
        return SUBSCRIPT_NO_EFFECT;
    }
    return 0;
}

static int StatChange(BattleContext *ctx, int battlerId, int param) {
    ctx->statChangeParam = param;
    ctx->statChangeType = BY_ABILITY;
    ctx->battlerIdStatChange = battlerId;
    ctx->battlerIdTemp = battlerId;
    return BATTLE_SUBSCRIPT_UPDATE_STAT_STAGE;
}

static int Surge(BattleContext *ctx, int battlerId, int terrain) {
    if (ctx->terrain == terrain) {
        return 0;
    }
    ctx->terrain = terrain;
    ctx->terrainTurns = 5;
    ctx->battlerIdTemp = battlerId;
    ctx->battlerIdAttacker = battlerId;
    ctx->statChangeType = BY_ABILITY;
    return SUBSCRIPT_TERRAIN_START;
}

/* those that change with their HP */
static int FormNow(const BattleMon *mon) {
    switch (mon->species) {
    case SPECIES_WISHIWASHI:
        return mon->level >= 20 && mon->hp > (s32)mon->maxHp / 4;
    case SPECIES_MINIOR:
        return mon->form != 0 && mon->form != MINIOR_CORE ? mon->form : mon->hp > (s32)mon->maxHp / 2 ? 0 : MINIOR_CORE;
    }
    return mon->form;
}

static int ChangeForm(BattleSystem *battleSystem, BattleContext *ctx, int battlerId, int form) {
    if (ctx->battleMons[battlerId].form == form) {
        return 0;
    }
    PcMega_ChangeForm(battleSystem, ctx, battlerId, form);
    ctx->later[battlerId].entryDone = TRUE;
    ctx->battlerIdTemp = battlerId;
    return BATTLE_SUBSCRIPT_FORM_CHANGE;
}

static int Entry(BattleSystem *battleSystem, BattleContext *ctx, int battlerId) {
    BattleMon *mon = &ctx->battleMons[battlerId];

    if (mon->form == 0 && pc_expansion_is_primal(mon->species, 1) && pc_expansion_mega_form(mon->species, mon->item, 0) != 0) {
        PcMega_ChangeForm(battleSystem, ctx, battlerId, 1);
        ctx->later[battlerId].entryDone = TRUE;
        ctx->battlerIdTemp = battlerId;
        return SUBSCRIPT_PRIMAL;
    }
    switch (PcAbility_Of(ctx, battlerId)) {
    case ABILITY_SCHOOLING:
    case ABILITY_SHIELDS_DOWN:
        return ChangeForm(battleSystem, ctx, battlerId, FormNow(mon));
    case ABILITY_HEAVY_METAL:
        mon->weight *= 2;
        return 0;
    case ABILITY_LIGHT_METAL:
        mon->weight /= 2;
        return 0;
    case ABILITY_DELTA_STREAM:
        ctx->battlerIdTemp = battlerId;
        return SUBSCRIPT_STRONG_WINDS;
    case ABILITY_SUPERSWEET_SYRUP:
        ctx->battlerIdAttacker = battlerId;
        for (int i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
            if (ctx->battleMons[i].hp != 0 && BattleSystem_GetFieldSide(battleSystem, i) != BattleSystem_GetFieldSide(battleSystem, battlerId)
                && ctx->battleMons[i].statChanges[STAT_EVASION] > 0) {
                PcMore_StatLater(ctx, i, DOWN_1(STAT_EVASION));
            }
        }
        return PcMore_Pending(battleSystem, ctx);
    case ABILITY_HOSPITALITY:
        for (int i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
            const BattleMon *ally = &ctx->battleMons[i];
            if (i != battlerId && BattleSystem_GetFieldSide(battleSystem, i) == BattleSystem_GetFieldSide(battleSystem, battlerId) && ally->hp != 0
                && ally->hp < (s32)ally->maxHp) {
                ctx->battlerIdStatChange = i;
                ctx->battlerIdTemp = battlerId;
                ctx->hpCalc = DamageDivide(ally->maxHp, 4);
                return SUBSCRIPT_HOSPITALITY;
            }
        }
        return 0;
    case ABILITY_INTREPID_SWORD:
        return StatChange(ctx, battlerId, UP_1(STAT_ATK));
    case ABILITY_DAUNTLESS_SHIELD:
        return StatChange(ctx, battlerId, UP_1(STAT_DEF));
    case ABILITY_EMBODY_ASPECT:
        return StatChange(ctx, battlerId, UP_1(STAT_SPEED));
    case ABILITY_EMBODY_ASPECT_2:
        return StatChange(ctx, battlerId, UP_1(STAT_SPDEF));
    case ABILITY_EMBODY_ASPECT_3:
        return StatChange(ctx, battlerId, UP_1(STAT_ATK));
    case ABILITY_EMBODY_ASPECT_4:
        return StatChange(ctx, battlerId, UP_1(STAT_DEF));
    case ABILITY_ELECTRIC_SURGE:
    case ABILITY_HADRON_ENGINE:
        return Surge(ctx, battlerId, PC_TERRAIN_ELECTRIC);
    case ABILITY_PSYCHIC_SURGE:
        return Surge(ctx, battlerId, PC_TERRAIN_PSYCHIC);
    case ABILITY_MISTY_SURGE:
        return Surge(ctx, battlerId, PC_TERRAIN_MISTY);
    case ABILITY_GRASSY_SURGE:
        return Surge(ctx, battlerId, PC_TERRAIN_GRASSY);
    case ABILITY_SCREEN_CLEANER:
        for (int side = 0; side < 2; side++) {
            ctx->fieldSideConditionFlags[side] &= ~(SIDE_CONDITION_REFLECT | SIDE_CONDITION_LIGHT_SCREEN);
            ctx->fieldSideConditionData[side].reflectTurns = 0;
            ctx->fieldSideConditionData[side].lightScreenTurns = 0;
        }
        return 0;
    }
    return 0;
}

int PcAbility_OnEntry(BattleSystem *battleSystem, BattleContext *ctx) {
    int script;

    if (ctx->loweredStat != 0) {
        int battlerId = ctx->loweredStat - 1, ability = PcAbility_Of(ctx, battlerId);
        ctx->loweredStat = 0;
        if (ctx->battleMons[battlerId].hp != 0 && (ability == ABILITY_DEFIANT || ability == ABILITY_COMPETITIVE)) {
            ctx->battlerIdStatChange = battlerId;
            return ability == ABILITY_DEFIANT ? SUBSCRIPT_DEFIANT : SUBSCRIPT_COMPETITIVE;
        }
    }
    script = PcMore_Watch(battleSystem, ctx);
    if (script != 0) {
        return script;
    }
    if (PcMoves_OnEntry(battleSystem, ctx, &script)) {
        return script;
    }
    for (int i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
        if (ctx->battleMons[i].hp != 0 && !ctx->later[i].entryDone) {
            ctx->later[i].entryDone = TRUE;
            script = Entry(battleSystem, ctx, i);
            script = script != 0 ? script : PcMore_Entry(battleSystem, ctx, i);
            if (script != 0) {
                return script;
            }
        }
    }
    return 0;
}

static BOOL WasHit(BattleContext *ctx, int target) {
    return !(ctx->moveStatusFlag & MOVE_STATUS_FAIL) && !(ctx->battleStatus & BATTLE_STATUS_CHARGE_TURN) && !(ctx->battleStatus2 & BATTLE_STATUS2_UTURN)
        && (ctx->selfTurnData[target].physicalDamage || ctx->selfTurnData[target].specialDamage);
}

static int HitTarget(BattleSystem *battleSystem, BattleContext *ctx, int attacker, int target, int moveType) {
    BattleMon *mon = &ctx->battleMons[target], *user = &ctx->battleMons[attacker];
    int ability = PcAbility_Of(ctx, target);
    BOOL physical = ctx->selfTurnData[target].physicalDamage != 0, contact = Contact(ctx, attacker, ctx->moveNoCur);

    if (user->hp != 0 && contact) {
        switch (ability) {
        case ABILITY_GOOEY:
        case ABILITY_TANGLING_HAIR:
            if (user->statChanges[STAT_SPEED] > 0) {
                /* the message names the one whose ability it is as the attacker */
                ctx->statChangeParam = DOWN_1(STAT_SPEED);
                ctx->statChangeType = 1;
                ctx->battlerIdStatChange = attacker;
                return BATTLE_SUBSCRIPT_UPDATE_STAT_STAGE;
            }
            return 0;
        case ABILITY_MUMMY:
        case ABILITY_LINGERING_AROMA:
            if (user->ability != ability && user->ability != ABILITY_MULTITYPE && user->ability != ABILITY_STANCE_CHANGE && user->ability != ABILITY_DISGUISE) {
                ctx->battlerIdTemp = attacker;
                return SUBSCRIPT_MUMMY;
            }
            return 0;
        case ABILITY_WANDERING_SPIRIT:
            if (user->ability != ability && user->ability != ABILITY_MULTITYPE && user->ability != ABILITY_WONDER_GUARD && user->ability != ABILITY_STANCE_CHANGE
                && user->ability != ABILITY_DISGUISE) {
                mon->ability = user->ability;
                user->ability = ability;
                return SUBSCRIPT_SWAP;
            }
            return 0;
        case ABILITY_PERISH_BODY:
            return !(user->moveEffectFlags & MOVE_EFFECT_FLAG_PERISH_SONG) ? SUBSCRIPT_PERISH_BODY : 0;
        }
    }
    if (ability == ABILITY_CURSED_BODY && user->hp != 0 && user->moveEffectData.disabledMove == 0 && ctx->moveNoCur != MOVE_STRUGGLE
        && BattleMon_GetMoveIndex(user, ctx->moveNoCur) != MAX_MON_MOVES && BattleSystem_Random(battleSystem) % 10 < 3) {
        user->moveEffectData.disabledMove = ctx->moveNoCur;
        user->moveEffectData.disabledTurns = 4;
        return SUBSCRIPT_CURSED_BODY;
    }
    if (ability == ABILITY_TOXIC_DEBRIS && physical) {
        int side = BattleSystem_GetFieldSide(battleSystem, attacker);
        if (ctx->fieldSideConditionData[side].toxicSpikesLayers < 2) {
            ctx->fieldSideConditionFlags[side] |= SIDE_CONDITION_TOXIC_SPIKES;
            ctx->fieldSideConditionData[side].toxicSpikesLayers++;
            return SUBSCRIPT_TOXIC_DEBRIS;
        }
    }
    if (ability == ABILITY_COTTON_DOWN) {
        for (int i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
            if (i != target && ctx->battleMons[i].hp != 0 && ctx->battleMons[i].statChanges[STAT_SPEED] > 0) {
                PcMore_StatLater(ctx, i, DOWN_1(STAT_SPEED));
            }
        }
        return PcMore_Pending(battleSystem, ctx);
    }
    if (ability == ABILITY_INNARDS_OUT && mon->hp == 0 && user->hp != 0 && GetBattlerAbility(ctx, attacker) != ABILITY_MAGIC_GUARD) {
        ctx->hpCalc = ctx->hitDamage; /* only what it had left */
        ctx->battlerIdTemp = attacker;
        return BATTLE_SUBSCRIPT_AFTERMATH;
    }
    if (mon->hp == 0) {
        return 0;
    }
    switch (ability) {
    case ABILITY_WEAK_ARMOR:
        if (physical) {
            ctx->battlerIdTemp = ctx->battlerIdStatChange = target;
            ctx->statChangeType = 1; /* by ability, the message would name the attacker's */
            return SUBSCRIPT_WEAK_ARMOR;
        }
        break;
    case ABILITY_JUSTIFIED:
        return moveType == TYPE_DARK ? StatChange(ctx, target, UP_1(STAT_ATK)) : 0;
    case ABILITY_RATTLED:
        return moveType == TYPE_DARK || moveType == TYPE_GHOST || moveType == TYPE_BUG ? StatChange(ctx, target, UP_1(STAT_SPEED)) : 0;
    case ABILITY_STAMINA:
        return StatChange(ctx, target, UP_1(STAT_DEF));
    case ABILITY_WATER_COMPACTION:
        return moveType == TYPE_WATER ? StatChange(ctx, target, UP_2(STAT_DEF)) : 0;
    case ABILITY_STEAM_ENGINE:
        return moveType == TYPE_WATER || moveType == TYPE_FIRE ? StatChange(ctx, target, UP_2(STAT_SPEED)) : 0;
    case ABILITY_THERMAL_EXCHANGE:
        return moveType == TYPE_FIRE ? StatChange(ctx, target, UP_1(STAT_ATK)) : 0;
    case ABILITY_BERSERK:
        if (mon->hp <= (s32)mon->maxHp / 2 && mon->hp - ctx->turnData[target].lastDamageTaken > (s32)mon->maxHp / 2) {
            return StatChange(ctx, target, UP_1(STAT_SPATK));
        }
        break;
    case ABILITY_ANGER_SHELL:
        if (mon->hp <= (s32)mon->maxHp / 2 && mon->hp - ctx->turnData[target].lastDamageTaken > (s32)mon->maxHp / 2) {
            ctx->battlerIdTemp = ctx->battlerIdStatChange = target;
            ctx->statChangeType = 1;
            return SUBSCRIPT_ANGER_SHELL;
        }
        break;
    case ABILITY_ELECTROMORPHOSIS:
        mon->moveEffectFlags |= MOVE_EFFECT_FLAG_CHARGE;
        mon->moveEffectData.isCharged = 2;
        break;
    case ABILITY_WIND_POWER:
        if (pc_expansion_move_kind(ctx->moveNoCur) & MOVE_KIND_WIND) {
            mon->moveEffectFlags |= MOVE_EFFECT_FLAG_CHARGE;
            mon->moveEffectData.isCharged = 2;
        }
        break;
    case ABILITY_SEED_SOWER:
        return Surge(ctx, target, PC_TERRAIN_GRASSY);
    case ABILITY_SAND_SPIT:
        if (!(ctx->fieldCondition & FIELD_CONDITION_SANDSTORM_ALL)) {
            ctx->battlerIdTemp = target;
            return BATTLE_SUBSCRIPT_SAND_STREAM;
        }
        break;
    }
    return 0;
}

/* the best of the plain stats, for Beast Boost */
static int HighestStat(const BattleMon *mon) {
    const u16 values[] = { mon->atk, mon->def, mon->speed, mon->spAtk, mon->spDef };
    int best = 0;
    for (int i = 1; i < 5; i++) {
        best = values[i] > values[best] ? i : best;
    }
    return best + STAT_ATK;
}

static int HitAttacker(BattleSystem *battleSystem, BattleContext *ctx, int attacker, int target) {
    BattleMon *mon = &ctx->battleMons[target], *user = &ctx->battleMons[attacker];

    if (user->hp == 0 || attacker == target) {
        return 0;
    }
    if (mon->hp == 0 && ctx->battlerIdFainted == target) {
        for (int i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
            if (i != attacker && ctx->battleMons[i].hp != 0 && PcAbility_Of(ctx, i) == ABILITY_SOUL_HEART) {
                PcMore_StatLater(ctx, i, UP_1(STAT_SPATK));
            }
        }
        switch (PcAbility_Of(ctx, attacker)) {
        case ABILITY_MOXIE:
        case ABILITY_CHILLING_NEIGH:
        case ABILITY_AS_ONE_GLASTRIER:
            return StatChange(ctx, attacker, UP_1(STAT_ATK));
        case ABILITY_GRIM_NEIGH:
        case ABILITY_AS_ONE_SPECTRIER:
        case ABILITY_SOUL_HEART:
            return StatChange(ctx, attacker, UP_1(STAT_SPATK));
        case ABILITY_BEAST_BOOST:
        case ABILITY_EELEVATE:
            return StatChange(ctx, attacker, UP_1(HighestStat(user)));
        }
        if (ctx->trainerAIData.moveData[ctx->moveNoCur].effect == 388) { /* Fell Stinger */
            ctx->statChangeParam = UP_2(STAT_ATK);
            ctx->statChangeType = 1;
            ctx->battlerIdStatChange = attacker;
            return BATTLE_SUBSCRIPT_UPDATE_STAT_STAGE;
        }
        return 0;
    }
    if (mon->hp != 0 && mon->status == 0 && WasHit(ctx, target) && mon->type1 != TYPE_POISON && mon->type2 != TYPE_POISON && mon->type1 != TYPE_STEEL
        && mon->type2 != TYPE_STEEL && !PcMoves_BlocksEffect(ctx, target, BATTLE_SUBSCRIPT_POISON) && BattleSystem_Random(battleSystem) % 10 < 3) {
        int ability = PcAbility_Of(ctx, attacker);
        if ((ability == ABILITY_POISON_TOUCH && Contact(ctx, attacker, ctx->moveNoCur)) || ability == ABILITY_TOXIC_CHAIN) {
            ctx->statChangeType = BY_ABILITY;
            ctx->battlerIdStatChange = target;
            ctx->battlerIdTemp = attacker;
            return ability == ABILITY_TOXIC_CHAIN ? BATTLE_SUBSCRIPT_BADLY_POISON : BATTLE_SUBSCRIPT_POISON;
        }
    }
    return 0;
}

BOOL PcAbility_OnHit(BattleSystem *battleSystem, BattleContext *ctx, int *script) {
    int attacker = ctx->battlerIdAttacker, target = ctx->battlerIdTarget, moveType = ctx->moveType;

    *script = 0;
    if (pc_expansion_id() == 0) {
        return FALSE;
    }
    if (moveType == 0) {
        moveType = GetBattlerAbility(ctx, attacker) == ABILITY_NORMALIZE ? TYPE_NORMAL : ctx->trainerAIData.moveData[ctx->moveNoCur].type;
    }
    if (attacker != target && WasHit(ctx, target)) {
        *script = PcMore_HitTarget(battleSystem, ctx, attacker, target, moveType);
        *script = *script != 0 ? *script : HitTarget(battleSystem, ctx, attacker, target, moveType);
    }
    if (*script == 0) {
        *script = HitAttacker(battleSystem, ctx, attacker, target);
        *script = *script != 0 ? *script : PcMore_HitAttacker(battleSystem, ctx, attacker, target);
    }
    return *script != 0;
}

BOOL PcAbility_TurnEnd(BattleSystem *battleSystem, BattleContext *ctx, int battlerId, int *script) {
    BattleMon *mon = &ctx->battleMons[battlerId];

    if (mon->hp == 0) {
        return FALSE;
    }
    switch (PcAbility_Of(ctx, battlerId)) {
    case ABILITY_MOODY: {
        int up, down, n;
        for (n = 0, up = BattleSystem_Random(battleSystem) % 5; n < 5 && mon->statChanges[STAT_ATK + up] == 12; n++, up = (up + 1) % 5) {
        }
        up = n == 5 ? 8 : up;
        for (n = 0, down = BattleSystem_Random(battleSystem) % 5; n < 5 && (mon->statChanges[STAT_ATK + down] == 0 || down == up); n++, down = (down + 1) % 5) {
        }
        down = n == 5 ? 8 : down;
        ctx->calcTemp = up;
        ctx->abilityTemp = down;
        ctx->battlerIdStatChange = battlerId;
        ctx->battlerIdTemp = battlerId;
        ctx->statChangeType = 1;
        *script = SUBSCRIPT_MOODY;
        return TRUE;
    }
    case ABILITY_SCHOOLING:
    case ABILITY_SHIELDS_DOWN:
    case ABILITY_HUNGER_SWITCH:
        *script = ChangeForm(battleSystem, ctx, battlerId, mon->species == SPECIES_MORPEKO ? !mon->form : FormNow(mon));
        return *script != 0;
    case ABILITY_HEALER:
        for (int i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
            u32 status = ctx->battleMons[i].status;
            if (i != battlerId && ctx->battleMons[i].hp != 0 && status != 0 && BattleSystem_GetFieldSide(battleSystem, i) == BattleSystem_GetFieldSide(battleSystem, battlerId)
                && BattleSystem_Random(battleSystem) % 10 < 3) {
                ctx->msgTemp = status & STATUS_SLEEP ? 0 : status & STATUS_POISON_ALL ? 1 : status & STATUS_BURN ? 2 : status & STATUS_PARALYSIS ? 3 : 4;
                ctx->battlerIdStatChange = battlerId;
                ctx->battlerIdTemp = i;
                *script = SUBSCRIPT_HEALER;
                return TRUE;
            }
        }
        break;
    }
    *script = PcMore_TurnEndAbility(battleSystem, ctx, battlerId);
    if (*script != 0) {
        return TRUE;
    }
    return FALSE;
}

int PcAbility_StatChange(BattleSystem *battleSystem, BattleContext *ctx, int stat, int change) {
    int battlerId = ctx->battlerIdStatChange;
    BOOL foe = BattleSystem_GetFieldSide(battleSystem, battlerId) != BattleSystem_GetFieldSide(battleSystem, ctx->battlerIdAttacker);
    int its = ctx->battlerIdAttacker != battlerId ? TargetAbility(ctx, ctx->battlerIdAttacker, battlerId) : PcAbility_Of(ctx, battlerId);

    if (its == ABILITY_CONTRARY) {
        change = -change;
    }
    if (its == ABILITY_GUARD_DOG && foe && stat == STAT_ATK && change < 0 && GetBattlerAbility(ctx, ctx->battlerIdAttacker) == ABILITY_INTIMIDATE
        && ctx->statChangeType == BY_ABILITY) {
        change = 1;
    }
    if (its == ABILITY_MIRROR_ARMOR && foe && change < 0 && !ctx->fieldSideConditionData[BattleSystem_GetFieldSide(battleSystem, battlerId)].mistTurns
        && !(ctx->battleMons[battlerId].status2 & STATUS2_SUBSTITUTE)) {
        PcMore_Reflect(ctx, ctx->battlerIdAttacker, stat, change); /* the game's code stops it here, like Clear Body */
        return change;
    }
    if (its == ABILITY_STEAM_ENGINE && change == 2 && ctx->statChangeType == BY_ABILITY) {
        change = 6; /* no side effect raises a stat that far */
    }
    if (change > 0) {
        PcMore_StatRaised(battleSystem, ctx, battlerId, stat, change);
    }
    if (change < 0 && foe && ctx->battleMons[battlerId].statChanges[stat] > 0 && !PcAbility_IsVeiled(ctx, battlerId)
        && !ctx->fieldSideConditionData[BattleSystem_GetFieldSide(battleSystem, battlerId)].mistTurns && !(ctx->battleMons[battlerId].status2 & STATUS2_SUBSTITUTE)) {
        ctx->loweredStat = battlerId + 1;
    }
    return change;
}

BOOL PcAbility_BeforeMove(BattleSystem *battleSystem, BattleContext *ctx) {
    int battlerId = ctx->battlerIdAttacker, moveNo = ctx->moveNoCur;
    BattleMon *mon = &ctx->battleMons[battlerId];
    const MoveTbl *move = &ctx->trainerAIData.moveData[moveNo];
    int ability = PcAbility_Of(ctx, battlerId), type, script = 0;

    switch (ability) {
    case ABILITY_STANCE_CHANGE: {
        int form = move->power != 0 ? 1 : moveNo == MOVE_KINGS_SHIELD ? 0 : mon->form;
        if (mon->species == SPECIES_AEGISLASH && mon->form != form) {
            PcMega_ChangeForm(battleSystem, ctx, battlerId, form);
            ctx->battlerIdTemp = battlerId;
            script = BATTLE_SUBSCRIPT_FORM_CHANGE;
        }
        break;
    }
    case ABILITY_PROTEAN:
    case ABILITY_LIBERO:
        type = ctx->moveType != 0 ? ctx->moveType : move->type;
        if (moveNo != MOVE_STRUGGLE && !ctx->later[battlerId].typeChanged && !(mon->type1 == type && mon->type2 == type)) {
            ctx->later[battlerId].typeChanged = TRUE;
            mon->type1 = mon->type2 = type;
            ctx->battlerIdTemp = battlerId;
            ctx->msgTemp = type;
            script = SUBSCRIPT_PROTEAN;
        }
        break;
    }
    if (script == 0) {
        return FALSE;
    }
    ReadBattleScriptFromNarc(ctx, NARC_a_0_0_1, script);
    ctx->commandNext = ctx->command;
    ctx->command = CONTROLLER_COMMAND_RUN_SCRIPT;
    return TRUE;
}

BOOL PcAbility_TakeHit(BattleSystem *battleSystem, BattleContext *ctx) {
    int target = ctx->battlerIdTarget, ability = TargetAbility(ctx, ctx->battlerIdAttacker, target);
    BattleMon *mon = &ctx->battleMons[target];

    if (ctx->damage >= 0 || mon->form != 0 || (mon->status2 & STATUS2_SUBSTITUTE)
        || !((ability == ABILITY_DISGUISE && mon->species == SPECIES_MIMIKYU)
            || (ability == ABILITY_ICE_FACE && mon->species == SPECIES_EISCUE && ctx->trainerAIData.moveData[ctx->moveNoCur].category == CATEGORY_PHYSICAL))) {
        return FALSE;
    }
    ctx->damage = 0;
    ctx->moveStatusFlag &= ~MOVE_STATUS_CRITICAL_HIT;
    PcMega_ChangeForm(battleSystem, ctx, target, 1);
    ctx->battlerIdTemp = target;
    ReadBattleScriptFromNarc(ctx, NARC_a_0_0_1, SUBSCRIPT_DISGUISE);
    ctx->commandNext = ctx->command;
    ctx->command = CONTROLLER_COMMAND_RUN_SCRIPT;
    return TRUE;
}

void PcAbility_SwitchOut(BattleSystem *battleSystem, BattleContext *ctx, int battlerId) {
    BattleMon *mon = &ctx->battleMons[battlerId];
    if (mon->hp != 0 && mon->species == SPECIES_PALAFIN && mon->form == 0 && PcAbility_Of(ctx, battlerId) == ABILITY_ZERO_TO_HERO) {
        PcMega_ChangeForm(battleSystem, ctx, battlerId, 1); /* until the battle ends */
    }
    if (mon->hp != 0 && PcAbility_Of(ctx, battlerId) == ABILITY_REGENERATOR) {
        mon->hp += mon->maxHp / 3;
        mon->hp = mon->hp > (s32)mon->maxHp ? (s32)mon->maxHp : mon->hp;
        BattleController_EmitBattleMonToPartyMonCopy(battleSystem, ctx, battlerId);
    }
}

/* its own ability or an ally's; places that the battle does not have are without HP */
static BOOL TeamHas(BattleContext *ctx, int battlerId, int ability) {
    for (int i = battlerId & 1; i < BATTLER_MAX; i += 2) {
        if ((i == battlerId || ctx->battleMons[i].hp != 0) && PcAbility_Of(ctx, i) == ability) {
            return TRUE;
        }
    }
    return FALSE;
}

BOOL PcAbility_IsVeiled(BattleContext *ctx, int battlerId) {
    const BattleMon *mon = &ctx->battleMons[battlerId];
    return (mon->type1 == TYPE_GRASS || mon->type2 == TYPE_GRASS) && TeamHas(ctx, battlerId, ABILITY_FLOWER_VEIL);
}

BOOL PcAbility_KeepsTarget(BattleContext *ctx, int battlerId) {
    int ability = PcAbility_Of(ctx, battlerId);
    return ability == ABILITY_STALWART || ability == ABILITY_PROPELLER_TAIL;
}

BOOL PcAbility_BlocksStatus(BattleContext *ctx, int battlerId, int status) {
    switch (PcAbility_Of(ctx, battlerId)) {
    case ABILITY_PURIFYING_SALT:
    case ABILITY_COMATOSE:
        return TRUE;
    }
    return PcAbility_IsVeiled(ctx, battlerId) || (status == STATUS_SLEEP && TeamHas(ctx, battlerId, ABILITY_SWEET_VEIL))
        || (status == STATUS_POISON && TeamHas(ctx, battlerId, ABILITY_PASTEL_VEIL));
}
