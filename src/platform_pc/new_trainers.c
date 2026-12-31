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
#define ONE_IN        4  /* so many Pokemon of ordinary trainers are new ones, apart from the first that every one has */
#define TRAINER_LANCE 675 /* at our side in the hideout with his Dragonite */
#define TRAINER_RED   260 /* his team stays as it is */
#define TEAM_LEAST    3

/* The important trainers' new Pokemon, chosen by hand. */
typedef struct {
    u16 trainer;
    u8 place;     /* in the team; PARTY_SIZE: one more at its end */
    u8 level;     /* of one more; the others keep theirs */
    u16 species;
    u16 moves[MAX_MON_MOVES];
} BossMon;

static const BossMon sBossMons[] = {
#include "boss_teams.inc"
};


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

/* What the rival took from Professor Elm: his to the end, whatever a list or chance says. In the first battle, before
 * he has a name, he is a PASSERBY (trainers 495 to 497), not a RIVAL. */
static BOOL IsRivalsStarter(Pokemon *mon, int trainerClass) {
    int species = GetMonData(mon, MON_DATA_SPECIES, NULL);
    return (trainerClass == TRAINERCLASS_RIVAL || trainerClass == TRAINERCLASS_PASSERBY) && species >= SPECIES_CHIKORITA && species <= SPECIES_FERALIGATR;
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

/* FALSE: nobody chose anything for this trainer */
static BOOL ChosenByHand(Party *party, int trainerId, int trainerClass) {
    BOOL found = FALSE;
    for (unsigned i = 0; i < NELEMS(sBossMons); i++) {
        const BossMon *b = &sBossMons[i];
        Pokemon *mon;
        int place = b->place;
        if (b->trainer != trainerId) {
            continue;
        }
        found = TRUE;
        if (!pc_species_exists(b->species)) {
            continue;
        }
        if (place >= Party_GetCount(party)) {
            Pokemon *first = Party_GetMonByIndex(party, 0), *more;
            if (Party_GetCount(party) == PARTY_SIZE) {
                continue;
            }
            place = Party_GetCount(party);
            more = AllocMonZeroed(HEAP_ID_DEFAULT);
            CreateMon(more, b->species, b->level, GetMonData(first, MON_DATA_HP_IV, NULL), TRUE, (s32)((u32)(trainerId * 6 + place) * 2654435761u), OT_ID_RANDOM_NO_SHINY, 0);
            Party_AddMon(party, more);
            Heap_Free(more);
        }
        mon = Party_GetMonByIndex(party, place);
        if (IsRivalsStarter(mon, trainerClass)) {
            continue;
        }
        Replace(mon, b->species, 0);
        for (int k = 0; k < MAX_MON_MOVES; k++) {
            MonSetMoveInSlot(mon, b->moves[k], (u8)k);
        }
    }
    return found;
}

static BOOL IsHarder(int trainerId) {
    return trainerId != TRAINER_LANCE && trainerId != TRAINER_RED;
}

u32 PcTrainers_AiFlags(int trainerId, int level, u32 flags) {
    /* no move without effect, the one that beats the other; later all that the leaders think of */
    return !IsHarder(trainerId) ? flags : flags | (level < 15 ? 3 : 7);
}

static int HighestLevel(Party *party) {
    int highest = 1;
    for (int i = 0; i < Party_GetCount(party); i++) {
        int level = GetMonData(Party_GetMonByIndex(party, i), MON_DATA_LEVEL, NULL);
        highest = level > highest ? level : highest;
    }
    return highest;
}

/* One level more, later up to three, and none that is born weak. */
static void MakeStronger(Party *party) {
    for (int i = 0; i < Party_GetCount(party); i++) {
        Pokemon *mon = Party_GetMonByIndex(party, i);
        int level = GetMonData(mon, MON_DATA_LEVEL, NULL), more = level < 7 ? 0 : level < 20 ? 1 : level < 40 ? 2 : 3;
        u32 exp, least = level < 7 ? 0 : level < 40 ? 12 : 20;
        u16 hp;
        level = level + more > MAX_LEVEL ? MAX_LEVEL : level + more;
        exp = GetMonExpBySpeciesAndLevel(GetMonData(mon, MON_DATA_SPECIES, NULL), level);
        SetMonData(mon, MON_DATA_EXPERIENCE, &exp);
        for (int k = 0; k < NUM_STATS; k++) {
            if (GetMonData(mon, MON_DATA_HP_IV + k, NULL) < least) {
                SetMonData(mon, MON_DATA_HP_IV + k, &least);
            }
        }
        CalcMonLevelAndStats(mon);
        hp = GetMonData(mon, MON_DATA_MAX_HP, NULL);
        SetMonData(mon, MON_DATA_HP, &hp);
    }
}

static BOOL HasSpecies(Party *party, int species) {
    for (int i = 0; i < Party_GetCount(party); i++) {
        if (GetMonData(Party_GetMonByIndex(party, i), MON_DATA_SPECIES, NULL) == species) {
            return TRUE;
        }
    }
    return FALSE;
}

/* Nobody has fewer than three: the others go with one that is there, a little below the
 * strongest. */
static void FillTeam(Party *party, int trainerId) {
    int had = Party_GetCount(party), highest = HighestLevel(party);
    for (int i = had; i < TEAM_LEAST && had > 0; i++) {
        Pokemon *of = Party_GetMonByIndex(party, (i - had) % had), *more;
        /* against the very first ones one has a single Pokemon */
        int level = highest - (highest < 7 ? 1 + i : i - had + 1), like = GetMonData(of, MON_DATA_SPECIES, NULL), species = 0;
        for (int k = 0; k < 6 && (species == 0 || HasSpecies(party, species)); k++) {
            species = pc_expansion_companion(trainerId, i + k * 100, like > SPECIES_ARCEUS ? SPECIES_RATTATA : like);
        }
        more = AllocMonZeroed(HEAP_ID_DEFAULT);
        CreateMon(more, species, level < 2 ? 2 : level, GetMonData(of, MON_DATA_HP_IV, NULL), TRUE, (s32)((u32)(trainerId * 6 + i) * 2654435761u), OT_ID_RANDOM_NO_SHINY, 0);
        Party_AddMon(party, more);
        Heap_Free(more);
    }
}

static void NewPokemon(Party *party, int trainerId, int trainerClass, BOOL chosen) {
    int count = Party_GetCount(party), always;
    BOOL boss = PcTrainers_IsBoss(trainerClass), found = FALSE;

    always = count == 0 ? 0 : (int)(((u32)trainerId * 3266489917u >> 16) % (u32)count);
    for (int k = 0; k < count && !boss && !chosen && trainerId != TRAINER_LANCE; k++) {
        int i = (always + k) % count;
        Pokemon *mon = Party_GetMonByIndex(party, i);
        int form, species = GetMonData(mon, MON_DATA_SPECIES, NULL);
        if (species > SPECIES_ARCEUS || IsRivalsStarter(mon, trainerClass) || (found && ((u32)(trainerId * 6 + i) * 2654435761u >> 16) % ONE_IN != 0)) {
            continue;
        }
        species = pc_expansion_for_trainer(trainerId, i, GetMonData(mon, MON_DATA_LEVEL, NULL), species, &form);
        if (species != 0) {
            Replace(mon, species, form);
            found = TRUE;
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

void PcTrainers_Change(Party *party, int trainerId, int trainerClass) {
    BOOL pack = pc_expansion_id() != 0 && pc_new_pokemon() != 0, chosen = FALSE;

    if (Party_GetCount(party) == 0) {
        return;
    }
    if (pack) {
        chosen = ChosenByHand(party, trainerId, trainerClass);
    }
    if (IsHarder(trainerId)) {
        FillTeam(party, trainerId);
        MakeStronger(party);
    }
    if (pack) {
        NewPokemon(party, trainerId, trainerClass, chosen);
    }
}
