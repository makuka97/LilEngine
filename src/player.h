#ifndef PLAYER_H
#define PLAYER_H

#include <stdbool.h>
#include <stdint.h>

typedef struct PlayerInput {
    float forward;      // -1.0 to +1.0
    float right;        // -1.0 to +1.0
    float swim_up;      // -1.0 (dive) to +1.0 (swim up)
    bool sprint;
    bool jump_pressed;
    bool on_ladder;     // True when overlapping a climbable ladder
} PlayerInput;

typedef struct Player {
    float x;
    float y;            // Feet world elevation
    float z;
    float vx;
    float vy;
    float vz;
    float yaw;
    float pitch;
    float eye_y;
    float bob_phase;
    bool grounded;
    bool swimming;
    bool underwater;
    bool climbing;
} Player;

void PlayerInit(Player *p, float x, float z, float yaw, uint32_t seed);
void PlayerApplyLook(Player *p, float delta_yaw, float delta_pitch);
void PlayerStep(Player *p, PlayerInput input, float dt, uint32_t seed);

#endif // PLAYER_H
