#include "terrain.h"
#include "config.h"

#include <math.h>
#include <stdlib.h>

static float SmoothStep(float edge0, float edge1, float x) {
    float t = (x - edge0) / (edge1 - edge0);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

static float Hash2D(int ix, int iz, uint32_t seed) {
    uint32_t h = (uint32_t)ix * 374761393u + (uint32_t)iz * 668265263u + seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= (h >> 16);
    return (float)(h & 0x00FFFFFFu) / (float)0x01000000u;
}

static float ValueNoise2D(float x, float z, uint32_t seed) {
    int ix = (int)floorf(x);
    int iz = (int)floorf(z);
    float fx = x - (float)ix;
    float fz = z - (float)iz;

    float ux = fx * fx * (3.0f - 2.0f * fx);
    float uz = fz * fz * (3.0f - 2.0f * fz);

    float a = Hash2D(ix,     iz,     seed);
    float b = Hash2D(ix + 1, iz,     seed);
    float c = Hash2D(ix,     iz + 1, seed);
    float d = Hash2D(ix + 1, iz + 1, seed);

    float ab = a + (b - a) * ux;
    float cd = c + (d - c) * ux;
    return ab + (cd - ab) * uz;
}

static float FractalNoise(float x, float z, uint32_t seed) {
    float sum = 0.0f;
    float amp = 0.55f;
    float freq = 1.0f;

    for (int i = 0; i < 4; i++) {
        sum += amp * ValueNoise2D(x * freq, z * freq, seed + (uint32_t)(i * 1013));
        freq *= 2.03f;
        amp *= 0.48f;
    }
    return sum;
}

float TerrainGetRiverCenterX(float z) {
    // Gentle S-curve river winding north-to-south across the map
    return 140.0f * sinf(z * 0.0045f) + 55.0f * cosf(z * 0.011f + 0.7f);
}

float TerrainGetHeight(float x, float z, uint32_t seed) {
    // Base rolling hills + ridged highland peaks
    float n_macro = FractalNoise(x * 0.0022f, z * 0.0022f, seed);
    float n_detail = FractalNoise(x * 0.014f, z * 0.014f, seed + 7919u);

    float ridge = 1.0f - fabsf(n_macro * 2.0f - 1.0f);
    ridge = ridge * ridge;

    float base_height = 2.5f + n_macro * 26.0f + ridge * 32.0f + (n_detail - 0.5f) * 3.2f;

    // Carve main winding river channel below WATER_LEVEL
    float river_x = TerrainGetRiverCenterX(z);
    float dist_river = fabsf(x - river_x);
    float river_half_width = 18.0f + 5.0f * sinf(z * 0.009f);
    float river_blend = SmoothStep(river_half_width * 0.45f, river_half_width * 2.6f, dist_river);
    float river_bed = -3.2f + (n_detail - 0.5f) * 0.5f;

    float h = river_bed + (base_height - river_bed) * river_blend;

    // Carve a scenic central-east lake basin connected to the river valley
    float dx_lake = (x - 190.0f) / 145.0f;
    float dz_lake = (z - 120.0f) / 115.0f;
    float lake_r = sqrtf(dx_lake * dx_lake + dz_lake * dz_lake);
    float lake_blend = SmoothStep(0.55f, 1.25f, lake_r);
    float lake_bed = -4.5f + (n_detail - 0.5f) * 0.4f;

    h = lake_bed + (h - lake_bed) * lake_blend;
    return h;
}

TerrainVec3 TerrainGetNormal(float x, float z, uint32_t seed) {
    const float eps = 0.75f;
    float hL = TerrainGetHeight(x - eps, z, seed);
    float hR = TerrainGetHeight(x + eps, z, seed);
    float hD = TerrainGetHeight(x, z - eps, seed);
    float hU = TerrainGetHeight(x, z + eps, seed);

    TerrainVec3 n = { hL - hR, 2.0f * eps, hD - hU };
    float len = sqrtf(n.x * n.x + n.y * n.y + n.z * n.z);
    if (len > 0.00001f) {
        n.x /= len;
        n.y /= len;
        n.z /= len;
    } else {
        n.x = 0.0f;
        n.y = 1.0f;
        n.z = 0.0f;
    }
    return n;
}

bool TerrainIsChunkVisible(int cx, int cz, TerrainVec3 cam_pos, TerrainVec3 cam_forward, float max_dist) {
    float min_x = -WORLD_HALF + (float)cx * CHUNK_SIZE;
    float min_z = -WORLD_HALF + (float)cz * CHUNK_SIZE;
    float center_x = min_x + CHUNK_SIZE * 0.5f;
    float center_z = min_z + CHUNK_SIZE * 0.5f;

    // Chunk bounding radius in XZ plus generous vertical margin
    const float chunk_radius = CHUNK_SIZE * 0.85f;

    float dx = center_x - cam_pos.x;
    float dz = center_z - cam_pos.z;
    float dist_sq = dx * dx + dz * dz;
    float cull_dist = max_dist + chunk_radius;

    if (dist_sq > cull_dist * cull_dist) {
        return false;
    }

    // Always keep immediate chunks around the camera visible
    if (dist_sq < (CHUNK_SIZE * 1.6f) * (CHUNK_SIZE * 1.6f)) {
        return true;
    }

    // Horizontal view cone check (wide ~125 deg FOV margin so corners never clip)
    float fwd_len = sqrtf(cam_forward.x * cam_forward.x + cam_forward.z * cam_forward.z);
    if (fwd_len < 0.001f) {
        return true;
    }
    float fx = cam_forward.x / fwd_len;
    float fz = cam_forward.z / fwd_len;

    float dist = sqrtf(dist_sq);
    float dot = (dx * fx + dz * fz) / dist;
    return dot > -0.35f;
}

#ifndef HEADLESS_TEST
#include "shaders.h"

static void BuildChunkMesh(TerrainChunk *chunk, uint32_t seed) {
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

    float min_y = 1e9f;
    float max_y = -1e9f;

    int v = 0;
    for (int gz = 0; gz < side; gz++) {
        for (int gx = 0; gx < side; gx++) {
            float wx = origin_x + (float)gx * step;
            float wz = origin_z + (float)gz * step;
            float wy = TerrainGetHeight(wx, wz, seed);
            TerrainVec3 n = TerrainGetNormal(wx, wz, seed);

            if (wy < min_y) min_y = wy;
            if (wy > max_y) max_y = wy;

            mesh.vertices[v * 3 + 0] = wx;
            mesh.vertices[v * 3 + 1] = wy;
            mesh.vertices[v * 3 + 2] = wz;

            mesh.normals[v * 3 + 0] = n.x;
            mesh.normals[v * 3 + 1] = n.y;
            mesh.normals[v * 3 + 2] = n.z;

            mesh.texcoords[v * 2 + 0] = wx / CHUNK_SIZE;
            mesh.texcoords[v * 2 + 1] = wz / CHUNK_SIZE;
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

            // Counter-clockwise winding when viewed from +Y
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
    chunk->bounds = (BoundingBox){
        .min = { origin_x, min_y, origin_z },
        .max = { origin_x + CHUNK_SIZE, max_y, origin_z + CHUNK_SIZE }
    };
    chunk->uploaded = true;
}

bool TerrainWorldInit(TerrainWorld *world, uint32_t seed) {
    world->seed = seed;
    world->chunk_count = CHUNKS_PER_SIDE * CHUNKS_PER_SIDE;
    world->chunks = (TerrainChunk *)MemAlloc((unsigned int)world->chunk_count * sizeof(TerrainChunk));
    if (world->chunks == NULL) {
        return false;
    }

    world->shader = LoadShaderFromMemory(TERRAIN_VS, TERRAIN_FS);
    if (world->shader.id == 0) {
        MemFree(world->chunks);
        world->chunks = NULL;
        return false;
    }

    world->loc_view_pos    = GetShaderLocation(world->shader, "viewPos");
    world->loc_sun_dir     = GetShaderLocation(world->shader, "sunDir");
    world->loc_sky_horizon = GetShaderLocation(world->shader, "skyHorizonColor");
    world->loc_sky_zenith  = GetShaderLocation(world->shader, "skyZenithColor");
    world->loc_water_level = GetShaderLocation(world->shader, "waterLevel");
    world->loc_fog_density = GetShaderLocation(world->shader, "fogDensity");

    world->material = LoadMaterialDefault();
    world->material.shader = world->shader;

    int i = 0;
    for (int cz = 0; cz < CHUNKS_PER_SIDE; cz++) {
        for (int cx = 0; cx < CHUNKS_PER_SIDE; cx++) {
            world->chunks[i].cx = cx;
            world->chunks[i].cz = cz;
            world->chunks[i].uploaded = false;
            BuildChunkMesh(&world->chunks[i], seed);
            i++;
        }
    }

    return true;
}

int TerrainWorldDraw(TerrainWorld *world, Camera3D camera, Vector3 sun_dir, Vector3 sky_horizon, Vector3 sky_zenith) {
    float view_pos[3] = { camera.position.x, camera.position.y, camera.position.z };
    float sun[3] = { sun_dir.x, sun_dir.y, sun_dir.z };
    float hor[3] = { sky_horizon.x, sky_horizon.y, sky_horizon.z };
    float zen[3] = { sky_zenith.x, sky_zenith.y, sky_zenith.z };
    float water_level = WATER_LEVEL;
    float fog_density = FOG_DENSITY;

    SetShaderValue(world->shader, world->loc_view_pos, view_pos, SHADER_UNIFORM_VEC3);
    SetShaderValue(world->shader, world->loc_sun_dir, sun, SHADER_UNIFORM_VEC3);
    SetShaderValue(world->shader, world->loc_sky_horizon, hor, SHADER_UNIFORM_VEC3);
    SetShaderValue(world->shader, world->loc_sky_zenith, zen, SHADER_UNIFORM_VEC3);
    SetShaderValue(world->shader, world->loc_water_level, &water_level, SHADER_UNIFORM_FLOAT);
    SetShaderValue(world->shader, world->loc_fog_density, &fog_density, SHADER_UNIFORM_FLOAT);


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

    int drawn_chunks = 0;
    for (int i = 0; i < world->chunk_count; i++) {
        TerrainChunk *c = &world->chunks[i];
        if (!c->uploaded) continue;
        if (!TerrainIsChunkVisible(c->cx, c->cz, cpos, cfwd, MAX_VIEW_DIST)) continue;

        DrawMesh(c->mesh, world->material, identity);
        drawn_chunks++;
    }

    return drawn_chunks;
}

void TerrainWorldUnload(TerrainWorld *world) {
    if (world->chunks != NULL) {
        for (int i = 0; i < world->chunk_count; i++) {
            if (world->chunks[i].uploaded) {
                UnloadMesh(world->chunks[i].mesh);
            }
        }
        MemFree(world->chunks);
        world->chunks = NULL;
    }

    // Reset material shader pointer before unloading so default shader is not double-freed
    world->material.shader = (Shader){ 0 };
    UnloadMaterial(world->material);
    UnloadShader(world->shader);
}
#endif // HEADLESS_TEST
