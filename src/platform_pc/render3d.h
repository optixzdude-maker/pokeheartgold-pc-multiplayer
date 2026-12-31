/* render3d.h - "remastered" graphics: the 3D scene of the DS drawn again by the
 * graphics card, at the size it has in the window, with sun shadows in the
 * overworld. The game's 2D layers go back over it pixel for pixel.
 *
 * nitro/gpu3d_pc.c gives the polygons and nitro/ppu_pc.c the 2D layers of each
 * frame; gfx_pc.c draws the result. Nothing here changes what the game does. */
#ifndef PHG_RENDER3D_H
#define PHG_RENDER3D_H

#include <stdbool.h>
#include <stdint.h>

/* What a polygon belongs to in the overworld. */
enum {
    R3D_OTHER,       /* not the overworld: no shadows */
    R3D_MAP,         /* ground, buildings, trees: casts and receives */
    R3D_SPRITE,      /* people and Pokemon, flat and turned to the camera */
    R3D_EFFECT,      /* grass, footprints...: only receives */
    R3D_BLOB,        /* the round shadows of the DS: not drawn in the sun */
};

/* In R3dPoly.attr, a bit that the DS does not use: a shadow that is part of a
 * map's model (g3d_mdl_bind.c). Not drawn in the sun. */
#define R3D_BAKED (1u << 30)
/* The same for water and for trees. */
#define R3D_WATER (1u << 21)
#define R3D_TREE  (1u << 22)
#define R3D_GRASS (1u << 23)   /* the tall one, painted on the ground */
#define R3D_TUFT  (1u << 31)   /* made by battle_world.c: it can hide those who battle */

typedef struct {
    float clip[4];       /* as the DS clips it, in the polygon's viewport */
    float pos[3];        /* before the projection: seen from the camera */
    float color[3];      /* 0..1 */
    float uv[2];         /* texels */
} R3dVertex;

typedef struct {
    R3dVertex v[4];
    uint32_t  attr, tex, pltt;       /* POLYGON_ATTR, TEXIMAGE_PARAM, PLTT_BASE */
    int16_t   vx1, vy1, vx2, vy2;    /* viewport */
    uint8_t   n, kind;
} R3dPoly;

/* The overworld's camera and light. sun 0: indoors, no shadows. */
typedef struct {
    float view[4][3];    /* world to camera, row vectors */
    float target[3];     /* what the camera looks at, in the world */
    float extent;        /* about how far one sees from there */
    float sun;           /* 0..1 strength of the shadows */
    float hour;          /* 0..24 */
    float field;         /* 1: it is the overworld, 2: under the sky */
    float proj[4][4];    /* camera to clip space, row vectors */
} R3dScene;

typedef struct {
    uint32_t        serial;          /* another one for each list of polygons */
    const R3dPoly  *polys;
    int             count;           /* all, also those out of view (they cast shadows) */
    const uint16_t *order;           /* those in view, in drawing order: opaque, then translucent */
    int             visible, opaque;
    bool            wbuffer;
    float           near_w;          /* smallest w in view, for the w buffer */
    uint32_t        disp3dcnt, clear_color, fog_color;
    float           clear_depth;     /* -1..1, or w */
    uint16_t        fog_offset;
    uint8_t         alpha_ref, fog_table[32];
    uint16_t        toon[32];
    const uint8_t  *tex_img, *tex_pal;    /* 0x80000 and 0x18000 bytes */
    R3dScene        scene;
} R3dFrame;

/* With one wide picture (gfx_pc.c) up to so many DS pixels are seen at each
 * side of the DS picture. */
#define R3D_SIDE    96
#define R3D_LAYER_W (256 + 2 * R3D_SIDE)

/* The 2D layers around the 3D one, for each DS pixel (RGBA8). With the 3D
 * colour C and its alpha A: rest.a = 0: over.rgb + over.a * C;
 * rest.a = 255: from over.rgb to C by A; where there is no 3D: rest.rgb. */
typedef struct {
    uint32_t over[192][R3D_LAYER_W], rest[192][R3D_LAYER_W];   /* the DS picture starts at R3D_SIDE */
    float    hofs[192];              /* BG0HOFS of each line */
    int      bright;                 /* MASTER_BRIGHT: 0 none, 1 up, 2 down */
    float    bright_by;              /* 0..1 */
    /* In a battle where one stands (battle_world.h): how much of the world is seen, 0..255: in
     * `rest` in the lowest 8 bits, in `over` in the next ones; what they say is added to it. */
    uint32_t world[192][R3D_LAYER_W];
    bool     has_world;
    int      screen;                 /* 0 top, 1 bottom */
} R3dLayers;

/* What comes down in the overworld (weather_pc.c). */
#define R3D_SPLASH_FRAMES 4
typedef struct {
    float   pos[3];                  /* on the ground */
    uint8_t ring, frame;             /* a ring on water, or a small crown; 0 .. R3D_SPLASH_FRAMES - 1 */
} R3dSplash;

typedef struct {
    float            tint[3], grey;  /* the light: times the colours, and how much of them goes away */
    float            flash;          /* lightning, 0..1 */
    const uint32_t  *air;            /* 192 rows of R3D_LAYER_W pixels between the scene and the 2D layers, RGBA8 with alpha times colour */
    const R3dSplash *splash;         /* drawn in the scene */
    int              splashes;
    float            splash_alpha;
    uint32_t         step;           /* another one when the splashes changed */
} R3dWeather;

/* Texture decoder (gpu3d_pc.c): sw * th texels RGBA8 with alpha times colour;
 * says which palette bytes it used. */
typedef void (*R3dDecode)(uint32_t tex, uint32_t pltt, uint32_t *out, uint32_t *pal_lo, uint32_t *pal_hi);

/* Wanted (config: graphics = remastered) and possible here. */
bool r3d_on(void);
/* How many are seen now, 0 .. R3D_SIDE. The scenes are kept for as many from
 * the next frame of the game on. */
void r3d_set_side(float side);
float r3d_side(void);
/* Which backgrounds (bits 0-3) and sprites (bit 4) go on there too, besides
 * the 3D layer (more bits: battle_wide.h). Lines below `last` are like that one; 0: none. */
void r3d_set_side_layers(unsigned bits, int last);
int  r3d_side_last(void);
unsigned r3d_side_layers(void);
void r3d_set_wanted(bool wanted);
/* The light of the overworld: leaves, clouds, water, depth of field (config: light). */
void r3d_set_light(bool wanted);
/* OpenGL is ready / about to go. */
bool r3d_init(void);
void r3d_shutdown(void);

/* Asks this function before a picture of the overworld is drawn; false: fine weather. */
void r3d_set_weather(bool (*ask)(const R3dScene *scene, float side, R3dWeather *out));

/* A frame to show; the memory must stay as it is until the next one. */
void r3d_submit(const R3dFrame *frame, const R3dLayers *layers, R3dDecode decode);
/* No remastered picture (2D screens, or the screen is off). */
void r3d_cancel(void);
/* The screen (0, 1) that has a remastered picture, or -1. */
int  r3d_screen(void);
/* That picture is going to or coming from black or white. */
bool r3d_faded(void);
/* Draws that screen in the current viewport of w x h pixels. */
void r3d_draw(int w, int h, int filter);
/* The same, but only this part of the window is painted. */
void r3d_draw_part(int w, int h, int filter, const int part[4]);
/* The same as a new picture, top row first (free()); for screenshots. */
uint32_t *r3d_picture(int w, int h);

/* For battle_world.c: the frame that is shown, or NULL; its textures can be kept. */
const R3dFrame *r3d_shown(void);
/* Returns how much of it, at the bottom, is empty: 0..1. */
float r3d_keep_texture(uint32_t tex, uint32_t pltt);
/* A picture of our own among them; and the mean colour of one, 0..255. */
void r3d_keep_picture(uint32_t tex, uint32_t pltt, const uint32_t *px);
/* Its pixels, to be freed; NULL: it is not kept. */
uint32_t *r3d_kept_pixels(uint32_t tex, uint32_t pltt);
void r3d_forget_kept(void);
/* Only the kept world, in the current viewport; false: there is none. */
bool r3d_draw_world(int w, int h);

#endif /* PHG_RENDER3D_H */
