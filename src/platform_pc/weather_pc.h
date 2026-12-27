/* weather_pc.h - rain, snow and diamond dust of the overworld in the remastered
 * graphics: drawn here pixel by pixel as wide as the picture is, instead of the
 * game's 64 sprites that only reach over the DS's 256 pixels.
 *
 * field/weather_manager.c keeps deciding when there is weather and how strong
 * it is; render3d.c puts the pixels between the 3D scene and the 2D layers. */
#ifndef PHG_WEATHER_PC_H
#define PHG_WEATHER_PC_H

#include "field_system.h"

/* The weather `weather` (constants/weather.h) runs; each step of its task. going:
 * it is on its way out; full: it was there already when the map appeared. */
void PcWeather_Run(FieldSystem *fieldSystem, int weather, BOOL going, BOOL full);
/* It is gone, with its map or for another one. */
void PcWeather_End(int weather);
/* The game's own sprites of rain and snow are not needed. */
BOOL PcWeather_Draws(void);

/* Mist is a background of the game (BG2): it goes on at the sides of a wide
 * picture while it is there. Bits as for r3d_set_side_layers(). */
void PcWeather_Mist(int weather, BOOL there);
unsigned PcWeather_SideLayers(void);

#endif /* PHG_WEATHER_PC_H */
