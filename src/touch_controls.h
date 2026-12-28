#ifndef TOUCH_CONTROLS_H
#define TOUCH_CONTROLS_H

#include <stdbool.h>
#include "player.h"

typedef struct TouchRect {
    float x;
    float y;
    float w;
    float h;
} TouchRect;

typedef struct TouchLayout {
    float stick_base_x;
    float stick_base_y;
    float stick_radius;
    TouchRect btn_jump;
    TouchRect btn_dive;
    TouchRect btn_sprint;
    TouchRect btn_use;
    TouchRect btn_bag;
    TouchRect btn_toggle;
} TouchLayout;

typedef struct TouchControls {
    bool enabled;
    bool sprint_locked;
    int prev_touch_count;
    int toggle_cooldown;

    bool move_active;
    bool move_is_mouse;
    int move_touch_id;
    float move_origin_x;
    float move_origin_y;
    float move_knob_x;
    float move_knob_y;

    bool look_active;
    bool look_is_mouse;
    int look_touch_id;
    float look_last_x;
    float look_last_y;

    float move_forward;
    float move_right;
    float look_delta_yaw;
    float look_delta_pitch;
    bool sprint_active;
    bool jump_held;
    bool jump_just_pressed;
    bool dive_held;
    bool use_held;
    bool use_just_pressed;
    bool bag_held;
    bool bag_just_pressed;
    int hotbar_tapped;
} TouchControls;

TouchLayout TouchComputeLayout(int screen_w, int screen_h);
bool TouchPointInRect(float px, float py, TouchRect r);
void TouchEvaluateStick(
    float origin_x,
    float origin_y,
    float cur_x,
    float cur_y,
    float max_radius,
    float *out_right,
    float *out_forward,
    bool *out_auto_sprint,
    float *out_clamped_x,
    float *out_clamped_y
);

#ifndef HEADLESS_TEST
void TouchControlsInit(TouchControls *tc, bool start_enabled);
void TouchControlsUpdate(TouchControls *tc, int screen_w, int screen_h);
void TouchControlsApplyToPlayer(const TouchControls *tc, PlayerInput *in_out_input, bool is_swimming);
void TouchControlsDraw(const TouchControls *tc, int screen_w, int screen_h, bool is_swimming);
#endif // HEADLESS_TEST

#endif // TOUCH_CONTROLS_H
