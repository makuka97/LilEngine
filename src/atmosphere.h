#ifndef ATMOSPHERE_H
#define ATMOSPHERE_H

#include <stdbool.h>
#include <stdint.h>

#define SKY_STAR_COUNT 450

typedef struct AtmVec3 {
    float x;
    float y;
    float z;
} AtmVec3;

typedef struct SkyStar {
    float dir_x;
    float dir_y;
    float dir_z;
    float size;
    float phase;
    uint8_t r;
    uint8_t g;
    uint8_t b;
} SkyStar;

typedef struct AtmosphereState {
    float time_of_day;      // Normalized [0.0, 1.0): 0.25 = 06:00, 0.50 = 12:00, 0.75 = 18:00
    float rain_intensity;   // [0.0, 1.0] overcast damping
    AtmVec3 sun_dir;
    AtmVec3 sky_horizon;
    AtmVec3 sky_zenith;
    float sun_elevation;    // -1.0 (midnight) to +1.0 (noon)
    float star_visibility;  // [0.0, 1.0] smooth twilight-to-night star alpha
} AtmosphereState;

AtmosphereState AtmosphereEvaluate(float time_of_day);
AtmosphereState AtmosphereEvaluateWithWeather(float time_of_day, float rain_intensity);
void AtmosphereFormatClock(float time_of_day, char *out_buf, int buf_size);

#ifndef HEADLESS_TEST
#include "raylib.h"

typedef struct AtmosphereSky {
    Mesh dome_mesh;
    Material dome_material;
    SkyStar stars[SKY_STAR_COUNT];
    bool initialized;
} AtmosphereSky;

bool AtmosphereSkyInit(AtmosphereSky *sky);
void AtmosphereSkyDraw(AtmosphereSky *sky, const AtmosphereState *atm, Camera3D camera, float sim_time);
void AtmosphereSkyUnload(AtmosphereSky *sky);
#endif // HEADLESS_TEST

#endif // ATMOSPHERE_H
