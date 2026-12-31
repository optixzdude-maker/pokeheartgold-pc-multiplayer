/*
 * mp_coop.c - see mp_coop.h.
 *
 * The battle type is TRAINER | DOUBLES | LINK | MULTI | FRONTIER, which the
 * game knows how to play: the owner's game runs the battle and the trainers,
 * both show it. That kind of battle gives nothing and leaves no trace, so
 * pc_mp_coop_battle_over and the reward task do what an ordinary trainer
 * battle does: HP, PP and status are kept, and on a victory each player gets
 * the prize money and the Exp. Points, with new levels, moves and evolutions.
 *
 * Before the battle each player chooses three Pokemon, or two when three
 * players fight (a triple battle): their place in the party is kept in sTeam.
 * The bag is in mp_coop_bag.c.
 *
 * An ordinary trainer beaten together counts as beaten in all their saves; for
 * gym leaders, rivals and others with a script of their own see mp_story.h.
 * When no player has a Pokemon left, all lose money and black out.
 */
#include "global.h"

#include "constants/battle.h"
#include "constants/maps.h"
#include "constants/sndseq.h"
#include "constants/species.h"
#include "constants/std_script.h"
#include "constants/trainers.h"

#include "battle/battle.h"
#include "battle/battle_setup.h"
#include "battle/battle_system.h"

#include "bag.h"
#include "battle_link_comm.h"
#include "blackout.h"
#include "encounter.h"
#include "evolution_scene.h"
#include "field_bgm.h"
#include "field_overworld_restore.h"
#include "field_overworld_transition.h"
#include "field_system.h"
#include "field_warp_tasks.h"
#include "frontier_field_support.h"
#include "game_clear.h"
#include "game_stats.h"
#include "item.h"
#include "launch_application.h"
#include "map_header.h"
#include "party.h"
#include "party_menu.h"
#include "player_data.h"
#include "pokedex.h"
#include "pokemon.h"
#include "pokemon_mood.h"
#include "pokemon_summary.h"
#include "pm_string.h"
#include "save_arrays.h"
#include "screen_fade.h"
#include "script.h"
#include "script_manager.h"
#include "script_pokemon_util.h"
#include "sound.h"
#include "sound_playback.h"
#include "sound_system.h"
#include "system.h"
#include "trainer_data.h"
#include "use_item_on_mon.h"

#include "mp_client.h"
#include "mp_coop.h"
#include "mp_dialog.h"
#include "mp_link.h"
#include "mp_story.h"
#include "platform_pc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COOP_BATTLE_TYPE \
    (BATTLE_TYPE_TRAINER | BATTLE_TYPE_DOUBLES | BATTLE_TYPE_LINK | BATTLE_TYPE_MULTI | BATTLE_TYPE_FRONTIER)

/* battle_command.c */
u32  CalcPrizeMoney(BattleSystem *battleSystem, BattleContext *ctx, int trainerIndex);
void BattleScript_CalcEffortValues(Party *party, int partySlot, u32 species, u32 form);

/* What the friends' games must know of the battle (both are little endian). */
typedef struct {
    u16 trainer1, trainer2;       /* trainer2 0 or = trainer1: one trainer */
    u16 mapSection, mapNumber;
    u8  battleBg, terrain, timeOfDay, weather;
    u8  ordinary;                 /* counts as beaten in all saves */
    u8  harmless;                 /* losing is part of the story: no blackout */
    StoryPoint story;
} CoopInfo;
_Static_assert(sizeof(CoopInfo) <= MP_MAX_EXTRA, "sent with the invitation");

#define MAX_PLAYERS 3

static CoopInfo sInfo;
static BOOL sCoop;                /* from the setup to the end of the battle */
static int sPlayers;              /* in the battle: 2, or 3 in a triple battle */
static BOOL sAlone;               /* the owner fights alone: no offer */
static u8 sTeam[PARTY_SIZE];      /* place in the party + 1, in the order chosen */
static BOOL sChoosing;

/* What the battle brought. */
static struct {
    u32 money, lost;
    u32 exp[PARTY_SIZE];
    u8  fought;                   /* bit per slot */
    u8  revived;                  /* 1 + the slot that got 1 HP back */
} sGain;

/* -------------------------------------------------------------- the battle */

BOOL pc_mp_coop_battle(void) {
    return sCoop;
}

BOOL pc_mp_coop_one_trainer(void) {
    return sCoop && (sInfo.trainer2 == 0 || sInfo.trainer2 == sInfo.trainer1);
}

BOOL pc_mp_coop_triple(void) {
    return sCoop && sPlayers == 3;
}

BOOL pc_mp_coop_harmless(void) {
    return sInfo.harmless;
}

void pc_mp_coop_trainer_message(int trainerId, int battlerId, BOOL won, String *out) {
    int id = TRMSG_WIN;
    if (!won) {
        id = sInfo.trainer1 != sInfo.trainer2 ? TRMSG_LOSE : battlerId == BATTLER_ENEMY ? TRMSG_DBL_LOSE_1 : TRMSG_DBL_LOSE_2;
    }
    String_SetEmpty(out);
    if (TrainerMessageWithIdPairExists(trainerId, id, HEAP_ID_BATTLE)) {
        GetTrainerMessageByIdPair(trainerId, id, out, HEAP_ID_BATTLE);
    }
}

static BattleSetup *NewSetup(FieldSystem *fieldSystem) {
    sPlayers = mp_link_count();
    BattleSetup *setup = BattleSetup_New(HEAP_ID_FIELD2, COOP_BATTLE_TYPE);
    BattleSetup_InitForLinkBattle(setup, fieldSystem, sTeam);
    setup->battleBg = sInfo.battleBg;
    setup->terrain = sInfo.terrain;
    setup->timeOfDay = sInfo.timeOfDay;
    setup->weatherType = sInfo.weather;
    setup->mapSection = sInfo.mapSection;
    setup->mapNumber = sInfo.mapNumber;
    setup->trainerId[BATTLER_ENEMY] = sInfo.trainer1;
    setup->trainerId[BATTLER_ENEMY2] = pc_mp_coop_one_trainer() ? sInfo.trainer1 : sInfo.trainer2;
    if (pc_mp_coop_triple()) {
        setup->trainerId[BATTLER_ENEMY3] = sInfo.trainer1;
    }
    EnemyTrainerSet_Init(setup, fieldSystem->saveData, HEAP_ID_FIELD2);
    setup->battleType = COOP_BATTLE_TYPE;   /* one trainer on two places: one team, see BattleSystem_InitFromSetup */
    BattleLink_SendSetup(setup);            /* it is there when the way into the battle has been shown */
    return setup;
}

/* The last place of the enemies' side with a team of its own. */
static int LastEnemy(void) {
    return pc_mp_coop_one_trainer() ? BATTLER_ENEMY : BATTLER_ENEMY2;
}

static BOOL IsFighter(Pokemon *mon) {
    return GetMonData(mon, MON_DATA_SPECIES, NULL) != SPECIES_NONE && !GetMonData(mon, MON_DATA_IS_EGG, NULL);
}

/* As STATE_GET_EXP_START in battle_command.c. */
static u32 ExpFor(Pokemon *mon, u32 yield, PlayerProfile *profile) {
    if (GetItemAttr(GetMonData(mon, MON_DATA_HELD_ITEM, NULL), ITEM_VAR_HOLD_EFFECT, HEAP_ID_BATTLE) == HOLD_EFFECT_EXP_UP) {
        yield = yield * 150 / 100;
    }
    yield = yield * 150 / 100;   /* a trainer's */
    if (GetMonData(mon, MON_DATA_OT_ID, NULL) != PlayerProfile_GetTrainerID(profile)) {
        yield = yield * (GetMonData(mon, MON_DATA_LANGUAGE, NULL) != gGameLanguage ? 170 : 150) / 100;
    }
    return yield;
}

static void GainExp(Party *party, PlayerProfile *profile, Pokemon *enemy) {
    u32 species = GetMonData(enemy, MON_DATA_SPECIES, NULL);
    u32 yield = GetMonBaseStat(species, BASE_EXP_YIELD) * GetMonData(enemy, MON_DATA_LEVEL, NULL) / 7;
    int fighters = 0, sharers = 0;
    for (int i = 0; i < Party_GetCount(party); i++) {
        Pokemon *mon = Party_GetMonByIndex(party, i);
        if (IsFighter(mon) && GetMonData(mon, MON_DATA_HP, NULL) != 0) {
            fighters += sGain.fought >> i & 1;
            sharers += GetItemAttr(GetMonData(mon, MON_DATA_HELD_ITEM, NULL), ITEM_VAR_HOLD_EFFECT, HEAP_ID_BATTLE) == HOLD_EFFECT_EXP_SHARE;
        }
    }
    for (int i = 0; i < Party_GetCount(party); i++) {
        Pokemon *mon = Party_GetMonByIndex(party, i);
        BOOL fought = sGain.fought >> i & 1;
        u32 share = 0;
        if (!IsFighter(mon) || GetMonData(mon, MON_DATA_HP, NULL) == 0 || GetMonData(mon, MON_DATA_LEVEL, NULL) >= 100) {
            continue;
        }
        if (pc_exp_all()) {
            share = fought ? yield : yield / 2;
        } else {
            if (fought) {
                share = (sharers > 0 ? yield / 2 : yield) / fighters;
            }
            if (GetItemAttr(GetMonData(mon, MON_DATA_HELD_ITEM, NULL), ITEM_VAR_HOLD_EFFECT, HEAP_ID_BATTLE) == HOLD_EFFECT_EXP_SHARE) {
                share += yield / 2 / sharers;
            } else if (!fought) {
                continue;
            }
        }
        sGain.exp[i] += ExpFor(mon, share > 0 ? share : 1, profile);
        BattleScript_CalcEffortValues(party, i, species, GetMonData(enemy, MON_DATA_FORM, NULL));
    }
}

/* As BtlCmd_PayPrizeMoney; each player gets all of it. */
static u32 Prize(BattleSystem *battleSystem, Party *party) {
    u32 prize;
    battleSystem->ctx->prizeMoneyValue = 1;
    for (int i = 0; i < Party_GetCount(party); i++) {
        if (sGain.fought >> i & 1
            && GetItemAttr(GetMonData(Party_GetMonByIndex(party, i), MON_DATA_HELD_ITEM, NULL), ITEM_VAR_HOLD_EFFECT, HEAP_ID_BATTLE) == HOLD_EFFECT_MONEY_UP) {
            battleSystem->ctx->prizeMoneyValue = 2;
        }
    }
    prize = CalcPrizeMoney(battleSystem, battleSystem->ctx, BATTLER_ENEMY);   /* doubled: DOUBLES */
    if (!pc_mp_coop_one_trainer()) {
        prize = prize / 2 + CalcPrizeMoney(battleSystem, battleSystem->ctx, BATTLER_ENEMY2) / 2;
    } else if (sInfo.trainer2 == 0) {
        prize /= 2;
    }
    return prize;
}

/* Where a Pokemon of our team is in the party. */
static int PartySlot(int i) {
    return sTeam[i] - 1;
}

/* Battle_BattleExit, while the battle's data and heap still exist. */
void pc_mp_coop_battle_over(BattleSystem *battleSystem) {
    SaveData *saveData = SaveData_Get();
    Party *party = SaveArray_Party_Get(saveData);
    PlayerProfile *profile = Save_PlayerData_GetProfile(saveData);
    int me = mp_link_aid() * 2;   /* our place: battler 0, 2 or 4 */
    int outcome = battleSystem->battleOutcomeFlag & 0x3F;

    memset(&sGain, 0, sizeof sGain);
    if (outcome == BATTLE_OUTCOME_NONE) {
        return;                   /* somebody left: it never happened */
    }
    for (int i = 0; i < Party_GetCount(battleSystem->trainerParty[me]); i++) {
        static const int sKept[] = { MON_DATA_HP, MON_DATA_STATUS };
        Pokemon *from = Party_GetMonByIndex(battleSystem->trainerParty[me], i), *to = Party_GetMonByIndex(party, PartySlot(i));
        sGain.fought |= (battleSystem->monsBattled[me] >> i & 1) << PartySlot(i);
        for (int k = 0; k < NELEMS(sKept); k++) {
            u32 value = GetMonData(from, sKept[k], NULL);
            SetMonData(to, sKept[k], &value);
        }
        for (int k = 0; k < MAX_MON_MOVES; k++) {
            u8 pp = GetMonData(from, MON_DATA_MOVE1_PP + k, NULL);
            if (GetMonData(from, MON_DATA_MOVE1 + k, NULL) == GetMonData(to, MON_DATA_MOVE1 + k, NULL)) {
                SetMonData(to, MON_DATA_MOVE1_PP + k, &pp);
            }
        }
    }
    Save_Bag_Copy(battleSystem->bag, Save_Bag_Get(saveData));
    for (int side = BATTLER_ENEMY; side <= LastEnemy(); side += 2) {
        u8 seen = 0;
        for (int place = side; place < battleSystem->maxBattlers; place += 2) {   /* all with this team */
            seen |= battleSystem->trainerParty[place] == battleSystem->trainerParty[side] ? battleSystem->monsBattled[place] : 0;
        }
        for (int i = 0; i < Party_GetCount(battleSystem->trainerParty[side]); i++) {
            if (seen >> i & 1) {
                Pokedex_SetMonSeenFlag(Save_Pokedex_Get(saveData), Party_GetMonByIndex(battleSystem->trainerParty[side], i));
            }
        }
    }
    if (outcome == BATTLE_OUTCOME_WIN) {
        sGain.money = Prize(battleSystem, party);
        for (int side = BATTLER_ENEMY; side <= LastEnemy(); side += 2) {
            for (int i = 0; i < Party_GetCount(battleSystem->trainerParty[side]); i++) {
                GainExp(party, profile, Party_GetMonByIndex(battleSystem->trainerParty[side], i));
            }
        }
        PlayerProfile_AddMoney(profile, sGain.money);
        /* The friend finished it. The overworld needs somebody who can walk
         * behind the player: without one the game stops with "A communication
         * error has occurred", so this is done before it comes back. */
        for (int i = 0; i < Party_GetCount(party) && CountAlivePokemon(party) == 0; i++) {
            Pokemon *mon = Party_GetMonByIndex(party, i);
            if (IsFighter(mon)) {
                u32 value = 1;
                SetMonData(mon, MON_DATA_HP, &value);
                value = 0;
                SetMonData(mon, MON_DATA_STATUS, &value);
                sGain.revived = i + 1;
            }
        }
    } else if (!sInfo.harmless) {
        sGain.lost = CalcMoneyLoss(party, profile);
        PlayerProfile_SubMoney(profile, sGain.lost);
        pc_log("mp: battle together lost, and $%u", (unsigned)sGain.lost);
    }
    pc_log("mp: battle together over, outcome %d, money %u, exp %u %u %u %u %u %u, fought %02X", outcome, sGain.money,
        sGain.exp[0], sGain.exp[1], sGain.exp[2], sGain.exp[3], sGain.exp[4], sGain.exp[5], sGain.fought);
}

String *pc_mp_coop_loss_text(enum HeapID heapID) {
    char text[60];
    if (sGain.lost == 0) {
        return NULL;
    }
    snprintf(text, sizeof text, "You lost $%u.", (unsigned)sGain.lost);
    sGain.lost = 0;
    return Dialog_NewString(text, heapID);
}

/* ---------------------------------------------------------------- the team */

typedef struct {
    int step, count;
    PartyMenuArgs *menu;
} Prepare;

/* Six Pokemon in all; three each in a 2-on-2 battle too. */
static int TeamSize(void) {
    return mp_link_count() == MAX_PLAYERS ? 2 : 3;
}

enum {
    P_START, P_ASKED, P_MENU, P_CHOSEN, P_FADE, P_READY, P_WAIT,
};

BOOL pc_mp_coop_choosing(void) {
    return sChoosing;
}

static BOOL Task_Prepare(TaskManager *taskManager) {
    FieldSystem *fieldSystem = TaskManager_GetFieldSystem(taskManager);
    Prepare *p = TaskManager_GetEnvironment(taskManager);
    Party *party = SaveArray_Party_Get(fieldSystem->saveData);

    switch (p->step) {
    case P_START:
        memset(sTeam, 0, sizeof sTeam);
        for (int i = 0; i < Party_GetCount(party); i++) {
            Pokemon *mon = Party_GetMonByIndex(party, i);
            if (IsFighter(mon) && GetMonData(mon, MON_DATA_HP, NULL) != 0 && p->count++ == 0) {
                sTeam[0] = i + 1;
            }
        }
        if (p->count <= 1) {
            p->step = P_READY;     /* nothing to choose */
            break;
        }
        p->count = p->count < TeamSize() ? p->count : TeamSize();
        if (getenv("PHG_TEST_TEAM") != NULL) {   /* for tests: "214", or its first digits */
            for (int i = 0; i < p->count; i++) {
                sTeam[i] = getenv("PHG_TEST_TEAM")[i] - '0';
            }
            p->step = P_READY;
            break;
        }
        Dialog_Say(fieldSystem, "Choose %d Pok" DIALOG_E_ACUTE "mon for this battle.", p->count);
        p->step = P_ASKED;
        break;
    case P_ASKED:
        if (Dialog_Printed() && Dialog_Pressed(PAD_BUTTON_A | PAD_BUTTON_B)) {
            Dialog_Close(fieldSystem);
            sChoosing = TRUE;
            CallTask_LeaveOverworld(taskManager);
            p->step = P_MENU;
        }
        break;
    case P_MENU:
        p->menu = NULL;
        TaskManager_CallFrontierPartySelect(taskManager, (void **)&p->menu, PARTY_MENU_CONTEXT_UNION_ROOM_BATTLE_SELECT, 0,
            p->count, p->count, MAX_LEVEL, 0);
        p->step = P_CHOSEN;
        break;
    case P_CHOSEN: {
        BOOL chosen = p->menu->partySlot == 6;
        memset(sTeam, 0, sizeof sTeam);
        memcpy(sTeam, p->menu->selectedOrder, p->count);
        Heap_Free(p->menu);
        if (!chosen && !pc_mp_link_lost()) {
            p->step = P_MENU;      /* the friend is waiting */
            break;
        }
        sChoosing = FALSE;
        CallTask_RestoreOverworld(taskManager);
        p->step = P_FADE;
        break;
    }
    case P_FADE:
        CallTask_FadeFromBlack(taskManager);
        p->step = P_READY;
        break;
    case P_READY:
        pc_log("mp: team %d %d %d", sTeam[0], sTeam[1], sTeam[2]);
        mp_link_ready();
        if (!mp_link_all_ready()) {
            Dialog_Say(fieldSystem, mp_link_count() > 2 ? "Waiting for the other players\nto choose..." : "Waiting for the other player\nto choose...");
        }
        p->step = P_WAIT;
        break;
    case P_WAIT:
        if (mp_link_all_ready() || pc_mp_link_lost()) {
            Heap_Free(p);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

u8 *mp_coop_team(void) {
    return sTeam;
}

void mp_coop_prepare(TaskManager *taskManager) {
    Prepare *p = Heap_AllocAtEnd(HEAP_ID_FIELD2, sizeof *p);
    memset(p, 0, sizeof *p);
    TaskManager_Call(taskManager, Task_Prepare, p);
}

/* -------------------------------------------------------------- the reward */

enum {
    R_START, R_NEXT_MON, R_TOLD, R_LEVEL, R_LEARN, R_LEARNED, R_FULL, R_FULL_YESNO,
    R_FORGET, R_FORGET_APP, R_FORGET_FADE, R_FORGOTTEN,
    R_EVOLVE, R_EVOLVING, R_EVOLVED_FADE, R_REVIVED, R_FRIEND, R_BADGE, R_ITEM, R_STORY, R_TOLD_STORY,
    R_HALL, R_HALL_FADED, R_HALL_ARRIVED, R_CREDITS, R_CREDITS_FADED, R_END,
};

typedef struct {
    int step;
    BOOL friend;                  /* we joined somebody else's battle */
    int slot;                     /* the Pokemon being rewarded */
    BOOL toldRest;
    u8 rewarded, leveled;         /* bit per slot */
    int learnIndex;
    u16 move;
    BOOL left;                    /* the overworld was left for evolutions */
    PokemonSummaryArgs *summary;
    EvolutionTaskData *evolution;
    StoryResult story;
    int itemsTold, after;
} Reward;

static void InsertNames(Pokemon *mon, u16 move) {
    u16 name[POKEMON_NAME_LENGTH + 1];
    GetMonData(mon, MON_DATA_NICKNAME, name);
    Dialog_SetInsert(0, name);
    if (move != MOVE_NONE) {
        String *string = GetMoveName(move, HEAP_ID_FIELD1);
        Dialog_SetInsert(1, String_cstr(string));
        String_Delete(string);
    }
}

static BOOL sFanfare;

static BOOL Confirmed(void) {
    if (sFanfare) {
        sFanfare = IsFanfarePlaying();   /* must be asked every frame: it counts */
    }
    return !sFanfare && Dialog_Printed() && Dialog_Pressed(PAD_BUTTON_A | PAD_BUTTON_B);
}

/* First the Pokemon that fought, then the rest; -1 when all are done. */
static int NextRewarded(const Reward *r) {
    for (int fought = 1; fought >= 0; fought--) {
        for (int i = 0; i < PARTY_SIZE; i++) {
            if (sGain.exp[i] != 0 && !(r->rewarded >> i & 1) && (sGain.fought >> i & 1) == fought) {
                return i;
            }
        }
    }
    return -1;
}

/* A message; once confirmed, step `after` follows. */
#define Tell(fieldSystem, r, next, ...) \
    do { \
        Dialog_Say(fieldSystem, __VA_ARGS__); \
        (r)->after = (next); \
        (r)->step = R_TOLD_STORY; \
    } while (0)

static BOOL Task_Reward(TaskManager *taskManager) {
    FieldSystem *fieldSystem = TaskManager_GetFieldSystem(taskManager);
    Reward *r = TaskManager_GetEnvironment(taskManager);
    SaveData *saveData = fieldSystem->saveData;
    Party *party = SaveArray_Party_Get(saveData);
    Pokemon *mon = Party_GetMonByIndex(party, r->slot);
    int choice;

    switch (r->step) {
    case R_START:
        Dialog_Say(fieldSystem, "You got $%u for winning!", (unsigned)sGain.money);
        r->step = R_TOLD;
        break;
    case R_NEXT_MON:
        r->slot = NextRewarded(r);
        if (r->slot < 0) {
            r->slot = 0;
            r->step = R_EVOLVE;
            break;
        }
        r->rewarded |= 1 << r->slot;
        mon = Party_GetMonByIndex(party, r->slot);
        {
            u32 exp = GetMonData(mon, MON_DATA_EXPERIENCE, NULL) + sGain.exp[r->slot];   /* Pokemon_TryLevelUp stops at 100 */
            SetMonData(mon, MON_DATA_EXPERIENCE, &exp);
        }
        InsertNames(mon, MOVE_NONE);
        if (sGain.fought >> r->slot & 1 || !pc_exp_all()) {
            Dialog_Say(fieldSystem, DIALOG_INSERT_0 " gained\n%u Exp. Points!", (unsigned)sGain.exp[r->slot]);
            r->step = R_TOLD;
        } else if (!r->toldRest) {
            r->toldRest = TRUE;
            Dialog_Say(fieldSystem, "The rest of your team gained\nExp. Points too!");
            r->step = R_TOLD;
        } else {
            r->step = R_LEVEL;
        }
        break;
    case R_TOLD:
        if (Confirmed()) {
            r->step = r->rewarded == 0 ? R_NEXT_MON : R_LEVEL;
        }
        break;
    case R_LEVEL:
        if (!Pokemon_TryLevelUp(mon)) {
            r->step = R_NEXT_MON;
            break;
        }
        MonApplyFriendshipMod(mon, MON_MOOD_MODIFIER_LEVEL_UP_IN_BATTLE, MapHeader_GetMapSec(fieldSystem->location->mapId));
        ApplyMonMoodModifier(mon, 0);
        CalcMonStats(mon);
        r->leveled |= 1 << r->slot;
        r->learnIndex = 0;
        InsertNames(mon, MOVE_NONE);
        PlayFanfare(SEQ_ME_LVUP);
        sFanfare = TRUE;
        Dialog_Say(fieldSystem, DIALOG_INSERT_0 " grew to\nLv. %u!", (unsigned)GetMonData(mon, MON_DATA_LEVEL, NULL));
        r->step = R_LEARNED;
        break;
    case R_LEARNED:
        if (Confirmed()) {
            r->step = R_LEARN;
        }
        break;
    case R_LEARN: {
        u32 result = MonTryLearnMoveOnLevelUp(mon, &r->learnIndex, &r->move);
        if (result == 0) {
            r->step = R_LEVEL;
        } else if (result == MOVE_APPEND_FULL) {
            InsertNames(mon, r->move);
            Dialog_Say(fieldSystem, DIALOG_INSERT_0 " wants to learn " DIALOG_INSERT_1 ".\nForget another move for it?");
            r->step = R_FULL;
        } else if (result != MOVE_APPEND_KNOWN) {
            InsertNames(mon, r->move);
            Dialog_Say(fieldSystem, DIALOG_INSERT_0 " learned\n" DIALOG_INSERT_1 "!");
            r->step = R_LEARNED;
        }
        break;
    }
    case R_FULL:
        if (Dialog_Printed()) {
            Dialog_OpenYesNo(fieldSystem);
            r->step = R_FULL_YESNO;
        }
        break;
    case R_FULL_YESNO:
        choice = Dialog_MenuChoice();
        if (choice == 1) {
            Dialog_Close(fieldSystem);
            CallTask_LeaveOverworld(taskManager);
            r->step = R_FORGET;
        } else if (choice != LIST_NOTHING_CHOSEN) {
            Dialog_Say(fieldSystem, DIALOG_INSERT_0 " did not learn\n" DIALOG_INSERT_1 ".");
            r->step = R_LEARNED;
        }
        break;
    case R_FORGET:
        r->summary = LearnForgetMove_LaunchApp(HEAP_ID_FIELD3, fieldSystem, r->slot, r->move);
        r->step = R_FORGET_APP;
        break;
    case R_FORGET_APP:
        if (!FieldSystem_ApplicationIsRunning(fieldSystem)) {
            int moveSlot = MoveSelectionResult_GetMoveSlot((MoveSelectionResult *)r->summary);
            Heap_Free(r->summary);
            if (moveSlot < MAX_MON_MOVES) {
                PartyMonSetMoveInSlot(party, r->slot, moveSlot, r->move);
                r->move = MOVE_NONE;   /* learned */
            }
            CallTask_RestoreOverworld(taskManager);
            r->step = R_FORGET_FADE;
        }
        break;
    case R_FORGET_FADE:
        CallTask_FadeFromBlack(taskManager);
        r->step = R_FORGOTTEN;
        break;
    case R_FORGOTTEN:
        Dialog_Say(fieldSystem, r->move == MOVE_NONE ? "%sforgot a move and learned\n%s!" : "%sdid not learn\n%s.",
            DIALOG_INSERT_0 " ", DIALOG_INSERT_1);
        r->step = R_LEARNED;
        break;

    case R_EVOLVE:
        for (r->slot = 0; r->slot < PARTY_SIZE && !(r->leveled >> r->slot & 1); r->slot++) {
        }
        if (r->slot == PARTY_SIZE) {
            r->slot = 0;
            if (r->left) {
                StopBGM(SEQ_GS_SHINKA, 0);   /* the evolution's goes on by itself */
                Sound_SetScene(SOUND_SCENE_NONE);
                FieldBGM_PlayEffectiveForMapHeader(fieldSystem, fieldSystem->location->mapId);
                CallTask_RestoreOverworld(taskManager);
                r->step = R_EVOLVED_FADE;
            } else {
                r->step = R_REVIVED;
            }
        } else {
            int method;
            mon = Party_GetMonByIndex(party, r->slot);
            u16 species = GetMonEvolution(party, mon, EVOCTX_LEVELUP, MapHeader_GetMapEvolutionMethod(fieldSystem->location->mapId), &method);
            if (species == SPECIES_NONE) {
                r->leveled &= ~(1 << r->slot);
            } else if (!r->left) {
                r->left = TRUE;
                Dialog_Close(fieldSystem);
                Sound_Stop();   /* the map's */
                CallTask_LeaveOverworld(taskManager);
            } else {
                r->leveled &= ~(1 << r->slot);
                Heap_Create(HEAP_ID_3, HEAP_ID_EVOLUTION, 0x30000);
                r->evolution = EvolutionScene_New(party, mon, species, Save_PlayerData_GetOptionsAddr(saveData),
                    PokemonSummary_GetDefaultUnk2C(saveData), Save_Pokedex_Get(saveData), Save_Bag_Get(saveData),
                    Save_GameStats_Get(saveData), method, 3, HEAP_ID_EVOLUTION);
                r->step = R_EVOLVING;
            }
        }
        break;
    case R_EVOLVING:
        if (EvolutionScene_IsDone(r->evolution)) {
            EvolutionScene_Delete(r->evolution);
            Heap_Destroy(HEAP_ID_EVOLUTION);
            r->step = R_EVOLVE;
        }
        break;
    case R_EVOLVED_FADE:
        CallTask_FadeFromBlack(taskManager);
        r->step = R_REVIVED;
        break;

    case R_REVIVED:
        r->step = R_FRIEND;
        if (sGain.revived != 0) {
            InsertNames(Party_GetMonByIndex(party, sGain.revived - 1), MOVE_NONE);
            Tell(fieldSystem, r, R_FRIEND, DIALOG_INSERT_0 " got back up\nwith 1 HP.");
        }
        break;
    case R_FRIEND:
        r->step = R_END;
        if (r->friend && sInfo.ordinary) {
            if (!TrainerFlagCheck(saveData, sInfo.trainer1)) {
                TrainerFlagSet(saveData, sInfo.trainer1);
                if (!(sInfo.trainer2 == 0 || sInfo.trainer2 == sInfo.trainer1)) {
                    TrainerFlagSet(saveData, sInfo.trainer2);
                }
                Tell(fieldSystem, r, R_END, "This trainer now counts as beaten\nin your game too.");
            }
        } else if (r->friend) {
            mp_story_follow(fieldSystem, &sInfo.story, sInfo.mapNumber == fieldSystem->location->mapId, &r->story);
            r->step = R_BADGE;
        }
        break;
    case R_BADGE:
        r->step = R_ITEM;
        if (r->story.badge >= 0) {
            PlayFanfare(SEQ_ME_BADGE);
            sFanfare = TRUE;
            Tell(fieldSystem, r, R_ITEM, "You received the\n%s BADGE!", mp_story_badge_name(r->story.badge));
        }
        break;
    case R_ITEM:
        if (r->itemsTold < r->story.itemCount) {
            String *name = String_New(40, HEAP_ID_FIELD1);
            GetItemNameIntoString(name, r->story.item[r->itemsTold], HEAP_ID_FIELD1);
            Dialog_SetInsert(0, String_cstr(name));
            String_Delete(name);
            PlayFanfare(SEQ_ME_ITEM);
            sFanfare = TRUE;
            Tell(fieldSystem, r, R_ITEM, "You received " DIALOG_INSERT_0 "\n(x%d)!", r->story.quantity[r->itemsTold]);
            r->itemsTold++;
        } else {
            r->step = R_STORY;
        }
        break;
    case R_STORY:
        r->step = R_END;
        if (r->story.outcome == STORY_GOES_ON) {
            Tell(fieldSystem, r, R_END, "This battle now counts as won\nin your game too.");
        } else if (r->story.outcome == STORY_ELSEWHERE) {
            Tell(fieldSystem, r, R_END, "Your own story is at another point:\nthis battle does not change it.");
        } else if (r->story.outcome == STORY_NOT_AT_LEAGUE) {
            Tell(fieldSystem, r, R_END, "This only counts if you are at the\nPok" DIALOG_E_ACUTE "mon League too.");
        } else if (r->story.outcome == STORY_ELITE_FOUR_LEFT) {
            Tell(fieldSystem, r, R_END, "You must beat all of the Elite Four\nbefore this counts for you.");
        } else if (r->story.outcome == STORY_CHAMPION) {
            Tell(fieldSystem, r, R_HALL, "You beat the Champion too!\nOn to the Hall of Fame!");
        } else if (r->story.outcome == STORY_NOT_READY_FOR_RED) {
            Tell(fieldSystem, r, R_END, "RED only counts for a Champion\nwith all 16 BADGES.");
        } else if (r->story.outcome == STORY_RED_AWAY) {
            Tell(fieldSystem, r, R_END, "You have beaten RED before. Win at\nthe League again to face him anew.");
        } else if (r->story.outcome == STORY_RED) {
            Tell(fieldSystem, r, R_CREDITS, "You beat RED too!");
        }
        break;
    /* As the end of the script in the Champion's room; the script of the Hall
     * of Fame starts by itself: the team is recorded, the game saved. */
    case R_HALL:
        Dialog_Close(fieldSystem);
        BeginNormalPaletteFade(FADE_BOTH_SCREENS, FADE_TYPE_BRIGHTNESS_OUT, FADE_TYPE_BRIGHTNESS_OUT, RGB_BLACK, 6, 1, HEAP_ID_FIELD1);
        r->step = R_HALL_FADED;
        break;
    case R_HALL_FADED:
        if (IsPaletteFadeFinished()) {
            CallTask_ScriptWarp(taskManager, MAP_POKEMON_LEAGUE_HALL_OF_FAME, -1, 6, 22, DIR_NORTH);
            r->step = R_HALL_ARRIVED;
        }
        break;
    case R_HALL_ARRIVED:
        CallTask_FadeFromBlack(taskManager);
        r->step = R_END;
        break;
    /* As the end of Red's script: saved, then the credits and the title screen. */
    case R_CREDITS:
        Dialog_Close(fieldSystem);
        BeginNormalPaletteFade(FADE_BOTH_SCREENS, FADE_TYPE_BRIGHTNESS_OUT, FADE_TYPE_BRIGHTNESS_OUT, RGB_BLACK, 6, 1, HEAP_ID_FIELD1);
        r->step = R_CREDITS_FADED;
        break;
    case R_CREDITS_FADED:
        if (IsPaletteFadeFinished()) {
            CallTask_GameClear(taskManager, TRUE);   /* does not come back */
            r->step = R_END;
        }
        break;
    case R_TOLD_STORY:
        if (Confirmed()) {
            r->step = r->after;
        }
        break;
    case R_END:
        Dialog_Close(fieldSystem);
        Heap_Free(r);
        return TRUE;
    }
    return FALSE;
}

static void CallTask_Reward(TaskManager *taskManager, BOOL friend) {
    Reward *r = Heap_AllocAtEnd(HEAP_ID_FIELD2, sizeof *r);
    memset(r, 0, sizeof *r);
    r->friend = friend;
    TaskManager_Call(taskManager, Task_Reward, r);
}

/* --------------------------------------------------------------- the friend */

typedef struct {
    int step;
    u32 winFlag;
} Join;

static BOOL Task_Join(TaskManager *taskManager) {
    FieldSystem *fieldSystem = TaskManager_GetFieldSystem(taskManager);
    Join *j = TaskManager_GetEnvironment(taskManager);
    int size;

    switch (j->step++) {
    case 0: {
        const void *extra = mp_link_extra(&size);
        memset(&sInfo, 0, sizeof sInfo);
        memcpy(&sInfo, extra, size < (int)sizeof sInfo ? size : (int)sizeof sInfo);
        sCoop = TRUE;
        pc_CallTask_CoopEncounter(taskManager, NewSetup(fieldSystem), &j->winFlag);
        break;
    }
    case 1:
        sCoop = FALSE;
        mp_link_disconnect(taskManager);
        break;
    case 2:
        if (j->winFlag == BATTLE_OUTCOME_WIN) {
            CallTask_Reward(taskManager, TRUE);
        } else if (j->winFlag == BATTLE_OUTCOME_NONE) {
            Dialog_Say(fieldSystem, "The connection was lost.");
        } else if (!sInfo.harmless) {
            CallTask_Blackout(taskManager);
        }
        break;
    case 3:
        if (Dialog_Printed() && !Dialog_Pressed(PAD_BUTTON_A | PAD_BUTTON_B) && j->winFlag == BATTLE_OUTCOME_NONE) {
            j->step--;
            break;
        } else if (!Dialog_Printed()) {
            j->step--;
            break;
        }
        Dialog_Close(fieldSystem);
        Heap_Free(j);
        return TRUE;
    }
    return FALSE;
}

void mp_coop_join(TaskManager *taskManager) {
    Join *j = Heap_AllocAtEnd(HEAP_ID_FIELD2, sizeof *j);
    memset(j, 0, sizeof *j);
    TaskManager_Call(taskManager, Task_Join, j);
}

/* ------------------------------------------------------- the same trainer */

/* The scripts of ordinary trainers: 3000 + trainer, 5000 + for their partners. */
static BOOL IsTrainerScript(u16 script) {
    return script >= _std_npc_trainer && script < _std_npc_trainer_2 + (_std_npc_trainer_2 - _std_npc_trainer);
}

enum {
    T_NONE,
    T_OPEN,                       /* spotted, talking, or asked: can be joined */
    T_CLOSED,                     /* decided, or in the battle, until the script ends */
};

typedef struct {
    u16 trainer1, trainer2;       /* trainer2 may be 0 */
    u8  phase, pad;
} Facing;

static Facing sMine, sTheirs[MP_CLIENT_PLAYERS];

/* Every trainer of b is in a. */
static BOOL Covers(const Facing *a, const Facing *b) {
    return (b->trainer1 == a->trainer1 || b->trainer1 == a->trainer2)
        && (b->trainer2 == 0 || b->trainer2 == a->trainer1 || b->trainer2 == a->trainer2);
}

static void Face(u32 trainer1, u32 trainer2, int phase) {
    Facing now = { .trainer1 = trainer1, .trainer2 = trainer2, .phase = phase };
    if (memcmp(&now, &sMine, sizeof now) != 0) {
        sMine = now;
        pc_log("mp: in front of trainer %u+%u, phase %d", (unsigned)trainer1, (unsigned)trainer2, phase);
        mp_link_tell_trainer(&sMine, sizeof sMine);
    }
}

static void FaceClosed(void) {
    if (sMine.phase != T_NONE) {
        Face(sMine.trainer1, sMine.trainer2, T_CLOSED);
    }
}

void mp_coop_hear(int player, const void *data, int size) {
    if (size == sizeof(Facing)) {
        memcpy(&sTheirs[player], data, size);
    }
}

void mp_coop_forget(int player) {
    memset(&sTheirs[player], 0, sizeof sTheirs[player]);
}

/* The players in front of our trainer who are in this phase: bit per id. The
 * trainers of one of the two must all be in the other's battle. */
static u8 AtOurTrainer(int phase) {
    u8 players = 0;
    for (int i = 0; i < MP_CLIENT_PLAYERS; i++) {
        if ((mp_link_online() >> i & 1) && sTheirs[i].phase == phase && (Covers(&sTheirs[i], &sMine) || Covers(&sMine, &sTheirs[i]))) {
            players |= 1 << i;
        }
    }
    return players;
}

/* The trainers of a player's invitation. */
static BOOL InvitedTo(const void *extra, int size, Facing *out) {
    CoopInfo info;
    if (extra == NULL || size != sizeof info) {
        return FALSE;
    }
    memcpy(&info, extra, sizeof info);
    *out = (Facing) { .trainer1 = info.trainer1, .trainer2 = info.trainer2 };
    return TRUE;
}

/* Who invites us to the battle we are about to begin, or -1. When we asked
 * each other the smaller id leads, unless only the other battle has all of the
 * trainers: our own script counts them as beaten. */
static int Caller(void) {
    for (int i = 0; i < MP_CLIENT_PLAYERS; i++) {
        Facing theirs;
        int size = 0;
        const void *extra = i != mp_link_me() ? mp_link_invitation(i, MP_COOP, &size) : NULL;
        if (InvitedTo(extra, size, &theirs) && Covers(&theirs, &sMine)
            && !(mp_link_asked(i) && Covers(&sMine, &theirs) && mp_link_me() < i)) {
            return i;
        }
    }
    return -1;
}

/* Our answer to all who want to fight this trainer with us. */
static void DeclineCallers(void) {
    for (int i = 0; i < MP_CLIENT_PLAYERS; i++) {
        Facing theirs;
        int size = 0;
        const void *extra = i != mp_link_me() ? mp_link_invitation(i, MP_COOP, &size) : NULL;
        if (InvitedTo(extra, size, &theirs) && (Covers(&theirs, &sMine) || Covers(&sMine, &theirs))) {
            mp_link_answer(i, FALSE);
        }
    }
}

BOOL mp_coop_asks_anyway(const void *extra, int size) {
    Facing theirs;
    return sMine.phase == T_OPEN && InvitedTo(extra, size, &theirs) && Covers(&theirs, &sMine);
}

/* The script that is running, if one is. */
static ScriptEnvironment *RunningScript(FieldSystem *fieldSystem) {
    for (TaskManager *task = fieldSystem->taskman; task != NULL; task = task->prev) {
        if (task->func == Task_RunScripts) {
            return task->env;
        }
    }
    return NULL;
}

/* Tells the others early: as soon as a trainer spotted our player or is talked
 * to. The battles of the story are known when they are offered. */
void mp_coop_update(FieldSystem *fieldSystem) {
    static int sFrames;
    if (fieldSystem->taskman == NULL) {
        Face(0, 0, T_NONE);
    } else if (sMine.phase == T_NONE) {
        ScriptEnvironment *env = RunningScript(fieldSystem);
        if (env != NULL && env->engagedTrainers[0].trainerId != 0) {
            BOOL two = env->engagedTrainers[0].encounterType != 0 && env->engagedTrainers[1].trainerId != env->engagedTrainers[0].trainerId;
            Face(env->engagedTrainers[0].trainerId, two ? env->engagedTrainers[1].trainerId : 0, T_OPEN);
        } else if (env != NULL && IsTrainerScript(env->activeScriptNumber)) {
            u32 trainer = ScriptNumToTrainerNum(env->activeScriptNumber);
            if (!TrainerFlagCheck(fieldSystem->saveData, trainer)) {
                Face(trainer, 0, T_OPEN);
            }
        }
    }
    if (sMine.phase != T_NONE && ++sFrames >= 60) {   /* for who has just come */
        sFrames = 0;
        mp_link_tell_trainer(&sMine, sizeof sMine);
    }
}

/* ---------------------------------------------------------------- the owner */

enum {
    O_ASK, O_ASKED, O_YESNO, O_YES, O_WAIT, O_FOLLOW, O_PREPARE, O_LINK, O_BATTLE, O_UNLINK, O_REWARD, O_NOTE, O_ALONE, O_END,
};

typedef struct {
    int step;
    u32 trainer1, trainer2, a4, a5;
    enum HeapID heapID;
    u32 *winFlag;
    int friend;
    int peer;                     /* the question names this player, -1: nobody */
    int told;                     /* what the message says while waiting, see TellWaiting */
    u8  asked;                    /* our invitation went to these */
    u8  peersAsked;               /* asked because they are in front of the trainer too */
    BOOL joined;                  /* the friend leads the battle */
    BOOL decided;                 /* no more questions */
    BOOL linked, ordinary;
    StoryPoint story;
} Owner;

/* The scripts all trainers share, not one written for this trainer. */
static BOOL IsOrdinaryTrainer(TaskManager *taskManager) {
    ScriptEnvironment *env = TaskManager_GetEnvironment(taskManager);
    if (env == NULL || env->check != Unk80_10_C_MAGIC) {
        return FALSE;
    }
    return IsTrainerScript(env->activeScriptNumber);
}

static void FillInfo(FieldSystem *fieldSystem, const Owner *o) {
    BattleSetup *setup = BattleSetup_New(HEAP_ID_FIELD2, BATTLE_TYPE_TRAINER);
    BattleSetup_InitFromFieldSystem(setup, fieldSystem);
    memset(&sInfo, 0, sizeof sInfo);
    sInfo.trainer1 = o->trainer1;
    sInfo.trainer2 = o->trainer2;
    sInfo.mapSection = setup->mapSection;
    sInfo.mapNumber = setup->mapNumber;
    sInfo.battleBg = setup->battleBg;
    sInfo.terrain = setup->terrain;
    sInfo.timeOfDay = setup->timeOfDay;
    sInfo.weather = setup->weatherType;
    sInfo.ordinary = o->ordinary;
    sInfo.harmless = o->a4 != 0;
    sInfo.story = o->story;
    BattleSetup_Delete(setup);
}

/* Somebody in front of the same trainer, or -1. */
static int Peer(void) {
    int caller = Caller();
    u8 others = AtOurTrainer(T_OPEN);
    for (int i = 0; caller < 0 && i < MP_CLIENT_PLAYERS; i++) {
        caller = others >> i & 1 ? i : -1;
    }
    return caller;
}

/* Who waits, and for whom: a friend who said yes, or -1; else `peer`, somebody
 * in front of the trainer, or -1: anybody. */
static void TellWaiting(FieldSystem *fieldSystem, Owner *o, int friend, int peer) {
    int now = friend >= 0 ? 0x10 | friend : peer;
    if (now == o->told) {
        return;
    }
    o->told = now;
    if (friend >= 0) {
        Dialog_Say(fieldSystem, "%s joins you! Press A to start\nor wait for one more player.", mp_link_name(friend));
    } else {
        Dialog_Say(fieldSystem, "Waiting for %s...\nPress B to fight alone.", peer >= 0 ? mp_link_name(peer) : "player");
    }
}

/* The first of these players, -1: nobody. */
static int FirstOf(u8 players) {
    int i = 0;
    while (i < MP_CLIENT_PLAYERS && !(players >> i & 1)) {
        i++;
    }
    return i < MP_CLIENT_PLAYERS ? i : -1;
}

/* Starts with those who said yes, two at most; the others are told. */
static void StartWith(FieldSystem *fieldSystem, Owner *o, u8 yes) {
    u8 players[MAX_PLAYERS] = { mp_link_me() };
    int count = 1;
    if (o->friend >= 0 && (yes >> o->friend & 1)) {   /* "... joins you!" was said already */
        players[count++] = o->friend;
        yes &= ~(1 << o->friend);
    }
    for (; yes != 0 && count < MAX_PLAYERS; yes &= yes - 1) {
        players[count++] = FirstOf(yes);
    }
    o->friend = players[1];
    FaceClosed();
    o->decided = TRUE;
    mp_link_start(players, count, &sInfo, sizeof sInfo);
    if (count == MAX_PLAYERS) {
        Dialog_Say(fieldSystem, "%s and\n%s join you!", mp_link_name(players[1]), mp_link_name(players[2]));
    } else {
        Dialog_Say(fieldSystem, "%s joins you!", mp_link_name(o->friend));
    }
}

static BOOL Task_Owner(TaskManager *taskManager) {
    FieldSystem *fieldSystem = TaskManager_GetFieldSystem(taskManager);
    Owner *o = TaskManager_GetEnvironment(taskManager);
    u8 yes, no, open;
    int choice, size;

    switch (o->step) {
    case O_ASK:
        o->peer = Peer();
        if (o->peer >= 0) {
            Dialog_Say(fieldSystem, "%s faces this trainer too.\nFight together?", mp_link_name(o->peer));
        } else {
            Dialog_Say(fieldSystem, "Wait for a friend to fight\nthis trainer together?");
        }
        o->step = O_ASKED;
        break;
    case O_ASKED:
        if (Dialog_Printed()) {
            Dialog_OpenYesNo(fieldSystem);
            o->step = O_YESNO;
        }
        break;
    case O_YESNO:
        choice = Dialog_MenuChoice();
        if (choice == LIST_NOTHING_CHOSEN) {
            if (Peer() != o->peer) {   /* somebody came, or went: the question changes */
                Dialog_CloseMenu();
                o->step = O_ASK;
            }
        } else {
            o->step = choice == 1 ? O_YES : O_ALONE;
        }
        break;
    case O_YES:
        o->friend = Caller();
        if (o->friend >= 0) {
            mp_link_cancel();          /* what we asked ourselves */
            mp_link_answer(o->friend, TRUE);
            Dialog_Say(fieldSystem, "Waiting for %s...\nPress B to fight alone.", mp_link_name(o->friend));
            o->step = O_FOLLOW;
        } else if (mp_link_online() != 0) {
            FillInfo(fieldSystem, o);
            o->peersAsked = AtOurTrainer(T_OPEN);
            o->asked = mp_link_online();
            mp_link_ask(o->asked, MP_COOP, &sInfo, sizeof sInfo);
            o->told = -2;
            TellWaiting(fieldSystem, o, -1, FirstOf(o->peersAsked));
            o->step = O_WAIT;
        } else {
            o->step = O_ALONE;
        }
        break;
    case O_WAIT:
        yes = mp_link_answers(&no, &open);
        no &= AtOurTrainer(T_OPEN);    /* said no before the trainer came to them as well */
        open = (open | no) & ~(o->peersAsked & AtOurTrainer(T_CLOSED));   /* those fight alone */
        if ((yes & (yes - 1)) != 0 || (yes != 0 && open == 0)) {   /* two friends, or one and nobody left to ask */
            StartWith(fieldSystem, o, yes);
            mp_link_connect_early();
            mp_coop_prepare(taskManager);
            o->step = O_PREPARE;
            break;
        }
        if (Caller() >= 0) {           /* we asked each other: they lead */
            o->step = O_YES;
            break;
        }
        for (int i = 0; i < MP_CLIENT_PLAYERS; i++) {
            if (no >> i & 1) {
                mp_link_ask_again(i, &sInfo, sizeof sInfo);
                o->peersAsked |= 1 << i;
            }
        }
        if (yes != 0) {                /* room for one more; the friend may also leave again */
            o->friend = FirstOf(yes);
            if (Dialog_Pressed(PAD_BUTTON_A) && Dialog_Printed() && o->told == (0x10 | o->friend)) {
                StartWith(fieldSystem, o, yes);
                mp_link_connect_early();
                mp_coop_prepare(taskManager);
                o->step = O_PREPARE;
            } else {
                TellWaiting(fieldSystem, o, o->friend, -1);
            }
        } else if (open == 0) {
            mp_link_cancel();
            if (o->peersAsked != 0 && (mp_link_online() & ~o->asked) != 0) {
                o->step = O_ASK;       /* the rest may want to */
            } else {
                Dialog_Say(fieldSystem, "Nobody can come now.\nYou fight alone!");
                o->step = O_NOTE;
            }
        } else if (Dialog_Pressed(PAD_BUTTON_B)) {
            mp_link_cancel();
            o->step = O_ALONE;
        } else if (o->told >= 0 && !(open >> o->told & 1)) {   /* the friend left again, or who we wait for fights alone */
            TellWaiting(fieldSystem, o, -1, FirstOf(open & o->peersAsked));
        }
        break;
    case O_FOLLOW:
        if (mp_link_started()) {
            FaceClosed();
            o->friend = mp_link_player(0);
            o->joined = TRUE;
            o->decided = TRUE;
            DeclineCallers();
            Dialog_Say(fieldSystem, "You join %s!", mp_link_name(o->friend));
            mp_link_connect_early();
            mp_coop_prepare(taskManager);
            o->step = O_PREPARE;
        } else if (mp_link_invitation(o->friend, MP_COOP, &size) == NULL) {
            if (Peer() >= 0) {
                o->step = O_YES;       /* they follow a third player themselves */
            } else {
                Dialog_Say(fieldSystem, "%s fights without you.\nYou fight alone!", mp_link_name(o->friend));
                o->step = O_NOTE;
            }
        } else if (Dialog_Pressed(PAD_BUTTON_B)) {
            o->step = O_ALONE;
        }
        break;
    case O_PREPARE:
        if (!mp_link_connected()) {
            Dialog_Say(fieldSystem, "Connecting... Please wait.");
        }
        mp_link_connect(taskManager, &o->linked);
        o->step = O_LINK;
        break;
    case O_LINK:
        if (!o->linked) {
            mp_link_disconnect(taskManager);
            Dialog_Say(fieldSystem, "The connection was lost.\nYou fight alone!");
            o->step = O_NOTE;
            break;
        }
        Dialog_Close(fieldSystem);
        if (o->joined) {
            memcpy(&sInfo, mp_link_extra(&size), sizeof sInfo);   /* InvitedTo checked the size */
            sInfo.harmless = o->a4 != 0;
        }
        sCoop = TRUE;
        GameStats_Inc(Save_GameStats_Get(fieldSystem->saveData), GAME_STAT_TRAINER_BATTLES);
        pc_CallTask_CoopEncounter(taskManager, NewSetup(fieldSystem), o->winFlag);
        o->step = O_BATTLE;
        break;
    case O_BATTLE:
        sCoop = FALSE;
        mp_link_disconnect(taskManager);
        o->step = O_UNLINK;
        break;
    case O_UNLINK:
        if (*o->winFlag == BATTLE_OUTCOME_WIN) {
            CallTask_Reward(taskManager, FALSE);
            o->step = O_END;
        } else if (*o->winFlag == BATTLE_OUTCOME_NONE) {
            if (mp_link_count() > 2) {   /* one of them */
                Dialog_Say(fieldSystem, "The connection was lost.\nYou fight alone!");
            } else {
                Dialog_Say(fieldSystem, "The link to %s was lost.\nYou fight alone!", mp_link_name(o->friend));
            }
            o->step = O_NOTE;
        } else {
            o->step = O_END;   /* the script knows what to do */
        }
        break;

    case O_NOTE:
        if (!o->decided && Peer() >= 0) {   /* the trainer has come to somebody else too */
            o->step = O_ASK;
        } else if (Dialog_Printed() && Dialog_Pressed(PAD_BUTTON_A | PAD_BUTTON_B)) {
            o->step = O_ALONE;
        }
        break;
    case O_ALONE:
        FaceClosed();
        DeclineCallers();
        Dialog_Close(fieldSystem);
        sAlone = TRUE;
        SetupAndStartTrainerBattle(taskManager, o->trainer1, o->trainer2, 0, o->a4, o->a5, o->heapID, o->winFlag);
        sAlone = FALSE;
        o->step = O_END;
        break;
    case O_END:
        Dialog_Close(fieldSystem);
        Heap_Free(o);
        return TRUE;
    }
    return FALSE;
}

BOOL pc_mp_coop_offer(TaskManager *taskManager, u32 trainer1, u32 trainer2, u32 followerTrainer, u32 a4, u32 a5, enum HeapID heapID, u32 *winFlag) {
    FieldSystem *fieldSystem = TaskManager_GetFieldSystem(taskManager);
    if (sAlone || mp_link_online() == 0 || followerTrainer != 0 || winFlag == NULL
        || CountAlivePokemon(SaveArray_Party_Get(fieldSystem->saveData)) == 0) {
        FaceClosed();
        return FALSE;
    }
    Owner *o = Heap_AllocAtEnd(HEAP_ID_FIELD2, sizeof *o);
    memset(o, 0, sizeof *o);
    o->trainer1 = trainer1;
    o->trainer2 = trainer2;
    o->a4 = a4;
    o->a5 = a5;
    o->heapID = heapID;
    o->winFlag = winFlag;
    o->ordinary = IsOrdinaryTrainer(taskManager);
    Face(trainer1, trainer2 != trainer1 ? trainer2 : 0, T_OPEN);
    mp_story_mark(taskManager, trainer1, &o->story);
    TaskManager_Call(taskManager, Task_Owner, o);
    return TRUE;
}
