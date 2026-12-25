/*
 * new_abilities.h - what the abilities of generations 5 and 6 do in battle
 * (PC only). Those not listed here have a name and a text but no effect yet.
 */
#ifndef PHG_NEW_ABILITIES_H
#define PHG_NEW_ABILITIES_H

#include "battle/battle.h"

#define ABILITY_SHEER_FORCE   125
#define ABILITY_DEFEATIST     129
#define ABILITY_SAND_RUSH     146
#define ABILITY_MAGIC_BOUNCE  156
#define ABILITY_PRANKSTER     158
#define ABILITY_SAND_FORCE    159
#define ABILITY_TURBOBLAZE    163
#define ABILITY_TERAVOLT      164
#define ABILITY_FUR_COAT      169
#define ABILITY_REFRIGERATE   174
#define ABILITY_STRONG_JAW    173
#define ABILITY_MEGA_LAUNCHER 178
#define ABILITY_TOUGH_CLAWS   181
#define ABILITY_PIXILATE      182
#define ABILITY_AERILATE      184
#define ABILITY_PARENTAL_BOND 185
#define ABILITY_DARK_AURA     186
#define ABILITY_FAIRY_AURA    187
#define ABILITY_AURA_BREAK    188

/* The type a move takes from its user's ability, 0: its own. */
int PcAbility_MoveType(BattleContext *ctx, int battlerId, int moveNo);
/* Changes the numbers of the damage formula. */
void PcAbility_Damage(BattleSystem *battleSystem, BattleContext *ctx, int attacker, int target, int moveNo, int moveType, u32 fieldCondition,
    u16 *power, u16 *atk, u16 *def, u16 *spAtk);
int PcAbility_Priority(BattleContext *ctx, int battlerId, int moveNo);
BOOL PcAbility_DoublesSpeed(int ability, u32 fieldCondition);

#endif /* PHG_NEW_ABILITIES_H */
