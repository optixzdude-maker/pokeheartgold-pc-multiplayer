/* field_sun.c - see field_sun.h. */
#include "field_sun.h"

#include <nnsys/g3d.h>

#include "constants/maps.h"
#include "constants/weather.h"

#include "camera.h"
#include "gf_rtc.h"
#include "map_header.h"

#include "nitro/gpu3d_pc.h"

_Static_assert(PC_DRAW_BLOB == R3D_BLOB && PC_DRAW_SPRITE == R3D_SPRITE, "the same numbers");

/* The clouds take the shadows away. */
static float Clearness(u32 weather) {
    switch (weather) {
    case WEATHER_SUNNY:        return 1.0f;
    case WEATHER_DIAMOND_DUST: return 0.8f;
    case WEATHER_SNOW:         return 0.5f;
    case WEATHER_FLASH:
    case WEATHER_FLASH_2:
    case WEATHER_LOW_LIGHT:    return 0.0f;
    default:                   return 0.3f;
    }
}

/* Under the sky; also the forests, that the game counts as indoors. */
static BOOL IsOutside(u32 mapId) {
    return MapHeader_IsOutdoors(mapId) || mapId == MAP_ILEX_FOREST || mapId == MAP_VIRIDIAN_FOREST;
}

void PcField_BeginScene(FieldSystem *fieldSystem) {
    R3dScene scene;
    RTCTime time;
    const float one = 1.0f / FX32_ONE;
    const fx32 *view = (const fx32 *)&NNS_G3dGlb.cameraMtx;
    for (int i = 0; i < 12; i++) {
        scene.view[i / 3][i % 3] = (float)view[i] * one;
    }
    VecFx32 target = Camera_GetLookAtCamTarget(fieldSystem->camera);
    scene.target[0] = (float)target.x * one;
    scene.target[1] = (float)target.y * one;
    scene.target[2] = (float)target.z * one;
    u16 angle = Camera_GetPerspectiveAngle(fieldSystem->camera);
    float slope = (float)FX_SinIdx(angle) / (float)FX_CosIdx(angle);
    scene.extent = (float)Camera_GetDistance(fieldSystem->camera) * one * slope * 2.4f;
    GF_RTC_CopyTime(&time);
    scene.hour = (float)time.hour + (float)time.minute / 60.0f;
    scene.sun = IsOutside(fieldSystem->location->mapId) ? Clearness(WeatherManager_GetWeather(fieldSystem->mapSystems->weatherManager)) : 0.0f;
    const fx32 *proj = (const fx32 *)&NNS_G3dGlb.projMtx;
    for (int i = 0; i < 16; i++) {
        scene.proj[i / 4][i % 4] = (float)proj[i] * one;
    }
    scene.field = IsOutside(fieldSystem->location->mapId) ? 2 : 1;
    pc_gpu3d_scene(&scene);
}

int PcField_Draw(int kind) {
    int before = pc_gpu3d_tagged();
    NNS_G3dGeFlushBuffer();
    pc_gpu3d_tag(kind);
    return before;
}
