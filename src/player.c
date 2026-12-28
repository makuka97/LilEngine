#include "player.h"
#include "config.h"
#include "terrain.h"

#include <math.h>
#include <string.h>

static float ClampPlayerF(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

void PlayerInit(Player *p, float x, float z, float yaw, uint32_t seed) {
    memset(p, 0, sizeof(Player));
    p->x = ClampPlayerF(x, -WORLD_HALF + 8.0f, WORLD_HALF - 8.0f);
    p->z = ClampPlayerF(z, -WORLD_HALF + 8.0f, WORLD_HALF - 8.0f);
    p->y = TerrainGetHeight(p->x, p->z, seed);
    p->yaw = yaw;
    p->pitch = 0.0f;
    p->eye_y = p->y + PLAYER_EYE_HEIGHT;
    p->grounded = true;
}

void PlayerApplyLook(Player *p, float delta_yaw, float delta_pitch) {
    p->yaw += delta_yaw;
    p->pitch = ClampPlayerF(p->pitch + delta_pitch, -1.48f, 1.48f);
}

void PlayerStep(Player *p, PlayerInput input, float dt, uint32_t seed) {
    if (dt <= 0.0f) return;

    float ground_y = TerrainGetHeight(p->x, p->z, seed);
    float water_depth = WATER_LEVEL - ground_y;

    p->swimming = (!input.on_ladder) && (water_depth > 1.15f) && (p->y < WATER_LEVEL - 0.35f);
    p->underwater = (p->eye_y < WATER_LEVEL);
    p->climbing = input.on_ladder;

    // Horizontal wish direction from camera yaw
    float sin_y = sinf(p->yaw);
    float cos_y = cosf(p->yaw);
    float fwd_x = sin_y;
    float fwd_z = -cos_y;
    float right_x = cos_y;
    float right_z = sin_y;

    float wish_x = fwd_x * input.forward + right_x * input.right;
    float wish_z = fwd_z * input.forward + right_z * input.right;
    float wish_len = sqrtf(wish_x * wish_x + wish_z * wish_z);
    if (wish_len > 1.0f) {
        wish_x /= wish_len;
        wish_z /= wish_len;
    }

    float max_speed = PLAYER_WALK_SPEED;
    if (p->swimming) {
        max_speed = PLAYER_SWIM_SPEED * (input.sprint ? 1.35f : 1.0f);
    } else if (input.sprint) {
        max_speed = PLAYER_SPRINT_SPEED;
    }

    if (p->climbing) {
        // Climbable ladder physics: smooth vertical ascent/descent with zero fall damage
        p->vx = wish_x * (PLAYER_WALK_SPEED * 0.65f);
        p->vz = wish_z * (PLAYER_WALK_SPEED * 0.65f);

        float climb_vy = input.forward * 4.4f + input.swim_up * 4.4f;
        if (input.jump_pressed) {
            climb_vy = 5.5f;
        }
        p->vy = climb_vy;
        p->grounded = false;
    } else if (p->swimming) {
        float accel = 18.0f;
        p->vx += (wish_x * max_speed - p->vx) * ClampPlayerF(accel * dt, 0.0f, 1.0f);
        p->vz += (wish_z * max_speed - p->vz) * ClampPlayerF(accel * dt, 0.0f, 1.0f);

        float target_vy = input.swim_up * 4.2f;
        if (fabsf(input.swim_up) < 0.05f && p->y < WATER_LEVEL - 0.85f) {
            target_vy = 0.65f; // Gentle natural buoyancy toward water surface
        }
        p->vy += (target_vy - p->vy) * ClampPlayerF(8.0f * dt, 0.0f, 1.0f);
        p->grounded = false;
    } else {
        float accel = p->grounded ? 34.0f : 10.0f;
        p->vx += (wish_x * max_speed - p->vx) * ClampPlayerF(accel * dt, 0.0f, 1.0f);
        p->vz += (wish_z * max_speed - p->vz) * ClampPlayerF(accel * dt, 0.0f, 1.0f);

        if (p->grounded && input.jump_pressed) {
            p->vy = PLAYER_JUMP_VELOCITY;
            p->grounded = false;
        }

        p->vy -= GRAVITY_ACCEL * dt;
    }

    float next_x = ClampPlayerF(p->x + p->vx * dt, -WORLD_HALF + 4.0f, WORLD_HALF - 4.0f);
    float next_z = ClampPlayerF(p->z + p->vz * dt, -WORLD_HALF + 4.0f, WORLD_HALF - 4.0f);

    // Prevent walking up overly steep cliffs (> ~42 degrees) when grounded
    if (p->grounded && !p->climbing) {
        float step_dist = sqrtf((next_x - p->x) * (next_x - p->x) + (next_z - p->z) * (next_z - p->z));
        if (step_dist > 0.0001f) {
            float next_ground = TerrainGetHeight(next_x, next_z, seed);
            float rise = next_ground - ground_y;
            if (rise / step_dist > 0.90f) {
                next_x = p->x;
                next_z = p->z;
                p->vx = 0.0f;
                p->vz = 0.0f;
            }
        }
    }

    p->x = next_x;
    p->z = next_z;
    p->y += p->vy * dt;

    float new_ground = TerrainGetHeight(p->x, p->z, seed);
    if (!p->swimming && p->y <= new_ground) {
        p->y = new_ground;
        if (p->vy < 0.0f) p->vy = 0.0f;
        p->grounded = true;
    } else if (!p->swimming && !p->climbing && (p->y - new_ground) > 0.18f) {
        p->grounded = false;
    }

    // Prevent swimming above surface unless jumping out onto shore
    if (p->swimming && p->y > WATER_LEVEL - 0.35f && p->vy > 0.0f) {
        p->y = WATER_LEVEL - 0.35f;
        p->vy = 0.0f;
    }

    float horiz_speed = sqrtf(p->vx * p->vx + p->vz * p->vz);
    if ((p->grounded || p->swimming || p->climbing) && horiz_speed > 0.4f) {
        float bob_rate = input.sprint ? 12.5f : 8.8f;
        p->bob_phase += bob_rate * dt;
    }

    float bob_offset = (p->grounded && horiz_speed > 0.4f) ? (sinf(p->bob_phase) * 0.055f) : 0.0f;
    p->eye_y = p->y + PLAYER_EYE_HEIGHT + bob_offset;
}
