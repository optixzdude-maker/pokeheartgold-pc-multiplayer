/*
 * new_evolutions.c - see new_evolutions.h.
 */
#include "new_evolutions.h"

#include "constants/pokemon.h"

#include "expansion.h"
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
};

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
            *method = context >= EVOCTX_ITEM_CHECK ? 0 : e[0];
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
    if (form != oldForm) {
        SetMonData(mon, MON_DATA_FORM, &form);
        UpdateMonAbility(mon);
    }
}
