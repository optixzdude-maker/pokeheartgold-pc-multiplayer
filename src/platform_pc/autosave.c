/*
 * autosave.c - see autosave.h. What the SAVE menu writes, in the places where
 * that menu can be opened: Field_SaveGameNormal, at a moment when the player
 * is free. The file gets the whole save in one go.
 */
#include "global.h"

#include "constants/field/map_load.h"

#include "field_system.h"
#include "frontier_field_support.h"
#include "overlay_01.h"
#include "save.h"
#include "save_vars_flags.h"
#include "start_menu.h"
#include "sys_flags.h"

#include "autosave.h"
#include "mp/mp_link.h"
#include "platform_pc.h"

#define SETTLED     8     /* frames without a script: another one may follow */
#define NOTICE_MS   1500
#define RETRY       30    /* frames until the file is tried again... */
#define RETRIES     20    /* ...this often: a virus scanner may hold it */

static BOOL sWanted;
static int sFree;                 /* frames */
static int sRetries, sRetryWait;

void pc_autosave_wanted(void) {
    sWanted = pc_autosave_on();
    sFree = 0;
}

void pc_autosave_forget(void) {
    sWanted = FALSE;
    sFree = 0;
}


/* As StartMenu_Init and its list of buttons. */
static BOOL SaveMenuExists(FieldSystem *fieldSystem) {
    SaveVarsFlags *flags = Save_VarsFlags_Get(fieldSystem->saveData);
    return fieldSystem->mapLoadType == MAP_LOAD_TYPE_OVERWORLD
        && !Save_VarsFlags_CheckSafariSysFlag(flags)
        && !Save_VarsFlags_CheckBugContestFlag(flags)
        && !Save_VarsFlags_CheckPalParkSysFlag(flags)
        && !FieldSystem_MapIsBattleTowerMultiPartnerSelectRoom(fieldSystem)
        && FieldSystem_MapIsNotMysteryZone(fieldSystem)
        && FieldSystem_ShouldDrawStartMenuIcon(fieldSystem, START_MENU_ICON_SAVE);
}

static void Saved(BOOL ok) {
    if (ok) {
        sRetries = 0;
        pc_notice("Saved", NOTICE_MS);
    } else if (sRetries == 0) {
        sRetries = RETRIES;
    } else if (--sRetries == 0) {
        pc_notice("The game could not be saved: the save file cannot be written.", 6000);
    }
    sRetryWait = RETRY;
}

void pc_autosave_update(FieldSystem *fieldSystem, BOOL resting) {
    if (sRetries > 0 && --sRetryWait <= 0) {
        Saved(pc_save_flush());
    }
    if (!sWanted || ++sFree < SETTLED || !resting || pc_mp_link_active() || !SaveMenuExists(fieldSystem)) {
        return;
    }
    sWanted = FALSE;
    if (!pc_autosave_on()) {
        return;
    }
    if (!Save_FlashChipIsDetected(fieldSystem->saveData) || Save_FileDoesNotBelongToPlayer(fieldSystem->saveData)) {
        pc_log("autosave: no, the file holds another game");   /* until the player saves over it */
        return;
    }
    uint64_t start = pc_os_ms();
    pc_save_hold(true);
    BOOL done = Field_SaveGameNormal(fieldSystem);
    BOOL written = pc_save_hold(false);
    pc_log("autosave: %s in %u ms", done && written ? "saved" : "failed", (unsigned)(pc_os_ms() - start));
    if (done) {
        Saved(written);
    }
}
