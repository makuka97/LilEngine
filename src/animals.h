#ifndef ANIMALS_H
#define ANIMALS_H

#include <stdbool.h>
#include <stdint.h>
#include "config.h"

typedef enum AnimalSpecies {
    ANIMAL_DEER = 0,
    ANIMAL_BIRD = 1,
    ANIMAL_FISH = 2
} AnimalSpecies;

typedef enum AnimalState {
    ASTATE_IDLE = 0,
    ASTATE_WANDER = 1,
    ASTATE_SEEK_WATER = 2,
    ASTATE_DRINK = 3,
    ASTATE_FLEE = 4,
    ASTATE_FLY_SCATTER = 5
} AnimalState;

typedef struct Animal {
    float x;
    float y;
    float z;
    float yaw;
    float pitch;
    float scale;
    float anim_phase;
    float state_timer;
    float thirst;
    uint8_t species;
    uint8_t state;
    uint8_t variant;
} Animal;

typedef struct AnimalSim {
    uint32_t rng;
    Animal items[ANIMAL_MAX_COUNT];
    int count;
    int deer_count;
    int bird_count;
    int fish_count;
} AnimalSim;

// Pure deterministic wildlife AI (available in both headless tests and runtime)
void AnimalSimInit(AnimalSim *sim, uint32_t seed);
void AnimalSimStep(
    AnimalSim *sim,
    float dt,
    float player_x,
    float player_y,
    float player_z,
    bool player_sprinting,
    uint32_t seed
);

#ifndef HEADLESS_TEST
#include "raylib.h"

typedef struct AnimalWorld {
    Mesh unit_box;
    Shader shader;
    Material material;
    int loc_diffuse;
    int loc_view_pos;
    int loc_sun_dir;
    int loc_sky_horizon;
    int loc_sky_zenith;
    int loc_fog_density;
} AnimalWorld;

bool AnimalWorldInit(AnimalWorld *world);
int AnimalWorldDraw(AnimalWorld *world, const AnimalSim *sim, Camera3D camera, Vector3 sun_dir, Vector3 sky_horizon, Vector3 sky_zenith);
void AnimalWorldUnload(AnimalWorld *world);
#endif // HEADLESS_TEST

#endif // ANIMALS_H
