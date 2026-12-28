#include "touch_controls.h"

#include <math.h>
#include <string.h>

TouchLayout TouchComputeLayout(int screen_w, int screen_h) {
    float w = (float)(screen_w > 320 ? screen_w : 320);
    float h = (float)(screen_h > 240 ? screen_h : 240);
    float short_side = (w < h) ? w : h;

    float pad = short_side * 0.04f;
    if (pad < 12.0f) pad = 12.0f;
    if (pad > 28.0f) pad = 28.0f;

    float btn_size = short_side * 0.135f;
    if (btn_size < 52.0f) btn_size = 52.0f;
    if (btn_size > 82.0f) btn_size = 82.0f;

    float stick_r = short_side * 0.135f;
    if (stick_r < 52.0f) stick_r = 52.0f;
    if (stick_r > 84.0f) stick_r = 84.0f;

    // Leave clearance above bottom hotbar
    float bottom_y = h - pad - btn_size - 56.0f;

    TouchLayout L;
    L.stick_radius = stick_r;
    L.stick_base_x = pad + stick_r + 8.0f;
    L.stick_base_y = h - pad - stick_r - 56.0f;

    L.btn_jump = (TouchRect){
        w - pad - btn_size,
        bottom_y,
        btn_size,
        btn_size
    };

    L.btn_dive = (TouchRect){
        L.btn_jump.x - pad * 0.65f - btn_size,
        bottom_y,
        btn_size,
        btn_size
    };

    L.btn_use = (TouchRect){
        L.btn_jump.x,
        L.btn_jump.y - pad * 0.65f - btn_size,
        btn_size,
        btn_size
    };

    L.btn_sprint = (TouchRect){
        L.btn_dive.x,
        L.btn_dive.y - pad * 0.65f - btn_size * 0.85f,
        btn_size,
        btn_size * 0.85f
    };

    L.btn_bag = (TouchRect){
        w - 332.0f,
        12.0f,
        80.0f,
        36.0f
    };

    L.btn_toggle = (TouchRect){
        w - 122.0f,
        12.0f,
        110.0f,
        36.0f
    };

    return L;
}

bool TouchPointInRect(float px, float py, TouchRect r) {
    return (px >= r.x) && (px <= r.x + r.w) && (py >= r.y) && (py <= r.y + r.h);
}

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
) {
    float dx = cur_x - origin_x;
    float dy = cur_y - origin_y;
    float dist = sqrtf(dx * dx + dy * dy);

    float clamped_dist = (dist > max_radius) ? max_radius : dist;
    float nx = (dist > 0.0001f) ? (dx / dist) : 0.0f;
    float ny = (dist > 0.0001f) ? (dy / dist) : 0.0f;

    if (out_clamped_x) *out_clamped_x = origin_x + nx * clamped_dist;
    if (out_clamped_y) *out_clamped_y = origin_y + ny * clamped_dist;

    float norm = (max_radius > 0.001f) ? (clamped_dist / max_radius) : 0.0f;
    const float deadzone = 0.14f;

    if (norm <= deadzone) {
        if (out_right) *out_right = 0.0f;
        if (out_forward) *out_forward = 0.0f;
        if (out_auto_sprint) *out_auto_sprint = false;
        return;
    }

    float scaled = (norm - deadzone) / (1.0f - deadzone);
    if (scaled > 1.0f) scaled = 1.0f;

    if (out_right) *out_right = nx * scaled;
    if (out_forward) *out_forward = -ny * scaled;
    if (out_auto_sprint) *out_auto_sprint = (norm >= 0.78f);
}

#ifndef HEADLESS_TEST
#include "raylib.h"

#if defined(PLATFORM_WEB)
#include <emscripten/emscripten.h>

#define MAX_WEB_TOUCHES 8
typedef struct WebTouchPoint {
    int id;
    float x;
    float y;
} WebTouchPoint;

static WebTouchPoint g_web_touches[MAX_WEB_TOUCHES];
static int g_web_touch_count = 0;
static bool g_web_touch_active_device = false;

EMSCRIPTEN_KEEPALIVE
void WebClearTouches(void) {
    g_web_touch_count = 0;
    g_web_touch_active_device = true;
}

EMSCRIPTEN_KEEPALIVE
void WebPushTouch(int id, float x, float y) {
    g_web_touch_active_device = true;
    if (g_web_touch_count < MAX_WEB_TOUCHES) {
        g_web_touches[g_web_touch_count].id = id;
        g_web_touches[g_web_touch_count].x = x;
        g_web_touches[g_web_touch_count].y = y;
        g_web_touch_count++;
    }
}
#endif

static int GetActiveTouchCount(void) {
#if defined(PLATFORM_WEB)
    if (g_web_touch_active_device) return g_web_touch_count;
#endif
    return GetTouchPointCount();
}

static int GetActiveTouchId(int index) {
#if defined(PLATFORM_WEB)
    if (g_web_touch_active_device) {
        if (index >= 0 && index < g_web_touch_count) return g_web_touches[index].id;
        return 0;
    }
#endif
    return GetTouchPointId(index);
}

static Vector2 GetActiveTouchPos(int index) {
#if defined(PLATFORM_WEB)
    if (g_web_touch_active_device) {
        if (index >= 0 && index < g_web_touch_count) {
            return (Vector2){ g_web_touches[index].x, g_web_touches[index].y };
        }
        return (Vector2){ 0.0f, 0.0f };
    }
#endif
    return GetTouchPosition(index);
}

static bool IsTouchDeviceActive(void) {
#if defined(PLATFORM_WEB)
    if (g_web_touch_active_device) return true;
#endif
    return GetTouchPointCount() > 0;
}

static Rectangle ToRayRect(TouchRect r) {
    return (Rectangle){ r.x, r.y, r.w, r.h };
}

static int HitTestHotbarSlot(float px, float py, int screen_w, int screen_h, bool touch_enabled) {
    int slot_size = touch_enabled ? 46 : 52;
    int gap = 6;
    int total_w = 8 * slot_size + 7 * gap;
    int start_x = (screen_w - total_w) / 2;
    int start_y = screen_h - slot_size - (touch_enabled ? 12 : 14);

    for (int i = 0; i < 8; i++) {
        TouchRect r = { (float)(start_x + i * (slot_size + gap)), (float)start_y, (float)slot_size, (float)slot_size };
        if (TouchPointInRect(px, py, r)) return i;
    }
    return -1;
}

void TouchControlsInit(TouchControls *tc, bool start_enabled) {
    memset(tc, 0, sizeof(TouchControls));
    tc->enabled = start_enabled;
    tc->hotbar_tapped = -1;
}

static int FindTouchIndexById(int touch_count, int target_id) {
    for (int i = 0; i < touch_count; i++) {
        if (GetActiveTouchId(i) == target_id) {
            return i;
        }
    }
    return -1;
}

static void ResetActiveTouches(TouchControls *tc, TouchLayout layout) {
    tc->move_active = false;
    tc->move_is_mouse = false;
    tc->look_active = false;
    tc->look_is_mouse = false;
    tc->move_forward = 0.0f;
    tc->move_right = 0.0f;
    tc->move_knob_x = layout.stick_base_x;
    tc->move_knob_y = layout.stick_base_y;
    tc->sprint_active = false;
    tc->sprint_locked = false;
    tc->jump_held = false;
    tc->jump_just_pressed = false;
    tc->dive_held = false;
    tc->use_held = false;
    tc->use_just_pressed = false;
    tc->bag_held = false;
    tc->bag_just_pressed = false;
    tc->hotbar_tapped = -1;
}

void TouchControlsUpdate(TouchControls *tc, int screen_w, int screen_h) {
    TouchLayout layout = TouchComputeLayout(screen_w, screen_h);

    tc->look_delta_yaw = 0.0f;
    tc->look_delta_pitch = 0.0f;
    tc->jump_just_pressed = false;
    tc->use_just_pressed = false;
    tc->bag_just_pressed = false;
    tc->hotbar_tapped = -1;

    if (tc->toggle_cooldown > 0) {
        tc->toggle_cooldown--;
    }

    int touch_count = GetActiveTouchCount();
    bool touch_device = IsTouchDeviceActive();

    bool toggle_tapped = false;
    if (tc->toggle_cooldown == 0) {
        if (touch_device) {
            if (touch_count > tc->prev_touch_count) {
                for (int i = 0; i < touch_count; i++) {
                    Vector2 tp = GetActiveTouchPos(i);
                    if (TouchPointInRect(tp.x, tp.y, layout.btn_toggle)) {
                        toggle_tapped = true;
                        break;
                    }
                }
            }
        } else if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            Vector2 mp = GetMousePosition();
            if (TouchPointInRect(mp.x, mp.y, layout.btn_toggle)) {
                toggle_tapped = true;
            }
        }
    }

    tc->prev_touch_count = touch_count;

    if (toggle_tapped) {
        tc->enabled = !tc->enabled;
        tc->toggle_cooldown = 10;
        ResetActiveTouches(tc, layout);
        return;
    }

    if (!tc->enabled) {
        ResetActiveTouches(tc, layout);
        return;
    }

    bool prev_jump_held = tc->jump_held;
    bool prev_use_held = tc->use_held;
    bool prev_bag_held = tc->bag_held;

    bool any_jump = false;
    bool any_dive = false;
    bool any_use = false;
    bool any_bag = false;
    bool any_sprint_btn = false;
    bool sprint_just_tapped = false;
    bool stick_auto_sprint = false;

    if (touch_device) {
        for (int i = 0; i < touch_count; i++) {
            int id = GetActiveTouchId(i);
            Vector2 pos = GetActiveTouchPos(i);

            if ((tc->move_active && !tc->move_is_mouse && id == tc->move_touch_id) ||
                (tc->look_active && !tc->look_is_mouse && id == tc->look_touch_id)) {
                continue;
            }

            int hb = HitTestHotbarSlot(pos.x, pos.y, screen_w, screen_h, true);
            if (hb >= 0) {
                tc->hotbar_tapped = hb;
                continue;
            }
            if (TouchPointInRect(pos.x, pos.y, layout.btn_jump)) {
                any_jump = true;
                continue;
            }
            if (TouchPointInRect(pos.x, pos.y, layout.btn_dive)) {
                any_dive = true;
                continue;
            }
            if (TouchPointInRect(pos.x, pos.y, layout.btn_use)) {
                any_use = true;
                continue;
            }
            if (TouchPointInRect(pos.x, pos.y, layout.btn_bag)) {
                any_bag = true;
                continue;
            }
            if (TouchPointInRect(pos.x, pos.y, layout.btn_sprint)) {
                any_sprint_btn = true;
                continue;
            }
            if (TouchPointInRect(pos.x, pos.y, layout.btn_toggle)) {
                continue;
            }

            if (pos.x < (float)screen_w * 0.48f && !tc->move_active) {
                tc->move_active = true;
                tc->move_is_mouse = false;
                tc->move_touch_id = id;
                tc->move_origin_x = pos.x;
                tc->move_origin_y = pos.y;
                tc->move_knob_x = pos.x;
                tc->move_knob_y = pos.y;
            } else if (pos.x >= (float)screen_w * 0.48f && !tc->look_active) {
                tc->look_active = true;
                tc->look_is_mouse = false;
                tc->look_touch_id = id;
                tc->look_last_x = pos.x;
                tc->look_last_y = pos.y;
            }
        }

        int move_idx = (tc->move_active && !tc->move_is_mouse)
            ? FindTouchIndexById(touch_count, tc->move_touch_id)
            : -1;

        if (move_idx >= 0) {
            Vector2 cur = GetActiveTouchPos(move_idx);
            TouchEvaluateStick(
                tc->move_origin_x,
                tc->move_origin_y,
                cur.x,
                cur.y,
                layout.stick_radius,
                &tc->move_right,
                &tc->move_forward,
                &stick_auto_sprint,
                &tc->move_knob_x,
                &tc->move_knob_y
            );
        } else {
            tc->move_active = false;
            tc->move_is_mouse = false;
            tc->move_forward = 0.0f;
            tc->move_right = 0.0f;
            tc->move_knob_x = layout.stick_base_x;
            tc->move_knob_y = layout.stick_base_y;
        }

        int look_idx = (tc->look_active && !tc->look_is_mouse)
            ? FindTouchIndexById(touch_count, tc->look_touch_id)
            : -1;

        if (look_idx >= 0) {
            Vector2 cur = GetActiveTouchPos(look_idx);
            float dx = cur.x - tc->look_last_x;
            float dy = cur.y - tc->look_last_y;
            tc->look_last_x = cur.x;
            tc->look_last_y = cur.y;

            const float touch_look_sens = 0.0052f;
            tc->look_delta_yaw = dx * touch_look_sens;
            tc->look_delta_pitch = -dy * touch_look_sens;
        } else {
            tc->look_active = false;
            tc->look_is_mouse = false;
        }
    } else if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
        Vector2 mp = GetMousePosition();
        int hb = HitTestHotbarSlot(mp.x, mp.y, screen_w, screen_h, true);

        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !TouchPointInRect(mp.x, mp.y, layout.btn_toggle)) {
            if (hb >= 0) {
                tc->hotbar_tapped = hb;
            } else if (TouchPointInRect(mp.x, mp.y, layout.btn_sprint)) {
                sprint_just_tapped = true;
            } else if (!TouchPointInRect(mp.x, mp.y, layout.btn_jump) &&
                       !TouchPointInRect(mp.x, mp.y, layout.btn_dive) &&
                       !TouchPointInRect(mp.x, mp.y, layout.btn_use) &&
                       !TouchPointInRect(mp.x, mp.y, layout.btn_bag)) {
                if (mp.x < (float)screen_w * 0.48f) {
                    tc->move_active = true;
                    tc->move_is_mouse = true;
                    tc->move_origin_x = mp.x;
                    tc->move_origin_y = mp.y;
                    tc->move_knob_x = mp.x;
                    tc->move_knob_y = mp.y;
                } else {
                    tc->look_active = true;
                    tc->look_is_mouse = true;
                    tc->look_last_x = mp.x;
                    tc->look_last_y = mp.y;
                }
            }
        }

        if (TouchPointInRect(mp.x, mp.y, layout.btn_jump)) any_jump = true;
        if (TouchPointInRect(mp.x, mp.y, layout.btn_dive)) any_dive = true;
        if (TouchPointInRect(mp.x, mp.y, layout.btn_use)) any_use = true;
        if (TouchPointInRect(mp.x, mp.y, layout.btn_bag)) any_bag = true;
        if (TouchPointInRect(mp.x, mp.y, layout.btn_sprint)) any_sprint_btn = true;

        if (tc->move_active && tc->move_is_mouse) {
            TouchEvaluateStick(
                tc->move_origin_x,
                tc->move_origin_y,
                mp.x,
                mp.y,
                layout.stick_radius,
                &tc->move_right,
                &tc->move_forward,
                &stick_auto_sprint,
                &tc->move_knob_x,
                &tc->move_knob_y
            );
        } else if (tc->look_active && tc->look_is_mouse) {
            float dx = mp.x - tc->look_last_x;
            float dy = mp.y - tc->look_last_y;
            tc->look_last_x = mp.x;
            tc->look_last_y = mp.y;

            const float touch_look_sens = 0.0052f;
            tc->look_delta_yaw = dx * touch_look_sens;
            tc->look_delta_pitch = -dy * touch_look_sens;
        }
    } else {
        tc->move_active = false;
        tc->move_is_mouse = false;
        tc->look_active = false;
        tc->look_is_mouse = false;
        tc->move_forward = 0.0f;
        tc->move_right = 0.0f;
        tc->move_knob_x = layout.stick_base_x;
        tc->move_knob_y = layout.stick_base_y;
    }

    if (sprint_just_tapped) {
        tc->sprint_locked = !tc->sprint_locked;
    }

    tc->jump_held = any_jump;
    tc->jump_just_pressed = (any_jump && !prev_jump_held);
    tc->dive_held = any_dive;
    tc->use_held = any_use;
    tc->use_just_pressed = (any_use && !prev_use_held);
    tc->bag_held = any_bag;
    tc->bag_just_pressed = (any_bag && !prev_bag_held);
    tc->sprint_active = stick_auto_sprint || any_sprint_btn || tc->sprint_locked;
}

void TouchControlsApplyToPlayer(const TouchControls *tc, PlayerInput *in_out_input, bool is_swimming) {
    if (!tc->enabled) return;

    if (fabsf(tc->move_forward) > 0.01f) in_out_input->forward = tc->move_forward;
    if (fabsf(tc->move_right) > 0.01f) in_out_input->right = tc->move_right;
    if (tc->sprint_active) in_out_input->sprint = true;

    if (tc->jump_held) {
        if (is_swimming) {
            in_out_input->swim_up += 1.0f;
        } else if (tc->jump_just_pressed) {
            in_out_input->jump_pressed = true;
        }
    }

    if (tc->dive_held) {
        in_out_input->swim_up -= 1.0f;
    }
}

static void DrawActionButton(TouchRect r, const char *label, bool active, Color accent) {
    Color fill = active ? Fade(accent, 0.65f) : Fade(BLACK, 0.42f);
    Color border = active ? RAYWHITE : Fade(RAYWHITE, 0.55f);
    Rectangle rr = ToRayRect(r);

    DrawRectangleRounded(rr, 0.35f, 8, fill);
    DrawRectangleRoundedLinesEx(rr, 0.35f, 8, 2.0f, border);

    int font_size = 14;
    int text_w = MeasureText(label, font_size);
    DrawText(
        label,
        (int)(r.x + (r.w - (float)text_w) * 0.5f),
        (int)(r.y + (r.h - (float)font_size) * 0.5f),
        font_size,
        RAYWHITE
    );
}

void TouchControlsDraw(const TouchControls *tc, int screen_w, int screen_h, bool is_swimming) {
    TouchLayout layout = TouchComputeLayout(screen_w, screen_h);
    Rectangle tog_rect = ToRayRect(layout.btn_toggle);

    DrawRectangleRounded(tog_rect, 0.4f, 6, Fade(BLACK, 0.55f));
    DrawRectangleRoundedLinesEx(tog_rect, 0.4f, 6, 1.5f, tc->enabled ? SKYBLUE : GRAY);
    const char *tog_label = tc->enabled ? "TOUCH: ON" : "TOUCH: OFF";
    int tw = MeasureText(tog_label, 13);
    DrawText(tog_label, (int)(layout.btn_toggle.x + (layout.btn_toggle.w - (float)tw) * 0.5f), (int)(layout.btn_toggle.y + 11.0f), 13, RAYWHITE);

    if (!tc->enabled) return;

    float bx = tc->move_active ? tc->move_origin_x : layout.stick_base_x;
    float by = tc->move_active ? tc->move_origin_y : layout.stick_base_y;
    float kx = tc->move_active ? tc->move_knob_x : bx;
    float ky = tc->move_active ? tc->move_knob_y : by;

    DrawCircleV((Vector2){ bx, by }, layout.stick_radius, Fade(BLACK, 0.34f));
    DrawCircleLinesV((Vector2){ bx, by }, layout.stick_radius, Fade(RAYWHITE, 0.50f));
    DrawCircleLinesV((Vector2){ bx, by }, layout.stick_radius * 0.78f, Fade(GOLD, 0.35f));

    Color knob_col = tc->sprint_active ? Fade(GOLD, 0.80f) : Fade(RAYWHITE, 0.72f);
    DrawCircleV((Vector2){ kx, ky }, layout.stick_radius * 0.36f, knob_col);

    DrawActionButton(layout.btn_jump, is_swimming ? "SWIM UP" : "JUMP", tc->jump_held, SKYBLUE);
    DrawActionButton(layout.btn_dive, "DIVE", tc->dive_held, (Color){ 40, 175, 190, 255 });
    DrawActionButton(layout.btn_use, "USE", tc->use_held, LIME);
    DrawActionButton(layout.btn_sprint, "SPRINT", tc->sprint_active, ORANGE);
    DrawActionButton(layout.btn_bag, "BAG", tc->bag_held, GOLD);
}
#endif // HEADLESS_TEST
