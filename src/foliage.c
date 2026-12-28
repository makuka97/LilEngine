#include "foliage.h"
#include "terrain.h"
#include "water.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint32_t FoliageHash(int cx, int cz, int idx, uint32_t seed) {
    uint32_t h = (uint32_t)cx * 374761393u + (uint32_t)cz * 668265263u + (uint32_t)idx * 2147483647u + seed;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static float NextFloat01(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return (float)(x & 0x00FFFFFFu) / (float)0x01000000u;
}

int FoliageGenerateChunkInstances(
    int cx,
    int cz,
    uint32_t seed,
    FoliageInstance *out_instances,
    int max_instances
) {
    if (cx < 0 || cx >= CHUNKS_PER_SIDE || cz < 0 || cz >= CHUNKS_PER_SIDE) return 0;
    if (out_instances == NULL || max_instances <= 0) return 0;

    int cap = max_instances < FOLIAGE_MAX_PER_CHUNK ? max_instances : FOLIAGE_MAX_PER_CHUNK;
    float origin_x = -WORLD_HALF + (float)cx * CHUNK_SIZE;
    float origin_z = -WORLD_HALF + (float)cz * CHUNK_SIZE;

    uint32_t rng = FoliageHash(cx, cz, 99, seed);
    if (rng == 0u) rng = 0x9E3779B9u;

    const float min_dist_sq = FOLIAGE_MIN_TRUNK_SPACING * FOLIAGE_MIN_TRUNK_SPACING;
    int count = 0;

    for (int attempt = 0; attempt < 96 && count < cap; attempt++) {
        float lx = 3.0f + NextFloat01(&rng) * (CHUNK_SIZE - 6.0f);
        float lz = 3.0f + NextFloat01(&rng) * (CHUNK_SIZE - 6.0f);
        float wx = origin_x + lx;
        float wz = origin_z + lz;

        float wy = TerrainGetHeight(wx, wz, seed);
        if (wy <= WATER_LEVEL + 0.15f) continue;

        float h_x = TerrainGetHeight(wx + 1.5f, wz, seed);
        float h_z = TerrainGetHeight(wx, wz + 1.5f, seed);
        float slope = sqrtf((h_x - wy) * (h_x - wy) + (h_z - wy) * (h_z - wy)) / 1.5f;
        if (slope > 0.62f) continue;

        float depth_near = WaterGetDepth(wx, wz, seed);
        float river_x = TerrainGetRiverCenterX(wz);
        float dist_river = fabsf(wx - river_x);

        FoliageSpecies species = FOLIAGE_CONIFER;
        if (wy < WATER_LEVEL + 1.6f && (dist_river < 24.0f || depth_near > -1.2f)) {
            if (NextFloat01(&rng) < 0.65f) {
                species = FOLIAGE_REED;
            } else {
                species = FOLIAGE_BROADLEAF;
            }
        } else if (wy > 42.0f) {
            if (NextFloat01(&rng) > 0.35f) continue;
            species = FOLIAGE_CONIFER;
        } else if (wy < 22.0f && NextFloat01(&rng) < 0.45f) {
            species = FOLIAGE_BROADLEAF;
        }

        bool too_close = false;
        float req_sq = (species == FOLIAGE_REED) ? (min_dist_sq * 0.35f) : min_dist_sq;
        for (int j = 0; j < count; j++) {
            float dx = out_instances[j].x - wx;
            float dz = out_instances[j].z - wz;
            if ((dx * dx + dz * dz) < req_sq) {
                too_close = true;
                break;
            }
        }
        if (too_close) continue;

        out_instances[count].x = wx;
        out_instances[count].y = wy;
        out_instances[count].z = wz;
        out_instances[count].scale = (species == FOLIAGE_REED)
            ? (0.75f + NextFloat01(&rng) * 0.55f)
            : (0.82f + NextFloat01(&rng) * 0.68f);
        out_instances[count].rotation_y = NextFloat01(&rng) * 6.2831853f;
        out_instances[count].species = species;
        count++;
    }

    return count;
}

#ifndef HEADLESS_TEST
#include "raymath.h"
#include "shaders.h"

typedef struct MeshBuilder {
    float *verts;
    float *norms;
    float *uvs;
    unsigned char *cols;
    int tri_cap;
    int tri_count;
} MeshBuilder;

static void BuilderInit(MeshBuilder *b, int tri_cap) {
    b->tri_cap = tri_cap;
    b->tri_count = 0;
    int vcap = tri_cap * 3;
    b->verts = (float *)MemAlloc((unsigned int)(vcap * 3) * sizeof(float));
    b->norms = (float *)MemAlloc((unsigned int)(vcap * 3) * sizeof(float));
    b->uvs   = (float *)MemAlloc((unsigned int)(vcap * 2) * sizeof(float));
    b->cols  = (unsigned char *)MemAlloc((unsigned int)(vcap * 4) * sizeof(unsigned char));
}

static void BuilderPushTri(
    MeshBuilder *b,
    Vector3 a, Vector3 b_pt, Vector3 c,
    float flex_a, float flex_b, float flex_c,
    Color col
) {
    if (b->tri_count >= b->tri_cap) return;
    Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b_pt, a), Vector3Subtract(c, a)));
    if (Vector3LengthSqr(n) < 0.0001f) n = (Vector3){ 0.0f, 1.0f, 0.0f };

    Vector3 pts[3] = { a, b_pt, c };
    float flex[3] = { flex_a, flex_b, flex_c };

    for (int k = 0; k < 3; k++) {
        int vi = b->tri_count * 3 + k;
        b->verts[vi * 3 + 0] = pts[k].x;
        b->verts[vi * 3 + 1] = pts[k].y;
        b->verts[vi * 3 + 2] = pts[k].z;

        b->norms[vi * 3 + 0] = n.x;
        b->norms[vi * 3 + 1] = n.y;
        b->norms[vi * 3 + 2] = n.z;

        b->uvs[vi * 2 + 0] = 0.0f;
        b->uvs[vi * 2 + 1] = flex[k];

        b->cols[vi * 4 + 0] = col.r;
        b->cols[vi * 4 + 1] = col.g;
        b->cols[vi * 4 + 2] = col.b;
        b->cols[vi * 4 + 3] = col.a;
    }
    b->tri_count++;
}

static void BuilderAddCone(MeshBuilder *b, float y0, float y1, float r0, float r1, int sides, float flex0, float flex1, Color col) {
    const float two_pi = 6.2831853f;
    for (int s = 0; s < sides; s++) {
        float a0 = ((float)s / (float)sides) * two_pi;
        float a1 = ((float)(s + 1) / (float)sides) * two_pi;

        Vector3 p00 = { cosf(a0) * r0, y0, sinf(a0) * r0 };
        Vector3 p10 = { cosf(a1) * r0, y0, sinf(a1) * r0 };
        Vector3 p01 = { cosf(a0) * r1, y1, sinf(a0) * r1 };
        Vector3 p11 = { cosf(a1) * r1, y1, sinf(a1) * r1 };

        BuilderPushTri(b, p00, p01, p10, flex0, flex1, flex0, col);
        if (r1 > 0.001f) {
            BuilderPushTri(b, p10, p01, p11, flex0, flex1, flex1, col);
        }
    }
}

static Mesh BuilderFinish(MeshBuilder *b) {
    Mesh m = { 0 };
    m.triangleCount = b->tri_count;
    m.vertexCount = b->tri_count * 3;
    m.vertices = b->verts;
    m.normals = b->norms;
    m.texcoords = b->uvs;
    m.colors = b->cols;
    UploadMesh(&m, false);
    return m;
}

static Mesh BuildConiferMesh(void) {
    MeshBuilder b;
    BuilderInit(&b, 64);
    Color bark = { 86, 62, 42, 255 };
    Color pine1 = { 34, 78, 38, 255 };
    Color pine2 = { 42, 94, 44, 255 };
    Color pine3 = { 52, 110, 50, 255 };

    BuilderAddCone(&b, -0.2f, 2.2f, 0.24f, 0.14f, 6, 0.0f, 0.15f, bark);
    BuilderAddCone(&b, 1.5f, 3.6f, 1.55f, 0.25f, 7, 0.20f, 0.45f, pine1);
    BuilderAddCone(&b, 2.8f, 4.9f, 1.25f, 0.18f, 7, 0.40f, 0.72f, pine2);
    BuilderAddCone(&b, 4.1f, 6.2f, 0.88f, 0.00f, 7, 0.65f, 1.00f, pine3);
    return BuilderFinish(&b);
}

static Mesh BuildBroadleafMesh(void) {
    MeshBuilder b;
    BuilderInit(&b, 64);
    Color bark = { 98, 72, 48, 255 };
    Color leaf1 = { 54, 108, 42, 255 };
    Color leaf2 = { 72, 128, 48, 255 };

    BuilderAddCone(&b, -0.2f, 2.4f, 0.26f, 0.16f, 6, 0.0f, 0.18f, bark);
    BuilderAddCone(&b, 1.9f, 3.3f, 0.65f, 1.55f, 7, 0.25f, 0.65f, leaf1);
    BuilderAddCone(&b, 3.3f, 4.8f, 1.55f, 0.35f, 7, 0.65f, 1.00f, leaf2);
    return BuilderFinish(&b);
}

static Mesh BuildReedMesh(void) {
    MeshBuilder b;
    BuilderInit(&b, 24);
    Color reed_col = { 88, 136, 56, 255 };

    for (int k = 0; k < 5; k++) {
        float ox = cosf((float)k * 1.25f) * 0.24f;
        float oz = sinf((float)k * 1.25f) * 0.24f;
        float h = 1.15f + (float)(k % 3) * 0.25f;
        Vector3 p0 = { ox - 0.05f, -0.1f, oz };
        Vector3 p1 = { ox + 0.05f, -0.1f, oz };
        Vector3 p2 = { ox + 0.03f, h, oz + 0.04f };
        BuilderPushTri(&b, p0, p2, p1, 0.0f, 1.0f, 0.0f, reed_col);
    }
    return BuilderFinish(&b);
}

bool FoliageWorldInit(FoliageWorld *foliage, uint32_t seed) {
    memset(foliage, 0, sizeof(FoliageWorld));
    foliage->seed = seed;

    foliage->shader = LoadShaderFromMemory(FOLIAGE_VS, FOLIAGE_FS);
    if (foliage->shader.id == 0) return false;

    foliage->shader.locs[SHADER_LOC_MATRIX_MVP] = GetShaderLocation(foliage->shader, "mvp");
    foliage->shader.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocationAttrib(foliage->shader, "instanceTransform");

    foliage->loc_view_pos    = GetShaderLocation(foliage->shader, "viewPos");
    foliage->loc_sun_dir     = GetShaderLocation(foliage->shader, "sunDir");
    foliage->loc_sky_horizon = GetShaderLocation(foliage->shader, "skyHorizonColor");
    foliage->loc_sky_zenith  = GetShaderLocation(foliage->shader, "skyZenithColor");
    foliage->loc_fog_density = GetShaderLocation(foliage->shader, "fogDensity");
    foliage->loc_time        = GetShaderLocation(foliage->shader, "time");

    foliage->species_meshes[FOLIAGE_CONIFER]   = BuildConiferMesh();
    foliage->species_meshes[FOLIAGE_BROADLEAF] = BuildBroadleafMesh();
    foliage->species_meshes[FOLIAGE_REED]      = BuildReedMesh();

    for (int s = 0; s < FOLIAGE_SPECIES_COUNT; s++) {
        foliage->species_materials[s] = LoadMaterialDefault();
        foliage->species_materials[s].shader = foliage->shader;
        foliage->scratch_matrices[s] = (Matrix *)MemAlloc(FOLIAGE_MAX_VISIBLE_INST * sizeof(Matrix));
    }

    return true;
}

int FoliageWorldDraw(
    FoliageWorld *foliage,
    Camera3D camera,
    Vector3 sun_dir,
    Vector3 sky_horizon,
    Vector3 sky_zenith,
    float sim_time,
    const SurvivalState *survival
) {
    float fog_density = FOG_DENSITY;
    SetShaderValue(foliage->shader, foliage->loc_view_pos, &camera.position, SHADER_UNIFORM_VEC3);
    SetShaderValue(foliage->shader, foliage->loc_sun_dir, &sun_dir, SHADER_UNIFORM_VEC3);
    SetShaderValue(foliage->shader, foliage->loc_sky_horizon, &sky_horizon, SHADER_UNIFORM_VEC3);
    SetShaderValue(foliage->shader, foliage->loc_sky_zenith, &sky_zenith, SHADER_UNIFORM_VEC3);
    SetShaderValue(foliage->shader, foliage->loc_fog_density, &fog_density, SHADER_UNIFORM_FLOAT);
    SetShaderValue(foliage->shader, foliage->loc_time, &sim_time, SHADER_UNIFORM_FLOAT);

    // Upload active torch/campfire point lights to foliage shader
    if (survival != NULL) {
        PointLightData lights[MAX_POINT_LIGHTS];
        float yaw = atan2f(camera.target.x - camera.position.x, -(camera.target.z - camera.position.z));
        int lcount = SurvivalGatherPointLights(survival, camera.position.x, camera.position.y, camera.position.z, yaw, sim_time, lights, MAX_POINT_LIGHTS);
        int loc_cnt = GetShaderLocation(foliage->shader, "uPointLightCount");
        if (loc_cnt >= 0) {
            SetShaderValue(foliage->shader, loc_cnt, &lcount, SHADER_UNIFORM_INT);
            for (int i = 0; i < lcount; i++) {
                float p4[4] = { lights[i].x, lights[i].y, lights[i].z, lights[i].radius };
                float c3[3] = { lights[i].r, lights[i].g, lights[i].b };
                int lp = GetShaderLocation(foliage->shader, TextFormat("uPointLightPos[%d]", i));
                int lc = GetShaderLocation(foliage->shader, TextFormat("uPointLightColor[%d]", i));
                if (lp >= 0) SetShaderValue(foliage->shader, lp, p4, SHADER_UNIFORM_VEC4);
                if (lc >= 0) SetShaderValue(foliage->shader, lc, c3, SHADER_UNIFORM_VEC3);
            }
        }
    }

    int counts[FOLIAGE_SPECIES_COUNT] = { 0 };
    Vector3 cpos = camera.position;
    Vector3 cfwd = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
    TerrainVec3 t_cpos = { cpos.x, cpos.y, cpos.z };
    TerrainVec3 t_cfwd = { cfwd.x, cfwd.y, cfwd.z };

    int min_cx = (int)floorf((cpos.x - FOLIAGE_VIEW_DIST + WORLD_HALF) / CHUNK_SIZE);
    int max_cx = (int)floorf((cpos.x + FOLIAGE_VIEW_DIST + WORLD_HALF) / CHUNK_SIZE);
    int min_cz = (int)floorf((cpos.z - FOLIAGE_VIEW_DIST + WORLD_HALF) / CHUNK_SIZE);
    int max_cz = (int)floorf((cpos.z + FOLIAGE_VIEW_DIST + WORLD_HALF) / CHUNK_SIZE);

    if (min_cx < 0) min_cx = 0;
    if (max_cx >= CHUNKS_PER_SIDE) max_cx = CHUNKS_PER_SIDE - 1;
    if (min_cz < 0) min_cz = 0;
    if (max_cz >= CHUNKS_PER_SIDE) max_cz = CHUNKS_PER_SIDE - 1;

    for (int cz = min_cz; cz <= max_cz; cz++) {
        for (int cx = min_cx; cx <= max_cx; cx++) {
            if (!TerrainIsChunkVisible(cx, cz, t_cpos, t_cfwd, FOLIAGE_VIEW_DIST)) continue;

            FoliageChunk *fc = &foliage->chunks[cz][cx];
            if (!fc->generated) {
                fc->count = FoliageGenerateChunkInstances(cx, cz, foliage->seed, fc->items, FOLIAGE_MAX_PER_CHUNK);
                fc->generated = true;
            }

            for (int i = 0; i < fc->count; i++) {
                const FoliageInstance *inst = &fc->items[i];
                if (survival != NULL) {
                    int kind = (inst->species == FOLIAGE_REED) ? 3 : 1;
                    uint32_t nid = SurvivalMakeNodeId(kind, cx, cz, i);
                    if (SurvivalIsNodeHarvested(survival, nid)) continue;
                }

                int sp = (int)inst->species;
                if (sp < 0 || sp >= FOLIAGE_SPECIES_COUNT) continue;
                if (counts[sp] < FOLIAGE_MAX_VISIBLE_INST) {
                    Matrix m = MatrixMultiply(
                        MatrixMultiply(
                            MatrixScale(inst->scale, inst->scale, inst->scale),
                            MatrixRotateY(inst->rotation_y)
                        ),
                        MatrixTranslate(inst->x, inst->y, inst->z)
                    );
                    foliage->scratch_matrices[sp][counts[sp]++] = m;
                }
            }
        }
    }

    int total_drawn = 0;
    for (int s = 0; s < FOLIAGE_SPECIES_COUNT; s++) {
        if (counts[s] > 0) {
            DrawMeshInstanced(foliage->species_meshes[s], foliage->species_materials[s], foliage->scratch_matrices[s], counts[s]);
            total_drawn += counts[s];
        }
    }
    return total_drawn;
}

void FoliageWorldUnload(FoliageWorld *foliage) {
    for (int s = 0; s < FOLIAGE_SPECIES_COUNT; s++) {
        UnloadMesh(foliage->species_meshes[s]);
        foliage->species_materials[s].shader = (Shader){ 0 };
        UnloadMaterial(foliage->species_materials[s]);
        if (foliage->scratch_matrices[s] != NULL) {
            MemFree(foliage->scratch_matrices[s]);
            foliage->scratch_matrices[s] = NULL;
        }
    }
    UnloadShader(foliage->shader);
}
#endif // HEADLESS_TEST
