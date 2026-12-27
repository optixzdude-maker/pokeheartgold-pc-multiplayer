/*
 * mega.c - see mega.h.
 *
 * A Mega Evolution is a form of the species (expansion.c) held for the rest of
 * the battle. The form of the party's Pokemon changes on every machine, so
 * "this trainer already did it" is read from the party.
 */
#include "mega.h"

#include <stdio.h>

#include "battle/battle_controller.h"
#include "battle/battle_system.h"
#include "battle/battle_util.h"
#include "constants/battle_subscript.h"
#include "constants/moves.h"
#include "constants/sndseq.h"
#include "constants/species.h"

#include "expansion.h"
#include "expansion_ids.h"
#include "party.h"
#include "powers.h"
#include "pokemon.h"
#include "sound_playback.h"
#include "system.h"

#define INPUT_COMPUTER      1   /* OpponentData.inputMode */
#define MESSAGE_FORM_CHANGE 721 /* "... transformed!", of a wild one, of the foe's */
#define MESSAGE_MEGA        3000 /* the same three, in the pack */

void BattleSystem_PrintPlainMessageNow(BattleSystem *battleSystem, const char *text);

static struct {
    int offered; /* PC_POWER_ bits */
    int chosen;  /* PC_POWER_ */
    int battlerId, monIndex;
    Party *party; /* who already chose it this turn, for the other Pokemon of a double battle */
} s_menu;

/* START goes through what is offered, then "none" */
static int NextKind(int kind) {
    do {
        kind = (kind + 1) % PC_POWER_COUNT;
    } while (kind != PC_POWER_NONE && !(s_menu.offered & (1 << kind)));
    return kind;
}

static BOOL PartyHasMega(Party *party) {
    int i;
    for (i = 0; i < Party_GetCount(party); i++) {
        Pokemon *mon = Party_GetMonByIndex(party, i);
        int species = GetMonData(mon, MON_DATA_SPECIES, NULL), form = GetMonData(mon, MON_DATA_FORM, NULL);
        if (pc_expansion_is_mega(species, form) && !pc_expansion_is_primal(species, form)) {
            return TRUE;
        }
    }
    return FALSE;
}

/* 0: none. Rayquaza needs no stone, but the move Dragon Ascent. */
static int MegaForm(int species, int item, int form, const u16 *moves) {
    int i;
    if (pc_expansion_is_primal(species, 1)) {
        return 0;
    }
    for (i = 0; species == SPECIES_RAYQUAZA && i < MAX_MON_MOVES; i++) {
        if (moves[i] == MOVE_DRAGON_ASCENT) {
            item = MEGA_WITHOUT_STONE;
        }
    }
    return pc_expansion_mega_form(species, item, form);
}

static int MegaFormOf(Pokemon *mon) {
    u16 moves[MAX_MON_MOVES];
    int i;
    for (i = 0; i < MAX_MON_MOVES; i++) {
        moves[i] = GetMonData(mon, MON_DATA_MOVE1 + i, NULL);
    }
    return MegaForm(GetMonData(mon, MON_DATA_SPECIES, NULL), GetMonData(mon, MON_DATA_HELD_ITEM, NULL), GetMonData(mon, MON_DATA_FORM, NULL), moves);
}

static void PrintMenu(BattleSystem *battleSystem) {
    char text[96];
    static const char *const names[] = { "", "Mega Evolve", "Terastallize", "Dynamax", "Z-Move" };
    int next = NextKind(s_menu.chosen);
    snprintf(text, sizeof text, "%s\nSTART: %s", PcPowers_MenuText(battleSystem, s_menu.battlerId, s_menu.monIndex, s_menu.chosen),
        next == PC_POWER_NONE ? "not this turn" : names[next]);
    BattleSystem_PrintPlainMessageNow(battleSystem, text);
}

void PcMegaMenu_Open(BattleSystem *battleSystem, int battlerId, int monIndex) {
    Party *party = BattleSystem_GetParty(battleSystem, battlerId);
    BOOL other = s_menu.chosen && s_menu.battlerId != battlerId && s_menu.battlerId < battlerId && s_menu.party == party;

    PcPowers_ShowAll(battleSystem);
    s_menu.offered = 0;
    if (!other) {
        s_menu.chosen = PC_POWER_NONE;
        s_menu.battlerId = battlerId;
        s_menu.monIndex = monIndex;
        s_menu.party = party;
        if (!PartyHasMega(party)) {
            for (int kind = PC_POWER_TERASTAL; kind < PC_POWER_COUNT; kind++) {
                s_menu.offered |= PcPowers_Offered(battleSystem, battlerId, monIndex, kind) << kind;
            }
            if (MegaFormOf(BattleSystem_GetPartyMon(battleSystem, battlerId, monIndex)) != 0 && !PcPowers_SeenUsed(battleSystem, battlerId)) {
                s_menu.offered |= 1 << PC_POWER_MEGA;
            }
        }
    }
    if (s_menu.offered) {
        PrintMenu(battleSystem);
    }
}

BOOL PcMegaMenu_IsOffered(void) {
    return s_menu.offered != 0;
}

void PcMegaMenu_Update(BattleSystem *battleSystem) {
    if (s_menu.offered && (gSystem.newKeys & PAD_BUTTON_START)) {
        s_menu.chosen = NextKind(s_menu.chosen);
        PlaySE(SEQ_SE_DP_SELECT);
        PrintMenu(battleSystem);
    }
}

u32 PcMegaMenu_Answer(int battlerId, u32 input) {
    if (s_menu.battlerId != battlerId || !s_menu.offered) {
        return input;
    }
    if (input < 1 || input > MAX_MON_MOVES) {
        s_menu.chosen = PC_POWER_NONE;
        return input;
    }
    return s_menu.chosen ? input | ((s_menu.chosen + 3) << 4) : input;
}

BOOL PcMega_IsComputer(BattleSystem *battleSystem, int battlerId) {
    return (BattleSystem_GetBattleType(battleSystem) & BATTLE_TYPE_TRAINER) && BattleSystem_GetOpponentData(battleSystem, battlerId)->inputMode == INPUT_COMPUTER;
}

u8 PcMega_TakeChoice(BattleSystem *battleSystem, BattleContext *ctx, int battlerId, u8 input) {
    int kind = (input >> 4) - 3, move = input & 15;
    ctx->megaChosen &= ~(1 << battlerId);
    ctx->powerChosen[battlerId] = PC_POWER_NONE;
    if (kind >= PC_POWER_MEGA && kind < PC_POWER_COUNT && move >= 1 && move <= MAX_MON_MOVES) {
        ctx->megaChosen |= 1 << battlerId;
        ctx->powerChosen[battlerId] = kind;
        return move;
    }
    if (input >= 1 && input <= MAX_MON_MOVES && PcMega_IsComputer(battleSystem, battlerId)) {
        ctx->megaChosen |= 1 << battlerId; /* Evolve looks whether it can */
    }
    return input;
}

void PcMega_ChangeForm(BattleSystem *battleSystem, BattleContext *ctx, int battlerId, int form) {
    BattleMon *battleMon = &ctx->battleMons[battlerId];
    Pokemon *mon = AllocMonZeroed(HEAP_ID_BATTLE);
    u8 value = form;

    CopyPokemonToPokemon(BattleSystem_GetPartyMon(battleSystem, battlerId, ctx->selectedMonIndex[battlerId]), mon);
    SetMonData(mon, MON_DATA_FORM, &value);
    UpdateMonAbility(mon);
    CalcMonLevelAndStats(mon);
    battleMon->form = form;
    battleMon->atk = GetMonData(mon, MON_DATA_ATK, NULL);
    battleMon->def = GetMonData(mon, MON_DATA_DEF, NULL);
    battleMon->speed = GetMonData(mon, MON_DATA_SPEED, NULL);
    battleMon->spAtk = GetMonData(mon, MON_DATA_SP_ATK, NULL);
    battleMon->spDef = GetMonData(mon, MON_DATA_SP_DEF, NULL);
    battleMon->ability = GetMonData(mon, MON_DATA_ABILITY, NULL);
    battleMon->type1 = GetMonData(mon, MON_DATA_TYPE_1, NULL);
    battleMon->type2 = GetMonData(mon, MON_DATA_TYPE_2, NULL);
    Heap_Free(mon);

    /* its new ability acts as if it had just come in */
    battleMon->sendOutFlag = FALSE;
    battleMon->intimidateFlag = FALSE;
    battleMon->traceFlag = FALSE;
    battleMon->downloadFlag = FALSE;
    battleMon->anticipationFlag = FALSE;
    battleMon->forewarnFlag = FALSE;
    battleMon->friskFlag = FALSE;
    battleMon->moldBreakerFlag = FALSE;
    battleMon->pressureFlag = FALSE;
    ctx->later[battlerId].entryDone = FALSE;

    ctx->battleStatus2 |= BATTLE_STATUS2_RECALC_MON_STATS;
    BattleController_EmitBattleMonToPartyMonCopy(battleSystem, ctx, battlerId);
}

static BOOL Evolve(BattleSystem *battleSystem, BattleContext *ctx, int battlerId) {
    BattleMon *battleMon = &ctx->battleMons[battlerId];
    Party *party = BattleSystem_GetParty(battleSystem, battlerId);
    int form, i;

    if (battleMon->hp == 0 || (battleMon->status2 & STATUS2_TRANSFORM) || PartyHasMega(party) || PcPowers_Used(battleSystem, ctx, battlerId)) {
        return FALSE;
    }
    for (i = 0; i < BattleSystem_GetMaxBattlers(battleSystem); i++) {
        if ((ctx->megaDone & (1 << i)) && BattleSystem_GetParty(battleSystem, i) == party) {
            return FALSE;
        }
    }
    form = MegaForm(battleMon->species, battleMon->item, battleMon->form, battleMon->moves);
    if (form == 0) {
        return FALSE;
    }
    ctx->megaDone |= 1 << battlerId;
    PcMega_ChangeForm(battleSystem, ctx, battlerId, form);
    ctx->battlerIdTemp = battlerId;
    return TRUE;
}

static void RunScript(BattleContext *ctx, int script) {
    ReadBattleScriptFromNarc(ctx, NARC_a_0_0_1, script);
    ctx->commandNext = ctx->command;
    ctx->command = CONTROLLER_COMMAND_RUN_SCRIPT;
}

BOOL PcMega_BeforeAction(BattleSystem *battleSystem, BattleContext *ctx) {
    int maxBattlers = BattleSystem_GetMaxBattlers(battleSystem);
    int i, script;

    if (pc_expansion_id() != 0) {
        PcPowers_Keep(ctx);
    }
    if (ctx->megaEntry) {
        script = TryAbilityOnEntry(battleSystem, ctx);
        if (script) {
            RunScript(ctx, script);
            return TRUE;
        }
        ctx->megaEntry = FALSE;
    }
    if (ctx->megaChosen == 0 || ctx->executionIndex >= maxBattlers) {
        return FALSE;
    }
    /* after the switches and items, before the first move */
    if (ctx->playerActions[ctx->executionOrder[ctx->executionIndex]].command != CONTROLLER_COMMAND_FIGHT_INPUT) {
        return FALSE;
    }
    for (i = ctx->executionIndex; i < maxBattlers; i++) {
        int battlerId = ctx->executionOrder[i];
        BOOL chosen = (ctx->megaChosen >> battlerId) & 1;
        ctx->megaChosen &= ~(1 << battlerId);
        chosen = chosen && ctx->playerActions[battlerId].command == CONTROLLER_COMMAND_FIGHT_INPUT;
        if (chosen && ctx->powerChosen[battlerId] <= PC_POWER_MEGA && Evolve(battleSystem, ctx, battlerId)) {
            ctx->powerChosen[battlerId] = PC_POWER_NONE;
            RunScript(ctx, BATTLE_SUBSCRIPT_FORM_CHANGE);
            for (i = 0; i < (int)NELEMS(ctx->battleScriptBuffer); i++) {
                if (ctx->battleScriptBuffer[i] == MESSAGE_FORM_CHANGE) {
                    ctx->battleScriptBuffer[i] = MESSAGE_MEGA;
                    break;
                }
            }
            ctx->megaEntry = TRUE;
            return TRUE;
        }
        if (chosen && ctx->powerChosen[battlerId] != PC_POWER_MEGA && PcPowers_Start(battleSystem, ctx, battlerId)) {
            return TRUE;
        }
    }
    ctx->megaChosen = 0;
    return FALSE;
}

void PcMega_RevertAll(BattleSystem *battleSystem) {
    int battlerId, i;
    for (battlerId = 0; battlerId < BATTLER_MAX; battlerId++) {
        Party *party = battleSystem->trainerParty[battlerId];
        for (i = 0; i < Party_GetCount(party); i++) {
            Pokemon *mon = Party_GetMonByIndex(party, i);
            int form = GetMonData(mon, MON_DATA_FORM, NULL);
            int species = GetMonData(mon, MON_DATA_SPECIES, NULL);
            u8 before = species == 605 ? form & 2 /* Zen Mode: 1, 3 */ : pc_expansion_battle_form(species, form) ? 0 : pc_expansion_unmega_form(species, form);
            if (before != form) {
                SetMonData(mon, MON_DATA_FORM, &before);
                UpdateMonAbility(mon);
                CalcMonLevelAndStats(mon);
            }
        }
    }
    s_menu.chosen = PC_POWER_NONE;
    s_menu.offered = 0;
}
