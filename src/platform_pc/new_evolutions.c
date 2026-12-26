/*
 * new_evolutions.c - see new_evolutions.h.
 */
#include "new_evolutions.h"

#include "constants/pokemon.h"

#include "battle/battle_system.h"
#include "constants/battle.h"
#include "constants/weather.h"
#include "constants/species.h"

#include "expansion.h"
#include "expansion_ids.h"
#include "field_system.h"
#include "map_header.h"
#include "gf_rtc.h"
#include "move.h"
#include "pokemon.h"

/* hg-engine's methods after those of the game */
enum {
    NEW_EVO_DAY = 27,
    NEW_EVO_NIGHT,
    NEW_EVO_DUSK,
    NEW_EVO_MOVE_TYPE = 31,
    NEW_EVO_DARK_IN_PARTY,
    NEW_EVO_AMPED = 34,
    NEW_EVO_LOW_KEY,
    /* ours (tools/expansion/build_pack.py), with a count in an unused field of the Pokemon's data */
    NEW_EVO_COUNT = 40, /* so often what Count() looks for */
    NEW_EVO_HOLD,       /* holding something, by day and by night */
    NEW_EVO_RAIN,       /* a level, and rain on the map or at the end of the last battle */
};

#define MOVE_CRITICAL_MESSAGE 774
#define FAINTED_MESSAGE       30 /* and the two after it */
#define STEPS                 1000

#define SPECIES_PAWNIARD   674
#define SPECIES_BISHARP    675
#define SPECIES_PAWMO      972
#define SPECIES_BRAMBLIN   996
#define SPECIES_RELLOR     1003

static BOOL s_rained; /* at the end of the last battle; until the next step */
static struct {
    int battler, mon;  /* who attacked last, in the printed messages */
    u32 personality;
    int criticals;     /* of that Pokemon, in this battle */
} s_battle = { -1 };

/* the form of the last one found, for the scene that follows */
static struct {
    u32 personality;
    int species, form;
} s_last;

static BOOL IsAmped(Pokemon *mon) {
    /* hardy, brave, adamant, naughty, docile, impish, lax, hasty, jolly, naive, rash, sassy, quirky */
    return (0x1486B5Du >> GetMonNature(mon)) & 1;
}

static BOOL HasMoveOfType(Pokemon *mon, int type) {
    for (int i = 0; i < MAX_MON_MOVES; i++) {
        int move = GetMonData(mon, MON_DATA_MOVE1 + i, NULL);
        if (move != 0 && (int)GetMoveAttr(move, MOVEATTR_TYPE) == type) {
            return TRUE;
        }
    }
    return FALSE;
}

static BOOL HasDarkType(Party *party) {
    for (int i = 0; party != NULL && i < Party_GetCount(party); i++) {
        Pokemon *mon = Party_GetMonByIndex(party, i);
        if (GetMonData(mon, MON_DATA_TYPE_1, NULL) == TYPE_DARK || GetMonData(mon, MON_DATA_TYPE_2, NULL) == TYPE_DARK) {
            return TRUE;
        }
    }
    return FALSE;
}

FieldSystem *pc_test_field_system(void); /* field_system.c: the running one */

static BOOL IsRaining(void) {
    FieldSystem *fieldSystem = pc_test_field_system();
    int weather = fieldSystem != NULL ? MapHeader_GetWeatherType(fieldSystem->location->mapId) : 0;
    return s_rained || weather == WEATHER_RAIN || weather == WEATHER_HEAVY_RAIN || weather == WEATHER_THUNDERSTORM;
}

static void SetCount(Pokemon *mon, int count) {
    u16 value = count > 9999 ? 9999 : count;
    SetMonData(mon, MON_DATA_UNUSED_114, &value);
}

void PcEvolution_OnStep(Party *party) {
    s_rained = FALSE;
    if (pc_expansion_id() == 0) {
        return;
    }
    for (int i = 0; i < Party_GetCount(party); i++) { /* the first one that can fight */
        Pokemon *mon = Party_GetMonByIndex(party, i);
        if (!GetMonData(mon, MON_DATA_IS_EGG, NULL) && GetMonData(mon, MON_DATA_HP, NULL) != 0) {
            int species = GetMonData(mon, MON_DATA_SPECIES, NULL), count;
            if (species == SPECIES_PAWMO || species == SPECIES_BRAMBLIN || species == SPECIES_RELLOR) {
                count = GetMonData(mon, MON_DATA_UNUSED_114, NULL);
                if (count < STEPS) {
                    SetCount(mon, count + 1);
                }
            }
            break;
        }
    }
}

void PcEvolution_OnAttack(BattleSystem *battleSystem, int battlerId, int monIndex, int moveNo) {
    Pokemon *mon = BattleSystem_GetPartyMon(battleSystem, battlerId, monIndex);
    u32 personality = GetMonData(mon, MON_DATA_PERSONALITY, NULL);
    s_battle.battler = battlerId;
    s_battle.mon = monIndex;
    if ((moveNo == MOVE_RAGE_FIST && GetMonData(mon, MON_DATA_SPECIES, NULL) == SPECIES_PRIMEAPE)
        || (moveNo == MOVE_PSYSHIELD_BASH && GetMonData(mon, MON_DATA_SPECIES, NULL) == SPECIES_STANTLER)) {
        SetCount(mon, GetMonData(mon, MON_DATA_UNUSED_114, NULL) + 1);
    }
    if (GetMonData(mon, MON_DATA_SPECIES, NULL) == SPECIES_FARFETCHD && s_battle.personality != personality) {
        s_battle.personality = personality;
        s_battle.criticals = 0;
    }
}

void PcEvolution_OnMessage(BattleSystem *battleSystem, const BattleMessage *msg) {
    Pokemon *mon;
    int species;
    if (s_battle.battler < 0) {
        return;
    }
    mon = BattleSystem_GetPartyMon(battleSystem, s_battle.battler, s_battle.mon);
    species = GetMonData(mon, MON_DATA_SPECIES, NULL);
    if (msg->id == MOVE_CRITICAL_MESSAGE && species == SPECIES_FARFETCHD && GetMonData(mon, MON_DATA_FORM, NULL) != 0) {
        s_battle.criticals++;
        if (s_battle.criticals > (int)GetMonData(mon, MON_DATA_UNUSED_114, NULL)) {
            SetCount(mon, s_battle.criticals);
        }
    } else if (msg->id >= FAINTED_MESSAGE && msg->id < FAINTED_MESSAGE + 3 && species == SPECIES_BISHARP) {
        int fainted = GetMonData(BattleSystem_GetPartyMon(battleSystem, msg->param[0] & 0xFF, (msg->param[0] >> 8) & 0xFF), MON_DATA_SPECIES, NULL);
        if ((msg->param[0] & 0xFF) != s_battle.battler && (fainted == SPECIES_BISHARP || fainted == SPECIES_PAWNIARD)) {
            SetCount(mon, GetMonData(mon, MON_DATA_UNUSED_114, NULL) + 1);
        }
    }
}

void PcEvolution_OnBattleEnd(BattleSystem *battleSystem) {
    s_battle.battler = -1;
    s_battle.personality = 0;
    s_battle.criticals = 0;
    s_rained = battleSystem->ctx != NULL && (battleSystem->ctx->fieldCondition & FIELD_CONDITION_RAIN_ALL);
}

static BOOL LevelUp(Party *party, Pokemon *mon, int method, int param, int place) {
    int level = GetMonData(mon, MON_DATA_LEVEL, NULL);
    int friendship = GetMonData(mon, MON_DATA_FRIENDSHIP, NULL);
    int item = GetMonData(mon, MON_DATA_HELD_ITEM, NULL);
    int atk = GetMonData(mon, MON_DATA_ATK, NULL), def = GetMonData(mon, MON_DATA_DEF, NULL);
    int gender = GetMonData(mon, MON_DATA_GENDER, NULL);
    BOOL low = (GetMonData(mon, MON_DATA_PERSONALITY, NULL) >> 16) % 10 < 5;
    BOOL night = IsNighttime();
    RTCTime time;

    switch (method) {
    case EVO_FRIENDSHIP:
        return friendship >= 220;
    case EVO_FRIENDSHIP_DAY:
        return !night && friendship >= 220;
    case EVO_FRIENDSHIP_NIGHT:
        return night && friendship >= 220;
    case EVO_LEVEL:
        return param <= level;
    case EVO_LEVEL_ATK_GT_DEF:
        return param <= level && atk > def;
    case EVO_LEVEL_ATK_EQ_DEF:
        return param <= level && atk == def;
    case EVO_LEVEL_ATK_LT_DEF:
        return param <= level && atk < def;
    case EVO_LEVEL_PID_LO:
        return param <= level && low;
    case EVO_LEVEL_PID_HI:
        return param <= level && !low;
    case EVO_BEAUTY:
        return param <= (int)GetMonData(mon, MON_DATA_BEAUTY, NULL);
    case EVO_ITEM_DAY:
        return !night && param == item;
    case EVO_ITEM_NIGHT:
        return night && param == item;
    case EVO_HAS_MOVE:
        return MonHasMove(mon, param);
    case EVO_OTHER_PARTY_MON:
        return party != NULL && Party_HasMon(party, param) == 1;
    case EVO_LEVEL_MALE:
        return param <= level && gender == MON_MALE;
    case EVO_LEVEL_FEMALE:
        return param <= level && gender == MON_FEMALE;
    case EVO_CORONET:
    case EVO_ETERNA:
    case EVO_ROUTE217:
        return place == method;
    case NEW_EVO_DAY:
        return param <= level && !night;
    case NEW_EVO_NIGHT:
        return param <= level && night;
    case NEW_EVO_DUSK:
        GF_RTC_CopyTime(&time);
        return param <= level && time.hour >= 17 && time.hour < 19;
    case NEW_EVO_MOVE_TYPE:
        return friendship >= 220 && HasMoveOfType(mon, param);
    case NEW_EVO_DARK_IN_PARTY:
        return param <= level && HasDarkType(party);
    case NEW_EVO_AMPED:
        return param <= level && IsAmped(mon);
    case NEW_EVO_LOW_KEY:
        return param <= level && !IsAmped(mon);
    case NEW_EVO_COUNT:
        return param <= (int)GetMonData(mon, MON_DATA_UNUSED_114, NULL);
    case NEW_EVO_HOLD:
        return param == item;
    case NEW_EVO_RAIN:
        return param <= level && IsRaining();
    }
    return FALSE;
}

BOOL pc_expansion_evolution(Party *party, Pokemon *mon, int context, int usedItem, int *method, u16 *target) {
    int species = GetMonData(mon, MON_DATA_SPECIES, NULL), form = GetMonData(mon, MON_DATA_FORM, NULL);
    int resolved = pc_expansion_form(species, form);
    int item = GetMonData(mon, MON_DATA_HELD_ITEM, NULL);
    int gender = GetMonData(mon, MON_DATA_GENDER, NULL);
    u32 size;
    const u16 *e = pc_expansion_evolutions(resolved, &size);

    for (u32 i = 0; i < size / 6; i++, e += 3) {
        BOOL ok = FALSE;
        switch (context) {
        case EVOCTX_LEVELUP:
            ok = LevelUp(party, mon, e[0], e[1], usedItem);
            break;
        case EVOCTX_TRADE:
            ok = e[0] == EVO_TRADE || (e[0] == EVO_TRADE_ITEM && e[1] == item);
            break;
        case EVOCTX_ITEM_CHECK:
        case EVOCTX_ITEM_USE:
            ok = e[1] == usedItem
                && (e[0] == EVO_STONE || (e[0] == EVO_STONE_MALE && gender == MON_MALE) || (e[0] == EVO_STONE_FEMALE && gender == MON_FEMALE));
            break;
        }
        if (ok) {
            *target = e[2] & 0x7FF;
            *method = context >= EVOCTX_ITEM_CHECK ? 0 : e[0] == NEW_EVO_HOLD ? EVO_ITEM_DAY /* the item is used up */ : e[0];
            if (context != EVOCTX_ITEM_CHECK) {
                s_last.personality = GetMonData(mon, MON_DATA_PERSONALITY, NULL);
                s_last.species = *target;
                s_last.form = e[2] >> 11;
            }
            return TRUE;
        }
    }
    return resolved > 507;
}

void PcEvolution_SetForm(Pokemon *mon, int oldSpecies, int oldForm, int newSpecies) {
    u8 form = oldForm;
    if (pc_expansion_id() == 0) {
        return;
    }
    if (s_last.species == newSpecies && s_last.personality == GetMonData(mon, MON_DATA_PERSONALITY, NULL) && s_last.form != 0) {
        form = s_last.form;
    } else if (oldForm != 0 && pc_expansion_form(oldSpecies, oldForm) != oldSpecies && pc_expansion_form(newSpecies, oldForm) == newSpecies) {
        form = 0;   /* a regional form that evolves into a species of its own */
    }
    if (pc_expansion_form_by_gender(newSpecies)) {
        form = GetMonGender(mon) == MON_FEMALE;
    }
    SetCount(mon, 0);
    if (form != oldForm) {
        SetMonData(mon, MON_DATA_FORM, &form);
        UpdateMonAbility(mon);
    }
}
