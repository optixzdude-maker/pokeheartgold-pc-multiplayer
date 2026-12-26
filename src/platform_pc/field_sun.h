/* field_sun.h - tells the remastered graphics (render3d.h) about the overworld:
 * its camera, the time of day, and what is being drawn. */
#ifndef PHG_FIELD_SUN_H
#define PHG_FIELD_SUN_H

#include "field_system.h"

enum { PC_DRAW_OTHER, PC_DRAW_MAP, PC_DRAW_SPRITE, PC_DRAW_EFFECT, PC_DRAW_BLOB };   /* as R3D_... */

/* After the camera is set, before the map is drawn. */
void PcField_BeginScene(FieldSystem *fieldSystem);
/* What is drawn from now on; returns what it was. */
int PcField_Draw(int kind);

#endif /* PHG_FIELD_SUN_H */
