#include "audio_synth.h"
#include "config.h"
#include "terrain.h"

#include <math.h>
#include <string.h>

static float ClampAudioF(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

float AudioComputeWaterProximity(float x, float z, uint32_t seed) {
    float h = TerrainGetHeight(x, z, seed);
    if (h <= WATER_LEVEL + 0.5f) {
        return 1.0f;
    }

    float river_x = TerrainGetRiverCenterX(z);
    float dist_river = fabsf(x - river_x);

    float dx_lake = x - 190.0f;
    float dz_lake = z - 120.0f;
    float dist_lake = sqrtf(dx_lake * dx_lake + dz_lake * dz_lake) - 110.0f;
    if (dist_lake < 0.0f) dist_lake = 0.0f;

    float nearest = (dist_river < dist_lake) ? dist_river : dist_lake;
    float prox = 1.0f - (nearest / 95.0f);
    return ClampAudioF(prox, 0.0f, 1.0f);
}

AudioMixTargets AudioComputeMixTargets(
    float elevation,
    float water_proximity,
    float time_of_day,
    float rain_intensity,
    bool underwater,
    bool muted
) {
    AudioMixTargets t = { 0 };
    if (muted) {
        return t;
    }

    if (underwater) {
        t.vol_underwater = 0.72f;
        t.vol_wind = 0.04f;
        t.vol_river = 0.08f;
        t.vol_birds = 0.0f;
        t.vol_crickets = 0.0f;
        return t;
    }

    float rain = ClampAudioF(rain_intensity, 0.0f, 1.0f);
    float elev_factor = ClampAudioF((elevation - 4.0f) / 60.0f, 0.0f, 1.0f);
    t.vol_wind = 0.16f + 0.44f * elev_factor + 0.15f * rain;
    t.vol_river = 0.62f * ClampAudioF(water_proximity, 0.0f, 1.0f);
    t.vol_underwater = 0.0f;

    const float two_pi = 6.2831853f;
    float sun_angle = (time_of_day - 0.25f) * two_pi;
    float sun_elev = sinf(sun_angle);

    float day_blend = ClampAudioF((sun_elev + 0.12f) / 0.32f, 0.0f, 1.0f);
    float night_blend = ClampAudioF((-sun_elev - 0.02f) / 0.28f, 0.0f, 1.0f);
    float weather_quiet = 1.0f - rain * 0.75f;

    t.vol_birds = 0.42f * day_blend * (1.0f - elev_factor * 0.45f) * weather_quiet;
    t.vol_crickets = 0.45f * night_blend * (1.0f - elev_factor * 0.55f) * weather_quiet;
    return t;
}

#ifndef HEADLESS_TEST
#include "raylib.h"
#include "touch_controls.h"

static uint32_t RngAudioNext(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static float RngAudioRange(uint32_t *state, float lo, float hi) {
    float t = (float)(RngAudioNext(state) & 0x00FFFFFFu) / (float)0x01000000u;
    return lo + t * (hi - lo);
}

static bool TryLoadLoopMusic(const char *path, Music *out_music) {
    if (!FileExists(path)) return false;
    *out_music = LoadMusicStream(path);
    if (out_music->ctxData == NULL) return false;
    out_music->looping = true;
    SetMusicVolume(*out_music, 0.0f);
    PlayMusicStream(*out_music);
    return true;
}

static bool TryLoadSfx(const char *path, Sound *out_sound) {
    if (!FileExists(path)) return false;
    *out_sound = LoadSound(path);
    return (out_sound->frameCount > 0);
}

static void PlayVariedSfx(WildernessAudio *wa, Sound sfx, bool loaded, float base_vol, float pitch_lo, float pitch_hi) {
    if (!loaded || wa->muted) return;
    float pitch = RngAudioRange(&wa->rng, pitch_lo, pitch_hi);
    float vol = ClampAudioF(base_vol * RngAudioRange(&wa->rng, 0.90f, 1.08f), 0.0f, 1.0f);
    SetSoundPitch(sfx, pitch);
    SetSoundVolume(sfx, vol);
    PlaySound(sfx);
}

static TouchRect GetSoundButtonRect(int screen_w) {
    return (TouchRect){
        (float)screen_w - 242.0f,
        12.0f,
        112.0f,
        36.0f
    };
}

void WildernessAudioInit(WildernessAudio *wa, uint32_t seed) {
    memset(wa, 0, sizeof(WildernessAudio));
    wa->rng = seed ^ 0x91E10DA5u;
    if (wa->rng == 0u) wa->rng = 0x13579BDFu;

    InitAudioDevice();
    if (!IsAudioDeviceReady()) {
        wa->device_ready = false;
        return;
    }

    wa->device_ready = true;

    wa->has_wind       = TryLoadLoopMusic("assets/audio/wind_loop.ogg", &wa->loop_wind);
    wa->has_river      = TryLoadLoopMusic("assets/audio/river_loop.ogg", &wa->loop_river);
    wa->has_underwater = TryLoadLoopMusic("assets/audio/underwater_loop.ogg", &wa->loop_underwater);
    wa->has_birds      = TryLoadLoopMusic("assets/audio/birds_day_loop.ogg", &wa->loop_birds);
    wa->has_crickets   = TryLoadLoopMusic("assets/audio/night_crickets_loop.ogg", &wa->loop_crickets);

    wa->has_step_grass   = TryLoadSfx("assets/audio/step_grass.ogg", &wa->sfx_step_grass);
    wa->has_step_sand    = TryLoadSfx("assets/audio/step_sand.ogg", &wa->sfx_step_sand);
    wa->has_jump_land    = TryLoadSfx("assets/audio/jump_land.ogg", &wa->sfx_jump_land);
    wa->has_water_splash = TryLoadSfx("assets/audio/water_splash.ogg", &wa->sfx_water_splash);
    wa->has_swim_stroke  = TryLoadSfx("assets/audio/swim_stroke.ogg", &wa->sfx_swim_stroke);

    wa->prev_grounded = true;
}

static void UpdateLoopStream(Music *m, bool loaded, float *cur_vol, float target_vol, float blend) {
    if (!loaded) return;
    if (!IsMusicStreamPlaying(*m) && target_vol > 0.001f) {
        PlayMusicStream(*m);
    }
    UpdateMusicStream(*m);
    *cur_vol += (target_vol - *cur_vol) * blend;
    if (*cur_vol < 0.001f) *cur_vol = 0.0f;
    SetMusicVolume(*m, *cur_vol);
}

void WildernessAudioUpdate(
    WildernessAudio *wa,
    const Player *player,
    float horiz_speed,
    bool is_sprint,
    float time_of_day,
    float rain_intensity,
    float dt,
    uint32_t seed
) {
    if (!wa->device_ready) return;

    float water_prox = AudioComputeWaterProximity(player->x, player->z, seed);
    AudioMixTargets target = AudioComputeMixTargets(
        player->y,
        water_prox,
        time_of_day,
        rain_intensity,
        player->underwater,
        wa->muted
    );

    float blend = ClampAudioF(dt * 3.5f, 0.0f, 1.0f);
    UpdateLoopStream(&wa->loop_wind,       wa->has_wind,       &wa->current_mix.vol_wind,       target.vol_wind,       blend);
    UpdateLoopStream(&wa->loop_river,      wa->has_river,      &wa->current_mix.vol_river,      target.vol_river,      blend);
    UpdateLoopStream(&wa->loop_underwater, wa->has_underwater, &wa->current_mix.vol_underwater, target.vol_underwater, blend);
    UpdateLoopStream(&wa->loop_birds,      wa->has_birds,      &wa->current_mix.vol_birds,      target.vol_birds,      blend);
    UpdateLoopStream(&wa->loop_crickets,   wa->has_crickets,   &wa->current_mix.vol_crickets,   target.vol_crickets,   blend);

    if (player->swimming && !wa->prev_swimming) {
        PlayVariedSfx(wa, wa->sfx_water_splash, wa->has_water_splash, 0.75f, 0.92f, 1.08f);
    } else if (player->grounded && !wa->prev_grounded) {
        PlayVariedSfx(wa, wa->sfx_jump_land, wa->has_jump_land, 0.65f, 0.90f, 1.06f);
    }

    float bob_sin = sinf(player->bob_phase);
    if (player->grounded && horiz_speed > 0.8f) {
        if (bob_sin < -0.85f && wa->prev_bob_sin >= -0.85f) {
            bool on_sand = (player->y < WATER_LEVEL + 2.0f);
            float step_vol = is_sprint ? 0.62f : 0.42f;
            float p_lo = is_sprint ? 1.02f : 0.92f;
            float p_hi = is_sprint ? 1.15f : 1.05f;

            if (on_sand && wa->has_step_sand) {
                PlayVariedSfx(wa, wa->sfx_step_sand, wa->has_step_sand, step_vol, p_lo, p_hi);
            } else {
                PlayVariedSfx(wa, wa->sfx_step_grass, wa->has_step_grass, step_vol, p_lo, p_hi);
            }
        }
    } else if (player->swimming && horiz_speed > 0.8f) {
        if (bob_sin < -0.85f && wa->prev_bob_sin >= -0.85f) {
            float swim_vol = is_sprint ? 0.58f : 0.40f;
            PlayVariedSfx(wa, wa->sfx_swim_stroke, wa->has_swim_stroke, swim_vol, 0.92f, 1.10f);
        }
    }

    wa->prev_bob_sin = bob_sin;
    wa->prev_grounded = player->grounded;
    wa->prev_swimming = player->swimming;
}

void WildernessAudioToggleMute(WildernessAudio *wa) {
    wa->muted = !wa->muted;
}

void WildernessAudioDrawToggle(const WildernessAudio *wa, int screen_w) {
    TouchRect r = GetSoundButtonRect(screen_w);
    Rectangle rr = { r.x, r.y, r.w, r.h };

    DrawRectangleRounded(rr, 0.4f, 6, Fade(BLACK, 0.55f));
    DrawRectangleRoundedLinesEx(rr, 0.4f, 6, 1.5f, (!wa->muted && wa->device_ready) ? GREEN : GRAY);

    const char *label = (!wa->device_ready) ? "AUDIO: N/A" : (wa->muted ? "SOUND: OFF" : "SOUND: ON");
    int tw = MeasureText(label, 13);
    DrawText(label, (int)(r.x + (r.w - (float)tw) * 0.5f), (int)(r.y + 11.0f), 13, RAYWHITE);
}

bool WildernessAudioCheckToggleClick(WildernessAudio *wa, int screen_w) {
    TouchRect r = GetSoundButtonRect(screen_w);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        Vector2 mp = GetMousePosition();
        if (TouchPointInRect(mp.x, mp.y, r)) {
            WildernessAudioToggleMute(wa);
            return true;
        }
    }
    return false;
}

void WildernessAudioUnload(WildernessAudio *wa) {
    if (!wa->device_ready) return;

    if (wa->has_wind)       UnloadMusicStream(wa->loop_wind);
    if (wa->has_river)      UnloadMusicStream(wa->loop_river);
    if (wa->has_underwater) UnloadMusicStream(wa->loop_underwater);
    if (wa->has_birds)      UnloadMusicStream(wa->loop_birds);
    if (wa->has_crickets)   UnloadMusicStream(wa->loop_crickets);

    if (wa->has_step_grass)   UnloadSound(wa->sfx_step_grass);
    if (wa->has_step_sand)    UnloadSound(wa->sfx_step_sand);
    if (wa->has_jump_land)    UnloadSound(wa->sfx_jump_land);
    if (wa->has_water_splash) UnloadSound(wa->sfx_water_splash);
    if (wa->has_swim_stroke)  UnloadSound(wa->sfx_swim_stroke);

    CloseAudioDevice();
    wa->device_ready = false;
}
#endif // HEADLESS_TEST
