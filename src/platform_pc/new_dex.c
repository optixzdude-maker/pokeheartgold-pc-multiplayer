/*
 * new_dex.c - see new_dex.h.
 */
#include "new_dex.h"

#include "constants/maps.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "application/zukanlist/zkn_data/zukan_data.naix"

#include "expansion.h"
#include "filesystem.h"
#include "map_events.h"
#include "map_header.h"
#include "pokemon.h"
#include "save.h"
#include "save_wifi_history.h"
#include "wild_encounter.h"

#include <string.h>

#define JOHTO_COUNT 256

BOOL PcDex_IsNew(int species) {
    return species >= EXPANSION_FIRST && pc_species_exists(species);
}

BOOL PcDex_Has(int species, BOOL caught) {
    const u8 *bits = WiFiHistory_PcSpace(Save_WiFiHistory_Get(SaveData_Get()));
    int bit = (species - EXPANSION_FIRST) * 2 + (caught != 0);
    return (bits[bit / 8] >> (bit % 8)) & 1;
}

void PcDex_Set(int species, BOOL caught) {
    u8 *bits = WiFiHistory_PcSpace(Save_WiFiHistory_Get(SaveData_Get()));
    int bit = (species - EXPANSION_FIRST) * 2;
    bits[bit / 8] |= (caught ? 3 : 1) << (bit % 8);
    SaveSubstruct_UpdateCRC(SAVE_WIFI_HISTORY);
}

int PcDex_Number(int species, BOOL national) {
    return (national ? NATIONAL_DEX_COUNT : JOHTO_COUNT) + species - EXPANSION_FIRST + 1;
}

/* the ROM's species that is most nearly as high */
static int AsHigh(const u32 *heights, u32 height) {
    int best = 1;
    for (int i = 2; i <= NATIONAL_DEX_COUNT; i++) {
        int d = (int)heights[i] - (int)height, b = (int)heights[best] - (int)height;
        if (d * d < b * b) {
            best = i;
        }
    }
    return best;
}

static BOOL BelongsTo(int species, int member) {
    static const u8 types[] = { TYPE_NORMAL, TYPE_FIGHTING, TYPE_FLYING, TYPE_POISON, TYPE_GROUND, TYPE_ROCK, TYPE_BUG, TYPE_GHOST, TYPE_STEEL, TYPE_FIRE,
        TYPE_WATER, TYPE_GRASS, TYPE_ELECTRIC, TYPE_PSYCHIC, TYPE_ICE, TYPE_DRAGON, TYPE_DARK };
    if (member >= NARC_zukan_data_sort_order_types_normal && member <= NARC_zukan_data_sort_order_types_dark) {
        int type = types[member - NARC_zukan_data_sort_order_types_normal];
        return GetMonBaseStat(species, BASE_TYPE1) == type || GetMonBaseStat(species, BASE_TYPE2) == type;
    }
    if ((member >= NARC_zukan_data_sort_order_letters_a && member <= NARC_zukan_data_sort_order_letters_z) || member >= NARC_zukan_data_sort_order_letter_groups_abc) {
        const u16 *name = pc_expansion_text(237, species, NULL);
        int letter = name == NULL ? -1 : name[0] - 0x12B; /* A */
        return member <= NARC_zukan_data_sort_order_letters_z ? letter == member - NARC_zukan_data_sort_order_letters_a
                                                             : letter >= 0 && letter / 3 == member - NARC_zukan_data_sort_order_letter_groups_abc;
    }
    return member >= NARC_zukan_data_sort_order_dex_order_national && member <= NARC_zukan_data_sort_order_dex_order_shortest;
}

/* by height or weight, both ways */
static void Sort(u16 *list, int n, int member, enum HeapID heapID) {
    BOOL tall = member == NARC_zukan_data_sort_order_dex_order_tallest || member == NARC_zukan_data_sort_order_dex_order_shortest;
    BOOL up = member == NARC_zukan_data_sort_order_dex_order_shortest || member == NARC_zukan_data_sort_order_dex_order_lightest;
    u32 size;
    u32 *values = AllocAndReadWholeNarcMemberByIdPair(NARC_application_zukanlist_zkn_data_zukan_data,
        tall ? NARC_zukan_data_mon_stats_height : NARC_zukan_data_mon_stats_weight, heapID);
    size = GetNarcMemberSizeByIdPair(NARC_application_zukanlist_zkn_data_zukan_data, tall ? NARC_zukan_data_mon_stats_height : NARC_zukan_data_mon_stats_weight);
    values = PcDex_Extend(values, tall ? NARC_zukan_data_mon_stats_height : NARC_zukan_data_mon_stats_weight, &size, heapID);
    for (int i = 1; i < n; i++) {
        u16 species = list[i];
        int j;
        for (j = i; j > 0 && (up ? values[list[j - 1]] > values[species] : values[list[j - 1]] < values[species]); j--) {
            list[j] = list[j - 1];
        }
        list[j] = species;
    }
    Heap_Free(values);
}

void *PcDex_Extend(void *data, int member, u32 *size, enum HeapID heapID) {
    int item = member <= NARC_zukan_data_mon_stats_weight ? 4 : 2, n = (int)(*size / item), species;
    u8 *out;

    if (pc_expansion_id() == 0) {
        return data;
    }
    if (member < NARC_zukan_data_sort_order_dex_order_national) { /* a value for each species */
        u32 *heights = AllocAndReadWholeNarcMemberByIdPair(NARC_application_zukanlist_zkn_data_zukan_data, NARC_zukan_data_mon_stats_height, heapID);
        out = Heap_Alloc(heapID, PC_DEX_ENTRIES * item);
        memset(out, 0, PC_DEX_ENTRIES * item);
        memcpy(out, data, *size < (u32)(PC_DEX_ENTRIES * item) ? *size : (u32)(PC_DEX_ENTRIES * item));
        for (species = EXPANSION_FIRST; species <= EXPANSION_LAST; species++) {
            if (!PcDex_IsNew(species)) {
                continue;
            }
            if (member == NARC_zukan_data_mon_stats_height) {
                ((u32 *)out)[species] = pc_expansion_height(species);
            } else if (member == NARC_zukan_data_mon_stats_weight) {
                ((u32 *)out)[species] = pc_expansion_weight(species);
            } else {
                ((u16 *)out)[species] = ((u16 *)data)[AsHigh(heights, pc_expansion_height(species))];
            }
        }
        *size = PC_DEX_ENTRIES * item;
        Heap_Free(heights);
    } else {
        out = Heap_Alloc(heapID, PC_DEX_ENTRIES * item);
        n = n > 500 ? 500 : n;
        memcpy(out, data, n * item);
        for (species = EXPANSION_FIRST; species <= EXPANSION_LAST; species++) {
            if (PcDex_IsNew(species) && BelongsTo(species, member)) {
                ((u16 *)out)[n++] = species;
            }
        }
        if (member >= NARC_zukan_data_sort_order_dex_order_heaviest && member <= NARC_zukan_data_sort_order_dex_order_shortest) {
            Sort((u16 *)out, n, member, heapID);
        }
        *size = n * item;
    }
    Heap_Free(data);
    return out;
}

static BOOL SlotsHave(int map, const EncounterDataSlot *slots, int count, int species) {
    for (int i = 0; i < count; i++) {
        for (int level = slots[i].level_min; slots[i].species != 0 && level <= slots[i].level_max; level++) {
            if ((level == slots[i].level_min || i == 0 || level != slots[i - 1].level_max) && pc_expansion_is_wild(map, level, TRUE, species)) {
                return TRUE;
            }
        }
    }
    return FALSE;
}

/* As the game would pick it, on land, on the water and with the rods. */
static BOOL LivesOn(int map, int species) {
    EncounterData data;
    int legend, level;
    if (!MapHeader_HasWildEncounters(map)) {
        return FALSE;
    }
    for (int i = 0; pc_expansion_legend(map, i, &legend, &level); i++) {
        if (legend == species) {
            return TRUE;
        }
    }
    WildEncounters_ReadFromNarc(&data, map);
    for (int i = 0; data.encounterRate_walking != 0 && i < NUM_ENCOUNTERS_LAND; i++) {
        level = data.landSlots.levels[i];
        if ((i == 0 || level != data.landSlots.levels[i - 1]) && pc_expansion_is_wild(map, level, FALSE, species)) {
            return TRUE;
        }
    }
    return (data.encounterRate_surfing != 0 && SlotsHave(map, data.surfSlots, NUM_ENCOUNTERS_SURF, species))
        || (data.encounterRate_oldRod != 0 && SlotsHave(map, data.oldRodSlots, NUM_ENCOUNTERS_FISH, species))
        || (data.encounterRate_goodRod != 0 && SlotsHave(map, data.goodRodSlots, NUM_ENCOUNTERS_FISH, species))
        || (data.encounterRate_superRod != 0 && SlotsHave(map, data.superRodSlots, NUM_ENCOUNTERS_FISH, species));
}

void PcDex_AddAreas(s32 **areas, s32 *count, int species, const u16 *areaMaps, int areaCount, BOOL byPlace, enum HeapID heapID) {
    static int sOf;                      /* the species the maps are of */
    static u8 sLives[MAP_ID_MAX];
    s32 *list;
    int n = *count - 1;                  /* without the 0 */

    if (pc_expansion_id() == 0) {
        return;
    }
    if (sOf != species) {
        for (int map = 0; map < MAP_ID_MAX; map++) {
            sLives[map] = LivesOn(map, species);
        }
        sOf = species;
    }
    list = Heap_Alloc(heapID, (n + areaCount + 1) * sizeof *list);
    memcpy(list, *areas, n * sizeof *list);
    for (int area = 1; area < areaCount; area++) {   /* 0 is none */
        BOOL lives = !byPlace && sLives[areaMaps[area]];
        for (int map = 0; byPlace && !lives && map < MAP_ID_MAX; map++) {
            lives = sLives[map] && (map == areaMaps[area] || (MapHeader_GetMapSec(map) == MapHeader_GetMapSec(areaMaps[area]) && !MapHeader_MapIsOnMainMatrix(map)));
        }
        for (int i = 0; lives && i < n; i++) {
            lives = list[i] != area;
        }
        if (lives) {
            list[n++] = area;
        }
    }
    list[n] = 0;
    Heap_Free(*areas);
    *areas = list;
    *count = n + 1;
}
