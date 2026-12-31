#ifndef POKEHEARTGOLD_BATTLE_SYSTEM_H
#define POKEHEARTGOLD_BATTLE_SYSTEM_H

#include "battle/battle.h"
#include "battle/battle_setup.h"

#include "bag.h"
#include "pokemon.h"
#include "text.h"

BgConfig *BattleSystem_GetBgConfig(BattleSystem *battleSystem);
Window *BattleSystem_GetWindow(BattleSystem *battleSystem, int index);
u32 BattleSystem_GetBattleType(BattleSystem *battleSystem);
BattleContext *BattleSystem_GetBattleContext(BattleSystem *battleSystem);
OpponentData *BattleSystem_GetOpponentData(BattleSystem *battleSystem, int battlerId);
int BattleSystem_GetMaxBattlers(BattleSystem *battleSystem);
Party *BattleSystem_GetParty(BattleSystem *battleSystem, int battlerId);
int BattleSystem_GetPartySize(BattleSystem *battleSystem, int battlerId);
Pokemon *BattleSystem_GetPartyMon(BattleSystem *battleSystem, int battlerId, int index);
#ifdef PLATFORM_PC
// TRUE in a triple battle: three players of a shared battle, battlers 0, 2, 4 against 1, 3, 5.
BOOL BattleSystem_IsTriple(BattleSystem *battleSystem);
// The other battlers of this side, 0 to 2 of them; also places nobody stands on.
int BattleSystem_GetAllies(BattleSystem *battleSystem, int battlerId, int allies[2]);
// The battlers of the other side, 1 to 3 of them, from the nearest: the one right in front first.
// BattleSystem_GetOpponentBattler gives the first of these for side 2 and the second for side 0.
int BattleSystem_GetFoes(BattleSystem *battleSystem, int battlerId, int foes[3]);
// TRUE if both take their Pokemon from the same team.
BOOL BattleSystem_IsSameParty(BattleSystem *battleSystem, int battlerId1, int battlerId2);
// TRUE if this battler and another one of its side come from one team, also in a multi battle: a trainer alone against
// two or three players.
BOOL BattleSystem_SharesParty(BattleSystem *battleSystem, int battlerId);
// TRUE if another battler of the same team has this Pokemon out, or has chosen it to come next.
BOOL BattleSystem_IsMonTaken(BattleSystem *battleSystem, int battlerId, int partySlot);
// TRUE if nobody has stood here since the battle began: the trainer has fewer Pokemon than places.
BOOL BattleSystem_IsPlaceEmpty(BattleSystem *battleSystem, int battlerId);
// platform_pc/triples.c: the same as BattleSystem_IsTriple for code that has no BattleSystem, from the start of the
// battle to its exit.
void PcTriple_Set(BOOL on);
BOOL PcTriple_On(void);
// The middle of a Pokemon's picture, without its own height, in single, double and triple battles.
void PcTriple_GetPicPosition(int battlerType, int *x, int *y);
int PcTriple_GetPicZ(int battlerType);
// The three players stand close together before they send out their Pokemon.
int PcTriple_GetTrainerX(int battlerType);
// Its camera: at the start of the battle, and in each frame.
void PcTriple_Begin(BattleSystem *battleSystem);
void PcTriple_Frame(BattleSystem *battleSystem);
enum {
    PC_TRIPLE_CHOOSE,  // the player chooses for this battler
    PC_TRIPLE_MESSAGE, // "X used ..!"
    PC_TRIPLE_ANIM,    // an animation of a move or an effect
    PC_TRIPLE_SHOW,    // it falls, comes out, goes back
};
// Looks at what a command to this battler is about. FALSE: the camera is not there yet, try again in the next frame.
BOOL PcTriple_Ready(BattleSystem *battleSystem, int battlerId, int what, int attacker, int defender);
#else
#define BattleSystem_IsTriple(battleSystem)               FALSE
#define BattleSystem_SharesParty(battleSystem, battlerId) FALSE
#endif
PokepicManager *BattleSystem_GetPokepicManager(BattleSystem *battleSystem);
struct BattleAnimSystem *BattleSystem_GetBattleAnimSystem(BattleSystem *battleSystem);
SpriteSystem *BattleSystem_GetSpriteSystem(BattleSystem *battleSystem);
SpriteManager *BattleSystem_GetSpriteManager(BattleSystem *battleSystem);
BattleTerrain *BattleSystem_GetBattleTerrain(BattleSystem *battleSystem, int index);
BattleInput *BattleSystem_GetBattleInput(BattleSystem *battleSystem);
struct PartyGauge *BattleSystem_GetPartyGauge(BattleSystem *battleSystem, int index);
void BattleSystem_SetPartyGauge(BattleSystem *battleSystem, int index, struct PartyGauge *gauge);
BattleNumberPrinter *BattleSystem_GetHpNumPrinter(BattleSystem *battleSystem);
BattleNumberPrinter *BattleSystem_GetLevelNumPrinter(BattleSystem *battleSystem);
MsgData *BattleSystem_GetMessageLoader(BattleSystem *battleSystem);
MsgData *BattleSystem_GetAttackMessageLoader(BattleSystem *battleSystem);
PaletteData *BattleSystem_GetPaletteData(BattleSystem *battleSystem);
Pokedex *BattleSystem_GetPokedex(BattleSystem *battleSystem);
u8 *BattleSystem_GetSendBufferPtr(BattleSystem *battleSystem);
u8 *BattleSystem_GetRecvBufferPtr(BattleSystem *battleSystem);
u16 *BattleSystem_GetSendBufferReadPos(BattleSystem *battleSystem);
u16 *BattleSystem_GetSendBufferWritePos(BattleSystem *battleSystem);
u16 *BattleSystem_GetSendBufferEndPos(BattleSystem *battleSystem);
u16 *BattleSystem_GetRecvBufferReadPos(BattleSystem *battleSystem);
u16 *BattleSystem_GetRecvBufferWritePos(BattleSystem *battleSystem);
u16 *BattleSystem_GetRecvBufferEndPos(BattleSystem *battleSystem);
MonPicData *BattleSystem_GetMonPicDataList(BattleSystem *battleSystem);
MessageFormat *BattleSystem_GetMessageFormat(BattleSystem *battleSystem);
String *BattleSystem_GetMessageBuffer(BattleSystem *battleSystem);
u16 BattleSystem_GetTrainerIndex(BattleSystem *battleSystem, int battlerId);
Trainer *BattleSystem_GetTrainer(BattleSystem *battleSystem, int battlerId);
PlayerProfile *BattleSystem_GetPlayerProfile(BattleSystem *battleSystem, int battlerId);
Bag *BattleSystem_GetBag(BattleSystem *battleSystem);
BagCursor *BattleSystem_GetBagCursor(BattleSystem *battleSystem);
u16 BattleSystem_GetMonBall(BattleSystem *battleSystem, Pokemon *mon);
BOOL BattleSystem_IsFishing(BattleSystem *battleSystem);
u32 BattleSystem_GetTrainerGender(BattleSystem *battleSystem, int battlerId);
int BattleSystem_GetBattlerFromBattlerType(BattleSystem *battleSystem, int battlerType);
u8 BattleSystem_GetBattlerType(BattleSystem *battleSystem, int battlerId);
u8 BattleSystem_GetFieldSide(BattleSystem *battleSystem, int battlerId);
struct PaletteBlink *BattleSystem_GetMessageIcon(BattleSystem *battleSystem);
PCStorage *BattleSystem_GetPcStorage(BattleSystem *battleSystem);
Terrain BattleSystem_GetTerrainId(BattleSystem *battleSystem);
int BattleSystem_GetBackgroundId(BattleSystem *battleSystem);
int BattleSystem_GetLocation(BattleSystem *battleSystem);
int BattleSystem_GetBattlerIdPartner(BattleSystem *battleSystem, int battlerId);
int BattleSystem_GetOpponentBattler(BattleSystem *battleSystem, int battlerId, int side);
BOOL BattleSystem_RecoverStatus(BattleSystem *battleSystem, int battlerId, int selectedMonIndex, int movePos, int item);
u32 BattleSystem_GetBattleSpecial(BattleSystem *battleSystem);
TIMEOFDAY BattleSystem_GetTimezone(BattleSystem *battleSystem);
int BattleSystem_GetBgTimeOfDay(BattleSystem *battleSystem);
u8 BattleSystem_GetCancelRunDisplay(BattleSystem *battleSystem, int battlerId, u8 a2);
u16 BattleSystem_CheckEvolution(BattleSetup *setup, int *selectedMonIndex, int *evolutionCondition);
u8 BattleSystem_IsServer(BattleSystem *battleSystem);
u8 BattleSystem_GetSafariRunAttempts(BattleSystem *battleSystem);
int BattleSystem_GetSafariBallCount(BattleSystem *battleSystem);
void BattleSystem_SetSafariBallCount(BattleSystem *battleSystem, int item);
Options *BattleSystem_GetOptions(BattleSystem *battleSystem);
BOOL BattleSystem_AreBattleAnimationsOn(BattleSystem *battleSystem);
u32 BattleSystem_GetFrame(BattleSystem *battleSystem);
u8 BattleSystem_GetTextFrameDelay(BattleSystem *battleSystem);
u32 BattleSystem_GetBattleStyle(BattleSystem *battleSystem);
struct PokepicAnimManager *BattleSystem_GetPokepicAnimManager(BattleSystem *battleSystem);
SOUND_CHATOT *BattleSystem_GetChatotVoice(BattleSystem *battleSystem, int battlerId);
void BattleSystem_TryChangeForm(BattleSystem *battleSystem);
void BattleSystem_FlagMonBattled(BattleSystem *battleSystem, int battlerId, int selectedMonIndex);
void BattleSystem_EmptyMonFunc();
void BattleSystem_SetBackground(BattleSystem *battleSystem);
u8 *BattleSystem_GetBattleBgTiles(BattleSystem *battleSystem);
u16 *BattleSystem_GetBattleBgPalette(BattleSystem *battleSystem);
u16 *BattleSystem_GetBgPaletteBackup(BattleSystem *battleSystem);
u16 *BattleSystem_GetObjPaletteBackup(BattleSystem *battleSystem);
int BattleSystem_GetWeather(BattleSystem *battleSystem);
u8 BattleSystem_GetTutorialState(BattleSystem *battleSystem);
void BattleSystem_SetTutorialState(BattleSystem *battleSystem, u8 tutorialState);
BOOL BattleSystem_MetBill(BattleSystem *battleSystem);
void BattleSystem_GameStatIncrement(BattleSystem *battleSystem, int id);
void BattleSystem_AddSpeciesCaughtScore(BattleSystem *battleSystem);
void BattleSystem_SetField2440(BattleSystem *battleSystem, int ready);
void BattleSystem_SetSwitchingOrCanPickCommandMask(BattleSystem *battleSystem, u8 mask);
struct WaitingIcon *BattleSystem_GetWaitingIcon(BattleSystem *battleSystem);
void BattleSystem_SetWaitingIcon(BattleSystem *battleSystem, struct WaitingIcon *waitingIcon);
MonPicData *BattleSystem_GetMonPicData(BattleSystem *battleSystem, int index);
u8 *MonPicData_GetCharBuffer(MonPicData *ptr, int index);
void MonPicData_SetNarcId(MonPicData *ptr, int index, int narcId);
void MonPicData_SetPaletteId(MonPicData *ptr, int index, int paletteId);
void MonPicData_SetHeight(MonPicData *ptr, int index, int height);
void BattleSystem_SetGraphicsState(BattleSystem *battleSystem, u8 graphicsMode);
void BattleSystem_SetLinkSendStatePtr(BattleSystem *battleSystem, u8 *sendState);
void BattleSystem_SetLinkRecvStatePtr(BattleSystem *battleSystem, u8 *recvState);
void BattleSystem_SetLinkSendState(BattleSystem *battleSystem, u8 state);
void BattleSystem_SetLinkRecvState(BattleSystem *battleSystem, u8 state);
void BattleSystem_SetBattleFinished(BattleSystem *battleSystem, u8 finished);
BattleHpBar *BattleSystem_GetHpBar(BattleSystem *battleSystem, int battlerId);
void BattleSystem_HpBar_Init(BattleSystem *battleSystem);
void BattleSystem_SetHpBarEnabled(BattleSystem *battleSystem);
void BattleSystem_SetHpBarDisabled(BattleSystem *battleSystem);
void BattleSystem_HpBar_Delete(BattleSystem *battleSystem);
u8 BattleSystem_GetBattleOutcomeFlags(BattleSystem *battleSystem);
void BattleSystem_SetBattleOutcomeFlags(BattleSystem *battleSystem, u8 battleOutcomeFlag);
u8 BattleSystem_GetCriticalHpMusicFlag(BattleSystem *battleSystem);
void BattleSystem_SetCriticalHpMusicFlag(BattleSystem *battleSystem, u8 flag);
u8 BattleSystem_GetCriticalHpMusicDelay(BattleSystem *battleSystem);
void BattleSystem_SetCriticalHpMusicDelay(BattleSystem *battleSystem, u8 delay);
void BattleSystem_SetCaughtBattlerId(BattleSystem *battleSystem, int battlerId);
u16 BattleSystem_Random(BattleSystem *battleSystem);
u32 BattleSystem_GetRandTemp(BattleSystem *battleSystem);
void BattleSystem_SetRandTemp(BattleSystem *battleSystem, u32 temp);
void BattleSystem_RecordInput(BattleSystem *battleSystem, int battlerId, u8 data);
BOOL BattleSystem_ReadRecordedInput(BattleSystem *battleSystem, int battlerId, u8 *data);
u8 BattleSystem_PackRecordUpdate(BattleSystem *battleSystem, u8 *buffer);
void BattleSystem_UnpackRecordUpdate(BattleSystem *battleSystem, u16 size, u8 *buffer);
u16 BattleSystem_GetNetworkId(BattleSystem *battleSystem);
int BattleSystem_GetLinkPosition(BattleSystem *battleSystem, u16 battlerId);
u16 BattleSystem_GetTrainerItem(BattleSystem *battleSystem, int battlerId, int index);
BOOL BattleSystem_IsRecordingPaused(BattleSystem *battleSystem);
void BattleSystem_PauseRecording(BattleSystem *battleSystem, u32 flag);
BOOL BattleSystem_CanPauseRecording(BattleSystem *battleSystem);
void BattleSystem_StartRecordingStopTask(BattleSystem *battleSystem);
u8 BattleSystem_GetChatotVoiceParam(BattleSystem *battleSystem, int battlerId);
Pokemon *BattleSystem_GetBugContestCaughtMon(BattleSystem *battleSystem);
u8 BattleSystem_GetFollowMonSlot(BattleSystem *battleSystem, u32 battlerId);
void BattleSystem_GetBattlerIdsByType(BattleSystem *battleSystem, u8 *buffer);
void BattleSystem_GetBattlerTypes(BattleSystem *battleSystem, u8 *buffer);
void BattleSystem_GetPokepics(BattleSystem *battleSystem, Pokepic **pokepics);
void BattleSystem_SetHpBarPriority(BattleSystem *battleSystem, int priority);
u32 CalcMoneyLoss(Party *party, PlayerProfile *profile);
void BattleSystem_SetPokedexSeen(BattleSystem *battleSystem, int battlerId);
void BattleSystem_SetPokedexCaught(BattleSystem *battleSystem, int battlerId);
BOOL BattleSystem_CheckMonCaught(BattleSystem *battleSystem, int battlerId);
void BattleSystem_SetDefaultBlend(void);
u8 BattleSystem_PrintTrainerMessage(BattleSystem *battleSystem, int trainerId, int battlerId, int msgType, int delay);
u32 BattleSystem_PrintBattleMessage(BattleSystem *battleSystem, MsgData *data, BattleMessage *msg, u8 delay);
#ifdef PLATFORM_PC
u32 BattleSystem_PrintBattleMessages(BattleSystem *battleSystem, MsgData *data, BattleMessage *msgs, int count, u8 delay);
#endif
u32 BattleSystem_PrintMessageToWindow(BattleSystem *battleSystem, Window *window, MsgData *data, BattleMessage *msg, int x, int y, int flag, int width, int delay);

#endif
