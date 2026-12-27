/* wide_chosen.h - the Pokemon the cursor is on, for the side of the lists in
 * the wide picture: its picture, its name, what it holds and its moves, read
 * from the game's files when it becomes another one. */
#ifndef PHG_WIDE_CHOSEN_H
#define PHG_WIDE_CHOSEN_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool     there;
    uint16_t name[24];        /* the game's characters, up to 0xFFFF */
    bool     holds;
    uint16_t item[24];
    int      moves;
    struct {
        uint16_t name[24];
        int      pp, most;
    } move[4];
    /* like the canvas; 0 where they are clear */
    uint32_t face[80 * 80], icon[32 * 32], thing[32 * 32];
} PcChosen;
extern PcChosen g_pc_chosen;

/* For the game code: `mon` is a Pokemon, or NULL for none. Each frame. */
void pc_wide_choose(void *mon, int heap);

#endif /* PHG_WIDE_CHOSEN_H */
