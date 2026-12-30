/* situation_apps.c - which application of the game is which PcSituation. */
#include "situation_apps.h"

#include "situation.h"

#define APP(f) int f(OverlayManager *manager, int *state)
APP(Field_Continue_AppInit); APP(Field_NewGame_AppInit); APP(FieldMap_Init);
APP(Battle_Init); APP(Bag_Init);
APP(Pokedex_Init); APP(Pokegear_Init); APP(PokegearConfigure_Init); APP(PokegearMap_Init);
APP(PokegearPhone_Init); APP(PokegearRadio_Init); APP(FlyMap_Init); APP(PCBox_Init);
APP(PhotoAlbum_Init); APP(TrainerCard_Init); APP(OptionsMenu_Init); APP(NamingScreenApp_Init); APP(HatchEggApp_Init);
APP(TradeSequence_Init); APP(WirelessTradeSelectMon_Init); APP(OakSpeech_Init); APP(ChooseStarter_Init); APP(UseMail_Init);
APP(MailboxApp_Init); APP(MoveRelearner_Init); APP(ApricornBox_Init); APP(AlphPuzzle_Init);
APP(UnownReport_Init); APP(VoltorbFlip_Init); APP(RegisterHallOfFame_Init);
APP(MailView_Init); APP(EasyChat_Init); APP(ApricornBoxScreen_Init); APP(AprijuiceScreen_Init);
APP(BerryPots_Init); APP(BugContestSwapMon_Init); APP(FrontierRecordsApp_Init); APP(GlobalTerminalApp_Init); APP(Certificates_Init);
APP(HallOfFameShowcase_Init); APP(Credits_Init); APP(MagnetTrainCutscene_Init);
APP(ShipDepartureCutscene_Init); APP(LegendaryCinematic_Init);
extern const OverlayManagerTemplate gOverlayTemplate_PokemonSummary, gOverlayTemplate_PartyMenu;

static const struct { OverlayFunction init; short situation, page; } k_apps[] = {
    { Field_Continue_AppInit, PC_AT_HOLD, 0 },   /* around the field map and all that is opened from it */
    { Field_NewGame_AppInit, PC_AT_HOLD, 0 },
    { FieldMap_Init, PC_AT_FIELD, 0 },
    { Battle_Init, PC_AT_BATTLE_WATCH, 0 },
    { Bag_Init, PC_AT_BAG, 0 },
    { Pokedex_Init, PC_AT_POKEDEX, 0 },
    { Pokegear_Init, PC_AT_POKEGEAR, 0 },
    { PokegearConfigure_Init, PC_AT_POKEGEAR, 0 },
    { PokegearMap_Init, PC_AT_POKEGEAR, 1 },
    { PokegearPhone_Init, PC_AT_POKEGEAR, 2 },
    { PokegearRadio_Init, PC_AT_POKEGEAR, 3 },
    { FlyMap_Init, PC_AT_FLY_MAP, 0 },
    { PCBox_Init, PC_AT_BOX, 0 },
    { TrainerCard_Init, PC_AT_TRAINER_CARD, 0 },
    { OptionsMenu_Init, PC_AT_OPTIONS, 0 },
    { NamingScreenApp_Init, PC_AT_NAMING, 0 },
    { HatchEggApp_Init, PC_AT_HATCH, 0 },
    { TradeSequence_Init, PC_AT_TRADE, 0 },
    { WirelessTradeSelectMon_Init, PC_AT_TRADE, 1 },
    { OakSpeech_Init, PC_AT_OAK, 0 },
    { ChooseStarter_Init, PC_AT_STARTER, 0 },
    { UseMail_Init, PC_AT_MAIL, 0 },
    { MailView_Init, PC_AT_MAIL, 1 },
    { EasyChat_Init, PC_AT_MAIL, 2 },
    { MailboxApp_Init, PC_AT_MAIL, 3 },
    { MoveRelearner_Init, PC_AT_RELEARNER, 0 },
    { ApricornBox_Init, PC_AT_APRICORN, 0 },
    { ApricornBoxScreen_Init, PC_AT_APRICORN, 1 },
    { AprijuiceScreen_Init, PC_AT_APRICORN, 2 },
    { PhotoAlbum_Init, PC_AT_ALBUM, 0 },
    { AlphPuzzle_Init, PC_AT_UNOWN, 0 },
    { UnownReport_Init, PC_AT_UNOWN, 1 },
    { VoltorbFlip_Init, PC_AT_VOLTORB_FLIP, 0 },
    { RegisterHallOfFame_Init, PC_AT_CUTSCENE, 0 },
    { HallOfFameShowcase_Init, PC_AT_CUTSCENE, 0 },
    { Credits_Init, PC_AT_CUTSCENE, 1 },
    { MagnetTrainCutscene_Init, PC_AT_CUTSCENE, 0 },
    { ShipDepartureCutscene_Init, PC_AT_CUTSCENE, 0 },
    { LegendaryCinematic_Init, PC_AT_CUTSCENE, 0 },
    { BerryPots_Init, PC_AT_OTHER, 1 },
    { BugContestSwapMon_Init, PC_AT_OTHER, 1 },
    { FrontierRecordsApp_Init, PC_AT_OTHER, 1 },
    { GlobalTerminalApp_Init, PC_AT_OTHER, 1 },
    { Certificates_Init, PC_AT_OTHER, 2 },   /* it goes from one screen to the other */
};

void pc_situation_run_app(const OverlayManager *man) {
    OverlayFunction init = man->template.init;
    int starting = man->exec_state <= 1;
    if (init == gOverlayTemplate_PokemonSummary.init) {
        pc_situation_run(PC_AT_SUMMARY, 0, starting);
        return;
    }
    if (init == gOverlayTemplate_PartyMenu.init) {
        pc_situation_run(PC_AT_PARTY, 0, starting);
        return;
    }
    for (unsigned i = 0; i < sizeof(k_apps) / sizeof(k_apps[0]); i++) {
        if (k_apps[i].init == init) {
            pc_situation_run(k_apps[i].situation, k_apps[i].page, starting);
            return;
        }
    }
    pc_situation_run(PC_AT_UNKNOWN, 0, starting);
}
