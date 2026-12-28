#ifndef WATER_H
#define WATER_H

#include <stdbool.h>
#include <stdint.h>
#include "terrain.h"

// Pure water math (available in both headless tests and runtime)
float WaterGetDepth(float x, float z, uint32_t seed);
void WaterGetFlowVector(float x, float z, float *out_fx, float *out_fz);
bool WaterChunkHasWater(int cx, int cz, uint32_t seed);

#ifndef HEADLESS_TEST
#include "raylib.h"

typedef struct WaterChunk {
    int cx;
    int cz;
    Mesh mesh;
    bool has_water;
} WaterChunk;

typedef struct WaterWorld {
    uint32_t seed;
    WaterChunk *chunks;
    int chunk_count;
    int active_water_chunks;
    Shader shader;
    int loc_view_pos;
    int loc_sun_dir;
    int loc_sky_horizon;
    int loc_sky_zenith;
    int loc_time;
    int loc_fog_density;
    Material material;
} WaterWorld;

bool WaterWorldInit(WaterWorld *water, uint32_t seed);
int WaterWorldDraw(WaterWorld *water, Camera3D camera, Vector3 sun_dir, Vector3 sky_horizon, Vector3 sky_zenith, float time_sec);

void WaterWorldUnload(WaterWorld *water);
#endif // HEADLESS_TEST

#endif // WATER_H
