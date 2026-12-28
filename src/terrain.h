#ifndef TERRAIN_H
#define TERRAIN_H

#include <stdbool.h>
#include <stdint.h>

typedef struct TerrainVec3 {
    float x;
    float y;
    float z;
} TerrainVec3;

// Pure deterministic terrain math (available in both headless tests and runtime)
float TerrainGetRiverCenterX(float z);
float TerrainGetHeight(float x, float z, uint32_t seed);
TerrainVec3 TerrainGetNormal(float x, float z, uint32_t seed);
bool TerrainIsChunkVisible(int cx, int cz, TerrainVec3 cam_pos, TerrainVec3 cam_forward, float max_dist);

#ifndef HEADLESS_TEST
#include "raylib.h"

typedef struct TerrainChunk {
    int cx;
    int cz;
    BoundingBox bounds;
    Mesh mesh;
    bool uploaded;
} TerrainChunk;

typedef struct TerrainWorld {
    uint32_t seed;
    TerrainChunk *chunks;
    int chunk_count;
    Shader shader;
    int loc_view_pos;
    int loc_sun_dir;
    int loc_sky_horizon;
    int loc_sky_zenith;
    int loc_water_level;
    int loc_fog_density;
    Material material;
} TerrainWorld;

bool TerrainWorldInit(TerrainWorld *world, uint32_t seed);
int TerrainWorldDraw(TerrainWorld *world, Camera3D camera, Vector3 sun_dir, Vector3 sky_horizon, Vector3 sky_zenith);

void TerrainWorldUnload(TerrainWorld *world);
#endif // HEADLESS_TEST

#endif // TERRAIN_H
