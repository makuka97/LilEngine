#ifndef WEATHER_H
#define WEATHER_H

#include <stdbool.h>
#include <stdint.h>

#define WEATHER_PARTICLE_COUNT 420

typedef struct WeatherParticle {
    float x;
    float y;
    float z;
    float vx;
    float vy;
    float vz;
    float phase;
    float size;
} WeatherParticle;

typedef struct WeatherSystem {
    uint32_t rng;
    bool raining;
    float rain_intensity;
    float cycle_timer;
    float anim_time;
    WeatherParticle particles[WEATHER_PARTICLE_COUNT];
} WeatherSystem;

void WeatherInit(WeatherSystem *ws, uint32_t seed);
void WeatherToggleRain(WeatherSystem *ws);
void WeatherStep(WeatherSystem *ws, float dt, float cam_x, float cam_y, float cam_z);
float WeatherGetSkyDimming(const WeatherSystem *ws);

#ifndef HEADLESS_TEST
#include "raylib.h"

void WeatherDraw(const WeatherSystem *ws, Camera3D camera, float sun_elevation, bool is_submerged);
#endif // HEADLESS_TEST

#endif // WEATHER_H
