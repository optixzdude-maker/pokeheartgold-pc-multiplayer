/*
 * ppu_pc.h - software renderer of the DS 2D engines (see ppu_pc.c).
 */
#ifndef PHG_PPU_PC_H
#define PHG_PPU_PC_H

#include <stdint.h>

/* Draws both screens from the current DS video state into the
 * pc_gfx_framebuffer() buffers, running H-Blank DMA and the H-Blank
 * interrupt between scanlines. */
void pc_ppu_render_frame(void);

/* Pictures without 3D in one wide picture (wide_title.c): asked for before each
 * frame, both screens are drawn with PC_PPU_SIDE more pixels at each side. For
 * each background of the engines A and B, how it goes on there. */
#define PC_PPU_SIDE 96
#define PC_PPU_WIDE (256 + 2 * PC_PPU_SIDE)
enum {
    PC_BG_ONCE,               /* clear beside its 256 pixels */
    PC_BG_MIRROR,             /* mirrored at the edges of the screen */
    PC_BG_EDGE,               /* its first and last column again and again */
    PC_BG_MAP,                /* as its map has it */
    PC_BG_LAND,               /* so too, and mirrored where the picture on it ends */
};
void pc_ppu_ask_wide(const uint8_t a[4], const uint8_t b[4]);
/* Backgrounds (bits) before the 3D picture that are left out in the next frames:
 * they are shown elsewhere. */
void pc_ppu_leave_out(unsigned bgs);
/* What came of it: PC_PPU_WIDE x 192 pixels of the top (0) or the touch screen, or
 * NULL when the frame was not asked for. */
const uint32_t *pc_ppu_wide(int screen);
/* One background of an engine as it is now, 256 x 192 pixels, 0 where it is
 * clear; `alpha`: how much of it is seen while it is blended, of 16. */
void pc_ppu_background(int engine, int bg, uint32_t *out, int *alpha);

#endif
