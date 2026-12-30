/* one_screen.h - both DS screens as one wide picture: the world fills it, and
 * what the touch screen shows is put over it where it is needed. gfx_pc.c draws
 * the pieces and turns clicks on them back into touches. */
#ifndef PHG_ONE_SCREEN_H
#define PHG_ONE_SCREEN_H

#include <stdbool.h>

#define PC_PIECES 24
#define PC_PIECE_CANVAS 2    /* of wide_ui.h, in its own pixels */

/* A part of a DS screen and where it goes. The picture is 192 units high, as a
 * DS screen, and as wide as the window's shape gives. */
typedef struct {
    int   screen;             /* 0 top, 1 touch screen, -1 only a colour, PC_PIECE_CANVAS */
    float sx, sy, sw, sh;     /* in DS pixels */
    float x, y, w, h;         /* in units */
    float round;              /* radius of the corners, units */
    float alpha;              /* 0..1 */
    bool  shadow;
    unsigned colour;          /* of -1: r | g << 8 | b << 16 */
} PcPiece;

typedef struct {
    bool     world;           /* the top screen fills the picture, wider than on the DS */
    bool     main_engine;     /* ...or the one with the 3D picture, if that is the other one */
    unsigned side_layers;     /* its backgrounds that go on at the sides: r3d_set_side_layers */
    int      side_last;
    bool     touch_world;     /* the 3D picture of the touch screen is the world, not that of the top one */
    float    beside;          /* the 3D world is so many units further to the right */
    float    dim;             /* what is behind the pieces: 0 as it is, 1 black */
    bool     good;            /* to be kept: the last picture that was complete */
    bool     kept;            /* that one again: this one cannot be drawn yet */
    int      count;
    PcPiece  piece[PC_PIECES];/* the last ones in front */
} PcPicture;

/* What to show now in a picture so wide. Once per frame. */
void pc_one_screen(float width, PcPicture *out);

/* Goes up by one with each picture that is asked for. */
unsigned pc_picture_serial(void);
/* An arrangement cannot be drawn yet, as the page is only coming: the last good
 * picture stays, or it is black; for so many frames at most. */
void pc_picture_wait(int frames);

/* A photo is taken: field_take_photo.c. */
extern bool g_pc_viewfinder;
/* The mouse was used in the last seconds. */
bool pc_gfx_mouse_awake(void);
/* How wide the picture is, in units. */
float pc_gfx_picture_width(void);
/* gfx_pc.c asks this function. */
void pc_gfx_set_one_screen(void (*choose)(float width, PcPicture *out));

#endif /* PHG_ONE_SCREEN_H */
