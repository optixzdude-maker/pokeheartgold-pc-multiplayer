/* wide_chosen.c - see wide_chosen.h. */
#include "wide_chosen.h"

#include <string.h>

#include "global.h"

#include "constants/items.h"
#include "constants/moves.h"

#include "filesystem.h"
#include "filesystem_files_def.h"
#include "item.h"
#include "msgdata.h"
#include "pm_string.h"
#include "pokemon.h"
#include "pokemon_icon_idx.h"
#include "pokepic.h"

#include "wide_menu.h"

PcChosen g_pc_chosen;

static u32 s_file[0x4000 / 4], s_colours[0x1000 / 4];

static BOOL load(NarcId narc, s32 member, u32 *to, u32 size) {
    if (GetNarcMemberSizeByIdPair(narc, member) > size) {
        return FALSE;
    }
    ReadWholeNarcMemberByIdPair(to, narc, member);
    return TRUE;
}

/* The picture w tiles wide and h high at the start of the file. `in_rows`: its
 * tiles are not one after the other, but the picture is stored row by row, as
 * those of the Pokemon. */
static void picture(uint32_t *to, int w, int h, NarcId narc, s32 tiles, s32 colours, int palette, BOOL in_rows) {
    NNSG2dCharacterData *image;
    NNSG2dPaletteData *pal;

    memset(to, 0, (size_t)(w * h * 64) * sizeof *to);
    if (!load(narc, tiles, s_file, sizeof s_file) || !load(narc, colours, s_colours, sizeof s_colours)
        || !NNS_G2dGetUnpackedCharacterData(s_file, &image) || !NNS_G2dGetUnpackedPaletteData(s_colours, &pal)) {
        return;
    }
    const u8 *pixels = image->pRawData;
    const u16 *rgb = (const u16 *)pal->pRawData + 16 * palette;
    int row = w * 4;
    if (in_rows) {
        UnscanPokepic(image->pRawData, narc);
        row = image->W * 4;
    }
    for (int y = 0; y < h * 8; y++) {
        for (int x = 0; x < w * 8; x++) {
            u32 at = in_rows ? (u32)(y * row + x / 2) : (u32)((y / 8 * w + x / 8) * 32 + y % 8 * 4 + x % 8 / 2);
            if (at >= image->szByte) {
                return;
            }
            int c = pixels[at] >> (x & 1) * 4 & 15;
            if (c != 0) {
                u32 r = rgb[c] & 31, g = rgb[c] >> 5 & 31, b = rgb[c] >> 10 & 31;
                to[y * w * 8 + x] = 0xFF000000u | (r << 3 | r >> 2) | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2) << 16;
            }
        }
    }
}

void pc_wide_choose(void *chosen, int heap) {
    static u32 s_known[4];
    static Pokemon *s_mon;
    Pokemon *mon = chosen;
    PcChosen *c = &g_pc_chosen;

    if (mon == NULL || GetMonData(mon, MON_DATA_SPECIES, NULL) == SPECIES_NONE) {
        c->there = false;
        s_mon = NULL;
        return;
    }
    u32 now[4] = { GetMonData(mon, MON_DATA_PERSONALITY, NULL), GetMonData(mon, MON_DATA_SPECIES_OR_EGG, NULL) | GetMonData(mon, MON_DATA_FORM, NULL) << 16,
        GetMonData(mon, MON_DATA_HELD_ITEM, NULL), 0 };
    for (int i = 0; i < 4; i++) {
        c->move[i].pp = GetMonData(mon, MON_DATA_MOVE1_PP + i, NULL);
        now[3] = now[3] * 1009 + GetMonData(mon, MON_DATA_MOVE1 + i, NULL);
    }
    if (c->there && s_mon == mon && memcmp(now, s_known, sizeof now) == 0) {
        return;
    }
    s_mon = mon;
    memcpy(s_known, now, sizeof now);
    c->there = true;

    PokepicTemplate face;
    GetPokemonSpriteCharAndPlttNarcIds(&face, mon, MON_PIC_FACING_FRONT);
    picture(c->face, 10, 10, face.narcID, face.charDataID, face.palDataID, 0, TRUE);
    const BOOL egg = GetMonData(mon, MON_DATA_IS_EGG, NULL);
    picture(c->icon, 4, 4, NARC_poketool_icongra_poke_icon, Pokemon_GetIconNaix(mon), GetMonIconPlttNaix(),
        Pokemon_GetIconPalette(mon), FALSE);

    String *text = String_New(64, heap);
    GetMonData(mon, MON_DATA_NICKNAME_STRING, text);
    pc_wide_name(c->name, text->data, text->size);
    const u16 item = egg ? ITEM_NONE : now[2];
    c->holds = item != ITEM_NONE;
    if (c->holds) {
        GetItemNameIntoString(text, item, heap);
        pc_wide_name(c->item, text->data, text->size);
        picture(c->thing, 4, 4, NARC_itemtool_itemdata_item_icon, GetItemIndexMapping(item, ITEMNARC_NCGR), GetItemIndexMapping(item, ITEMNARC_NCLR), 0, FALSE);
    }
    String_Delete(text);
    c->moves = 0;
    for (int i = 0; i < 4 && !egg; i++) {
        u16 move = GetMonData(mon, MON_DATA_MOVE1 + i, NULL);
        if (move == MOVE_NONE) {
            break;
        }
        text = GetMoveName(move, heap);
        pc_wide_name(c->move[i].name, text->data, text->size);
        String_Delete(text);
        c->move[i].most = GetMonData(mon, MON_DATA_MOVE1_MAX_PP + i, NULL);
        c->moves++;
    }
}
