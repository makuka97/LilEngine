#include "animals.h"
#include "terrain.h"
#include "water.h"

#include <math.h>
#include <string.h>

static uint32_t RngNext(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static float RngFloat01(uint32_t *state) {
    return (float)(RngNext(state) & 0x00FFFFFFu) / (float)0x01000000u;
}

static float RngRange(uint32_t *state, float lo, float hi) {
    return lo + RngFloat01(state) * (hi - lo);
}

static float WrapAngle(float a) {
    const float pi = 3.14159265f;
    const float two_pi = 6.2831853f;
    while (a > pi) a -= two_pi;
    while (a < -pi) a += two_pi;
    return a;
}

static float TurnToward(float current, float target, float max_step) {
    float diff = WrapAngle(target - current);
    if (diff > max_step) diff = max_step;
    if (diff < -max_step) diff = -max_step;
    return WrapAngle(current + diff);
}

static float ClampF(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

void AnimalSimInit(AnimalSim *sim, uint32_t seed) {
    memset(sim, 0, sizeof(AnimalSim));
    sim->rng = seed ^ 0x5BF03635u;
    if (sim->rng == 0u) sim->rng = 0x12345678u;

    const float spawn_bound = WORLD_HALF - 48.0f;

    // 1. Spawn Forest Deer in meadows and gentle woodlands
    for (int i = 0; i < ANIMAL_COUNT_DEER && sim->count < ANIMAL_MAX_COUNT; i++) {
        float x = 0.0f, z = 0.0f, h = 0.0f;
        for (int attempt = 0; attempt < 80; attempt++) {
            float spread = (i < 24) ? 280.0f : spawn_bound;
            x = RngRange(&sim->rng, -spread, spread);
            z = RngRange(&sim->rng, -spread, spread);
            h = TerrainGetHeight(x, z, seed);
            TerrainVec3 n = TerrainGetNormal(x, z, seed);
            if (h > WATER_LEVEL + 1.2f && h < 36.0f && n.y >= 0.83f) {
                break;
            }
        }

        Animal *a = &sim->items[sim->count++];
        a->x = x;
        a->y = h;
        a->z = z;
        a->yaw = RngRange(&sim->rng, -3.14f, 3.14f);
        a->scale = RngRange(&sim->rng, 0.90f, 1.15f);
        a->anim_phase = RngRange(&sim->rng, 0.0f, 6.28f);
        a->state_timer = RngRange(&sim->rng, 1.5f, 6.0f);
        a->thirst = RngRange(&sim->rng, 0.1f, 0.85f);
        a->species = ANIMAL_DEER;
        a->state = (i % 2 == 0) ? ASTATE_IDLE : ASTATE_WANDER;
        a->variant = (uint8_t)(RngNext(&sim->rng) & 3u);
        sim->deer_count++;
    }

    // 2. Spawn Shoreline Waterfowl along the winding river and central lake
    for (int i = 0; i < ANIMAL_COUNT_BIRDS && sim->count < ANIMAL_MAX_COUNT; i++) {
        float x = 0.0f, z = 0.0f, h = 0.0f;
        for (int attempt = 0; attempt < 80; attempt++) {
            if (i % 3 == 0) {
                float ang = RngRange(&sim->rng, 0.0f, 6.2831853f);
                float rad = RngRange(&sim->rng, 35.0f, 145.0f);
                x = 190.0f + cosf(ang) * rad;
                z = 120.0f + sinf(ang) * rad;
            } else {
                z = RngRange(&sim->rng, -680.0f, 680.0f);
                float rx = TerrainGetRiverCenterX(z);
                float side = (RngFloat01(&sim->rng) < 0.5f) ? -1.0f : 1.0f;
                x = rx + side * RngRange(&sim->rng, 4.0f, 26.0f);
            }
            h = TerrainGetHeight(x, z, seed);
            TerrainVec3 n = TerrainGetNormal(x, z, seed);
            if (h > WATER_LEVEL - 2.2f && h < WATER_LEVEL + 2.8f && n.y >= 0.82f) {
                break;
            }
        }

        Animal *a = &sim->items[sim->count++];
        a->x = x;
        a->y = (h < WATER_LEVEL) ? WATER_LEVEL : h;
        a->z = z;
        a->yaw = RngRange(&sim->rng, -3.14f, 3.14f);
        a->scale = RngRange(&sim->rng, 0.88f, 1.12f);
        a->anim_phase = RngRange(&sim->rng, 0.0f, 6.28f);
        a->state_timer = RngRange(&sim->rng, 2.0f, 7.0f);
        a->species = ANIMAL_BIRD;
        a->state = ASTATE_IDLE;
        a->variant = (uint8_t)(RngNext(&sim->rng) & 3u);
        sim->bird_count++;
    }

    // 3. Spawn River & Lake Fish beneath clear water
    for (int i = 0; i < ANIMAL_COUNT_FISH && sim->count < ANIMAL_MAX_COUNT; i++) {
        float x = 0.0f, z = 0.0f, h = -2.0f;
        for (int attempt = 0; attempt < 80; attempt++) {
            if (i % 2 == 0) {
                float ang = RngRange(&sim->rng, 0.0f, 6.2831853f);
                float rad = RngRange(&sim->rng, 10.0f, 105.0f);
                x = 190.0f + cosf(ang) * rad;
                z = 120.0f + sinf(ang) * rad;
            } else {
                z = RngRange(&sim->rng, -700.0f, 700.0f);
                x = TerrainGetRiverCenterX(z) + RngRange(&sim->rng, -11.0f, 11.0f);
            }
            h = TerrainGetHeight(x, z, seed);
            if (h < WATER_LEVEL - 0.75f) {
                break;
            }
        }

        Animal *a = &sim->items[sim->count++];
        a->x = x;
        a->y = ClampF(h + 0.55f, h + 0.25f, WATER_LEVEL - 0.30f);
        a->z = z;
        a->yaw = RngRange(&sim->rng, -3.14f, 3.14f);
        a->scale = RngRange(&sim->rng, 0.80f, 1.30f);
        a->anim_phase = RngRange(&sim->rng, 0.0f, 6.28f);
        a->state_timer = RngRange(&sim->rng, 1.5f, 5.0f);
        a->species = ANIMAL_FISH;
        a->state = ASTATE_WANDER;
        a->variant = (uint8_t)(RngNext(&sim->rng) & 3u);
        sim->fish_count++;
    }
}

static void StepDeer(Animal *a, AnimalSim *sim, float dt, float px, float pz, bool sprinting, uint32_t seed) {
    float dx_p = a->x - px;
    float dz_p = a->z - pz;
    float dist_p = sqrtf(dx_p * dx_p + dz_p * dz_p);
    float alert_radius = sprinting ? 34.0f : 22.0f;

    if (dist_p < alert_radius) {
        a->state = ASTATE_FLEE;
        a->state_timer = RngRange(&sim->rng, 3.5f, 5.5f);
    }

    a->state_timer -= dt;
    a->thirst += dt * 0.022f;

    float move_speed = 0.0f;
    float turn_rate = 2.4f;

    if (a->state == ASTATE_FLEE) {
        move_speed = 9.2f;
        turn_rate = 4.6f;
        if (dist_p > 0.01f) {
            float flee_yaw = atan2f(dx_p, -dz_p);
            a->yaw = TurnToward(a->yaw, flee_yaw, turn_rate * dt);
        }
        if (a->state_timer <= 0.0f && dist_p > alert_radius * 1.4f) {
            a->state = ASTATE_WANDER;
            a->state_timer = RngRange(&sim->rng, 2.5f, 5.0f);
        }
    } else if (a->state == ASTATE_SEEK_WATER) {
        move_speed = 3.1f;
        float river_x = TerrainGetRiverCenterX(a->z);
        float to_river = river_x - a->x;
        float target_yaw = atan2f(to_river, 0.0f);
        a->yaw = TurnToward(a->yaw, target_yaw, turn_rate * dt);

        float cur_h = TerrainGetHeight(a->x, a->z, seed);
        if (cur_h <= WATER_LEVEL + 0.55f) {
            a->state = ASTATE_DRINK;
            a->state_timer = RngRange(&sim->rng, 3.5f, 6.0f);
            a->thirst = 0.0f;
        } else if (a->state_timer <= 0.0f) {
            a->state = ASTATE_WANDER;
            a->state_timer = 4.0f;
        }
    } else if (a->state == ASTATE_DRINK) {
        move_speed = 0.0f;
        if (a->state_timer <= 0.0f) {
            float river_x = TerrainGetRiverCenterX(a->z);
            float away_dir = (a->x < river_x) ? -1.57f : 1.57f;
            a->yaw = away_dir;
            a->state = ASTATE_WANDER;
            a->state_timer = RngRange(&sim->rng, 4.0f, 8.0f);
        }
    } else if (a->state == ASTATE_WANDER) {
        move_speed = 2.4f;
        a->yaw = WrapAngle(a->yaw + sinf(a->anim_phase * 0.25f) * 0.35f * dt);
        if (a->state_timer <= 0.0f) {
            if (a->thirst >= 1.0f) {
                a->state = ASTATE_SEEK_WATER;
                a->state_timer = 14.0f;
            } else {
                a->state = ASTATE_IDLE;
                a->state_timer = RngRange(&sim->rng, 2.5f, 6.5f);
            }
        }
    } else {
        move_speed = 0.0f;
        if (a->state_timer <= 0.0f) {
            a->yaw = WrapAngle(a->yaw + RngRange(&sim->rng, -1.8f, 1.8f));
            a->state = (a->thirst >= 1.0f) ? ASTATE_SEEK_WATER : ASTATE_WANDER;
            a->state_timer = RngRange(&sim->rng, 3.0f, 7.0f);
        }
    }

    if (move_speed > 0.01f) {
        float fx = sinf(a->yaw);
        float fz = -cosf(a->yaw);
        float step_dist = move_speed * dt;
        float cand_x = ClampF(a->x + fx * step_dist, -WORLD_HALF + 24.0f, WORLD_HALF - 24.0f);
        float cand_z = ClampF(a->z + fz * step_dist, -WORLD_HALF + 24.0f, WORLD_HALF - 24.0f);

        float cand_h = TerrainGetHeight(cand_x, cand_z, seed);
        TerrainVec3 cand_n = TerrainGetNormal(cand_x, cand_z, seed);

        bool blocked_by_water = (cand_h < WATER_LEVEL + 0.15f) && (a->state != ASTATE_SEEK_WATER || cand_h < WATER_LEVEL - 0.10f);
        bool blocked_by_cliff = (cand_n.y < 0.78f);

        if (blocked_by_water || blocked_by_cliff) {
            a->yaw = WrapAngle(a->yaw + 1.35f);
        } else {
            a->x = cand_x;
            a->z = cand_z;
            a->y = cand_h;
            a->anim_phase += dt * (a->state == ASTATE_FLEE ? 15.0f : 7.5f);
        }
    } else {
        a->y = TerrainGetHeight(a->x, a->z, seed);
        a->anim_phase += dt * 1.8f;
    }
}

static void StepBird(Animal *a, AnimalSim *sim, float dt, float px, float pz, uint32_t seed) {
    float dx_p = a->x - px;
    float dz_p = a->z - pz;
    float dist_p = sqrtf(dx_p * dx_p + dz_p * dz_p);

    if (a->state != ASTATE_FLY_SCATTER && dist_p < 18.0f) {
        a->state = ASTATE_FLY_SCATTER;
        a->state_timer = RngRange(&sim->rng, 5.5f, 8.5f);
        if (dist_p > 0.01f) {
            a->yaw = atan2f(dx_p, -dz_p) + RngRange(&sim->rng, -0.45f, 0.45f);
        }
    }

    a->state_timer -= dt;

    if (a->state == ASTATE_FLY_SCATTER) {
        float speed = 11.5f;
        a->yaw = WrapAngle(a->yaw + 0.55f * dt);
        a->x = ClampF(a->x + sinf(a->yaw) * speed * dt, -WORLD_HALF + 32.0f, WORLD_HALF - 32.0f);
        a->z = ClampF(a->z - cosf(a->yaw) * speed * dt, -WORLD_HALF + 32.0f, WORLD_HALF - 32.0f);

        float ground_y = TerrainGetHeight(a->x, a->z, seed);
        float floor_y = (ground_y < WATER_LEVEL) ? WATER_LEVEL : ground_y;

        if (a->state_timer > 1.8f) {
            float target_alt = floor_y + 11.0f;
            a->y += (target_alt - a->y) * ClampF(dt * 2.5f, 0.0f, 1.0f);
            a->pitch = 0.22f;
        } else {
            a->y += (floor_y - a->y) * ClampF(dt * 2.2f, 0.0f, 1.0f);
            a->pitch = -0.18f;
        }

        a->anim_phase += dt * 18.0f;

        if (a->state_timer <= 0.0f && a->y <= floor_y + 0.45f) {
            a->y = floor_y;
            a->pitch = 0.0f;
            a->state = ASTATE_IDLE;
            a->state_timer = RngRange(&sim->rng, 3.0f, 7.0f);
        }
    } else if (a->state == ASTATE_WANDER) {
        float speed = 1.6f;
        a->yaw = WrapAngle(a->yaw + sinf(a->anim_phase * 0.4f) * 0.6f * dt);
        float cand_x = ClampF(a->x + sinf(a->yaw) * speed * dt, -WORLD_HALF + 24.0f, WORLD_HALF - 24.0f);
        float cand_z = ClampF(a->z - cosf(a->yaw) * speed * dt, -WORLD_HALF + 24.0f, WORLD_HALF - 24.0f);
        float gh = TerrainGetHeight(cand_x, cand_z, seed);

        if (gh > WATER_LEVEL + 4.5f) {
            a->yaw = WrapAngle(a->yaw + 2.1f);
        } else {
            a->x = cand_x;
            a->z = cand_z;
            a->y = (gh < WATER_LEVEL) ? WATER_LEVEL : gh;
        }
        a->anim_phase += dt * 6.0f;

        if (a->state_timer <= 0.0f) {
            a->state = ASTATE_IDLE;
            a->state_timer = RngRange(&sim->rng, 2.0f, 5.5f);
        }
    } else {
        float gh = TerrainGetHeight(a->x, a->z, seed);
        a->y = (gh < WATER_LEVEL) ? WATER_LEVEL : gh;
        a->anim_phase += dt * 2.5f;
        if (a->state_timer <= 0.0f) {
            a->yaw = WrapAngle(a->yaw + RngRange(&sim->rng, -2.0f, 2.0f));
            a->state = ASTATE_WANDER;
            a->state_timer = RngRange(&sim->rng, 2.5f, 5.0f);
        }
    }
}
static void StepFish(Animal *a, AnimalSim *sim, float dt, float px, float py, float pz, uint32_t seed) {
    (void)sim;

    float dx_p = a->x - px;
    float dz_p = a->z - pz;
    float dist_p = sqrtf(dx_p * dx_p + dz_p * dz_p);

    if (py < WATER_LEVEL + 0.5f && dist_p < 11.0f) {
        a->state = ASTATE_FLEE;
        a->state_timer = 2.2f;
        if (dist_p > 0.01f) {
            a->yaw = atan2f(dx_p, -dz_p);
        }
    }

    a->state_timer -= dt;
    float speed = (a->state == ASTATE_FLEE) ? 5.8f : 1.9f;
    if (a->state == ASTATE_FLEE && a->state_timer <= 0.0f) {
        a->state = ASTATE_WANDER;
    }

    a->yaw = WrapAngle(a->yaw + sinf(a->anim_phase * 0.35f) * 0.75f * dt);
    float cand_x = ClampF(a->x + sinf(a->yaw) * speed * dt, -WORLD_HALF + 24.0f, WORLD_HALF - 24.0f);
    float cand_z = ClampF(a->z - cosf(a->yaw) * speed * dt, -WORLD_HALF + 24.0f, WORLD_HALF - 24.0f);
    float bed_h = TerrainGetHeight(cand_x, cand_z, seed);

    if (bed_h > WATER_LEVEL - 0.55f) {
        a->yaw = WrapAngle(a->yaw + 2.2f);
    } else {
        a->x = cand_x;
        a->z = cand_z;
        float desired_y = ClampF(bed_h + 0.65f, bed_h + 0.25f, WATER_LEVEL - 0.28f);
        a->y += (desired_y - a->y) * ClampF(dt * 3.0f, 0.0f, 1.0f);
    }

    a->anim_phase += dt * (a->state == ASTATE_FLEE ? 18.0f : 8.5f);
}

void AnimalSimStep(AnimalSim *sim, float dt, float player_x, float player_y, float player_z, bool player_sprinting, uint32_t seed) {
    if (dt <= 0.0f) return;

    for (int i = 0; i < sim->count; i++) {
        Animal *a = &sim->items[i];
        if (a->species == ANIMAL_DEER) {
            StepDeer(a, sim, dt, player_x, player_z, player_sprinting, seed);
        } else if (a->species == ANIMAL_BIRD) {
            StepBird(a, sim, dt, player_x, player_z, seed);
        } else {
            StepFish(a, sim, dt, player_x, player_y, player_z, seed);
        }
    }
}

#ifndef HEADLESS_TEST
#include "raymath.h"
#include "rlgl.h"
#include "shaders.h"

static void DrawPartBox(
    Mesh box,
    Material *mat,
    int loc_diffuse,
    Matrix root,
    Vector3 local_pos,
    Vector3 size,
    float rot_x,
    float rot_y,
    Color tint
) {
    float col[4] = {
        (float)tint.r / 255.0f,
        (float)tint.g / 255.0f,
        (float)tint.b / 255.0f,
        (float)tint.a / 255.0f
    };
    SetShaderValue(mat->shader, loc_diffuse, col, SHADER_UNIFORM_VEC4);

    Matrix m_scale = MatrixScale(size.x, size.y, size.z);
    Matrix m_rot = MatrixMultiply(MatrixRotateX(rot_x), MatrixRotateY(rot_y));
    Matrix m_trans = MatrixTranslate(local_pos.x, local_pos.y, local_pos.z);

    Matrix local = MatrixMultiply(MatrixMultiply(m_scale, m_rot), m_trans);
    Matrix world = MatrixMultiply(local, root);
    DrawMesh(box, *mat, world);
}

static void DrawDeerModel(const Animal *a, Mesh box, Material *mat, int loc_diff) {
    Matrix root = MatrixMultiply(
        MatrixMultiply(MatrixScale(a->scale, a->scale, a->scale), MatrixRotateY(-a->yaw)),
        MatrixTranslate(a->x, a->y, a->z)
    );

    Color coat = (a->variant == 0) ? (Color){ 148, 102, 62, 255 }
               : (a->variant == 1) ? (Color){ 126, 86, 52, 255 }
                                   : (Color){ 164, 118, 74, 255 };
    Color belly = { 218, 206, 186, 255 };
    Color dark = { 48, 36, 28, 255 };

    float moving = (a->state == ASTATE_WANDER || a->state == ASTATE_SEEK_WATER || a->state == ASTATE_FLEE) ? 1.0f : 0.0f;
    float stride = sinf(a->anim_phase) * (a->state == ASTATE_FLEE ? 0.68f : 0.38f) * moving;
    float bounce = fabsf(sinf(a->anim_phase)) * 0.08f * moving;

    // Torso & pale underbelly
    DrawPartBox(box, mat, loc_diff, root, (Vector3){ 0.0f, 0.98f + bounce, 0.0f }, (Vector3){ 0.44f, 0.46f, 1.18f }, 0.0f, 0.0f, coat);
    DrawPartBox(box, mat, loc_diff, root, (Vector3){ 0.0f, 0.78f + bounce, 0.0f }, (Vector3){ 0.36f, 0.12f, 0.96f }, 0.0f, 0.0f, belly);

    // White tail
    DrawPartBox(box, mat, loc_diff, root, (Vector3){ 0.0f, 1.14f + bounce, 0.62f }, (Vector3){ 0.14f, 0.22f, 0.12f }, 0.25f, 0.0f, belly);

    // Neck & head (dip down when grazing or drinking)
    float head_dip = (a->state == ASTATE_DRINK) ? 0.95f : ((a->state == ASTATE_IDLE) ? (0.35f + 0.25f * sinf(a->anim_phase)) : 0.0f);
    DrawPartBox(box, mat, loc_diff, root, (Vector3){ 0.0f, 1.32f + bounce - head_dip * 0.35f, -0.52f - head_dip * 0.18f }, (Vector3){ 0.24f, 0.52f, 0.28f }, -0.32f - head_dip * 0.75f, 0.0f, coat);
    DrawPartBox(box, mat, loc_diff, root, (Vector3){ 0.0f, 1.56f + bounce - head_dip * 0.68f, -0.72f - head_dip * 0.30f }, (Vector3){ 0.24f, 0.24f, 0.44f }, -head_dip * 0.4f, 0.0f, coat);

    // Ears
    DrawPartBox(box, mat, loc_diff, root, (Vector3){ -0.15f, 1.72f + bounce - head_dip * 0.68f, -0.58f - head_dip * 0.30f }, (Vector3){ 0.08f, 0.16f, 0.06f }, 0.0f, -0.25f, coat);
    DrawPartBox(box, mat, loc_diff, root, (Vector3){  0.15f, 1.72f + bounce - head_dip * 0.68f, -0.58f - head_dip * 0.30f }, (Vector3){ 0.08f, 0.16f, 0.06f }, 0.0f,  0.25f, coat);

    // Antlers on variant 0 bucks
    if (a->variant == 0) {
        DrawPartBox(box, mat, loc_diff, root, (Vector3){ -0.12f, 1.82f + bounce - head_dip * 0.68f, -0.60f - head_dip * 0.30f }, (Vector3){ 0.04f, 0.34f, 0.04f }, 0.15f, 0.0f, belly);
        DrawPartBox(box, mat, loc_diff, root, (Vector3){  0.12f, 1.82f + bounce - head_dip * 0.68f, -0.60f - head_dip * 0.30f }, (Vector3){ 0.04f, 0.34f, 0.04f }, 0.15f, 0.0f, belly);
    }

    // Four articulated legs
    DrawPartBox(box, mat, loc_diff, root, (Vector3){ -0.15f, 0.42f, -0.40f }, (Vector3){ 0.11f, 0.78f, 0.12f },  stride, 0.0f, dark);
    DrawPartBox(box, mat, loc_diff, root, (Vector3){  0.15f, 0.42f, -0.40f }, (Vector3){ 0.11f, 0.78f, 0.12f }, -stride, 0.0f, dark);
    DrawPartBox(box, mat, loc_diff, root, (Vector3){ -0.15f, 0.42f,  0.42f }, (Vector3){ 0.12f, 0.78f, 0.13f }, -stride, 0.0f, dark);
    DrawPartBox(box, mat, loc_diff, root, (Vector3){  0.15f, 0.42f,  0.42f }, (Vector3){ 0.12f, 0.78f, 0.13f },  stride, 0.0f, dark);
}

static void DrawBirdModel(const Animal *a, Mesh box, Material *mat, int loc_diff) {
    Matrix root = MatrixMultiply(
        MatrixMultiply(MatrixScale(a->scale, a->scale, a->scale), MatrixMultiply(MatrixRotateX(a->pitch), MatrixRotateY(-a->yaw))),
        MatrixTranslate(a->x, a->y, a->z)
    );

    Color body = (a->variant == 0) ? (Color){ 232, 234, 238, 255 }
               : (a->variant == 1) ? (Color){ 118, 96, 76, 255 }
                                   : (Color){ 78, 94, 82, 255 };
    Color wing = (a->variant == 0) ? (Color){ 198, 204, 212, 255 }
                                   : (Color){ 88, 72, 58, 255 };
    Color beak = { 228, 156, 44, 255 };

    float flap = (a->state == ASTATE_FLY_SCATTER) ? sinf(a->anim_phase) * 0.85f : 0.08f;

    // Body, neck, head & beak
    DrawPartBox(box, mat, loc_diff, root, (Vector3){ 0.0f, 0.22f,  0.00f }, (Vector3){ 0.24f, 0.20f, 0.42f }, 0.0f, 0.0f, body);
    DrawPartBox(box, mat, loc_diff, root, (Vector3){ 0.0f, 0.36f, -0.18f }, (Vector3){ 0.11f, 0.22f, 0.12f }, -0.25f, 0.0f, body);
    DrawPartBox(box, mat, loc_diff, root, (Vector3){ 0.0f, 0.46f, -0.24f }, (Vector3){ 0.13f, 0.12f, 0.16f }, 0.0f, 0.0f, body);
    DrawPartBox(box, mat, loc_diff, root, (Vector3){ 0.0f, 0.44f, -0.35f }, (Vector3){ 0.07f, 0.05f, 0.12f }, 0.0f, 0.0f, beak);

    // Flapping wings
    DrawPartBox(box, mat, loc_diff, root, (Vector3){ -0.24f, 0.26f + fabsf(flap) * 0.06f, 0.0f }, (Vector3){ 0.34f, 0.04f, 0.26f }, 0.0f, 0.0f, wing);
    DrawPartBox(box, mat, loc_diff, root, (Vector3){  0.24f, 0.26f + fabsf(flap) * 0.06f, 0.0f }, (Vector3){ 0.34f, 0.04f, 0.26f }, 0.0f, 0.0f, wing);
}

static void DrawFishModel(const Animal *a, Mesh box, Material *mat, int loc_diff) {
    Matrix root = MatrixMultiply(
        MatrixMultiply(MatrixScale(a->scale, a->scale, a->scale), MatrixRotateY(-a->yaw)),
        MatrixTranslate(a->x, a->y, a->z)
    );

    Color scales = (a->variant == 0) ? (Color){ 96, 134, 146, 255 }
                 : (a->variant == 1) ? (Color){ 138, 122, 88, 255 }
                                     : (Color){ 84, 118, 112, 255 };
    Color fin = { 176, 168, 144, 255 };

    float tail_wag = sinf(a->anim_phase) * 0.45f;

    // Streamlined body & wagging tail fin
    DrawPartBox(box, mat, loc_diff, root, (Vector3){ 0.0f, 0.0f, -0.05f }, (Vector3){ 0.12f, 0.16f, 0.46f }, 0.0f, tail_wag * 0.25f, scales);
    DrawPartBox(box, mat, loc_diff, root, (Vector3){ sinf(tail_wag) * 0.07f, 0.0f, 0.26f }, (Vector3){ 0.04f, 0.18f, 0.18f }, 0.0f, tail_wag, fin);
}

bool AnimalWorldInit(AnimalWorld *world) {
    memset(world, 0, sizeof(AnimalWorld));
    world->unit_box = GenMeshCube(1.0f, 1.0f, 1.0f);

    world->shader = LoadShaderFromMemory(ANIMAL_VS, ANIMAL_FS);
    if (world->shader.id == 0) {
        UnloadMesh(world->unit_box);
        return false;
    }

    world->loc_diffuse     = GetShaderLocation(world->shader, "diffuseColor");
    world->loc_view_pos    = GetShaderLocation(world->shader, "viewPos");
    world->loc_sun_dir     = GetShaderLocation(world->shader, "sunDir");
    world->loc_sky_horizon = GetShaderLocation(world->shader, "skyHorizonColor");
    world->loc_sky_zenith  = GetShaderLocation(world->shader, "skyZenithColor");
    world->loc_fog_density = GetShaderLocation(world->shader, "fogDensity");

    world->material = LoadMaterialDefault();
    world->material.shader = world->shader;
    return true;
}

int AnimalWorldDraw(AnimalWorld *world, const AnimalSim *sim, Camera3D camera, Vector3 sun_dir, Vector3 sky_horizon, Vector3 sky_zenith) {
    float view_pos[3] = { camera.position.x, camera.position.y, camera.position.z };
    float sun[3] = { sun_dir.x, sun_dir.y, sun_dir.z };
    float hor[3] = { sky_horizon.x, sky_horizon.y, sky_horizon.z };
    float zen[3] = { sky_zenith.x, sky_zenith.y, sky_zenith.z };
    float fog_density = FOG_DENSITY;

    SetShaderValue(world->shader, world->loc_view_pos, view_pos, SHADER_UNIFORM_VEC3);
    SetShaderValue(world->shader, world->loc_sun_dir, sun, SHADER_UNIFORM_VEC3);
    SetShaderValue(world->shader, world->loc_sky_horizon, hor, SHADER_UNIFORM_VEC3);
    SetShaderValue(world->shader, world->loc_sky_zenith, zen, SHADER_UNIFORM_VEC3);
    SetShaderValue(world->shader, world->loc_fog_density, &fog_density, SHADER_UNIFORM_FLOAT);


    Vector3 fwd = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
    const float max_dist_sq = ANIMAL_VIEW_DIST * ANIMAL_VIEW_DIST;

    int drawn = 0;
    for (int i = 0; i < sim->count; i++) {
        const Animal *a = &sim->items[i];
        float dx = a->x - camera.position.x;
        float dy = a->y - camera.position.y;
        float dz = a->z - camera.position.z;
        float dist_sq = dx * dx + dy * dy + dz * dz;
        if (dist_sq > max_dist_sq) continue;

        if (dist_sq > 144.0f) {
            float inv_d = 1.0f / sqrtf(dist_sq);
            float dot = (dx * fwd.x + dy * fwd.y + dz * fwd.z) * inv_d;
            if (dot < 0.15f) continue;
        }

        if (a->species == ANIMAL_DEER) {
            DrawDeerModel(a, world->unit_box, &world->material, world->loc_diffuse);
        } else if (a->species == ANIMAL_BIRD) {
            DrawBirdModel(a, world->unit_box, &world->material, world->loc_diffuse);
        } else {
            DrawFishModel(a, world->unit_box, &world->material, world->loc_diffuse);
        }
        drawn++;
    }

    return drawn;
}

void AnimalWorldUnload(AnimalWorld *world) {
    UnloadMesh(world->unit_box);
    world->material.shader = (Shader){ 0 };
    UnloadMaterial(world->material);
    UnloadShader(world->shader);
}
#endif // HEADLESS_TEST
