/* shiny_sparkle.h - little stars that twinkle around the shiny Pokemon of the
 * overworld: our own follower, those of the other players, the wild ones. */
#ifndef PHG_SHINY_SPARKLE_H
#define PHG_SHINY_SPARKLE_H

#include "field_types_def.h"

/* While the 3D scene is drawn, right after the billboards. */
void PcSparkle_Draw(FieldSystem *fieldSystem);

#endif /* PHG_SHINY_SPARKLE_H */
