/*
 * expansion.c - see expansion.h.
 */
#include "expansion.h"
#include "characters.h"
#include "constants/moves.h"
#include "platform_pc.h"
#include "party.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "save.h"
#include "save_arrays.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define X_TEXT         0xF001
#define X_FORMS        0xF002
#define X_ICON_PALETTE 0xF003
#define X_CRY          0xF005
#define X_BABY         0xF006
#define X_WEIGHT       0xF007
#define X_MEGA         0xF008
#define X_RETYPED      0xF009
#define X_WILD         0xF00A
#define X_LEARNSET     0xF00B
#define X_EVO          0xF00C
#define X_ABILITIES    0xF00D
#define X_ITEM         0xF00E
#define X_SIDE_EFFECTS 0xF00F
#define X_COMMANDS     0xF010
#define X_LEGENDS      0xF011
#define X_MOVE_KIND    0xF012
#define X_HIDDEN       0xF013
#define HIDDEN_ONE_IN  10 /* wild Pokemon that have their hidden ability */
#define PACK_VERSION   2
#define WILD_PER_MAP   8
#define FIRST_SIDE_EFFECT 145
#define FIRST_COMMAND  1225

#define NARC_PERSONAL 2

typedef struct {
    u16 species;
    u8 level, water;
    u16 form;
} WildEntry;

typedef struct {
    u32 archive, member, offset, size;
} Entry;

static u8 *s_data;
static const Entry *s_entries;
static u32 s_count, s_id;

void pc_expansion_load(void) {
    char path[1100];
    FILE *f;
    long size;
    snprintf(path, sizeof path, "%s/expansion.pak", pc_install_base_dir());
    f = fopen(path, "rb");
    if (f == NULL) {
        return;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    rewind(f);
    s_data = size > 16 ? malloc((size_t)size) : NULL;
    if (s_data == NULL || fread(s_data, 1, (size_t)size, f) != (size_t)size || memcmp(s_data, "PHGX", 4) != 0 || ((u32 *)s_data)[1] != PACK_VERSION
        || ((u32 *)s_data)[2] > ((u32)size - 16) / sizeof(Entry)) {
        pc_warn("expansion: %s is damaged or of another version, not used", path);
        free(s_data);
        s_data = NULL;
        fclose(f);
        return;
    }
    fclose(f);
    s_entries = (const Entry *)(s_data + 16);
    s_count = ((u32 *)s_data)[2];
    for (u32 i = 0; i < s_count; i++) {
        if (s_entries[i].offset > (u32)size || s_entries[i].size > (u32)size - s_entries[i].offset) {
            pc_warn("expansion: %s is damaged, not used", path);
            free(s_data);
            s_data = NULL;
            s_count = 0;
            return;
        }
    }
    s_id = 2166136261u;            /* FNV-1a */
    for (long i = 0; i < size; i++) {
        s_id = (s_id ^ s_data[i]) * 16777619u;
    }
    s_id |= s_id == 0;
    pc_log("expansion: %s, %u entries, %08X", path, (unsigned)s_count, (unsigned)s_id);
}

u32 pc_expansion_id(void) {
    return s_id;
}

static const void *Find(u32 archive, u32 member, u32 *size) {
    u32 lo = 0, hi = s_count;
    while (lo < hi) {
        u32 mid = (lo + hi) / 2;
        const Entry *e = &s_entries[mid];
        if (e->archive < archive || (e->archive == archive && e->member < member)) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (lo == s_count || s_entries[lo].archive != archive || s_entries[lo].member != member) {
        return NULL;
    }
    if (size != NULL) {
        *size = s_entries[lo].size;
    }
    return s_data + s_entries[lo].offset;
}

const void *pc_expansion_member(int narcId, s32 member, u32 *size) {
    const void *own = pc_character_member(narcId, member, size);
    return own != NULL ? own : s_count == 0 ? NULL : Find((u32)narcId, (u32)member, size);
}

const u16 *pc_expansion_text(int bank, u32 num, u32 *length) {
    u32 size;
    const u16 *text = s_count == 0 ? NULL : Find(X_TEXT, (u32)bank << 16 | num, &size);
    if (text != NULL && length != NULL) {
        *length = size / 2;
    }
    return text;
}

BOOL pc_expansion_has(int species) {
    return species > 507 && pc_expansion_member(NARC_PERSONAL, species, NULL) != NULL;
}

BOOL pc_species_exists(int species) {
    return species > 0 && (species <= 493 || (species >= EXPANSION_FIRST && species <= EXPANSION_LAST && pc_expansion_has(species)));
}

int pc_expansion_form_count(int species) {
    u32 size;
    return s_count != 0 && Find(X_FORMS, (u32)species, &size) != NULL ? (int)(size / 2) : 0;
}

int pc_expansion_form(int species, int form) {
    u32 size;
    const u16 *forms = s_count == 0 || form <= 0 ? NULL : Find(X_FORMS, (u32)species, &size);
    if (forms == NULL || (u32)form > size / 2 || forms[form - 1] == 0) {
        return species;
    }
    return forms[form - 1];
}

int pc_expansion_icon_palette(int species) {
    const u8 *p = s_count == 0 ? NULL : Find(X_ICON_PALETTE, (u32)species, NULL);
    return p != NULL ? *p : -1;
}

u32 pc_expansion_weight(int species) {
    const u32 *p = s_count == 0 ? NULL : Find(X_WEIGHT, (u32)species, NULL);
    return p != NULL ? *p : 0;
}

u32 pc_expansion_height(int species) {
    const u32 *p = s_count == 0 ? NULL : Find(X_WEIGHT, (u32)species, NULL);
    return p != NULL ? p[1] : 0;
}

const void *pc_expansion_cry(int species) {
    return s_count == 0 ? NULL : Find(X_CRY, (u32)species, NULL);
}

int pc_expansion_baby(int species) {
    const u16 *p = s_count == 0 ? NULL : Find(X_BABY, (u32)species, NULL);
    return p != NULL ? *p : 0;
}

/* {species, stone, form before, form after}, sorted */
static const u16 *Megas(u32 *count) {
    u32 size = 0;
    const u16 *m = s_count == 0 ? NULL : Find(X_MEGA, 0, &size);
    *count = size / 8;
    return m;
}

int pc_expansion_mega_form(int species, int item, int form) {
    u32 n;
    const u16 *m = Megas(&n);
    for (u32 i = 0; i < n; i++, m += 4) {
        if (m[0] == species && m[1] == item && m[2] == form) {
            return m[3];
        }
    }
    return 0;
}

int pc_expansion_unmega_form(int species, int form) {
    u32 n;
    const u16 *m = Megas(&n);
    for (u32 i = 0; i < n; i++, m += 4) {
        if (m[0] == species && m[3] == form) {
            return m[2];
        }
    }
    return form;
}

BOOL pc_expansion_is_mega(int species, int form) {
    return pc_expansion_unmega_form(species, form) != form;
}

BOOL pc_expansion_battle_form(int species, int form) {
    return (form == 1 && (species == 731 || species == 796 || species == 828 || species == 925 || species == 927 || species == 1014 || species == 895)) || (species == 824 && form >= 7)
        || (species == 895 && form == 2) || (species == 768 && form == 4) || (species == 1074 && form >= 1);
}

BOOL pc_expansion_is_primal(int species, int form) {
    return (species == SPECIES_KYOGRE || species == SPECIES_GROUDON) && form == 1;
}

const void *pc_expansion_item(int item) {
    return item <= 536 || s_count == 0 ? NULL : Find(X_ITEM, (u32)item, NULL);
}

BOOL pc_expansion_is_stone(int item) {
    return pc_expansion_item(item) != NULL;
}

int pc_expansion_stone(int index) {
    static int first = -1;
    if (s_count == 0) {
        return 0;
    }
    if (first < 0) {
        for (first = 0; first < (int)s_count && s_entries[first].archive < X_ITEM; first++) {
        }
    }
    index += first;
    return index < (int)s_count && s_entries[index].archive == X_ITEM ? (int)s_entries[index].member : 0;
}

const u16 *pc_expansion_learnset(int species, u32 *size) {
    *size = 0;
    return s_count == 0 ? NULL : Find(X_LEARNSET, (u32)species, size);
}

const u16 *pc_expansion_evolutions(int species, u32 *size) {
    *size = 0;
    return s_count == 0 ? NULL : Find(X_EVO, (u32)species, size);
}

int pc_expansion_ability(int species, int low) {
    const u16 *p = s_count == 0 || species <= 507 ? NULL : Find(X_ABILITIES, (u32)species, NULL);
    for (int i = 0; p != NULL && i < 2; i++) {
        if (p[i] > 255 && (p[i] & 255) == low) {
            return p[i];
        }
    }
    if (pc_expansion_hidden(species) > 255 && (pc_expansion_hidden(species) & 255) == low) {
        return pc_expansion_hidden(species);
    }
    return low;
}

int pc_expansion_hidden(int resolvedSpecies) {
    u32 size = 0;
    const u16 *p = s_count == 0 ? NULL : Find(X_HIDDEN, 0, &size);
    return resolvedSpecies > 0 && (u32)resolvedSpecies < size / 2 ? p[resolvedSpecies] : 0;
}

void pc_expansion_hide_ability(Pokemon *mon, u32 random) {
    u8 bit = 1;
    if (random % HIDDEN_ONE_IN == 0 && pc_expansion_hidden(pc_expansion_form(GetMonData(mon, MON_DATA_SPECIES, NULL), GetMonData(mon, MON_DATA_FORM, NULL))) != 0) {
        SetMonData(mon, MON_DATA_UNUSED_113, &bit);
        UpdateMonAbility(mon);
    }
}

int pc_expansion_side_effect(int index) {
    u32 size = 0;
    const u16 *p = s_count == 0 ? NULL : Find(X_SIDE_EFFECTS, 0, &size);
    return index >= FIRST_SIDE_EFFECT && (u32)(index - FIRST_SIDE_EFFECT) < size / 2 ? p[index - FIRST_SIDE_EFFECT] : 0;
}

int pc_expansion_command_size(int command) {
    u32 size = 0;
    const u16 *p = s_count == 0 ? NULL : Find(X_COMMANDS, 0, &size);
    return command >= FIRST_COMMAND && (u32)(command - FIRST_COMMAND) < size / 2 ? p[command - FIRST_COMMAND] : 1;
}

int pc_expansion_move_kind(int move) {
    const u16 *p = s_count == 0 ? NULL : Find(X_MOVE_KIND, (u32)move, NULL);
    return p != NULL ? *p : 0;
}

typedef struct {
    u16 species;
    u8 form, weight;
} Home;

typedef struct {
    u16 map, water, first, count;
} Habitat;

#include "habitats.inc"

#define COUNT(array) ((int)(sizeof(array) / sizeof((array)[0])))

/* where habitats.txt has it, else where the pack has it */
static int LegendHome(int species, int map) {
    for (int i = 0; i < COUNT(sLegendHomes); i++) {
        if (sLegendHomes[i][0] == species) {
            return sLegendHomes[i][1];
        }
    }
    return map;
}

BOOL pc_expansion_legend(int map, int index, int *species, int *level) {
    u32 size = 0;
    const u16 *p = s_count == 0 ? NULL : Find(X_LEGENDS, 0, &size);
    for (u32 i = 0; i < size / 6; i++, p += 3) {
        if (LegendHome(p[0], p[1]) == map && index-- == 0) {
            *species = p[0];
            *level = p[2];
            return TRUE;
        }
    }
    return FALSE;
}

/* the females of these have form 1, with a look or stats of their own */
BOOL pc_expansion_form_by_gender(int species) {
    static const u16 list[] = { 571, 642, 643, 718, 728, 926, 952, 966 };
    for (int i = 0; s_count != 0 && i < (int)(sizeof(list) / sizeof(list[0])); i++) {
        if (list[i] == species) {
            return TRUE;
        }
    }
    return FALSE;
}

BOOL pc_expansion_types(int species, u8 *type1, u8 *type2) {
    u32 size = 0;
    const u16 *p = s_count == 0 ? NULL : Find(X_RETYPED, 0, &size);
    for (u32 i = 0; i < size / 6; i++, p += 3) {
        if (p[0] == species) {
            *type1 = p[1];
            *type2 = p[2];
            return TRUE;
        }
    }
    return FALSE;
}

BOOL pc_expansion_fairy_move(int move) {
    return s_count != 0 && (move == MOVE_CHARM || move == MOVE_SWEET_KISS || move == MOVE_MOONLIGHT);
}

int pc_new_pokemon(void); /* config_pc.c */

typedef struct {
    int entry, weight; /* in the pack's list */
} Found;

/* the pack's entry of each of sHomes, -1: it has none */
static const s16 *HomeEntries(const WildEntry *w, u32 size) {
    static s16 entries[COUNT(sHomes)];
    static BOOL made;
    for (int i = 0; !made && i < COUNT(sHomes); i++) {
        entries[i] = -1;
        for (u32 k = 0; k < size / sizeof *w; k++) {
            if (w[k].species == sHomes[i].species && w[k].form == sHomes[i].form) {
                entries[i] = (s16)k;
                break;
            }
        }
    }
    made = TRUE;
    return entries;
}

static const Habitat *HabitatOf(int map, BOOL water) {
    for (int i = 0; i < COUNT(sHabitats); i++) {
        if (sHabitats[i].map == map && sHabitats[i].water == (water != 0)) {
            return &sHabitats[i];
        }
    }
    return NULL;
}

/* a map without a list of its own: the few whose number, mixed with the map's, comes first */
static int WildByNumber(const WildEntry *w, u32 size, int map, int level, BOOL water, Found found[WILD_PER_MAP]) {
    u32 best[WILD_PER_MAP];
    int n = 0;
    for (u32 i = 0; i < size / sizeof *w; i++) {
        u32 h = ((w[i].species + w[i].form * 4096u) * 2654435761u) ^ ((u32)map * 2246822519u);
        int k;
        if (w[i].level > level || w[i].water != (water != 0)) {
            continue;
        }
        h ^= h >> 15;
        h *= 3266489917u;
        h ^= h >> 13;
        for (k = 0; k < n && best[k] < h; k++) {
        }
        if (k == WILD_PER_MAP) {
            continue;
        }
        n = n < WILD_PER_MAP ? n + 1 : n;
        for (int m = n - 1; m > k; m--) {
            best[m] = best[m - 1];
            found[m] = found[m - 1];
        }
        best[k] = h;
        found[k] = (Found) { (int)i, 1 };
    }
    return n;
}

/* Who lives there (tools/expansion/habitats.txt) and is not too strong for the level.
   The same for every player: nothing here may depend on more than the map and the level. */
static int WildOfMap(const WildEntry *w, u32 size, int map, int level, BOOL water, Found found[WILD_PER_MAP]) {
    const Habitat *habitat = HabitatOf(map, water);
    const s16 *entries;
    int n = 0;
    if (habitat == NULL) {
        return WildByNumber(w, size, map, level, water, found);
    }
    entries = HomeEntries(w, size);
    for (int i = habitat->first; i < habitat->first + habitat->count && n < WILD_PER_MAP; i++) {
        if (entries[i] >= 0 && w[entries[i]].level <= level) {
            found[n++] = (Found) { entries[i], sHomes[i].weight };
        }
    }
    return n;
}

BOOL pc_expansion_is_wild(int map, int level, BOOL water, int species) {
    u32 size = 0;
    Found found[WILD_PER_MAP];
    int n;
    const WildEntry *w = s_count == 0 || pc_new_pokemon() <= 0 ? NULL : Find(X_WILD, 0, &size);
    n = w == NULL ? 0 : WildOfMap(w, size, map, level, water, found);
    while (n > 0) {
        if (w[found[--n].entry].species == species) {
            return TRUE;
        }
    }
    return FALSE;
}

int pc_expansion_wild(int map, int level, BOOL water, u32 random, int *form) {
    u32 size = 0;
    Found found[WILD_PER_MAP];
    int n, total = 0, pick;
    const WildEntry *w = s_count == 0 ? NULL : Find(X_WILD, 0, &size);
    if (w == NULL || (int)(random % 100) >= pc_new_pokemon()) {
        return 0;
    }
    n = WildOfMap(w, size, map, level, water, found);
    for (int i = 0; i < n; i++) {
        total += found[i].weight;
    }
    if (total == 0) {
        return 0;
    }
    pick = (int)(random / 100 % (u32)total);
    for (n = 0; pick >= found[n].weight; n++) {
        pick -= found[n].weight;
    }
    w += found[n].entry;
    *form = w->form;
    return w->species;
}

static int Strength(int species, int form) {
    BASE_STATS *stats = AllocAndLoadMonPersonal(pc_expansion_form(species, form), HEAP_ID_DEFAULT);
    int sum = stats->hp + stats->atk + stats->def + stats->speed + stats->spatk + stats->spdef;
    FreeMonPersonal(stats);
    return sum;
}

static BOOL SharesType(int a, int formA, int b) {
    BASE_STATS *one = AllocAndLoadMonPersonal(pc_expansion_form(a, formA), HEAP_ID_DEFAULT);
    BASE_STATS *two = AllocAndLoadMonPersonal(b, HEAP_ID_DEFAULT);
    BOOL ret = one->types[0] == two->types[0] || one->types[0] == two->types[1] || one->types[1] == two->types[0] || one->types[1] == two->types[1];
    FreeMonPersonal(one);
    FreeMonPersonal(two);
    return ret;
}

int pc_expansion_for_trainer(int trainer, int slot, int level, int species, int *form) {
    u32 size = 0, h = ((u32)trainer * 8 + slot) * 2654435761u;
    const WildEntry *w = s_count == 0 ? NULL : Find(X_WILD, 0, &size);
    int n = (int)(size / sizeof *w), strength;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    if (n == 0) {
        return 0;
    }
    /* the first in this trainer's order that is about as strong and of a type of the old one;
       if there is none, less alike, and at last of any type */
    strength = Strength(species, 0);
    for (int pass = 0; pass < 4; pass++) {
        for (int i = 0; i < n; i++) {
            const WildEntry *e = &w[(h / 100 + (u32)i * (n % 7 == 0 ? 11 : 7)) % (u32)n];
            int d;
            if (e->level > level) {
                continue;
            }
            d = Strength(e->species, e->form) - strength;
            if (d > (pass == 0 ? -50 : pass == 3 ? -300 : -110) && d < (pass == 0 ? 40 : 60) && (pass >= 2 || SharesType(e->species, e->form, species))) {
                *form = e->form;
                return e->species;
            }
        }
    }
    return 0;
}

/* No legends, and none that only does something odd: Ditto, Unown, Wobbuffet, Smeargle, Wynaut. */
static BOOL IsOrdinary(int species) {
    static const u16 k_not[] = { 132, 144, 145, 146, 150, 151, 201, 202, 235, 243, 244, 245, 249, 250, 251, 360 };
    for (unsigned i = 0; i < NELEMS(k_not); i++) {
        if (k_not[i] == species) {
            return FALSE;
        }
    }
    return species < 377 || (species > 386 && species < 480);
}

int pc_expansion_companion(int trainer, int slot, int species) {
    u32 h = ((u32)trainer * 8 + slot) * 2246822519u;
    int strength = Strength(species, 0);
    h ^= h >> 15;
    h *= 2654435761u;
    h ^= h >> 13;
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < SPECIES_ARCEUS; i++) {
            int other = (int)((h % SPECIES_ARCEUS + (u32)i * 7) % SPECIES_ARCEUS) + 1, d; /* 493 = 17 * 29: all of them */
            if (other == species || !IsOrdinary(other)) {
                continue;
            }
            d = Strength(other, 0) - strength;
            if (d > (pass == 0 ? -45 : -90) && d <= (pass == 0 ? 15 : 35) && SharesType(other, 0, species)) {
                return other;
            }
        }
    }
    return species;
}

static BOOL Unknown(BoxPokemon *mon) {
    return GetBoxMonData(mon, MON_DATA_SPECIES_EXISTS, NULL) && GetBoxMonData(mon, MON_DATA_SPECIES, NULL) > SPECIES_ARCEUS
        && GetBoxMonData(mon, MON_DATA_SPECIES, NULL) < 2000 && !pc_species_exists(GetBoxMonData(mon, MON_DATA_SPECIES, NULL));
}

void pc_expansion_check_save(struct SaveData *save) {
    Party *party = SaveArray_Party_Get(save);
    PCStorage *storage = SaveArray_PCStorage_Get(save);
    int found = 0;
    for (int i = 0; i < Party_GetCount(party); i++) {
        found += Unknown(Mon_GetBoxMon(Party_GetMonByIndex(party, i)));
    }
    for (int i = 0; i < NUM_BOXES * MONS_PER_BOX; i++) {
        found += Unknown(PCStorage_GetMonByIndexPair(storage, i / MONS_PER_BOX, i % MONS_PER_BOX));
    }
    if (found != 0) {
        pc_fatal("This save has %d Pokemon that need the file expansion.pak. Put it in the game's folder and start again. Your save was not changed.", found);
    }
}
