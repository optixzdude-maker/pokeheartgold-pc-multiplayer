/*
 * new_trainers.c - see new_trainers.h.
 */
#include "new_trainers.h"

#include "constants/items.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "constants/trainer_class.h"

#include "expansion.h"
#include "pokemon.h"

#define MEGA_LEVEL    30 /* below it nobody has a stone */
#define ONE_IN        4  /* so many Pokemon of ordinary trainers are new ones */

int pc_new_pokemon(void); /* config_pc.c */

BOOL PcTrainers_IsBoss(int trainerClass) {
    switch (trainerClass) {
    case TRAINERCLASS_RIVAL:
    case TRAINERCLASS_LEADER_FALKNER:
    case TRAINERCLASS_LEADER_BUGSY:
    case TRAINERCLASS_LEADER_WHITNEY:
    case TRAINERCLASS_LEADER_MORTY:
    case TRAINERCLASS_LEADER_PRYCE:
    case TRAINERCLASS_LEADER_JASMINE:
    case TRAINERCLASS_LEADER_CHUCK:
    case TRAINERCLASS_LEADER_CLAIR:
    case TRAINERCLASS_CHAMPION:
    case TRAINERCLASS_ELITE_FOUR_WILL:
    case TRAINERCLASS_ELITE_FOUR_KAREN:
    case TRAINERCLASS_ELITE_FOUR_KOGA:
    case TRAINERCLASS_ELITE_FOUR_BRUNO:
    case TRAINERCLASS_LEADER_BROCK:
    case TRAINERCLASS_LEADER_MISTY:
    case TRAINERCLASS_LEADER_LT_SURGE:
    case TRAINERCLASS_LEADER_ERIKA:
    case TRAINERCLASS_LEADER_JANINE:
    case TRAINERCLASS_LEADER_SABRINA:
    case TRAINERCLASS_LEADER_BLAINE:
    case TRAINERCLASS_LEADER_BLUE:
    case TRAINERCLASS_PKMN_TRAINER_RED:
        return TRUE;
    }
    return FALSE;
}

static void Replace(Pokemon *mon, u16 species, u8 form) {
    int level = GetMonData(mon, MON_DATA_LEVEL, NULL);
    u32 exp = GetMonExpBySpeciesAndLevel(species, level);
    u16 none = 0, hp;
    SetMonData(mon, MON_DATA_SPECIES, &species);
    if (pc_expansion_form_by_gender(species)) {
        form = GetMonGender(mon) == MON_FEMALE;
    }
    SetMonData(mon, MON_DATA_FORM, &form);
    SetMonData(mon, MON_DATA_EXPERIENCE, &exp);
    SetMonData(mon, MON_DATA_SPECIES_NAME, NULL);
    UpdateMonAbility(mon);
    for (int i = 0; i < MAX_MON_MOVES; i++) {
        SetMonData(mon, MON_DATA_MOVE1 + i, &none);
        SetMonData(mon, MON_DATA_MOVE1_PP + i, &none);
    }
    InitBoxMonMoveset(Mon_GetBoxMon(mon));
    CalcMonLevelAndStats(mon);
    hp = GetMonData(mon, MON_DATA_MAX_HP, NULL);
    SetMonData(mon, MON_DATA_HP, &hp);
}

/* its stone, by the order of the list if it has two */
static int StoneFor(Pokemon *mon, int choice) {
    int species = GetMonData(mon, MON_DATA_SPECIES, NULL), form = GetMonData(mon, MON_DATA_FORM, NULL);
    int found = 0, item;
    if (pc_expansion_is_primal(species, 1)) {
        return 0;
    }
    for (int i = 0; (item = pc_expansion_stone(i)) != 0; i++) {
        if (pc_expansion_mega_form(species, item, form) != 0) {
            found = item;
            if (choice == 0) {
                break;
            }
        }
    }
    return found;
}

void PcTrainers_Change(Party *party, int trainerId, int trainerClass) {
    int count = Party_GetCount(party);
    BOOL boss = PcTrainers_IsBoss(trainerClass);

    if (pc_expansion_id() == 0 || pc_new_pokemon() == 0) {
        return;
    }
    for (int i = 0; i < count && !boss; i++) {
        Pokemon *mon = Party_GetMonByIndex(party, i);
        int form, species = GetMonData(mon, MON_DATA_SPECIES, NULL);
        if (((u32)(trainerId * 6 + i) * 2654435761u >> 16) % ONE_IN != 0 || species > SPECIES_ARCEUS) {
            continue;
        }
        species = pc_expansion_for_trainer(trainerId, i, GetMonData(mon, MON_DATA_LEVEL, NULL), species, &form);
        if (species != 0) {
            Replace(mon, species, form);
        }
    }
    /* the last one that can, the strongest: leaders and the like always, one in four others */
    if (!boss && ((u32)trainerId * 2246822519u >> 16) % ONE_IN != 0) {
        return;
    }
    for (int i = count - 1; i >= 0; i--) {
        Pokemon *mon = Party_GetMonByIndex(party, i);
        u16 stone = GetMonData(mon, MON_DATA_LEVEL, NULL) >= MEGA_LEVEL ? StoneFor(mon, trainerId & 1) : 0;
        if (stone != 0) {
            SetMonData(mon, MON_DATA_HELD_ITEM, &stone);
            return;
        }
    }
}
