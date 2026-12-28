#include "weather.h"

#include <math.h>
#include <string.h>

static uint32_t WeatherRngNext(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static float WeatherFloat01(uint32_t *state) {
    return (float)(WeatherRngNext(state) & 0x00FFFFFFu) / (float)0x01000000u;
}

static float WeatherRange(uint32_t *state, float lo, float hi) {
    return lo + WeatherFloat01(state) * (hi - lo);
}

static float ClampWeather01(float v) {
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

void WeatherInit(WeatherSystem *ws, uint32_t seed) {
    memset(ws, 0, sizeof(WeatherSystem));
    ws->rng = seed ^ 0x3C6EF372u;
    if (ws->rng == 0u) ws->rng = 0x9E3779B9u;

    ws->raining = false;
    ws->rain_intensity = 0.0f;
    ws->cycle_timer = 75.0f;

    for (int i = 0; i < WEATHER_PARTICLE_COUNT; i++) {
        ws->particles[i].x = WeatherRange(&ws->rng, -36.0f, 36.0f);
        ws->particles[i].y = WeatherRange(&ws->rng, -8.0f, 26.0f);
        ws->particles[i].z = WeatherRange(&ws->rng, -36.0f, 36.0f);
        ws->particles[i].vx = WeatherRange(&ws->rng, -0.45f, 0.45f);
        ws->particles[i].vy = WeatherRange(&ws->rng, 0.15f, 0.55f);
        ws->particles[i].vz = WeatherRange(&ws->rng, -0.45f, 0.45f);
        ws->particles[i].phase = WeatherRange(&ws->rng, 0.0f, 6.2831853f);
        ws->particles[i].size = WeatherRange(&ws->rng, 0.05f, 0.11f);
    }
}

void WeatherToggleRain(WeatherSystem *ws) {
    ws->raining = !ws->raining;
    ws->cycle_timer = ws->raining ? 55.0f : 90.0f;
}

void WeatherStep(WeatherSystem *ws, float dt, float cam_x, float cam_y, float cam_z) {
    if (dt <= 0.0f) return;

    ws->anim_time += dt;
    ws->cycle_timer -= dt;
    if (ws->cycle_timer <= 0.0f) {
        WeatherToggleRain(ws);
    }

    float target = ws->raining ? 1.0f : 0.0f;
    float blend = ClampWeather01(dt * 0.45f);
    ws->rain_intensity += (target - ws->rain_intensity) * blend;
    if (ws->rain_intensity < 0.001f && !ws->raining) ws->rain_intensity = 0.0f;

    const float box_xz = 36.0f;
    const float box_y_min = -8.0f;
    const float box_y_max = 26.0f;
    const float span_xz = box_xz * 2.0f;
    const float span_y = box_y_max - box_y_min;

    bool rain_mode = (ws->rain_intensity > 0.25f);

    for (int i = 0; i < WEATHER_PARTICLE_COUNT; i++) {
        WeatherParticle *p = &ws->particles[i];
        p->phase += dt * 2.2f;

        if (rain_mode) {
            p->x += 2.2f * dt;
            p->y -= 24.0f * dt;
            p->z += 0.9f * dt;
        } else {
            p->x += (p->vx + sinf(p->phase) * 0.35f) * dt;
            p->y += (sinf(p->phase * 0.8f) * 0.28f) * dt;
            p->z += (p->vz + cosf(p->phase) * 0.35f) * dt;
        }

        while (p->x - cam_x > box_xz) p->x -= span_xz;
        while (p->x - cam_x < -box_xz) p->x += span_xz;
        while (p->z - cam_z > box_xz) p->z -= span_xz;
        while (p->z - cam_z < -box_xz) p->z += span_xz;
        while (p->y - cam_y > box_y_max) p->y -= span_y;
        while (p->y - cam_y < box_y_min) p->y += span_y;
    }
}

float WeatherGetSkyDimming(const WeatherSystem *ws) {
    return 1.0f - (ws->rain_intensity * 0.32f);
}

#ifndef HEADLESS_TEST
#include "rlgl.h"

void WeatherDraw(const WeatherSystem *ws, Camera3D camera, float sun_elevation, bool is_submerged) {
    if (is_submerged) return;

    BeginBlendMode(BLEND_ALPHA);

    if (ws->rain_intensity > 0.05f) {
        int active_drops = (int)((float)WEATHER_PARTICLE_COUNT * ClampWeather01(ws->rain_intensity));
        unsigned char alpha = (unsigned char)(ClampWeather01(ws->rain_intensity) * 145.0f);

        rlBegin(RL_LINES);
        rlColor4ub(195, 215, 235, alpha);
        for (int i = 0; i < active_drops; i++) {
            const WeatherParticle *p = &ws->particles[i];
            rlVertex3f(p->x, p->y, p->z);
            rlVertex3f(p->x - 0.11f, p->y + 1.15f, p->z - 0.045f);
        }
        rlEnd();
    } else {
        bool night_mode = (sun_elevation < 0.08f);
        int mote_count = night_mode ? 130 : 150;

        for (int i = 0; i < mote_count; i++) {
            const WeatherParticle *p = &ws->particles[i];
            float dx = p->x - camera.position.x;
            float dy = p->y - camera.position.y;
            float dz = p->z - camera.position.z;
            float dist_sq = dx * dx + dy * dy + dz * dz;
            if (dist_sq > 900.0f) continue;

            float pulse = 0.45f + 0.55f * sinf(p->phase * 1.4f);
            if (night_mode) {
                unsigned char a = (unsigned char)(pulse * 220.0f);
                DrawCube((Vector3){ p->x, p->y, p->z }, p->size * 1.15f, p->size * 1.15f, p->size * 1.15f, (Color){ 195, 255, 110, a });
            } else {
                unsigned char a = (unsigned char)(pulse * 115.0f);
                DrawCube((Vector3){ p->x, p->y, p->z }, p->size * 0.85f, p->size * 0.85f, p->size * 0.85f, (Color){ 255, 244, 196, a });
            }
        }
    }

    EndBlendMode();
}
#endif // HEADLESS_TEST
