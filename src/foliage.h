#ifndef FOLIAGE_H
#define FOLIAGE_H

#include <stdbool.h>
#include <stdint.h>
#include "config.h"

typedef enum FoliageSpecies {
    FOLIAGE_CONIFER = 0,
    FOLIAGE_BROADLEAF = 1,
    FOLIAGE_REED = 2,
    FOLIAGE_SPECIES_COUNT = 3
} FoliageSpecies;

typedef struct FoliageInstance {
    float x;
    float y;
    float z;
    float scale;
    float rotation_y;
    FoliageSpecies species;
} FoliageInstance;

typedef struct FoliageChunk {
    bool generated;
    int count;
    FoliageInstance items[FOLIAGE_MAX_PER_CHUNK];
} FoliageChunk;

int FoliageGenerateChunkInstances(
    int cx,
    int cz,
    uint32_t seed,
    FoliageInstance *out_instances,
    int max_instances
);

#ifndef HEADLESS_TEST
#include "raylib.h"
#include "survival.h"

typedef struct FoliageWorld {
    uint32_t seed;
    Mesh species_meshes[FOLIAGE_SPECIES_COUNT];
    Material species_materials[FOLIAGE_SPECIES_COUNT];
    Shader shader;
    int loc_view_pos;
    int loc_sun_dir;
    int loc_sky_horizon;
    int loc_sky_zenith;
    int loc_fog_density;
    int loc_time;
    Matrix *scratch_matrices[FOLIAGE_SPECIES_COUNT];
    FoliageChunk chunks[CHUNKS_PER_SIDE][CHUNKS_PER_SIDE];
} FoliageWorld;

bool FoliageWorldInit(FoliageWorld *foliage, uint32_t seed);
int FoliageWorldDraw(
    FoliageWorld *foliage,
    Camera3D camera,
    Vector3 sun_dir,
    Vector3 sky_horizon,
    Vector3 sky_zenith,
    float sim_time,
    const SurvivalState *survival
);
void FoliageWorldUnload(FoliageWorld *foliage);
#endif // HEADLESS_TEST

#endif // FOLIAGE_H
