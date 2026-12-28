#include "water.h"
#include "config.h"

#include <math.h>
#include <stdlib.h>

static float SmoothStepWater(float edge0, float edge1, float x) {
    float t = (x - edge0) / (edge1 - edge0);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

float WaterGetDepth(float x, float z, uint32_t seed) {
    return WATER_LEVEL - TerrainGetHeight(x, z, seed);
}

void WaterGetFlowVector(float x, float z, float *out_fx, float *out_fz) {
    // River tangent follows d(TerrainGetRiverCenterX)/dz toward +Z downstream
    const float eps = 1.0f;
    float dx = TerrainGetRiverCenterX(z + eps) - TerrainGetRiverCenterX(z - eps);
    float dz = 2.0f * eps;
    float len = sqrtf(dx * dx + dz * dz);
    float tx = (len > 0.0001f) ? (dx / len) : 0.0f;
    float tz = (len > 0.0001f) ? (dz / len) : 1.0f;

    float river_x = TerrainGetRiverCenterX(z);
    float dist_river = fabsf(x - river_x);
    float river_weight = 1.0f - SmoothStepWater(18.0f, 52.0f, dist_river);

    // Calm lake basin reduces linear current in favor of gentle wind drift
    float dx_lake = (x - 190.0f) / 145.0f;
    float dz_lake = (z - 120.0f) / 115.0f;
    float lake_r = sqrtf(dx_lake * dx_lake + dz_lake * dz_lake);
    float lake_calm = SmoothStepWater(0.45f, 1.15f, lake_r);

    float current_speed = (0.14f + 0.86f * river_weight) * (0.20f + 0.80f * lake_calm);
    *out_fx = tx * current_speed;
    *out_fz = tz * current_speed;
}

bool WaterChunkHasWater(int cx, int cz, uint32_t seed) {
    const int side = CHUNK_VERTS_SIDE;
    const int quads = side - 1;
    const float step = CHUNK_SIZE / (float)quads;

    float origin_x = -WORLD_HALF + (float)cx * CHUNK_SIZE;
    float origin_z = -WORLD_HALF + (float)cz * CHUNK_SIZE;

    for (int gz = 0; gz < side; gz++) {
        for (int gx = 0; gx < side; gx++) {
            float wx = origin_x + (float)gx * step;
            float wz = origin_z + (float)gz * step;
            if (TerrainGetHeight(wx, wz, seed) < WATER_LEVEL + 0.25f) {
                return true;
            }
        }
    }
    return false;
}

#ifndef HEADLESS_TEST
#include "rlgl.h"
#include "shaders.h"

static void BuildWaterChunkMesh(WaterChunk *chunk, uint32_t seed) {
    if (!WaterChunkHasWater(chunk->cx, chunk->cz, seed)) {
        chunk->has_water = false;
        return;
    }

    const int side = CHUNK_VERTS_SIDE;
    const int quads = side - 1;
    const int vert_count = side * side;
    const int tri_count = quads * quads * 2;
    const float step = CHUNK_SIZE / (float)quads;

    float origin_x = -WORLD_HALF + (float)chunk->cx * CHUNK_SIZE;
    float origin_z = -WORLD_HALF + (float)chunk->cz * CHUNK_SIZE;

    Mesh mesh = { 0 };
    mesh.vertexCount = vert_count;
    mesh.triangleCount = tri_count;
    mesh.vertices = (float *)MemAlloc((unsigned int)(vert_count * 3) * sizeof(float));
    mesh.normals = (float *)MemAlloc((unsigned int)(vert_count * 3) * sizeof(float));
    mesh.texcoords = (float *)MemAlloc((unsigned int)(vert_count * 2) * sizeof(float));
    mesh.indices = (unsigned short *)MemAlloc((unsigned int)(tri_count * 3) * sizeof(unsigned short));

    int v = 0;
    for (int gz = 0; gz < side; gz++) {
        for (int gx = 0; gx < side; gx++) {
            float wx = origin_x + (float)gx * step;
            float wz = origin_z + (float)gz * step;
            float depth = WaterGetDepth(wx, wz, seed);
            float fx = 0.0f;
            float fz = 0.0f;
            WaterGetFlowVector(wx, wz, &fx, &fz);

            mesh.vertices[v * 3 + 0] = wx;
            mesh.vertices[v * 3 + 1] = WATER_LEVEL;
            mesh.vertices[v * 3 + 2] = wz;

            // Store exact water depth in normal.x for shoreline foam & absorption
            mesh.normals[v * 3 + 0] = depth;
            mesh.normals[v * 3 + 1] = 1.0f;
            mesh.normals[v * 3 + 2] = 0.0f;

            // Store downstream river flow vector in texcoord
            mesh.texcoords[v * 2 + 0] = fx;
            mesh.texcoords[v * 2 + 1] = fz;
            v++;
        }
    }

    int idx = 0;
    for (int gz = 0; gz < quads; gz++) {
        for (int gx = 0; gx < quads; gx++) {
            unsigned short i0 = (unsigned short)(gz * side + gx);
            unsigned short i1 = (unsigned short)(i0 + 1);
            unsigned short i2 = (unsigned short)((gz + 1) * side + gx);
            unsigned short i3 = (unsigned short)(i2 + 1);

            mesh.indices[idx++] = i0;
            mesh.indices[idx++] = i2;
            mesh.indices[idx++] = i1;

            mesh.indices[idx++] = i1;
            mesh.indices[idx++] = i2;
            mesh.indices[idx++] = i3;
        }
    }

    UploadMesh(&mesh, false);
    chunk->mesh = mesh;
    chunk->has_water = true;
}

bool WaterWorldInit(WaterWorld *water, uint32_t seed) {
    water->seed = seed;
    water->chunk_count = CHUNKS_PER_SIDE * CHUNKS_PER_SIDE;
    water->active_water_chunks = 0;
    water->chunks = (WaterChunk *)MemAlloc((unsigned int)water->chunk_count * sizeof(WaterChunk));
    if (water->chunks == NULL) {
        return false;
    }

    water->shader = LoadShaderFromMemory(WATER_VS, WATER_FS);
    if (water->shader.id == 0) {
        MemFree(water->chunks);
        water->chunks = NULL;
        return false;
    }

    water->loc_view_pos    = GetShaderLocation(water->shader, "viewPos");
    water->loc_sun_dir     = GetShaderLocation(water->shader, "sunDir");
    water->loc_sky_horizon = GetShaderLocation(water->shader, "skyHorizonColor");
    water->loc_sky_zenith  = GetShaderLocation(water->shader, "skyZenithColor");
    water->loc_time        = GetShaderLocation(water->shader, "time");
    water->loc_fog_density = GetShaderLocation(water->shader, "fogDensity");

    water->material = LoadMaterialDefault();
    water->material.shader = water->shader;

    int i = 0;
    for (int cz = 0; cz < CHUNKS_PER_SIDE; cz++) {
        for (int cx = 0; cx < CHUNKS_PER_SIDE; cx++) {
            water->chunks[i].cx = cx;
            water->chunks[i].cz = cz;
            water->chunks[i].has_water = false;
            BuildWaterChunkMesh(&water->chunks[i], seed);
            if (water->chunks[i].has_water) {
                water->active_water_chunks++;
            }
            i++;
        }
    }

    return true;
}

int WaterWorldDraw(WaterWorld *water, Camera3D camera, Vector3 sun_dir, Vector3 sky_horizon, Vector3 sky_zenith, float time_sec) {
    float view_pos[3] = { camera.position.x, camera.position.y, camera.position.z };
    float sun[3] = { sun_dir.x, sun_dir.y, sun_dir.z };
    float hor[3] = { sky_horizon.x, sky_horizon.y, sky_horizon.z };
    float zen[3] = { sky_zenith.x, sky_zenith.y, sky_zenith.z };
    float fog_density = FOG_DENSITY;

    SetShaderValue(water->shader, water->loc_view_pos, view_pos, SHADER_UNIFORM_VEC3);
    SetShaderValue(water->shader, water->loc_sun_dir, sun, SHADER_UNIFORM_VEC3);
    SetShaderValue(water->shader, water->loc_sky_horizon, hor, SHADER_UNIFORM_VEC3);
    SetShaderValue(water->shader, water->loc_sky_zenith, zen, SHADER_UNIFORM_VEC3);
    SetShaderValue(water->shader, water->loc_time, &time_sec, SHADER_UNIFORM_FLOAT);
    SetShaderValue(water->shader, water->loc_fog_density, &fog_density, SHADER_UNIFORM_FLOAT);

    TerrainVec3 cpos = { camera.position.x, camera.position.y, camera.position.z };
    TerrainVec3 cfwd = {
        camera.target.x - camera.position.x,
        camera.target.y - camera.position.y,
        camera.target.z - camera.position.z
    };

    Matrix identity = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };

    BeginBlendMode(BLEND_ALPHA);
    rlDisableBackfaceCulling();

    int drawn_water = 0;
    for (int i = 0; i < water->chunk_count; i++) {
        WaterChunk *c = &water->chunks[i];
        if (!c->has_water) continue;
        if (!TerrainIsChunkVisible(c->cx, c->cz, cpos, cfwd, MAX_VIEW_DIST)) continue;

        DrawMesh(c->mesh, water->material, identity);
        drawn_water++;
    }

    rlEnableBackfaceCulling();
    EndBlendMode();

    return drawn_water;
}

void WaterWorldUnload(WaterWorld *water) {
    if (water->chunks != NULL) {
        for (int i = 0; i < water->chunk_count; i++) {
            if (water->chunks[i].has_water) {
                UnloadMesh(water->chunks[i].mesh);
            }
        }
        MemFree(water->chunks);
        water->chunks = NULL;
    }

    water->material.shader = (Shader){ 0 };
    UnloadMaterial(water->material);
    UnloadShader(water->shader);
}
#endif // HEADLESS_TEST
