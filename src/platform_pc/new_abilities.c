/*
 * new_abilities.c - see new_abilities.h.
 */
#include "new_abilities.h"

#include "battle/battle_system.h"
#include "battle/battle_util.h"
#include "constants/abilities.h"
#include "constants/moves.h"
#include "constants/pokemon.h"

#define MOVE_FLAG_CONTACT 1

static BOOL In(const u16 *moves, int moveNo) {
    for (; *moves != 0; moves++) {
        if (*moves == moveNo) {
            return TRUE;
        }
    }
    return FALSE;
}

int PcAbility_MoveType(BattleContext *ctx, int battlerId, int moveNo) {
    static const u16 own[] = { MOVE_HIDDEN_POWER, MOVE_WEATHER_BALL, MOVE_NATURAL_GIFT, MOVE_JUDGMENT, MOVE_STRUGGLE, 0 };
    const MoveTbl *move = &ctx->trainerAIData.moveData[moveNo];

    if (move->type != TYPE_NORMAL || move->power == 0 || In(own, moveNo)) {
        return 0;
    }
    switch (GetBattlerAbility(ctx, battlerId)) {
    case ABILITY_REFRIGERATE:
        return TYPE_ICE;
    case ABILITY_PIXILATE:
        return TYPE_MYSTERY; // Fairy
    case ABILITY_AERILATE:
        return TYPE_FLYING;
    }
    return 0;
}

static BOOL OnField(BattleSystem *battleSystem, BattleContext *ctx, int ability) {
    return CheckAbilityActive(battleSystem, ctx, CHECK_ABILITY_ALL_HP, 0, ability) != 0;
}

void PcAbility_Damage(BattleSystem *battleSystem, BattleContext *ctx, int attacker, int target, int moveNo, int moveType, u32 fieldCondition,
    u16 *power, u16 *atk, u16 *def, u16 *spAtk) {
    static const u16 bites[] = { MOVE_BITE, MOVE_CRUNCH, MOVE_FIRE_FANG, MOVE_ICE_FANG, MOVE_THUNDER_FANG, MOVE_HYPER_FANG, MOVE_POISON_FANG, 0 };
    static const u16 pulses[] = { MOVE_AURA_SPHERE, MOVE_DARK_PULSE, MOVE_DRAGON_PULSE, MOVE_WATER_PULSE, 0 };
    const MoveTbl *move = &ctx->trainerAIData.moveData[moveNo];
    const BattleMon *mon = &ctx->battleMons[attacker];
    int percent = 100;

    switch (GetBattlerAbility(ctx, attacker)) {
    case ABILITY_SHEER_FORCE: // the other half: no secondary effects (battle_util.c)
        percent = move->effectChance != 0 ? 130 : 100;
        break;
    case ABILITY_TOUGH_CLAWS:
        percent = move->flags & MOVE_FLAG_CONTACT ? 130 : 100;
        break;
    case ABILITY_REFRIGERATE:
    case ABILITY_PIXILATE:
    case ABILITY_AERILATE:
        percent = PcAbility_MoveType(ctx, attacker, moveNo) == moveType ? 130 : 100;
        break;
    case ABILITY_STRONG_JAW:
        percent = In(bites, moveNo) ? 150 : 100;
        break;
    case ABILITY_MEGA_LAUNCHER:
        percent = In(pulses, moveNo) ? 150 : 100;
        break;
    case ABILITY_SAND_FORCE:
        if ((fieldCondition & FIELD_CONDITION_SANDSTORM_ALL) && (moveType == TYPE_ROCK || moveType == TYPE_GROUND || moveType == TYPE_STEEL)
            && !OnField(battleSystem, ctx, ABILITY_CLOUD_NINE) && !OnField(battleSystem, ctx, ABILITY_AIR_LOCK)) {
            percent = 130;
        }
        break;
    case ABILITY_PARENTAL_BOND: // the second, weaker hit is counted into the first
        percent = 125;
        break;
    case ABILITY_DEFEATIST:
        if (mon->hp <= (s32)mon->maxHp / 2) {
            *atk /= 2;
            *spAtk /= 2;
        }
        break;
    }
    *power = *power * percent / 100;
    if ((moveType == TYPE_MYSTERY && OnField(battleSystem, ctx, ABILITY_FAIRY_AURA)) || (moveType == TYPE_DARK && OnField(battleSystem, ctx, ABILITY_DARK_AURA))) {
        *power = OnField(battleSystem, ctx, ABILITY_AURA_BREAK) ? *power * 3 / 4 : *power * 4 / 3;
    }
    if (CheckBattlerAbilityIfNotIgnored(ctx, attacker, target, ABILITY_FUR_COAT) == TRUE) {
        *def *= 2;
    }
}

int PcAbility_Priority(BattleContext *ctx, int battlerId, int moveNo) {
    return ctx->trainerAIData.moveData[moveNo].category == CATEGORY_STATUS && GetBattlerAbility(ctx, battlerId) == ABILITY_PRANKSTER;
}

BOOL PcAbility_DoublesSpeed(int ability, u32 fieldCondition) {
    return (ability == ABILITY_SAND_RUSH && (fieldCondition & FIELD_CONDITION_SANDSTORM_ALL));
}
