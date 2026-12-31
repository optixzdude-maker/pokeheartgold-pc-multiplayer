/*
 * mp_link.h - playing together (game side): trades, battles between players
 * and trainer battles fought by two or three players.
 *
 * Two to four games form a session. The game's own wireless code then links
 * them as if they stood in a Pokemon Center; its radio (nitro/wm_pc.c) goes
 * through the multiplayer server.
 */
#ifndef PHG_MP_LINK_H
#define PHG_MP_LINK_H

#include "field_types_def.h"
#include "task.h"

/* Once per frame while the overworld exists, even behind a battle. */
void pc_mp_link_update(FieldSystem *fieldSystem);

/* A battle between players or with a friend is running (or being prepared). */
BOOL pc_mp_link_active(void);
/* Another player of the session is gone: the battle cannot go on. */
BOOL pc_mp_link_lost(void);
/* Call each frame while waiting for another game in a battle; `what` changes
 * whenever something moves on, 0: not waiting. After 30 seconds without a
 * change the session is given up as if the others had left (pc_mp_link_lost
 * from then on, for them too): TRUE. */
BOOL pc_mp_link_stuck(u32 what);

/* For battle_link_comm.c: straight to the other games of the session, not through
 * the game's wireless code. What the others must know of us before the battle (as
 * soon as it is known, once in a session), and that of each player: NULL until all
 * of it is there. Then the packets of the battle, from all players, ours too. They
 * wait until they are taken: the slower game may still be loading. */
void        pc_mp_link_send_setup(const void *data, int size);
const void *pc_mp_link_setup(int aid, int *size);
int         pc_mp_link_players(void);      /* in the session, 0: none */
void        pc_mp_link_send_battle(const void *data, int size);
void       *pc_mp_link_battle_packet(void);      /* the next one, or NULL */
void        pc_mp_link_battle_packet_done(void); /* it was taken */

/* ------------------------------------------------------------ for mp_coop.c */

typedef enum {
    MP_TRADE,
    MP_SINGLE,
    MP_DOUBLE,
    MP_MULTI,      /* four players, 2 on 2; extra: the inviter's partner */
    MP_COOP,       /* two or three players against a trainer; extra: CoopInfo (mp_coop.c) */
    MP_ACTIVITY_COUNT,
} MpActivity;
#define MP_MAX_EXTRA 128

int         mp_link_me(void);              /* our player id */
u8          mp_link_online(void);          /* the other players: bit per id */
const char *mp_link_name(int player);
/* Invites these players; who leaves counts as a no. */
void        mp_link_ask(u8 players, MpActivity activity, const void *extra, int size);
/* Those who said yes, those who said no and those who have not answered. */
u8          mp_link_answers(u8 *no, u8 *open);
BOOL        mp_link_asked(int player);
/* After a no, in the same invitation. */
void        mp_link_ask_again(int player, const void *extra, int size);
void        mp_link_cancel(void);
/* What `player` sent along when inviting us to this; NULL: no invitation. */
const void *mp_link_invitation(int player, MpActivity activity, int *size);
/* After a yes, wait for mp_link_started, or until there is no invitation. */
void        mp_link_answer(int player, BOOL yes);
BOOL        mp_link_started(void);
void        mp_link_tell_trainer(const void *data, int size);   /* to mp_coop_hear */
/* Starts with those who said yes: players in the order of their AIDs, us
 * first. The others are told not to wait. */
void        mp_link_start(const u8 *players, int count, const void *extra, int size);
/* In a session, before the games are linked: ready when all have said so. */
void        mp_link_ready(void);
BOOL        mp_link_all_ready(void);
int         mp_link_count(void);           /* players in it */
int         mp_link_player(int aid);       /* player id */
int         mp_link_aid(void);             /* ours in the session */
const void *mp_link_extra(int *size);      /* of the session */
/* What a wild Pokemon on the map does (overworld_wild.c); no session needed. */
void        pc_mp_link_send_wild(u8 targets, const void *data, int size);
/* Links the games with the game's own wireless code already now: the task below
 * then only waits for the rest. */
void        mp_link_connect_early(void);
BOOL        mp_link_connected(void);       /* or it failed */
/* Tasks: links the games with the game's own wireless code, and ends it. */
void        mp_link_connect(TaskManager *taskManager, BOOL *ok);
void        mp_link_disconnect(TaskManager *taskManager);

#endif /* PHG_MP_LINK_H */
