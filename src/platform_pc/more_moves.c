/*
 * more_moves.c - see more_moves.h.
 */
#include "more_moves.h"

#include "battle/battle_controller.h"
#include "battle/battle_system.h"
#include "battle/battle_util.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/battle_subscript.h"
#include "constants/items.h"
#include "constants/message_tags.h"
#include "constants/moves.h"
#include "constants/pokemon.h"

#include "expansion.h"
#include "item.h"
#include "mega.h"
#include "new_abilities.h"
#include "new_moves.h"
#include "party.h"
#include "pokemon.h"

#define TYPE_FAIRY TYPE_MYSTERY
#define UP_1(stat)   (15 + (stat) - 1)
#define DOWN_1(stat) (22 + (stat) - 1)
#define UP_2(stat)   (39 + (stat) - 1)
#define DOWN_2(stat) (46 + (stat) - 1)

/* OWN_SUBSCRIPTS in tools/expansion/battle_data.py */
#define SUBSCRIPT_SAY      910 /* the message of the entry */
#define SUBSCRIPT_SAY_HP   911 /* and the HP of battlerTemp */
#define SUBSCRIPT_GO_BACK  912 /* battlerTemp goes back to its trainer */
#define SUBSCRIPT_IMPOSTER 913
#define SUBSCRIPT_BATTLE_BOND 515
#define SUBSCRIPT_ILLUSION 914 /* it is seen as it is */

/* Messages of battle_data.py (MORE_TEXTS): with a Pokemon three each (ours, a wild one, the foe's) */
enum {
    SAY_TYPE = 3100,
    SAY_HURLED = 3103,
    SAY_UPSIDE_DOWN = 3106,
    SAY_ELECTRIFIED = 3109,
    SAY_POWDER = 3112,
    SAY_REVIVED = 3115,
    SAY_ITEM_GONE = 3118,
    SAY_COPIED = 3121,
    SAY_TEAM = 3124,
    SAY_DANCE = 3127,
    SAY_INSTRUCTED = 3130,
    SAY_CURED = 3133,
    SAY_AGAIN = 3136,
    SAY_CHEEKS = 3139,
    SAY_CATCH = 3142,
    SAY_HARVEST = 3145,
    SAY_SHARED = 3148,
    SAY_ILLUSION = 3151,
    SAY_COMMAND = 3154,
    SAY_EXPLODED = 3157,
    SAY_CLEARED = 3160,
    SAY_HURT = 3163,
    SAY_ATE = 3166,
    SAY_STOLE = 3169,
    SAY_WONDER_ROOM = 3180,
    SAY_ROOM_END,
    SAY_MAGIC_ROOM,
    SAY_ION_DELUGE,
    SAY_FAIRY_LOCK,
    SAY_COURT,
};

#define SPECIES_DARMANITAN 605
#define SPECIES_GRENINJA   708
#define SPECIES_ZYGARDE    768
#define SPECIES_CRAMORANT  895
#define SPECIES_DONDOZO    1027
#define SPECIES_TERAPAGOS  1074
#define ZYGARDE_COMPLETE   4
#define MEMORY_FIRST       904 /* Fighting; 17 of them */
#define MEMORY_LAST        920

#define GUARD_WIDE   1
#define GUARD_QUICK  2
#define GUARD_MAT    4
#define GUARD_CRAFTY 8

static int Side(BattleSystem *battleSystem, int battlerId) {
    return BattleSystem_GetFieldSide(battleSystem, battlerId);
}

/* The first one that can fight; there are two in a triple battle. */
static int Ally(BattleSystem *battleSystem, BattleContext *ctx, int battlerId) {
    int allies[2], n = BattleSystem_GetAllies(battleSystem, battlerId, allies);
    for (int i = 0; i < n; i++) {
        if (ctx->battleMons[allies[i]].hp != 0) {
            return allies[i];
        }
    }
    return BATTLER_NONE;
}

static BOOL IsBerry(int item) {
    return item >= FIRST_BERRY_IDX && item <= LAST_BERRY_IDX;
}

static BOOL HasType(const BattleMon *mon, int type) {
    return mon->type1 == type || mon->type2 == type;
}

static void Say(BattleContext *ctx, int id, int battlerId) {
    ctx->buffMsg.id = id;
    ctx->buffMsg.tag = battlerId == BATTLER_NONE ? TAG_NONE : TAG_NICKNAME;
    ctx->buffMsg.param[0] = battlerId == BATTLER_NONE ? 0 : CreateNicknameTag(ctx, battlerId);
}

static void Later(BattleContext *ctx, int script, int battlerId, int hp) {
    if (ctx->pendingCount < NELEMS(ctx->pending)) {
        int i = ctx->pendingCount++;
        ctx->pending[i].script = script;
        ctx->pending[i].battlerTemp = battlerId;
        ctx->pending[i].battlerStat = battlerId;
        ctx->pending[i].statType = 1;
        ctx->pending[i].statParam = 0;
        ctx->pending[i].hp = hp;
        ctx->pending[i].msg = ctx->buffMsg;
    }
}

static void LaterSay(BattleContext *ctx, int id, int battlerId) {
    Say(ctx, id, battlerId);
    Later(ctx, SUBSCRIPT_SAY, battlerId, 0);
}

static void LaterHp(BattleContext *ctx, int id, int battlerId, int hp) {
    Say(ctx, id, battlerId);
    Later(ctx, SUBSCRIPT_SAY_HP, battlerId, hp);
}

static void LaterStat(BattleContext *ctx, int battlerId, int param) {
    if (ctx->pendingCount == NELEMS(ctx->pending)) {
        return;
    }
    Later(ctx, BATTLE_SUBSCRIPT_UPDATE_STAT_STAGE, battlerId, 0);
    ctx->pending[ctx->pendingCount - 1].statParam = param;
    ctx->pending[ctx->pendingCount - 1].statType = 2;
}

int PcMore_Pending(BattleSystem *battleSystem, BattleContext *ctx) {
    while (ctx->pendingCount != 0) {
        int script = ctx->pending[0].script, battlerId = ctx->pending[0].battlerTemp;
        ctx->battlerIdTemp = battlerId;
        ctx->battlerIdStatChange = ctx->pending[0].battlerStat;
        ctx->statChangeType = ctx->pending[0].statType;
        ctx->statChangeParam = ctx->pending[0].statParam;
        ctx->hpCalc = ctx->pending[0].hp;
        ctx->buffMsg = ctx->pending[0].msg;
        for (int i = 1; i < ctx->pendingCount; i++) {
            ctx->pending[i - 1] = ctx->pending[i];
        }
        ctx->pendingCount--;
        if (ctx->battleMons[battlerId].hp != 0) {
            return script;
        }
    }
    return 0;
}

static int Now(BattleContext *ctx, BattleSystem *battleSystem) {
    return PcMore_Pending(battleSystem, ctx);
}

/* ---- moves */

static BOOL SetThirdType(BattleContext *ctx, int target, int type) {
    if (HasType(&ctx->battleMons[target], type) || PcMore_ThirdType(ctx, target) == type) {
        return FALSE;
    }
    ctx->later[target].type3 = type + 1;
    return TRUE;
}

static BOOL KeepsAbility(int ability) {
    switch (ability) {
    case ABILITY_NONE:
    case ABILITY_MULTITYPE:
    case ABILITY_WONDER_GUARD:
    case ABILITY_TRACE:
    case ABILITY_FORECAST:
    case ABILITY_FLOWER_GIFT:
    case ABILITY_ILLUSION:
    case ABILITY_IMPOSTER:
    case ABILITY_ZEN_MODE:
    case ABILITY_STANCE_CHANGE:
    case ABILITY_DISGUISE:
    case ABILITY_ICE_FACE:
    case ABILITY_SCHOOLING:
    case ABILITY_SHIELDS_DOWN:
    case ABILITY_BATTLE_BOND:
    case ABILITY_POWER_CONSTRUCT:
    case ABILITY_RKS_SYSTEM:
    case ABILITY_COMATOSE:
    case ABILITY_RECEIVER:
    case ABILITY_POWER_OF_ALCHEMY:
    case ABILITY_NEUTRALIZING_GAS:
    case ABILITY_HUNGER_SWITCH:
    case ABILITY_GULP_MISSILE:
    case ABILITY_ZERO_TO_HERO:
    case ABILITY_COMMANDER:
        return TRUE;
    }
    return FALSE;
}

static void GiveAbility(BattleContext *ctx, int battlerId, int ability) {
    BattleMon *mon = &ctx->battleMons[battlerId];
    mon->ability = ability;
    mon->sendOutFlag = mon->intimidateFlag = mon->traceFlag = mon->downloadFlag = FALSE;
    ctx->later[battlerId].entryDone = FALSE;
}

/* The first one that fainted comes back with half of its HP. Every machine has its own copy of the party: PcMore_OnMessage. */
static int Fainted(BattleSystem *battleSystem, BattleContext *ctx, int battlerId) {
    Party *party = BattleSystem_GetParty(battleSystem, battlerId);
    int allies[2], n = BattleSystem_GetAllies(battleSystem, battlerId, allies);
    for (int i = 0; i < Party_GetCount(party); i++) {
        Pokemon *mon = Party_GetMonByIndex(party, i);
        BOOL out = i == ctx->selectedMonIndex[battlerId];
        for (int k = 0; k < n; k++) {
            out |= BattleSystem_IsSameParty(battleSystem, battlerId, allies[k]) && i == ctx->selectedMonIndex[allies[k]];
        }
        if (!out && GetMonData(mon, MON_DATA_HP, NULL) == 0 && !GetMonData(mon, MON_DATA_IS_EGG, NULL)) {
            return i;
        }
    }
    return -1;
}

void PcMore_OnMessage(BattleSystem *battleSystem, const BattleMessage *msg) {
    if (msg->id == SAY_REVIVED || msg->id == SAY_REVIVED + 1 || msg->id == SAY_REVIVED + 2) {
        Pokemon *mon = BattleSystem_GetPartyMon(battleSystem, msg->param[0] & 0xFF, msg->param[0] >> 8);
        u16 hp = GetMonData(mon, MON_DATA_MAX_HP, NULL) / 2;
        u32 status = 0;
        if (GetMonData(mon, MON_DATA_HP, NULL) == 0) {
            hp = hp == 0 ? 1 : hp;
            SetMonData(mon, MON_DATA_HP, &hp);
            SetMonData(mon, MON_DATA_STATUS, &status);
        }
    }
}

static void SwapSides(BattleContext *ctx) {
    const u32 both = SIDE_CONDITION_REFLECT | SIDE_CONDITION_LIGHT_SCREEN | SIDE_CONDITION_SAFEGUARD | SIDE_CONDITION_MIST | SIDE_CONDITION_TAILWIND | SIDE_CONDITION_SPIKES
        | SIDE_CONDITION_STEALTH_ROCKS | SIDE_CONDITION_TOXIC_SPIKES;
    SideConditionData *a = &ctx->fieldSideConditionData[0], *b = &ctx->fieldSideConditionData[1], keep = *a;
    u32 flags = ctx->fieldSideConditionFlags[0];
#define SWAP(field) (a->field = b->field, b->field = keep.field)
    ctx->fieldSideConditionFlags[0] = (flags & ~both) | (ctx->fieldSideConditionFlags[1] & both);
    ctx->fieldSideConditionFlags[1] = (ctx->fieldSideConditionFlags[1] & ~both) | (flags & both);
    SWAP(reflectTurns);
    SWAP(lightScreenTurns);
    SWAP(mistTurns);
    SWAP(safeguardTurns);
    SWAP(spikesLayers);
    SWAP(toxicSpikesLayers);
#undef SWAP
    ctx->stickyWeb = (ctx->stickyWeb & 1) << 1 | (ctx->stickyWeb & 2) >> 1;
}

static BOOL Eat(BattleContext *ctx, int battlerId) {
    BattleMon *mon = &ctx->battleMons[battlerId];
    int effect = GetBattlerHeldItemEffect(ctx, battlerId), hp;
    if (mon->hp == 0 || !IsBerry(mon->item) || (effect != HOLD_EFFECT_HP_RESTORE && effect != HOLD_EFFECT_HP_PCT_RESTORE)) {
        return FALSE;
    }
    hp = GetHeldItemModifier(ctx, battlerId, 0);
    hp = effect == HOLD_EFFECT_HP_RESTORE ? hp : DamageDivide(mon->maxHp * hp, 100);
    LaterHp(ctx, SAY_ATE, battlerId, hp);
    PcMore_ItemUsed(ctx, battlerId, mon->item);
    ctx->recycleItem[battlerId] = mon->item;
    mon->item = 0;
    return TRUE;
}

static BOOL MoveAgain(BattleContext *ctx, int battlerId, int moveNo, int target) {
    if (ctx->extraMove != 0 || ctx->battleMons[battlerId].hp == 0) {
        return FALSE;
    }
    ctx->extraMove = battlerId + 1;
    ctx->extraMoveNo = moveNo;
    ctx->extraTarget = target;
    return TRUE;
}

BOOL PcMore_Move(BattleSystem *battleSystem, BattleContext *ctx) {
    int attacker = ctx->battlerIdAttacker, target = ctx->battlerIdTarget, side = Side(battleSystem, attacker), n = BattleSystem_GetMaxBattlers(battleSystem);
    BattleMon *user = &ctx->battleMons[attacker], *mon = target == BATTLER_NONE ? user : &ctx->battleMons[target];
    int i, bit;

    if (target == BATTLER_NONE) {
        target = attacker;
    }
    switch (ctx->moveNoCur) {
    case MOVE_WONDER_ROOM:
        Say(ctx, ctx->wonderRoom ? SAY_ROOM_END : SAY_WONDER_ROOM, BATTLER_NONE);
        ctx->wonderRoom = ctx->wonderRoom ? 0 : 5;
        return TRUE;
    case MOVE_MAGIC_ROOM:
        Say(ctx, ctx->magicRoom ? SAY_ROOM_END : SAY_MAGIC_ROOM, BATTLER_NONE);
        ctx->magicRoom = ctx->magicRoom ? 0 : 5;
        return TRUE;
    case MOVE_ION_DELUGE:
        ctx->ionDeluge = TRUE;
        Say(ctx, SAY_ION_DELUGE, BATTLER_NONE);
        return TRUE;
    case MOVE_FAIRY_LOCK:
        if (ctx->fairyLock) {
            return FALSE;
        }
        ctx->fairyLock = 2;
        for (i = 0; i < n; i++) {
            if (ctx->battleMons[i].hp != 0 && !(ctx->battleMons[i].status2 & STATUS2_MEAN_LOOK)) {
                ctx->battleMons[i].status2 |= STATUS2_MEAN_LOOK;
                ctx->battleMons[i].moveEffectData.battlerIdMeanLook = i;
            }
        }
        Say(ctx, SAY_FAIRY_LOCK, BATTLER_NONE);
        return TRUE;
    case MOVE_COURT_CHANGE:
        SwapSides(ctx);
        Say(ctx, SAY_COURT, BATTLER_NONE);
        return TRUE;
    case MOVE_TRICK_OR_TREAT:
    case MOVE_FORESTS_CURSE:
        Say(ctx, SAY_TYPE, target);
        return SetThirdType(ctx, target, ctx->moveNoCur == MOVE_TRICK_OR_TREAT ? TYPE_GHOST : TYPE_GRASS);
    case MOVE_REFLECT_TYPE:
        if ((user->type1 == mon->type1 && user->type2 == mon->type2 && ctx->later[attacker].type3 == ctx->later[target].type3) || user->ability == ABILITY_MULTITYPE) {
            return FALSE;
        }
        user->type1 = mon->type1;
        user->type2 = mon->type2;
        ctx->later[attacker].type3 = ctx->later[target].type3;
        Say(ctx, SAY_TYPE, attacker);
        return TRUE;
    case MOVE_POWDER:
        ctx->later[target].powder = TRUE;
        Say(ctx, SAY_POWDER, target);
        return !HasType(mon, TYPE_GRASS) && !BattleContext_IsActionDone(ctx, target);
    case MOVE_ELECTRIFY:
        ctx->later[target].electrified = TRUE;
        Say(ctx, SAY_ELECTRIFIED, target);
        return !BattleContext_IsActionDone(ctx, target);
    case MOVE_TELEKINESIS:
        if (ctx->later[target].telekinesis || (mon->moveEffectFlags & MOVE_EFFECT_FLAG_INGRAIN) || (ctx->fieldCondition & FIELD_CONDITION_GRAVITY)) {
            return FALSE;
        }
        ctx->later[target].telekinesis = 3;
        mon->moveEffectData.magnetRiseTurns = 3;
        Say(ctx, SAY_HURLED, target);
        return TRUE;
    case MOVE_TOPSY_TURVY:
        for (i = STAT_ATK, bit = 0; i < NUM_BATTLE_STATS; i++) {
            bit |= mon->statChanges[i] != 6;
            mon->statChanges[i] = 12 - mon->statChanges[i];
        }
        Say(ctx, SAY_UPSIDE_DOWN, target);
        return bit;
    case MOVE_PURIFY:
        if (mon->status == 0) {
            return FALSE;
        }
        mon->status = 0;
        mon->status2 &= ~STATUS2_NIGHTMARE;
        BattleController_EmitBattleMonToPartyMonCopy(battleSystem, ctx, target);
        ctx->hpCalc = DamageDivide(user->maxHp, 2);
        ctx->battlerIdTemp = attacker;
        Say(ctx, SAY_CURED, target);
        return TRUE;
    case MOVE_INSTRUCT: {
        int move = ctx->moveNoBattlerPrev[target], at = move == 0 ? MAX_MON_MOVES : BattleMon_GetMoveIndex(mon, move);
        if (at >= MAX_MON_MOVES || mon->movePPCur[at] == 0 || move == MOVE_INSTRUCT || !Battler_CanSelectAction(ctx, target)) {
            return FALSE;
        }
        mon->movePPCur[at]--;
        Say(ctx, SAY_INSTRUCTED, target);
        return MoveAgain(ctx, target, move, attacker);
    }
    case MOVE_TEATIME:
        for (i = 0, bit = 0; i < n; i++) {
            bit |= Eat(ctx, i);
        }
        Say(ctx, SAY_COMMAND, attacker);
        return bit;
    case MOVE_CORROSIVE_GAS:
        if (!CanStealHeldItem(battleSystem, ctx, target) || pc_expansion_mega_form(mon->species, mon->item, 0) != 0) {
            return FALSE;
        }
        /* as with Knock Off it has the item again after the battle */
        ctx->fieldSideConditionData[Side(battleSystem, target)].battlerBitKnockedOffItem |= MaskOfFlagNo(ctx->selectedMonIndex[target]);
        mon->item = 0;
        Say(ctx, SAY_ITEM_GONE, target);
        return TRUE;
    case MOVE_DOODLE:
        if (KeepsAbility(mon->ability) || KeepsAbility(user->ability) || mon->ability == user->ability) {
            return FALSE;
        }
        for (i = 0; i < n; i++) {
            if (i == attacker || (Side(battleSystem, i) == side && ctx->battleMons[i].hp != 0 && !KeepsAbility(ctx->battleMons[i].ability))) {
                GiveAbility(ctx, i, mon->ability);
            }
        }
        Say(ctx, SAY_COPIED, attacker);
        return TRUE;
    case MOVE_REVIVAL_BLESSING:
        i = Fainted(battleSystem, ctx, attacker);
        if (i < 0) {
            return FALSE;
        }
        Say(ctx, SAY_REVIVED, attacker);
        ctx->buffMsg.param[0] = attacker | i << 8;
        return TRUE;
    case MOVE_WIDE_GUARD:
    case MOVE_QUICK_GUARD:
    case MOVE_MAT_BLOCK:
    case MOVE_CRAFTY_SHIELD:
        bit = ctx->moveNoCur == MOVE_WIDE_GUARD ? GUARD_WIDE : ctx->moveNoCur == MOVE_QUICK_GUARD ? GUARD_QUICK : ctx->moveNoCur == MOVE_MAT_BLOCK ? GUARD_MAT : GUARD_CRAFTY;
        if ((ctx->sideGuard[side] & bit) || (bit == GUARD_MAT && user->moveEffectData.fakeOutCount < ctx->totalTurns)) {
            return FALSE;
        }
        ctx->sideGuard[side] |= bit;
        Say(ctx, SAY_TEAM, attacker);
        return TRUE;
    }
    return FALSE;
}

BOOL PcMore_Guarded(BattleSystem *battleSystem, BattleContext *ctx, int attacker, int target) {
    const MoveTbl *move = &ctx->trainerAIData.moveData[ctx->moveNoCur];
    int guard = ctx->sideGuard[Side(battleSystem, target)];
    if (guard == 0 || Side(battleSystem, attacker) == Side(battleSystem, target)) {
        return FALSE;
    }
    if (move->category == CATEGORY_STATUS) {
        return (guard & GUARD_CRAFTY) && move->range != RANGE_FIELD && move->range != RANGE_USER && move->range != RANGE_USER_SIDE && move->range != RANGE_OPPONENT_SIDE;
    }
    if (!(move->flags & (1 << 1))) { /* goes through Protect */
        return FALSE;
    }
    return (guard & GUARD_MAT) || ((guard & GUARD_WIDE) && (move->range == RANGE_ADJACENT_OPPONENTS || move->range == RANGE_ALL_ADJACENT))
        || ((guard & GUARD_QUICK) && move->priority + PcAbility_Priority(ctx, attacker, ctx->moveNoCur) > 0);
}

BOOL PcMore_Fails(BattleSystem *battleSystem, BattleContext *ctx) {
    static const u16 mental[] = { MOVE_TAUNT, MOVE_TORMENT, MOVE_ENCORE, MOVE_DISABLE, MOVE_HEAL_BLOCK, MOVE_ATTRACT };
    int moveNo = ctx->moveNoCur, attacker = ctx->battlerIdAttacker, target = ctx->battlerIdTarget;
    int type = ctx->moveType != 0 ? ctx->moveType : ctx->trainerAIData.moveData[moveNo].type;

    if (type == TYPE_FIRE && ctx->later[attacker].powder) {
        ctx->later[attacker].powder = FALSE;
        if (GetBattlerAbility(ctx, attacker) != ABILITY_MAGIC_GUARD) {
            LaterHp(ctx, SAY_EXPLODED, attacker, DamageDivide(ctx->battleMons[attacker].maxHp * -1, 4));
        }
        return TRUE;
    }
    if (ctx->trainerAIData.moveData[moveNo].power != 0) {
        /* extreme weather: only as long as who made it is there */
        for (int i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
            int ability = PcAbility_Of(ctx, i);
            if (ctx->battleMons[i].hp != 0
                && ((ability == ABILITY_DESOLATE_LAND && type == TYPE_WATER && (ctx->fieldCondition & FIELD_CONDITION_SUN_ALL))
                    || (ability == ABILITY_PRIMORDIAL_SEA && type == TYPE_FIRE && (ctx->fieldCondition & FIELD_CONDITION_RAIN_ALL)))) {
                return TRUE;
            }
        }
    }
    if (target != BATTLER_NONE && target != attacker) {
        BOOL veil = PcAbility_Of(ctx, target) == ABILITY_AROMA_VEIL;
        for (int i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
            veil |= Side(battleSystem, i) == Side(battleSystem, target) && ctx->battleMons[i].hp != 0 && PcAbility_Of(ctx, i) == ABILITY_AROMA_VEIL;
        }
        for (int i = 0; veil && i < (int)NELEMS(mental); i++) {
            if (moveNo == mental[i]) {
                return TRUE;
            }
        }
    }
    return FALSE;
}

int PcMore_ThirdType(BattleContext *ctx, int battlerId) {
    return battlerId >= 0 && battlerId < BATTLER_MAX ? ctx->later[battlerId].type3 - 1 : -1;
}

static int MemoryType(int item) {
    static const u8 types[] = { TYPE_FIGHTING, TYPE_FLYING, TYPE_POISON, TYPE_GROUND, TYPE_ROCK, TYPE_BUG, TYPE_GHOST, TYPE_STEEL, TYPE_FIRE, TYPE_WATER, TYPE_GRASS,
        TYPE_ELECTRIC, TYPE_PSYCHIC, TYPE_ICE, TYPE_DRAGON, TYPE_DARK, TYPE_FAIRY };
    return item >= MEMORY_FIRST && item <= MEMORY_LAST ? types[item - MEMORY_FIRST] : TYPE_NORMAL;
}

int PcMore_MoveType(BattleContext *ctx, int battlerId, int moveNo) {
    int type = ctx->trainerAIData.moveData[moveNo].type;
    if (ctx->later[battlerId].electrified && moveNo != MOVE_STRUGGLE) {
        return TYPE_ELECTRIC;
    }
    if (moveNo == MOVE_MULTI_ATTACK) {
        type = MemoryType(ctx->battleMons[battlerId].item);
        return type;
    }
    return ctx->ionDeluge && type == TYPE_NORMAL && moveNo != MOVE_STRUGGLE ? TYPE_ELECTRIC : 0;
}

/* ---- another move at once */

BOOL PcMore_ExtraMove(BattleSystem *battleSystem, BattleContext *ctx) {
    static const u16 dances[] = { MOVE_SWORDS_DANCE, MOVE_PETAL_DANCE, MOVE_FEATHER_DANCE, MOVE_TEETER_DANCE, MOVE_DRAGON_DANCE, MOVE_LUNAR_DANCE, MOVE_QUIVER_DANCE,
        MOVE_FIERY_DANCE, MOVE_REVELATION_DANCE, MOVE_CLANGOROUS_SOUL, MOVE_VICTORY_DANCE, MOVE_AQUA_STEP };
    int attacker = ctx->battlerIdAttacker, moveNo = ctx->moveNoCur, target = ctx->battlerIdTarget, battlerId;

    if (pc_expansion_id() == 0) {
        return FALSE;
    }
    if (!ctx->noDance && ctx->extraMove == 0 && !(ctx->moveStatusFlag & MOVE_STATUS_FAIL) && (ctx->battleStatus2 & BATTLE_STATUS2_MOVE_SUCCEEDED)) {
        for (int k = 0; k < (int)NELEMS(dances); k++) {
            for (int i = 0; moveNo == dances[k] && i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
                if (i != attacker && ctx->battleMons[i].hp != 0 && PcAbility_Of(ctx, i) == ABILITY_DANCER && Battler_CanSelectAction(ctx, i)
                    && MoveAgain(ctx, i, moveNo, Side(battleSystem, i) != Side(battleSystem, attacker) ? attacker : target)) {
                    LaterSay(ctx, SAY_DANCE, i);
                }
            }
        }
    }
    if (ctx->pendingCount != 0) {
        ReadBattleScriptFromNarc(ctx, NARC_a_0_0_1, Now(ctx, battleSystem));
        ctx->commandNext = ctx->command;
        ctx->command = CONTROLLER_COMMAND_RUN_SCRIPT;
        ctx->noDance = ctx->extraMove != 0;
        return TRUE;
    }
    if (ctx->extraMove == 0) {
        ctx->noDance = FALSE;
        return FALSE;
    }
    battlerId = ctx->extraMove - 1;
    ctx->extraMove = 0;
    if (ctx->battleMons[battlerId].hp == 0) {
        ctx->noDance = FALSE;
        return FALSE;
    }
    moveNo = ctx->extraMoveNo;
    target = ctx->extraTarget;
    BattleContext_Init(ctx);
    ctx->battleStatus2 &= ~BATTLE_STATUS2_MOVE_SUCCEEDED;
    ctx->noDance = TRUE;
    ctx->punished = FALSE;
    ctx->battlerIdAttacker = battlerId;
    ctx->moveNoTemp = ctx->moveNoCur = moveNo;
    ctx->moveCheckSkipFlags = 1 | 8;
    ctx->battlerIdTarget = BattleSystem_GetMoveTarget(battleSystem, ctx, battlerId, moveNo, 1, 0);
    if (ctx->trainerAIData.moveData[moveNo].range == RANGE_SINGLE_TARGET && target != battlerId && target != BATTLER_NONE && ctx->battleMons[target].hp != 0) {
        ctx->battlerIdTarget = target;
    }
    ctx->command = CONTROLLER_COMMAND_23;
    return TRUE;
}

/* ---- abilities */

void PcMore_ItemUsed(BattleContext *ctx, int battlerId, int item) {
    if (pc_expansion_id() != 0 && IsBerry(item)) {
        ctx->later[battlerId].eaten = item;
        ctx->later[battlerId].cheeks = TRUE;
        ctx->later[battlerId].cud = 2;
    }
}

void PcMore_StatRaised(BattleSystem *battleSystem, BattleContext *ctx, int battlerId, int stat, int change) {
    for (int i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
        if (Side(battleSystem, i) != Side(battleSystem, battlerId) && ctx->battleMons[i].hp != 0 && PcAbility_Of(ctx, i) == ABILITY_OPPORTUNIST
            && PcAbility_Of(ctx, battlerId) != ABILITY_OPPORTUNIST && ctx->battleMons[battlerId].statChanges[stat] < 12 && ctx->battleMons[i].statChanges[stat] < 12) {
            LaterStat(ctx, i, change >= 2 ? UP_2(stat) : UP_1(stat));
        }
    }
}

void PcMore_StatLater(BattleContext *ctx, int battlerId, int param) {
    LaterStat(ctx, battlerId, param);
}

void PcMore_Reflect(BattleContext *ctx, int battlerId, int stat, int change) {
    if (battlerId < BATTLER_MAX && ctx->battleMons[battlerId].hp != 0) {
        LaterStat(ctx, battlerId, change <= -2 ? DOWN_2(stat) : DOWN_1(stat));
    }
}

/* The place in the party of the one that is shown for `index`: the last that can fight. */
int PcMore_IllusionOf(BattleSystem *battleSystem, int battlerId, int index) {
    Party *party = BattleSystem_GetParty(battleSystem, battlerId);
    if (index >= Party_GetCount(party)) { /* an empty place, see BattleSystem_IsPlaceEmpty */
        return index;
    }
    Pokemon *self = Party_GetMonByIndex(party, index);
    int species = GetMonData(self, MON_DATA_SPECIES, NULL);
    if (pc_expansion_id() == 0 || (species != 620 && species != 621) || GetMonData(self, MON_DATA_ABILITY, NULL) != ABILITY_ILLUSION
        || ((battlerId & 1) && !(BattleSystem_GetBattleType(battleSystem) & BATTLE_TYPE_TRAINER))) {
        return index;
    }
    for (int i = Party_GetCount(party) - 1; i > index; i--) {
        Pokemon *mon = Party_GetMonByIndex(party, i);
        if (GetMonData(mon, MON_DATA_HP, NULL) != 0 && !GetMonData(mon, MON_DATA_IS_EGG, NULL)) {
            return i;
        }
    }
    return index;
}

Pokemon *PcMore_Shown(BattleSystem *battleSystem, BattleContext *ctx, int battlerId) {
    if (pc_expansion_id() == 0) {
        return NULL;
    }
    if (ctx->later[battlerId].shownAs == 0 && !ctx->later[battlerId].entryDone && !ctx->later[battlerId].unmasked && ctx->battleMons[battlerId].hp != 0) {
        int index = PcMore_IllusionOf(battleSystem, battlerId, ctx->selectedMonIndex[battlerId]);
        if (index != ctx->selectedMonIndex[battlerId]) {
            ctx->later[battlerId].shownAs = index + 1;
        }
    }
    return ctx->later[battlerId].shownAs != 0 ? BattleSystem_GetPartyMon(battleSystem, battlerId, ctx->later[battlerId].shownAs - 1) : NULL;
}

int PcMore_ShownIndex(BattleContext *ctx, int battlerId) {
    int shown = battlerId < BATTLER_MAX ? ctx->later[battlerId].shownAs : 0;
    return shown != 0 ? shown - 1 : ctx->selectedMonIndex[battlerId];
}

static void MimicTerrain(BattleContext *ctx, int battlerId) {
    static const u8 types[] = { 0, TYPE_GRASS, TYPE_FAIRY, TYPE_ELECTRIC, TYPE_PSYCHIC };
    BattleMon *mon = &ctx->battleMons[battlerId];
    if (ctx->terrain != 0) {
        mon->type1 = mon->type2 = types[ctx->terrain];
    } else {
        mon->type1 = GetMonBaseStat_HandleAlternateForm(mon->species, mon->form, BASE_TYPE1);
        mon->type2 = GetMonBaseStat_HandleAlternateForm(mon->species, mon->form, BASE_TYPE2);
    }
}

static int ChangeForm(BattleSystem *battleSystem, BattleContext *ctx, int battlerId, int form) {
    if (ctx->battleMons[battlerId].form == form) {
        return 0;
    }
    PcMega_ChangeForm(battleSystem, ctx, battlerId, form);
    if (ctx->battleMons[battlerId].species == SPECIES_DARMANITAN) {
        ctx->battleMons[battlerId].ability = ABILITY_ZEN_MODE;
    }
    ctx->later[battlerId].entryDone = TRUE;
    ctx->battlerIdTemp = battlerId;
    return BATTLE_SUBSCRIPT_FORM_CHANGE;
}

static int ZenForm(const BattleMon *mon) {
    /* 0 and 1: from Unova, 2 and 3: from Galar */
    BOOL zen = mon->hp <= (s32)mon->maxHp / 2;
    return mon->species != SPECIES_DARMANITAN ? mon->form : (mon->form & 2) + (zen ? 1 : 0);
}

int PcMore_Entry(BattleSystem *battleSystem, BattleContext *ctx, int battlerId) {
    BattleMon *mon = &ctx->battleMons[battlerId];
    int ally = Ally(battleSystem, ctx, battlerId), i, k, n;
    int allies[2], foes[3];
    switch (PcAbility_Of(ctx, battlerId)) {
    case ABILITY_RKS_SYSTEM:
        mon->type1 = mon->type2 = MemoryType(mon->item);
        break;
    case ABILITY_MIMICRY:
        MimicTerrain(ctx, battlerId);
        break;
    case ABILITY_ZEN_MODE:
        return ChangeForm(battleSystem, ctx, battlerId, ZenForm(mon));
    case ABILITY_CURIOUS_MEDICINE:
        n = BattleSystem_GetAllies(battleSystem, battlerId, allies);
        for (k = 0; k < n; k++) {
            if (ctx->battleMons[allies[k]].hp != 0) {
                for (i = STAT_ATK; i < NUM_BATTLE_STATS; i++) {
                    ctx->battleMons[allies[k]].statChanges[i] = 6;
                }
                LaterSay(ctx, SAY_CLEARED, allies[k]);
            }
        }
        break;
    case ABILITY_COSTAR:
        for (i = STAT_ATK; ally != BATTLER_NONE && i < NUM_BATTLE_STATS; i++) {
            mon->statChanges[i] = ctx->battleMons[ally].statChanges[i];
        }
        break;
    case ABILITY_TERA_SHIFT:
        if (mon->species == SPECIES_TERAPAGOS && mon->form == 0) {
            return ChangeForm(battleSystem, ctx, battlerId, 1);
        }
        break;
    case ABILITY_COMMANDER:
        n = BattleSystem_GetAllies(battleSystem, battlerId, allies);
        for (k = 0; k < n; k++) {
            if (ctx->battleMons[allies[k]].hp != 0 && ctx->battleMons[allies[k]].species == SPECIES_DONDOZO) {
                ally = allies[k];
            }
        }
        if (ally != BATTLER_NONE && ctx->battleMons[ally].species == SPECIES_DONDOZO && !ctx->later[battlerId].commanded) {
            ctx->later[battlerId].commanded = TRUE;
            for (i = STAT_ATK; i <= STAT_SPDEF; i++) {
                ctx->battleMons[ally].statChanges[i] = ctx->battleMons[ally].statChanges[i] > 10 ? 12 : ctx->battleMons[ally].statChanges[i] + 2;
            }
            LaterSay(ctx, SAY_COMMAND, ally);
        }
        break;
    case ABILITY_IMPOSTER:
        i = (battlerId + 1) & 1;
        if (BattleSystem_IsTriple(battleSystem)) { /* the nearest */
            n = BattleSystem_GetFoes(battleSystem, battlerId, foes);
            for (i = foes[0], k = 1; k < n && ctx->battleMons[i].hp == 0; k++) {
                i = foes[k];
            }
        } else if (ctx->battleMons[i].hp == 0 && i + 2 < BattleSystem_GetMaxBattlers(battleSystem)) {
            i += 2;
        }
        if (ctx->battleMons[i].hp != 0 && !(ctx->battleMons[i].status2 & (STATUS2_TRANSFORM | STATUS2_SUBSTITUTE)) && !(mon->status2 & STATUS2_TRANSFORM)) {
            ctx->battlerIdAttacker = battlerId;
            ctx->battlerIdTarget = i;
            ctx->battlerIdTemp = battlerId;
            return SUBSCRIPT_IMPOSTER;
        }
        break;
    }
    return ctx->pendingCount != 0 ? Now(ctx, battleSystem) : 0;
}

static BOOL WasHit(BattleContext *ctx, int target) {
    return !(ctx->moveStatusFlag & MOVE_STATUS_FAIL) && !(ctx->battleStatus & BATTLE_STATUS_CHARGE_TURN) && !(ctx->battleStatus2 & BATTLE_STATUS2_UTURN)
        && (ctx->selfTurnData[target].physicalDamage || ctx->selfTurnData[target].specialDamage);
}

static BOOL Touches(BattleContext *ctx, int attacker) {
    int ability = PcAbility_Of(ctx, attacker);
    return (ctx->trainerAIData.moveData[ctx->moveNoCur].flags & 1) && ability != ABILITY_LONG_REACH;
}

static int Steal(BattleSystem *battleSystem, BattleContext *ctx, int thief, int from) {
    BattleMon *a = &ctx->battleMons[thief], *b = &ctx->battleMons[from];
    if (a->item != 0 || b->item == 0 || !CanStealHeldItem(battleSystem, ctx, from) || GetBattlerAbility(ctx, from) == ABILITY_STICKY_HOLD
        || pc_expansion_mega_form(b->species, b->item, 0) != 0) {
        return 0;
    }
    a->item = b->item;
    b->item = 0;
    Say(ctx, SAY_STOLE, thief);
    ctx->buffMsg.tag = TAG_NICKNAME_ITEM;
    ctx->buffMsg.param[1] = a->item;
    BattleController_EmitBattleMonToPartyMonCopy(battleSystem, ctx, thief);
    BattleController_EmitBattleMonToPartyMonCopy(battleSystem, ctx, from);
    return SUBSCRIPT_SAY;
}

int PcMore_HitTarget(BattleSystem *battleSystem, BattleContext *ctx, int attacker, int target, int moveType) {
    BattleMon *mon = &ctx->battleMons[target], *user = &ctx->battleMons[attacker];
    int ability = PcAbility_Of(ctx, target), script;

    if (ctx->later[target].shownAs != 0) {
        ctx->later[target].shownAs = 0;
        ctx->later[target].unmasked = TRUE;
        if (mon->hp != 0) {
            Later(ctx, SUBSCRIPT_ILLUSION, target, 0);
            LaterSay(ctx, SAY_ILLUSION, target);
            return Now(ctx, battleSystem);
        }
    }
    if (ability == ABILITY_GULP_MISSILE && mon->species == SPECIES_CRAMORANT && mon->form != 0 && user->hp != 0) {
        int form = mon->form;
        LaterHp(ctx, SAY_HURT, attacker, DamageDivide(user->maxHp * -1, 4));
        if (form == 1) {
            LaterStat(ctx, attacker, DOWN_1(STAT_DEF));
        } else if (user->status == 0) {
            Later(ctx, BATTLE_SUBSCRIPT_PARALYZE, attacker, 0);
            ctx->pending[ctx->pendingCount - 1].statType = 2;
        }
        if (mon->hp != 0) {
            ChangeForm(battleSystem, ctx, target, 0);
            Later(ctx, BATTLE_SUBSCRIPT_FORM_CHANGE, target, 0);
        }
        return Now(ctx, battleSystem);
    }
    if (mon->hp == 0) {
        return 0;
    }
    switch (ability) {
    case ABILITY_PICKPOCKET:
        return user->hp != 0 && Touches(ctx, attacker) ? Steal(battleSystem, ctx, target, attacker) : 0;
    case ABILITY_WIMP_OUT:
    case ABILITY_EMERGENCY_EXIT:
        if (mon->hp <= (s32)mon->maxHp / 2 && mon->hp - ctx->turnData[target].lastDamageTaken > (s32)mon->maxHp / 2) {
            ctx->battlerIdTemp = ctx->battlerIdStatChange = target;
            return SUBSCRIPT_GO_BACK;
        }
        break;
    case ABILITY_SPICY_SPRAY:
        if (user->hp != 0 && user->status == 0 && !HasType(user, TYPE_FIRE) && !PcMoves_BlocksEffect(ctx, attacker, BATTLE_SUBSCRIPT_BURN)) {
            ctx->statChangeType = 3;
            ctx->battlerIdStatChange = attacker;
            ctx->battlerIdTemp = target;
            return BATTLE_SUBSCRIPT_BURN;
        }
        break;
    }
    script = 0;
    return script;
}

int PcMore_HitAttacker(BattleSystem *battleSystem, BattleContext *ctx, int attacker, int target) {
    BattleMon *mon = &ctx->battleMons[target], *user = &ctx->battleMons[attacker];
    int ability = PcAbility_Of(ctx, attacker);

    if (user->hp == 0 || attacker == target) {
        return 0;
    }
    if (ability == ABILITY_BATTLE_BOND && mon->hp == 0 && ctx->battlerIdFainted == target && !ctx->later[attacker].boosted) {
        ctx->later[attacker].boosted = TRUE;
        ctx->battlerIdTemp = ctx->battlerIdStatChange = attacker;
        ctx->statChangeType = 1;
        return SUBSCRIPT_BATTLE_BOND;
    }
    if (ability == ABILITY_GULP_MISSILE && user->species == SPECIES_CRAMORANT && user->form == 0 && (ctx->moveNoCur == MOVE_SURF || ctx->moveNoCur == MOVE_DIVE)
        && WasHit(ctx, target)) {
        return ChangeForm(battleSystem, ctx, attacker, user->hp > (s32)user->maxHp / 2 ? 1 : 2);
    }
    if (ability == ABILITY_MAGICIAN && WasHit(ctx, target)) {
        return Steal(battleSystem, ctx, attacker, target);
    }
    if (ability == ABILITY_POISON_PUPPETEER && mon->hp != 0 && (mon->status & STATUS_POISON_ALL) && !(mon->status2 & STATUS2_CONFUSION) && !ctx->later[target].puppet
        && !(ctx->moveStatusFlag & MOVE_STATUS_FAIL)) {
        ctx->later[target].puppet = TRUE;
        ctx->statChangeType = 3;
        ctx->battlerIdStatChange = target;
        ctx->battlerIdTemp = attacker;
        return BATTLE_SUBSCRIPT_CONFUSE;
    }
    return 0;
}

/* Who touched one behind these shields. */
static int Punish(BattleContext *ctx) {
    int attacker = ctx->battlerIdAttacker, target = ctx->battlerIdTarget;
    BattleMon *user;
    if (ctx->punished || !(ctx->moveStatusFlag & MOVE_STATUS_PROTECTED) || target == BATTLER_NONE || attacker == target || attacker >= BATTLER_MAX) {
        return 0;
    }
    ctx->punished = TRUE;
    user = &ctx->battleMons[attacker];
    if (user->hp == 0 || !Touches(ctx, attacker)) {
        return 0;
    }
    switch (ctx->moveNoProtect[target]) {
    case MOVE_SPIKY_SHIELD:
        if (GetBattlerAbility(ctx, attacker) != ABILITY_MAGIC_GUARD) {
            LaterHp(ctx, SAY_HURT, attacker, DamageDivide(user->maxHp * -1, 8));
        }
        break;
    case MOVE_KINGS_SHIELD:
        LaterStat(ctx, attacker, DOWN_1(STAT_ATK));
        break;
    case MOVE_OBSTRUCT:
        LaterStat(ctx, attacker, DOWN_2(STAT_DEF));
        break;
    case MOVE_SILK_TRAP:
        LaterStat(ctx, attacker, DOWN_1(STAT_SPEED));
        break;
    case MOVE_BANEFUL_BUNKER:
    case MOVE_BURNING_BULWARK: {
        int script = ctx->moveNoProtect[target] == MOVE_BANEFUL_BUNKER ? BATTLE_SUBSCRIPT_POISON : BATTLE_SUBSCRIPT_BURN;
        BOOL immune = script == BATTLE_SUBSCRIPT_BURN ? HasType(user, TYPE_FIRE) : HasType(user, TYPE_POISON) || HasType(user, TYPE_STEEL);
        if (user->status == 0 && !immune && !PcMoves_BlocksEffect(ctx, attacker, script)) {
            ctx->moveStatusFlag &= ~MOVE_STATUS_FAIL;
            Later(ctx, script, attacker, 0);
            ctx->pending[ctx->pendingCount - 1].statType = 2;
        }
        break;
    }
    }
    return 0;
}

/* Things that can happen to anyone, whenever scripts can run. */
static void Watch(BattleSystem *battleSystem, BattleContext *ctx) {
    for (int i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
        BattleMon *mon = &ctx->battleMons[i];
        int ability = PcAbility_Of(ctx, i), allies[2], n = BattleSystem_GetAllies(battleSystem, i, allies);
        if (mon->hp == 0) {
            continue;
        }
        if (ctx->later[i].cheeks) {
            ctx->later[i].cheeks = FALSE;
            if (ability == ABILITY_CHEEK_POUCH && mon->hp < (s32)mon->maxHp) {
                LaterHp(ctx, SAY_CHEEKS, i, DamageDivide(mon->maxHp, 3));
            }
        }
        for (int k = 0; k < n; k++) {
            BattleMon *ally = &ctx->battleMons[allies[k]];
            if ((ability == ABILITY_RECEIVER || ability == ABILITY_POWER_OF_ALCHEMY) && ally->hp == 0 && ally->species != 0 && !KeepsAbility(ally->ability)) {
                GiveAbility(ctx, i, ally->ability);
                LaterSay(ctx, SAY_COPIED, i);
                break;
            }
            if (ability == ABILITY_SYMBIOSIS && mon->item != 0 && ally->hp != 0 && ally->item == 0 && ally->moveEffectData.knockOffFlag && CanStealHeldItem(battleSystem, ctx, i)) {
                ally->item = mon->item;
                mon->item = 0;
                Say(ctx, SAY_SHARED, i);
                ctx->buffMsg.tag = TAG_NICKNAME_ITEM;
                ctx->buffMsg.param[1] = ally->item;
                Later(ctx, SUBSCRIPT_SAY, i, 0);
                BattleController_EmitBattleMonToPartyMonCopy(battleSystem, ctx, i);
                BattleController_EmitBattleMonToPartyMonCopy(battleSystem, ctx, allies[k]);
                break;
            }
        }
    }
}

int PcMore_Watch(BattleSystem *battleSystem, BattleContext *ctx) {
    ctx->poisonAnyone = 0;
    Punish(ctx);
    Watch(battleSystem, ctx);
    return Now(ctx, battleSystem);
}

int PcMore_TurnEndAbility(BattleSystem *battleSystem, BattleContext *ctx, int battlerId) {
    BattleMon *mon = &ctx->battleMons[battlerId];
    BOOL sun = (ctx->fieldCondition & FIELD_CONDITION_SUN_ALL) != 0;

    switch (PcAbility_Of(ctx, battlerId)) {
    case ABILITY_ZEN_MODE:
        return ChangeForm(battleSystem, ctx, battlerId, ZenForm(mon));
    case ABILITY_POWER_CONSTRUCT:
        return mon->species == SPECIES_ZYGARDE && mon->form != ZYGARDE_COMPLETE && mon->hp <= (s32)mon->maxHp / 2 ? ChangeForm(battleSystem, ctx, battlerId, ZYGARDE_COMPLETE) : 0;
    case ABILITY_MIMICRY:
        MimicTerrain(ctx, battlerId);
        break;
    case ABILITY_HARVEST:
        if (mon->item == 0 && ctx->later[battlerId].eaten != 0 && (sun || BattleSystem_Random(battleSystem) % 2 == 0)) {
            mon->item = ctx->later[battlerId].eaten;
            ctx->later[battlerId].eaten = 0;
            BattleController_EmitBattleMonToPartyMonCopy(battleSystem, ctx, battlerId);
            Say(ctx, SAY_HARVEST, battlerId);
            ctx->buffMsg.tag = TAG_NICKNAME_ITEM;
            ctx->buffMsg.param[1] = mon->item;
            return SUBSCRIPT_SAY;
        }
        break;
    case ABILITY_CUD_CHEW:
        if (ctx->later[battlerId].eaten != 0 && ctx->later[battlerId].cud != 0 && --ctx->later[battlerId].cud == 0) {
            int item = mon->item, effect, hp;
            mon->item = ctx->later[battlerId].eaten;
            ctx->later[battlerId].eaten = 0;
            effect = GetBattlerHeldItemEffect(ctx, battlerId);
            hp = GetHeldItemModifier(ctx, battlerId, 0);
            mon->item = item;
            if ((effect == HOLD_EFFECT_HP_RESTORE || effect == HOLD_EFFECT_HP_PCT_RESTORE) && mon->hp < (s32)mon->maxHp) {
                Say(ctx, SAY_AGAIN, battlerId);
                ctx->hpCalc = effect == HOLD_EFFECT_HP_RESTORE ? hp : DamageDivide(mon->maxHp * hp, 100);
                ctx->battlerIdTemp = battlerId;
                return SUBSCRIPT_SAY_HP;
            }
        }
        break;
    }
    return 0;
}

BOOL PcMore_TurnEnd(BattleSystem *battleSystem, BattleContext *ctx) {
    int n = BattleSystem_GetMaxBattlers(battleSystem);
    if (ctx->turnEndIndex != 0) {
        return FALSE;
    }
    ctx->ionDeluge = FALSE;
    ctx->sideGuard[0] = ctx->sideGuard[1] = 0;
    ctx->punished = FALSE;
    for (int i = 0; i < n; i++) {
        ctx->later[i].powder = ctx->later[i].electrified = FALSE;
        if (ctx->later[i].telekinesis) {
            ctx->later[i].telekinesis--;
        }
    }
    if (ctx->fairyLock && --ctx->fairyLock == 0) {
        for (int i = 0; i < n; i++) {
            if (ctx->battleMons[i].moveEffectData.battlerIdMeanLook == i) {
                ctx->battleMons[i].status2 &= ~STATUS2_MEAN_LOOK;
            }
        }
    }
    if ((ctx->wonderRoom && --ctx->wonderRoom == 0) | (ctx->magicRoom && --ctx->magicRoom == 0)) {
        LaterSay(ctx, SAY_ROOM_END, BATTLER_NONE);
        /* one that is there: PcMore_Pending leaves out what is about a fainted one */
        int there = 0;
        while (there < n - 1 && ctx->battleMons[there].hp == 0) {
            there++;
        }
        ctx->pending[ctx->pendingCount - 1].battlerTemp = there;
    }
    return FALSE;
}
