/*
 * new_moves.c - see new_moves.h.
 */
#include "new_moves.h"

#include "battle/battle_command.h"
#include "battle/battle_controller.h"
#include "battle/battle_system.h"
#include "battle/battle_util.h"
#include "constants/battle.h"
#include "constants/battle_subscript.h"
#include "constants/abilities.h"
#include "constants/message_tags.h"
#include "constants/move_effects.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "msgdata/msg/msg_0197.h"

#include "expansion.h"
#include "more_moves.h"

#define EFFECT_ALWAYS_CRITICAL   282
#define EFFECT_THREE_CRITICALS   366
#define EFFECT_FIRST_TURN_ONLY   373
#define EFFECT_PROTECT_SIDE      371
#define EFFECT_HURRICANE         341
#define EFFECT_BLEAKWIND_STORM   356
#define EFFECT_SANDSEAR_STORM    358
#define SPECIES_HOOPA            770
#define MAX(a, b)                ((a) > (b) ? (a) : (b))
#define MIN(a, b)                ((a) < (b) ? (a) : (b))
#define STAT_DOWN_1(stat)        (22 + (stat) - 1)

BOOL PcMoves_IsGrounded(BattleContext *ctx, int battlerId) {
    const BattleMon *mon = &ctx->battleMons[battlerId];
    if ((ctx->fieldCondition & FIELD_CONDITION_GRAVITY) || (mon->moveEffectFlags & MOVE_EFFECT_FLAG_INGRAIN)
        || GetBattlerHeldItemEffect(ctx, battlerId) == HOLD_EFFECT_SPEED_DOWN_GROUNDED) {
        return TRUE;
    }
    return mon->type1 != TYPE_FLYING && mon->type2 != TYPE_FLYING && GetBattlerAbility(ctx, battlerId) != ABILITY_LEVITATE && !mon->moveEffectData.magnetRiseTurns;
}

static int Battler(BattleContext *ctx, int category) {
    switch (category) {
    case BATTLER_CATEGORY_DEFENDER:
        return ctx->battlerIdTarget;
    case BATTLER_CATEGORY_SIDE_EFFECT_MON:
        return ctx->battlerIdStatChange;
    case BATTLER_CATEGORY_MSG_BATTLER_TEMP:
    case BATTLER_CATEGORY_MSG_TEMP:
        return ctx->battlerIdTemp;
    default:
        return ctx->battlerIdAttacker;
    }
}

/* After You and Quash: `battlerId` moves next, or last. */
static BOOL MoveInOrder(BattleSystem *battleSystem, BattleContext *ctx, int battlerId, BOOL last) {
    int n = BattleSystem_GetMaxBattlers(battleSystem), at;
    for (at = ctx->executionIndex + 1; at < n && ctx->executionOrder[at] != battlerId; at++) {
    }
    if (at >= n || ctx->playerActions[battlerId].command != CONTROLLER_COMMAND_FIGHT_INPUT) {
        return FALSE;
    }
    if (last) {
        for (; at < n - 1; at++) {
            ctx->executionOrder[at] = ctx->executionOrder[at + 1];
        }
    } else {
        for (; at > ctx->executionIndex + 1; at--) {
            ctx->executionOrder[at] = ctx->executionOrder[at - 1];
        }
    }
    ctx->executionOrder[at] = battlerId;
    return TRUE;
}

static BOOL StartTerrain(BattleContext *ctx) {
    int terrain = 0;
    switch (ctx->moveNoCur) {
    case MOVE_GRASSY_TERRAIN:
        terrain = PC_TERRAIN_GRASSY;
        break;
    case MOVE_MISTY_TERRAIN:
        terrain = PC_TERRAIN_MISTY;
        break;
    case MOVE_ELECTRIC_TERRAIN:
        terrain = PC_TERRAIN_ELECTRIC;
        break;
    case MOVE_PSYCHIC_TERRAIN:
        terrain = PC_TERRAIN_PSYCHIC;
        break;
    }
    if (terrain == 0 || terrain == ctx->terrain) {
        ctx->moveStatusFlag |= MOVE_STATUS_FAILED;
        return FALSE;
    }
    ctx->terrain = terrain;
    ctx->terrainTurns = 5;
    return TRUE;
}

static BOOL TryAuroraVeil(BattleSystem *battleSystem, BattleContext *ctx) {
    int side = BattleSystem_GetFieldSide(battleSystem, ctx->battlerIdAttacker);
    if (!(ctx->fieldCondition & FIELD_CONDITION_HAIL_ALL)
        || (ctx->fieldSideConditionFlags[side] & (SIDE_CONDITION_REFLECT | SIDE_CONDITION_LIGHT_SCREEN)) == (SIDE_CONDITION_REFLECT | SIDE_CONDITION_LIGHT_SCREEN)) {
        return FALSE;
    }
    ctx->fieldSideConditionFlags[side] |= SIDE_CONDITION_REFLECT | SIDE_CONDITION_LIGHT_SCREEN;
    ctx->fieldSideConditionData[side].reflectTurns = 5;
    ctx->fieldSideConditionData[side].reflectBattler = ctx->battlerIdAttacker;
    ctx->fieldSideConditionData[side].lightScreenTurns = 5;
    ctx->fieldSideConditionData[side].lightScreenBattler = ctx->battlerIdAttacker;
    ctx->buffMsg.id = msg_0197_00194;
    ctx->buffMsg.tag = TAG_MOVE_SIDE;
    ctx->buffMsg.param[0] = ctx->moveNoCur;
    ctx->buffMsg.param[1] = ctx->battlerIdAttacker;
    return TRUE;
}

static void LoseType(BattleMon *mon, int type) {
    int other = mon->type1 == type ? mon->type2 : mon->type1;
    mon->type1 = mon->type2 = other == type ? TYPE_NORMAL : other;
}

static void SetFlag(BattleContext *ctx, int moveNo, int battlerId) {
    BattleMon *mon = &ctx->battleMons[battlerId], *user = &ctx->battleMons[ctx->battlerIdAttacker];
    u16 speed = mon->speed;
    switch (moveNo) {
    case MOVE_FICKLE_BEAM:
        ctx->fickleBeam = TRUE;
        break;
    case MOVE_LASER_FOCUS:
        ctx->later[battlerId].laserFocus = 2;
        break;
    case MOVE_GLAIVE_RUSH:
        ctx->later[battlerId].glaiveRush = 2;
        break;
    case MOVE_SPEED_SWAP:
        mon->speed = user->speed;
        user->speed = speed;
        break;
    }
}

BOOL PcMoves_Command(BattleSystem *battleSystem, BattleContext *ctx) {
    int at = ctx->scriptSeqNo, command = ctx->battleScriptBuffer[at];
    const int *arg = &ctx->battleScriptBuffer[at + 1];
    int jump = -1; /* the argument with the place to go on at */
    BattleMon *mon;

    switch (command - 1000) {
    case 225: /* ReduceWeight */
        mon = &ctx->battleMons[Battler(ctx, arg[0])];
        mon->weight = mon->weight > 1000 ? mon->weight - 1000 : 1;
        break;
    case 226: { /* CalcHeavySlamPower */
        int times = ctx->battleMons[ctx->battlerIdAttacker].weight / MAX(1, ctx->battleMons[ctx->battlerIdTarget].weight);
        ctx->movePower = times >= 5 ? 120 : times == 4 ? 100 : times == 3 ? 80 : times == 2 ? 60 : 40;
        break;
    }
    case 236: /* UpdateTerrainOverlay: end it, or start that of the move */
        if (arg[0]) {
            ctx->terrain = PC_TERRAIN_NONE;
        } else if (!StartTerrain(ctx)) {
            jump = 1;
        }
        break;
    case 237: /* GotoIfTerrainOverlayIsType */
        jump = ctx->terrain == arg[0] ? 1 : -1;
        break;
    case 246: /* ChangeExecutionOrderPriority: 1 next, 2 last */
        jump = MoveInOrder(battleSystem, ctx, Battler(ctx, arg[0]), arg[1] != 1) ? -1 : 2;
        break;
    case 251: /* SwitchInAbilityCheck: leave the loop, PcAbility_OnEntry looks at that by itself */
        jump = 0;
        break;
    case 252: { /* TryStickyWeb */
        int bit = 1 << BattleSystem_GetFieldSide(battleSystem, ctx->battlerIdTarget);
        if (ctx->stickyWeb & bit) {
            jump = 0;
        }
        ctx->stickyWeb |= bit;
        break;
    }
    case 262: /* TryAuroraVeil */
        if (!TryAuroraVeil(battleSystem, ctx)) {
            ctx->moveStatusFlag |= MOVE_STATUS_FAILED;
        }
        break;
    case 264: /* StrengthSapCalc */
        ctx->hpCalc = ctx->battleMons[ctx->battlerIdTarget].atk;
        break;
    case 265: /* CheckTargetIsPartner */
        jump = BattleSystem_GetFieldSide(battleSystem, ctx->battlerIdTarget) == BattleSystem_GetFieldSide(battleSystem, ctx->battlerIdAttacker) ? 0 : -1;
        break;
    case 266: /* ClearSmog */
        for (int i = STAT_ATK; i < NUM_BATTLE_STATS; i++) {
            ctx->battleMons[ctx->battlerIdTarget].statChanges[i] = 6;
        }
        break;
    case 270: /* HandleSoak */
    case 271: /* HandleMagicPowder */
        mon = &ctx->battleMons[ctx->battlerIdTarget];
        mon->type1 = mon->type2 = command - 1000 == 270 ? TYPE_WATER : TYPE_PSYCHIC;
        break;
    case 274: /* HandleBurnUp */
        LoseType(&ctx->battleMons[ctx->battlerIdAttacker], TYPE_FIRE);
        break;
    case 275: /* HandleDoubleShock */
        LoseType(&ctx->battleMons[ctx->battlerIdAttacker], TYPE_ELECTRIC);
        break;
    case 277: /* SetMoveConditionFlag */
        SetFlag(ctx, arg[0], Battler(ctx, arg[1]));
        break;
    case 500: /* the moves of more_moves.c */
        jump = PcMore_Move(battleSystem, ctx) ? -1 : 0;
        break;
    case 288: /* DivideVarByValueRoundUp: only ever the HP */
        ctx->hpCalc = (ctx->hpCalc + arg[1] - 1) / arg[1];
        break;
    }
    ctx->scriptSeqNo = jump >= 0 ? at + 2 + jump + arg[jump] : at + pc_expansion_command_size(command);
    return FALSE;
}

int PcMoves_Type(BattleContext *ctx, int battlerId, int moveNo) {
    static const u8 types[] = { 0, TYPE_GRASS, TYPE_MYSTERY, TYPE_ELECTRIC, TYPE_PSYCHIC };
    int more = PcMore_MoveType(ctx, battlerId, moveNo);
    if (more != 0) {
        return more;
    }
    switch (moveNo) {
    case MOVE_REVELATION_DANCE:
        return ctx->battleMons[battlerId].type1;
    case MOVE_TERRAIN_PULSE:
        return PcMoves_IsGrounded(ctx, battlerId) ? types[ctx->terrain] : 0;
    }
    return 0;
}

static int Raised(const BattleMon *mon) {
    int n = 0;
    for (int i = STAT_ATK; i < NUM_BATTLE_STATS; i++) {
        n += MAX(0, mon->statChanges[i] - 6);
    }
    return n;
}

void PcMoves_Damage(BattleSystem *battleSystem, BattleContext *ctx, int attacker, int target, int moveNo, int moveType, u32 fieldCondition, PcDamage *d) {
    const BattleMon *user = &ctx->battleMons[attacker], *mon = &ctx->battleMons[target];
    int power = *d->power, mySpeed = MAX(1, (int)ctx->effectiveSpeed[attacker]), itsSpeed = MAX(1, (int)ctx->effectiveSpeed[target]);
    BOOL done = BattleContext_IsActionDone(ctx, target);

    if (ctx->wonderRoom) {
        int def = *d->def;
        *d->def = *d->spDef;
        *d->spDef = def;
    }
    switch (moveNo) {
    case MOVE_ELECTRO_BALL:
        power = mySpeed >= itsSpeed * 4 ? 150 : mySpeed >= itsSpeed * 3 ? 120 : mySpeed >= itsSpeed * 2 ? 80 : mySpeed >= itsSpeed ? 60 : 40;
        break;
    case MOVE_STORED_POWER:
    case MOVE_POWER_TRIP:
        power = 20 + 20 * Raised(user);
        break;
    case MOVE_ACROBATICS:
        power *= user->item == 0 ? 2 : 1;
        break;
    case MOVE_HEX:
    case MOVE_INFERNAL_PARADE:
        power *= mon->status != 0 ? 2 : 1;
        break;
    case MOVE_VENOSHOCK:
    case MOVE_BARB_BARRAGE:
        power *= mon->status & STATUS_POISON_ALL ? 2 : 1;
        break;
    case MOVE_BOLT_BEAK:
    case MOVE_FISHIOUS_REND:
        power *= done ? 1 : 2;
        break;
    case MOVE_TRIPLE_AXEL:
        power = 20 * MAX(1, 4 - ctx->multiHitCount);
        break;
    case MOVE_FICKLE_BEAM:
        power *= ctx->fickleBeam ? 2 : 1;
        break;
    case MOVE_PSYBLADE:
        power = ctx->terrain == PC_TERRAIN_ELECTRIC ? power * 3 / 2 : power;
        break;
    case MOVE_EXPANDING_FORCE:
        power = ctx->terrain == PC_TERRAIN_PSYCHIC && PcMoves_IsGrounded(ctx, attacker) ? power * 3 / 2 : power;
        break;
    case MOVE_RISING_VOLTAGE:
        power *= ctx->terrain == PC_TERRAIN_ELECTRIC && PcMoves_IsGrounded(ctx, target) ? 2 : 1;
        break;
    case MOVE_MISTY_EXPLOSION:
        power = ctx->terrain == PC_TERRAIN_MISTY && PcMoves_IsGrounded(ctx, attacker) ? power * 3 / 2 : power;
        break;
    case MOVE_TERRAIN_PULSE:
        power *= ctx->terrain != 0 && PcMoves_IsGrounded(ctx, attacker) ? 2 : 1;
        break;
    case MOVE_GRAV_APPLE:
        power = fieldCondition & FIELD_CONDITION_GRAVITY ? power * 3 / 2 : power;
        break;
    case MOVE_HYDRO_STEAM: /* the sun halves Water moves, but makes this one half as strong again */
        power *= fieldCondition & FIELD_CONDITION_SUN_ALL ? 3 : 1;
        break;
    case MOVE_COLLISION_COURSE:
    case MOVE_ELECTRO_DRIFT:
        break;
    case MOVE_RAGE_FIST:
        power = MIN(350, 50 + 50 * user->hitCount);
        break;
    case MOVE_HARD_PRESS:
        power = MAX(1, 100 * mon->hp / (int)mon->maxHp);
        break;
    case MOVE_DRAGON_ENERGY:
        power = MAX(1, 150 * user->hp / (int)user->maxHp);
        break;
    case MOVE_LAST_RESPECTS: {
        Party *party = BattleSystem_GetParty(battleSystem, attacker);
        for (int i = 0; i < Party_GetCount(party); i++) {
            power += GetMonData(Party_GetMonByIndex(party, i), MON_DATA_HP, NULL) == 0 ? 50 : 0;
        }
        break;
    }
    case MOVE_LASH_OUT:
        power *= ctx->loweredStat == attacker + 1 ? 2 : 1;
        break;
    case MOVE_FOUL_PLAY:
        *d->atk = mon->atk;
        break;
    case MOVE_BODY_PRESS:
        *d->atk = user->def;
        break;
    case MOVE_PSYSHOCK:
    case MOVE_PSYSTRIKE:
    case MOVE_SECRET_SWORD:
        *d->spDef = mon->def;
        break;
    }
    if (ctx->terrain != 0) {
        BOOL mine = PcMoves_IsGrounded(ctx, attacker), its = PcMoves_IsGrounded(ctx, target);
        if (mine && ((ctx->terrain == PC_TERRAIN_GRASSY && moveType == TYPE_GRASS) || (ctx->terrain == PC_TERRAIN_ELECTRIC && moveType == TYPE_ELECTRIC)
                || (ctx->terrain == PC_TERRAIN_PSYCHIC && moveType == TYPE_PSYCHIC))) {
            power = power * 13 / 10;
        }
        if (its && ((ctx->terrain == PC_TERRAIN_MISTY && moveType == TYPE_DRAGON)
                || (ctx->terrain == PC_TERRAIN_GRASSY && (moveNo == MOVE_EARTHQUAKE || moveNo == MOVE_MAGNITUDE || moveNo == MOVE_BULLDOZE)))) {
            power /= 2;
        }
    }
    if (ctx->later[target].glaiveRush) {
        power *= 2;
    }
    *d->power = MIN(power, 0xFFFF);
}

int PcMoves_AlwaysCritical(BattleContext *ctx, int attacker, int target) {
    int effect = ctx->trainerAIData.moveData[ctx->moveNoCur].effect;
    return effect == EFFECT_ALWAYS_CRITICAL || effect == EFFECT_THREE_CRITICALS || ctx->later[attacker].laserFocus
        || (PcAbility_Of(ctx, attacker) == ABILITY_MERCILESS && (ctx->battleMons[target].status & STATUS_POISON_ALL));
}

BOOL PcMoves_HitsInRain(int effect) {
    return effect == EFFECT_HURRICANE || (effect >= EFFECT_BLEAKWIND_STORM && effect <= EFFECT_SANDSEAR_STORM);
}

BOOL PcMoves_IsProtect(BattleContext *ctx, int moveNo) {
    int effect = ctx->trainerAIData.moveData[moveNo].effect;
    return effect == MOVE_EFFECT_PROTECT || effect == EFFECT_PROTECT_SIDE;
}

BOOL PcMoves_IsCharged(int effect) {
    return effect == 318 || effect == 324 || effect == 325 || effect == 363 || effect == 364;
}

int PcMoves_Priority(BattleContext *ctx, int battlerId, int moveNo) {
    return moveNo == MOVE_GRASSY_GLIDE && ctx->terrain == PC_TERRAIN_GRASSY && PcMoves_IsGrounded(ctx, battlerId);
}

static BOOL HasType(const BattleMon *mon, int type) {
    return mon->type1 == type || mon->type2 == type;
}

BOOL PcMoves_Fails(BattleSystem *battleSystem, BattleContext *ctx) {
    int moveNo = ctx->moveNoCur, attacker = ctx->battlerIdAttacker, target = ctx->battlerIdTarget;
    const BattleMon *user = &ctx->battleMons[attacker], *mon = target == BATTLER_NONE ? NULL : &ctx->battleMons[target];
    const MoveTbl *move = &ctx->trainerAIData.moveData[moveNo];

    if (moveNo > MOVE_SHADOW_FORCE && moveNo != ctx->moveNoPrev) {
        ctx->fickleBeam = FALSE;
    }
    switch (moveNo) {
    case MOVE_STEEL_ROLLER:
        return ctx->terrain == 0;
    case MOVE_BURN_UP:
        return !HasType(user, TYPE_FIRE);
    case MOVE_DOUBLE_SHOCK:
        return !HasType(user, TYPE_ELECTRIC);
    case MOVE_AURORA_VEIL: {
        int side = BattleSystem_GetFieldSide(battleSystem, attacker);
        return !(ctx->fieldCondition & FIELD_CONDITION_HAIL_ALL)
            || (ctx->fieldSideConditionFlags[side] & (SIDE_CONDITION_REFLECT | SIDE_CONDITION_LIGHT_SCREEN)) == (SIDE_CONDITION_REFLECT | SIDE_CONDITION_LIGHT_SCREEN);
    }
    case MOVE_POLTERGEIST:
        return mon == NULL || mon->item == 0;
    case MOVE_SYNCHRONOISE:
        return mon == NULL || !(HasType(mon, user->type1) || HasType(mon, user->type2));
    case MOVE_SOAK:
        return mon == NULL || (mon->type1 == TYPE_WATER && mon->type2 == TYPE_WATER);
    case MOVE_MAGIC_POWDER:
        return mon == NULL || (mon->type1 == TYPE_PSYCHIC && mon->type2 == TYPE_PSYCHIC);
    case MOVE_VENOM_DRENCH:
        return mon == NULL || !(mon->status & STATUS_POISON_ALL);
    case MOVE_STRENGTH_SAP:
        return mon == NULL || mon->statChanges[STAT_ATK] == 0;
    case MOVE_CLANGOROUS_SOUL:
        return user->hp <= (s32)user->maxHp / 3;
    case MOVE_FILLET_AWAY:
        return user->hp <= (s32)user->maxHp / 2;
    case MOVE_HYPERSPACE_FURY:
        return user->species != SPECIES_HOOPA || user->form == 0;
    }
    if (PcMore_Fails(battleSystem, ctx)) {
        return TRUE;
    }
    if (moveNo > MOVE_SHADOW_FORCE && move->effect == 0 && move->power == 0) {
        return TRUE; /* one that is not made yet */
    }
    if (move->effect == EFFECT_FIRST_TURN_ONLY) {
        return user->moveEffectData.fakeOutCount < ctx->totalTurns;
    }
    /* Psychic Terrain keeps quick moves away from who stands on it */
    if (ctx->terrain == PC_TERRAIN_PSYCHIC && mon != NULL && target != attacker && move->priority + PcAbility_Priority(ctx, attacker, moveNo) > 0
        && BattleSystem_GetFieldSide(battleSystem, target) != BattleSystem_GetFieldSide(battleSystem, attacker) && move->range == RANGE_SINGLE_TARGET
        && PcMoves_IsGrounded(ctx, target)) {
        return TRUE;
    }
    return FALSE;
}

static void RunScript(BattleContext *ctx, int script) {
    ReadBattleScriptFromNarc(ctx, NARC_a_0_0_1, script);
    ctx->commandNext = ctx->command;
    ctx->command = CONTROLLER_COMMAND_RUN_SCRIPT;
}

#define SUBSCRIPT_TERRAIN_HEAL 346
#define SUBSCRIPT_TERRAIN_END  347

BOOL PcMoves_TurnEnd(BattleSystem *battleSystem, BattleContext *ctx) {
    int n = BattleSystem_GetMaxBattlers(battleSystem);

    PcMore_TurnEnd(battleSystem, ctx);
    while (ctx->turnEndIndex < n) {
        int battlerId = ctx->turnEndIndex++;
        const BattleMon *mon = &ctx->battleMons[battlerId];
        if (ctx->later[battlerId].laserFocus) {
            ctx->later[battlerId].laserFocus--;
        }
        if (ctx->later[battlerId].glaiveRush) {
            ctx->later[battlerId].glaiveRush--;
        }
        if (ctx->terrain == PC_TERRAIN_GRASSY && mon->hp != 0 && mon->hp < (s32)mon->maxHp && !mon->moveEffectData.healBlockTurns && PcMoves_IsGrounded(ctx, battlerId)) {
            ctx->battlerIdTemp = battlerId;
            ctx->hpCalc = DamageDivide(mon->maxHp, 16);
            RunScript(ctx, SUBSCRIPT_TERRAIN_HEAL);
            return TRUE;
        }
    }
    if (ctx->turnEndIndex == n) {
        ctx->turnEndIndex++;
        if (ctx->terrain != 0 && --ctx->terrainTurns == 0) {
            RunScript(ctx, SUBSCRIPT_TERRAIN_END);
            return TRUE;
        }
    }
    return FALSE;
}

BOOL PcMoves_OnEntry(BattleSystem *battleSystem, BattleContext *ctx, int *script) {
    for (int i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
        if (ctx->battleMons[i].hp == 0 || ctx->later[i].webDone) {
            continue;
        }
        ctx->later[i].webDone = TRUE;
        if ((ctx->stickyWeb & (1 << BattleSystem_GetFieldSide(battleSystem, i))) && PcMoves_IsGrounded(ctx, i)
            && ctx->battleMons[i].statChanges[STAT_SPEED] > 0) {
            ctx->statChangeParam = STAT_DOWN_1(STAT_SPEED);
            ctx->statChangeType = 2;
            ctx->battlerIdStatChange = i;
            *script = BATTLE_SUBSCRIPT_UPDATE_STAT_STAGE;
            return TRUE;
        }
    }
    return FALSE;
}

void PcMoves_ClearHazards(BattleContext *ctx, int side) {
    ctx->stickyWeb &= ~(1 << side);
}

void PcMoves_ResetBattler(BattleContext *ctx, int battlerId) {
    MI_CpuClear8(&ctx->later[battlerId], sizeof ctx->later[0]);
}

BOOL PcMoves_BlocksEffect(BattleContext *ctx, int battlerId, int script) {
    int status;
    ctx->poisonAnyone = (script == BATTLE_SUBSCRIPT_POISON || script == BATTLE_SUBSCRIPT_BADLY_POISON) && ctx->battlerIdAttacker < BATTLER_MAX
            && PcAbility_Of(ctx, ctx->battlerIdAttacker) == ABILITY_CORROSION ? battlerId + 1 : 0;
    switch (script) {
    case BATTLE_SUBSCRIPT_FALL_ASLEEP:
    case BATTLE_SUBSCRIPT_YAWN:
        status = STATUS_SLEEP;
        break;
    case BATTLE_SUBSCRIPT_POISON:
    case BATTLE_SUBSCRIPT_BADLY_POISON:
        status = STATUS_POISON;
        break;
    case BATTLE_SUBSCRIPT_BURN:
        status = STATUS_BURN;
        break;
    case BATTLE_SUBSCRIPT_PARALYZE:
        status = STATUS_PARALYSIS;
        break;
    case BATTLE_SUBSCRIPT_FREEZE:
        status = STATUS_FREEZE;
        break;
    default:
        return FALSE;
    }
    if (PcAbility_BlocksStatus(ctx, battlerId, status)) {
        return TRUE;
    }
    return PcMoves_IsGrounded(ctx, battlerId) && (ctx->terrain == PC_TERRAIN_MISTY || (ctx->terrain == PC_TERRAIN_ELECTRIC && status == STATUS_SLEEP));
}
