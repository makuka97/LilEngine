#include "atmosphere.h"
#include "config.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static float Wrap01(float t) {
    t = fmodf(t, 1.0f);
    if (t < 0.0f) t += 1.0f;
    return t;
}

static float Clamp01(float v) {
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

static AtmVec3 LerpVec3(AtmVec3 a, AtmVec3 b, float t) {
    t = Clamp01(t);
    return (AtmVec3){
        a.x + (b.x - a.x) * t,
        a.y + (b.y - a.y) * t,
        a.z + (b.z - a.z) * t
    };
}

AtmosphereState AtmosphereEvaluate(float time_of_day) {
    AtmosphereState atm;
    float tod = Wrap01(time_of_day);
    atm.time_of_day = tod;

    const float two_pi = 6.2831853f;
    float angle = (tod - 0.25f) * two_pi;
    float elev = sinf(angle);
    atm.sun_elevation = elev;

    float light_y = (elev >= -0.05f) ? fmaxf(elev, 0.08f) : fmaxf(-elev * 0.65f, 0.12f);
    float horiz = cosf(angle);
    AtmVec3 raw_dir = { horiz * 0.85f, light_y, 0.48f };
    float len = sqrtf(raw_dir.x * raw_dir.x + raw_dir.y * raw_dir.y + raw_dir.z * raw_dir.z);
    atm.sun_dir = (AtmVec3){ raw_dir.x / len, raw_dir.y / len, raw_dir.z / len };

    AtmVec3 night_hor = { 0.07f, 0.11f, 0.19f };
    AtmVec3 night_zen = { 0.02f, 0.04f, 0.09f };

    AtmVec3 gold_hor  = { 0.92f, 0.58f, 0.36f };
    AtmVec3 gold_zen  = { 0.26f, 0.38f, 0.64f };

    AtmVec3 day_hor   = { 0.68f, 0.80f, 0.90f };
    AtmVec3 day_zen   = { 0.34f, 0.56f, 0.82f };

    if (elev < -0.15f) {
        atm.sky_horizon = night_hor;
        atm.sky_zenith  = night_zen;
    } else if (elev < 0.18f) {
        float t = (elev + 0.15f) / 0.33f;
        atm.sky_horizon = LerpVec3(night_hor, gold_hor, t);
        atm.sky_zenith  = LerpVec3(night_zen, gold_zen, t);
    } else if (elev < 0.52f) {
        float t = (elev - 0.18f) / 0.34f;
        atm.sky_horizon = LerpVec3(gold_hor, day_hor, t);
        atm.sky_zenith  = LerpVec3(gold_zen, day_zen, t);
    } else {
        atm.sky_horizon = day_hor;
        atm.sky_zenith  = day_zen;
    }

    return atm;
}

void AtmosphereFormatClock(float time_of_day, char *out_buf, int buf_size) {
    float tod = Wrap01(time_of_day);
    int total_minutes = (int)(tod * 24.0f * 60.0f) % (24 * 60);
    int hours = total_minutes / 60;
    int mins = total_minutes % 60;
    snprintf(out_buf, (size_t)buf_size, "%02d:%02d", hours, mins);
}

#ifndef HEADLESS_TEST
#include "raymath.h"
#include "rlgl.h"

#define NIGHT_STAR_COUNT 220

typedef struct NightStar {
    float dx;
    float dy;
    float dz;
    float size;
    float phase;
    unsigned char r;
    unsigned char g;
    unsigned char b;
} NightStar;

static NightStar g_night_stars[NIGHT_STAR_COUNT];
static bool g_night_stars_ready = false;

static uint32_t StarRngNext(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static float StarFloat01(uint32_t *state) {
    return (float)(StarRngNext(state) & 0x00FFFFFFu) / (float)0x01000000u;
}

static void InitNightStars(void) {
    if (g_night_stars_ready) return;
    uint32_t rng = WORLD_SEED ^ 0x57A25123u;
    const float two_pi = 6.2831853f;
    const float half_pi = 1.5707963f;

    for (int i = 0; i < NIGHT_STAR_COUNT; i++) {
        float u = StarFloat01(&rng);
        float el = 0.08f + powf(u, 0.72f) * (half_pi - 0.10f);
        float az = StarFloat01(&rng) * two_pi;

        float cos_el = cosf(el);
        g_night_stars[i].dx = cosf(az) * cos_el;
        g_night_stars[i].dy = sinf(el);
        g_night_stars[i].dz = sinf(az) * cos_el;
        g_night_stars[i].size = 1.5f + StarFloat01(&rng) * 2.4f;
        g_night_stars[i].phase = StarFloat01(&rng) * two_pi * 8.0f;

        uint32_t tint = StarRngNext(&rng) & 3u;
        if (tint == 0u) {
            g_night_stars[i].r = 205; g_night_stars[i].g = 225; g_night_stars[i].b = 255;
        } else if (tint == 1u) {
            g_night_stars[i].r = 255; g_night_stars[i].g = 238; g_night_stars[i].b = 205;
        } else {
            g_night_stars[i].r = 245; g_night_stars[i].g = 248; g_night_stars[i].b = 255;
        }
    }
    g_night_stars_ready = true;
}

bool AtmosphereSkyInit(AtmosphereSky *sky) {
    memset(sky, 0, sizeof(AtmosphereSky));
    InitNightStars();

    const int rings = 12;
    const int sectors = 24;
    const int tri_count = rings * sectors * 2;
    const int vert_count = tri_count * 3;

    Mesh mesh = { 0 };
    mesh.vertexCount = vert_count;
    mesh.triangleCount = tri_count;
    mesh.vertices = (float *)MemAlloc((unsigned int)(vert_count * 3) * sizeof(float));
    mesh.colors = (unsigned char *)MemAlloc((unsigned int)(vert_count * 4) * sizeof(unsigned char));

    const float two_pi = 6.2831853f;
    const float half_pi = 1.5707963f;

    int v = 0;
    for (int r = 0; r < rings; r++) {
        float t0 = (float)r / (float)rings;
        float t1 = (float)(r + 1) / (float)rings;
        float el0 = -0.25f + t0 * (half_pi + 0.25f);
        float el1 = -0.25f + t1 * (half_pi + 0.25f);

        float y0 = sinf(el0), rad0 = cosf(el0);
        float y1 = sinf(el1), rad1 = cosf(el1);

        for (int s = 0; s < sectors; s++) {
            float az0 = ((float)s / (float)sectors) * two_pi;
            float az1 = ((float)(s + 1) / (float)sectors) * two_pi;

            Vector3 p00 = { cosf(az0) * rad0, y0, sinf(az0) * rad0 };
            Vector3 p10 = { cosf(az1) * rad0, y0, sinf(az1) * rad0 };
            Vector3 p01 = { cosf(az0) * rad1, y1, sinf(az0) * rad1 };
            Vector3 p11 = { cosf(az1) * rad1, y1, sinf(az1) * rad1 };

            Vector3 tris[6] = { p00, p01, p10, p10, p01, p11 };
            for (int k = 0; k < 6; k++) {
                mesh.vertices[v * 3 + 0] = tris[k].x;
                mesh.vertices[v * 3 + 1] = tris[k].y;
                mesh.vertices[v * 3 + 2] = tris[k].z;
                mesh.colors[v * 4 + 0] = 255;
                mesh.colors[v * 4 + 1] = 255;
                mesh.colors[v * 4 + 2] = 255;
                mesh.colors[v * 4 + 3] = 255;
                v++;
            }
        }
    }

    UploadMesh(&mesh, true);
    sky->dome_mesh = mesh;
    sky->dome_material = LoadMaterialDefault();
    sky->initialized = true;
    return true;
}

void AtmosphereSkyDraw(AtmosphereSky *sky, const AtmosphereState *atm, Camera3D camera, float sim_time) {
    if (!sky->initialized) return;

    int vert_count = sky->dome_mesh.vertexCount;
    for (int i = 0; i < vert_count; i++) {
        float vy = sky->dome_mesh.vertices[i * 3 + 1];
        float clamped_y = (vy < 0.0f) ? 0.0f : ((vy > 1.0f) ? 1.0f : vy);
        float horizon_factor = powf(1.0f - clamped_y, 3.0f);

        float r = atm->sky_zenith.x + (atm->sky_horizon.x - atm->sky_zenith.x) * horizon_factor;
        float g = atm->sky_zenith.y + (atm->sky_horizon.y - atm->sky_zenith.y) * horizon_factor;
        float b = atm->sky_zenith.z + (atm->sky_horizon.z - atm->sky_zenith.z) * horizon_factor;

        sky->dome_mesh.colors[i * 4 + 0] = (unsigned char)(Clamp01(r) * 255.0f);
        sky->dome_mesh.colors[i * 4 + 1] = (unsigned char)(Clamp01(g) * 255.0f);
        sky->dome_mesh.colors[i * 4 + 2] = (unsigned char)(Clamp01(b) * 255.0f);
        sky->dome_mesh.colors[i * 4 + 3] = 255;
    }
    UpdateMeshBuffer(sky->dome_mesh, 3, sky->dome_mesh.colors, vert_count * 4, 0);

    rlDisableDepthMask();
    rlDisableBackfaceCulling();

    Matrix xform = MatrixMultiply(
        MatrixScale(680.0f, 680.0f, 680.0f),
        MatrixTranslate(camera.position.x, camera.position.y, camera.position.z)
    );
    DrawMesh(sky->dome_mesh, sky->dome_material, xform);

    // Draw twinkling stars from dusk through night
    if (atm->sun_elevation < 0.08f) {
        float night_fade = Clamp01((0.08f - atm->sun_elevation) / 0.26f);
        float anim_t = sim_time * 2.4f;

        BeginBlendMode(BLEND_ALPHA);
        for (int i = 0; i < NIGHT_STAR_COUNT; i++) {
            const NightStar *st = &g_night_stars[i];
            float horizon_fade = Clamp01((st->dy - 0.06f) / 0.22f);
            float twinkle = 0.72f + 0.28f * sinf(anim_t + st->phase);
            float alpha = night_fade * horizon_fade * twinkle;
            if (alpha <= 0.02f) continue;

            Vector3 star_pos = {
                camera.position.x + st->dx * 645.0f,
                camera.position.y + st->dy * 645.0f,
                camera.position.z + st->dz * 645.0f
            };
            Color col = { st->r, st->g, st->b, (unsigned char)(alpha * 255.0f) };
            DrawCube(star_pos, st->size, st->size, st->size, col);
        }
        EndBlendMode();
    }

    // Draw glowing moon opposite the sun during dusk, night, and dawn
    const float two_pi = 6.2831853f;
    float sun_angle = (atm->time_of_day - 0.25f) * two_pi;
    float sun_horiz = cosf(sun_angle);
    Vector3 moon_dir = Vector3Normalize((Vector3){
        -sun_horiz * 0.85f,
        -atm->sun_elevation,
        -0.48f
    });

    if (moon_dir.y > -0.08f) {
        float moon_fade = Clamp01((0.14f - atm->sun_elevation) / 0.28f);
        if (moon_fade > 0.01f) {
            Vector3 moon_pos = {
                camera.position.x + moon_dir.x * 615.0f,
                camera.position.y + moon_dir.y * 615.0f,
                camera.position.z + moon_dir.z * 615.0f
            };

            BeginBlendMode(BLEND_ALPHA);
            // Outer atmospheric lunar glow
            DrawSphere(moon_pos, 32.0f, (Color){ 175, 205, 245, (unsigned char)(moon_fade * 42.0f) });
            // Crisp silver-blue moon disc
            DrawSphere(moon_pos, 17.5f, (Color){ 234, 242, 255, (unsigned char)(moon_fade * 255.0f) });
            EndBlendMode();
        }
    }

    // Draw glowing sun disc during daytime
    if (atm->sun_elevation > -0.08f) {
        Vector3 sun_pos = {
            camera.position.x + atm->sun_dir.x * 620.0f,
            camera.position.y + atm->sun_dir.y * 620.0f,
            camera.position.z + atm->sun_dir.z * 620.0f
        };
        Color sun_core = (atm->sun_elevation < 0.22f)
            ? (Color){ 255, 196, 128, 255 }
            : (Color){ 255, 248, 224, 255 };
        DrawSphere(sun_pos, 22.0f, sun_core);
    }

    rlEnableBackfaceCulling();
    rlEnableDepthMask();
}

void AtmosphereSkyUnload(AtmosphereSky *sky) {
    if (!sky->initialized) return;
    UnloadMesh(sky->dome_mesh);
    UnloadMaterial(sky->dome_material);
    sky->initialized = false;
}
#endif // HEADLESS_TEST
