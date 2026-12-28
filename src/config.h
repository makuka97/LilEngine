#ifndef CONFIG_H
#define CONFIG_H

// Window & Engine Defaults
#define WINDOW_WIDTH              1280
#define WINDOW_HEIGHT             720
#define WINDOW_TITLE              "Wilderness 3D"

// Deterministic Fixed-Timestep Simulation
#define SIM_TICK_HZ               60.0
#define SIM_DT                    (1.0 / SIM_TICK_HZ)
#define MAX_FRAME_DT              0.25

// Seamless World Dimensions (2,048m x 2,048m)
#define WORLD_SEED                1337u
#define CHUNK_SIZE                64.0f
#define CHUNKS_PER_SIDE           32
#define WORLD_SIZE                (CHUNK_SIZE * (float)CHUNKS_PER_SIDE)
#define WORLD_HALF                (WORLD_SIZE * 0.5f)
#define CHUNK_GRID_RES            32
#define CHUNK_VERTS_SIDE          (CHUNK_GRID_RES + 1)
#define VIEW_DISTANCE             760.0f
#define MAX_VIEW_DIST             760.0f
#define FOG_DENSITY               0.0022f

// Terrain & Water Constants
#define WATER_LEVEL               0.0f
#define MAX_TERRAIN_HEIGHT        88.0f

// Player Movement & Physics Constants
#define PLAYER_EYE_HEIGHT         1.68f
#define PLAYER_WALK_SPEED         5.4f
#define PLAYER_RUN_SPEED          9.6f
#define PLAYER_SPRINT_SPEED       9.6f
#define PLAYER_SWIM_SPEED         4.2f
#define PLAYER_JUMP_VELOCITY      7.6f
#define GRAVITY_ACCEL             20.0f
#define PLAYER_MAX_SLOPE_DEG      42.0f

// Foliage & Instancing Constants
#define FOLIAGE_MAX_PER_CHUNK     28
#define FOLIAGE_MIN_TRUNK_SPACING 4.2f
#define FOLIAGE_VIEW_DIST         460.0f
#define FOLIAGE_MAX_VISIBLE_INST  4096

// Wildlife Simulation Constants
#define ANIMAL_COUNT_DEER         60
#define ANIMAL_COUNT_BIRDS        80
#define ANIMAL_COUNT_FISH         80
#define ANIMAL_MAX_COUNT          (ANIMAL_COUNT_DEER + ANIMAL_COUNT_BIRDS + ANIMAL_COUNT_FISH)
#define ANIMAL_VIEW_DIST          240.0f

// Day-Night Cycle (240 seconds = 4 minutes per full day)
#define DAY_CYCLE_SECONDS         240.0f
#define START_TIME_OF_DAY         0.36f

#endif // CONFIG_H
