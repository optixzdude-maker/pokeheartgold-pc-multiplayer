#include "move.h"

#include "global.h"

#include "constants/moves.h"
#include "constants/pokemon.h"

#include "filesystem.h"
#ifdef PLATFORM_PC
#include "platform_pc/expansion.h"
#endif

void LoadMoveTbl(MoveTbl *dest) {
#ifdef PLATFORM_PC
    MI_CpuFill8(dest, 0, (NUM_MOVES + 1) * sizeof(MoveTbl));
    ReadFromNarcMemberByIdPair(dest, NARC_poketool_waza_waza_tbl, 0, 0, (MOVE_SHADOW_FORCE + 1) * sizeof(MoveTbl));
    for (int i = 0; i <= NUM_MOVES; i++) {
        const void *own = i > MOVE_SHADOW_FORCE ? pc_expansion_member(NARC_poketool_waza_waza_tbl, i, NULL) : NULL;
        if (own != NULL) {
            MI_CpuCopy8(own, &dest[i], sizeof(MoveTbl));
        }
        if (pc_expansion_fairy_move(i)) {
            dest[i].type = TYPE_MYSTERY;
        }
    }
#else
    ReadFromNarcMemberByIdPair(dest, NARC_poketool_waza_waza_tbl, 0, 0, (NUM_MOVES + 1) * sizeof(MoveTbl));
#endif
}

u32 GetMoveAttr(u16 moveId, MoveAttr attrno) {
    MoveTbl movedata;
    LoadMoveEntry(moveId, &movedata);
    return GetMoveTblAttr(&movedata, attrno);
}

u8 GetMoveMaxPP(u16 moveId, u8 ppUps) {
    u8 pp;
    if (ppUps > 3) {
        ppUps = 3;
    }
    pp = GetMoveAttr(moveId, MOVEATTR_PP);
    return pp + ((pp * 20 * ppUps) / 100);
}

u32 GetMoveTblAttr(MoveTbl *moveTbl, MoveAttr attr) {
    switch (attr) {
    case MOVEATTR_EFFECT:
        return moveTbl->effect;
    case MOVEATTR_CLASS:
        return moveTbl->category;
    case MOVEATTR_POWER:
        return moveTbl->power;
    case MOVEATTR_TYPE:
        return moveTbl->type;
    case MOVEATTR_ACCURACY:
        return moveTbl->accuracy;
    case MOVEATTR_PP:
        return moveTbl->pp;
    case MOVEATTR_EFFECT_CHANCE:
        return moveTbl->effectChance;
    case MOVEATTR_RANGE:
        return moveTbl->range;
    case MOVEATTR_PRIORTY:
        return moveTbl->priority;
    case MOVEATTR_UNK9:
        return moveTbl->flags;
    case MOVEATTR_UNK10:
        return moveTbl->unkC;
    case MOVEATTR_CONTEST_TYPE:
        return moveTbl->contestType;
    default:
        return (u32)moveTbl;
    }
}

void LoadMoveEntry(u16 moveId, MoveTbl *moveTbl) {
#ifdef PLATFORM_PC
    if (moveId > MOVE_SHADOW_FORCE && pc_expansion_member(NARC_poketool_waza_waza_tbl, moveId, NULL) == NULL) {
        moveId = MOVE_NONE; // a move of a pack that is not there
    }
#endif
    ReadWholeNarcMemberByIdPair(moveTbl, NARC_poketool_waza_waza_tbl, moveId);
#ifdef PLATFORM_PC
    if (pc_expansion_fairy_move(moveId)) {
        moveTbl->type = TYPE_MYSTERY;
    }
#endif
}
