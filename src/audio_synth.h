#ifndef AUDIO_SYNTH_H
#define AUDIO_SYNTH_H

#include <stdbool.h>
#include <stdint.h>
#include "player.h"

typedef struct AudioMixTargets {
    float vol_wind;
    float vol_river;
    float vol_underwater;
    float vol_birds;
    float vol_crickets;
} AudioMixTargets;

float AudioComputeWaterProximity(float x, float z, uint32_t seed);
AudioMixTargets AudioComputeMixTargets(
    float elevation,
    float water_proximity,
    float time_of_day,
    float rain_intensity,
    bool underwater,
    bool muted
);

#ifndef HEADLESS_TEST
#include "raylib.h"

typedef struct WildernessAudio {
    bool device_ready;
    bool muted;
    uint32_t rng;

    Music loop_wind;
    bool has_wind;
    Music loop_river;
    bool has_river;
    Music loop_underwater;
    bool has_underwater;
    Music loop_birds;
    bool has_birds;
    Music loop_crickets;
    bool has_crickets;

    AudioMixTargets current_mix;

    Sound sfx_step_grass;
    bool has_step_grass;
    Sound sfx_step_sand;
    bool has_step_sand;
    Sound sfx_jump_land;
    bool has_jump_land;
    Sound sfx_water_splash;
    bool has_water_splash;
    Sound sfx_swim_stroke;
    bool has_swim_stroke;

    float prev_bob_sin;
    bool prev_grounded;
    bool prev_swimming;
} WildernessAudio;

void WildernessAudioInit(WildernessAudio *wa, uint32_t seed);
void WildernessAudioUpdate(
    WildernessAudio *wa,
    const Player *player,
    float horiz_speed,
    bool is_sprint,
    float time_of_day,
    float rain_intensity,
    float dt,
    uint32_t seed
);
void WildernessAudioToggleMute(WildernessAudio *wa);
void WildernessAudioDrawToggle(const WildernessAudio *wa, int screen_w);
bool WildernessAudioCheckToggleClick(WildernessAudio *wa, int screen_w);
void WildernessAudioUnload(WildernessAudio *wa);
#endif // HEADLESS_TEST

#endif // AUDIO_SYNTH_H
