/*
 * expansion.c - see expansion.h.
 */
#include "expansion.h"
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
#define WILD_PER_MAP   4
#define X_TEXT_ITEM(i) (222u << 16 | (u32)(i))

#define NARC_PERSONAL 2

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
    if (s_data == NULL || fread(s_data, 1, (size_t)size, f) != (size_t)size || memcmp(s_data, "PHGX", 4) != 0 || ((u32 *)s_data)[1] != 1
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
    return s_count == 0 ? NULL : Find((u32)narcId, (u32)member, size);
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

BOOL pc_expansion_is_stone(int item) {
    return item > 536 && s_count != 0 && Find(X_TEXT, X_TEXT_ITEM(item), NULL) != NULL;
}

int pc_expansion_stone(int index) {
    for (int item = 537; item < 1024; item++) {
        if (pc_expansion_is_stone(item) && index-- == 0) {
            return item;
        }
    }
    return 0;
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

int pc_expansion_wild(int map, int level, BOOL water, u32 random) {
    struct { u16 species; u8 level, water; } const *w;
    u32 size = 0, best[WILD_PER_MAP];
    int species[WILD_PER_MAP], n = 0;
    w = s_count == 0 ? NULL : Find(X_WILD, 0, &size);
    if (w == NULL || (int)(random % 100) >= pc_new_pokemon()) {
        return 0;
    }
    /* the few whose number, mixed with the map's, comes first */
    for (u32 i = 0; i < size / 4; i++) {
        u32 h = (w[i].species * 2654435761u) ^ ((u32)map * 2246822519u);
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
            species[m] = species[m - 1];
        }
        best[k] = h;
        species[k] = w[i].species;
    }
    return n == 0 ? 0 : species[random / 100 % n];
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
