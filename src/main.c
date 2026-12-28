#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include "config.h"
#include "sim.h"
#include "terrain.h"
#include "water.h"
#include "foliage.h"
#include "animals.h"
#include "atmosphere.h"
#include "player.h"
#include "touch_controls.h"
#include "audio_synth.h"
#include "weather.h"
#include "survival.h"

#include <math.h>
#include <stdio.h>
#include <time.h>

#if defined(PLATFORM_WEB)
    #include <emscripten/emscripten.h>
#endif

typedef struct GameState {
    SimClock sim;
    AtmosphereSky sky;
    TerrainWorld terrain;
    WaterWorld water;
    FoliageWorld foliage;
    AnimalWorld animal_world;
    AnimalSim animal_sim;
    Player player;
    Camera3D camera;
    TouchControls touch;
    WildernessAudio audio;
    WeatherSystem weather;
    SurvivalState survival;

    bool mouse_captured;
    float time_of_day;
    bool time_paused;
    bool show_hud;
    bool wireframe;
    bool free_fly;
    bool jump_queued;
    float toast_timer;
    char toast_text[160];
} GameState;

static GameState g_game;

static void SaveTimestampedScreenshot(char *out_path, size_t out_size) {
#if defined(PLATFORM_WEB)
    snprintf(out_path, out_size, "wilderness_capture.png");
    TakeScreenshot(out_path);
#else
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    if (tm_info != NULL) {
        strftime(out_path, out_size, "build/shot_%Y%m%d_%H%M%S.png", tm_info);
    } else {
        snprintf(out_path, out_size, "build/shot_capture.png");
    }
    TakeScreenshot(out_path);
#endif
}

static void DrawCompassHUD(float yaw_rad, float time_of_day, bool time_paused, bool raining) {
    int screen_w = GetScreenWidth();
    int cx = screen_w / 2;

    float deg = fmodf(yaw_rad * (180.0f / 3.14159265f), 360.0f);
    if (deg < 0.0f) deg += 360.0f;

    const char *cardinal = "N";
    if (deg >= 22.5f && deg < 67.5f) cardinal = "NE";
    else if (deg >= 67.5f && deg < 112.5f) cardinal = "E";
    else if (deg >= 112.5f && deg < 157.5f) cardinal = "SE";
    else if (deg >= 157.5f && deg < 202.5f) cardinal = "S";
    else if (deg >= 202.5f && deg < 247.5f) cardinal = "SW";
    else if (deg >= 247.5f && deg < 292.5f) cardinal = "W";
    else if (deg >= 292.5f && deg < 337.5f) cardinal = "NW";

    char clock_str[16];
    AtmosphereFormatClock(time_of_day, clock_str, sizeof(clock_str));

    DrawRectangle(cx - 140, 12, 280, 34, Fade(BLACK, 0.62f));
    DrawText(
        TextFormat("%s %03.0f | %s%s%s", cardinal, deg, clock_str, time_paused ? "(P)" : "", raining ? " | RAIN" : ""),
        cx - 124,
        21,
        15,
        RAYWHITE
    );
}

static void UpdateDebugFlyCamera(Camera3D *camera, float *yaw, float *pitch, float dt, bool mouse_captured) {
    if (mouse_captured) {
        Vector2 delta = GetMouseDelta();
        const float sensitivity = 0.0024f;
        *yaw += delta.x * sensitivity;
        *pitch -= delta.y * sensitivity;
        if (*pitch > 1.48f) *pitch = 1.48f;
        if (*pitch < -1.48f) *pitch = -1.48f;
    }

    Vector3 forward = Vector3Normalize((Vector3){
        cosf(*pitch) * sinf(*yaw),
        sinf(*pitch),
        -cosf(*pitch) * cosf(*yaw)
    });
    Vector3 right = Vector3Normalize(Vector3CrossProduct(forward, (Vector3){ 0.0f, 1.0f, 0.0f }));
    Vector3 move = { 0.0f, 0.0f, 0.0f };

    if (IsKeyDown(KEY_W)) move = Vector3Add(move, forward);
    if (IsKeyDown(KEY_S)) move = Vector3Subtract(move, forward);
    if (IsKeyDown(KEY_D)) move = Vector3Add(move, right);
    if (IsKeyDown(KEY_A)) move = Vector3Subtract(move, right);
    if (IsKeyDown(KEY_SPACE)) move.y += 1.0f;
    if (IsKeyDown(KEY_C) || IsKeyDown(KEY_LEFT_CONTROL)) move.y -= 1.0f;

    if (Vector3LengthSqr(move) > 0.0001f) {
        move = Vector3Normalize(move);
        float speed = IsKeyDown(KEY_LEFT_SHIFT) ? 140.0f : 42.0f;
        camera->position = Vector3Add(camera->position, Vector3Scale(move, speed * dt));
    }
    camera->target = Vector3Add(camera->position, forward);
}

static void UploadPointLightsToShader(Shader sh, const PointLightData *lights, int lcount) {
    int loc_cnt = GetShaderLocation(sh, "uPointLightCount");
    if (loc_cnt < 0) return;
    SetShaderValue(sh, loc_cnt, &lcount, SHADER_UNIFORM_INT);
    for (int i = 0; i < lcount; i++) {
        float p4[4] = { lights[i].x, lights[i].y, lights[i].z, lights[i].radius };
        float c3[3] = { lights[i].r, lights[i].g, lights[i].b };
        int lp = GetShaderLocation(sh, TextFormat("uPointLightPos[%d]", i));
        int lc = GetShaderLocation(sh, TextFormat("uPointLightColor[%d]", i));
        if (lp >= 0) SetShaderValue(sh, lp, p4, SHADER_UNIFORM_VEC4);
        if (lc >= 0) SetShaderValue(sh, lc, c3, SHADER_UNIFORM_VEC3);
    }
}

static void UpdateDrawFrame(void) {
    GameState *g = &g_game;
    double frame_dt = (double)GetFrameTime();
    int screen_w = GetScreenWidth();
    int screen_h = GetScreenHeight();

    bool sound_clicked = WildernessAudioCheckToggleClick(&g->audio, screen_w);
    if (!sound_clicked) {
        TouchControlsUpdate(&g->touch, screen_w, screen_h);
    }

    if (g->touch.hotbar_tapped >= 0 && g->touch.hotbar_tapped < HOTBAR_SLOTS) {
        g->survival.selected_hotbar = g->touch.hotbar_tapped;
    }

    if ((g->touch.enabled || g->survival.crafting_open) && g->mouse_captured) {
        g->mouse_captured = false;
        EnableCursor();
    }

#if defined(PLATFORM_WEB)
    if (!sound_clicked && !g->touch.enabled && !g->survival.crafting_open && GetTouchPointCount() == 0 && !g->mouse_captured && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        TouchLayout tl = TouchComputeLayout(screen_w, screen_h);
        Vector2 mp = GetMousePosition();
        if (!TouchPointInRect(mp.x, mp.y, tl.btn_toggle)) {
            g->mouse_captured = true;
            DisableCursor();
        }
    }
#endif

    if (IsKeyPressed(KEY_TAB)) {
        g->mouse_captured = !g->mouse_captured;
        if (g->mouse_captured) DisableCursor();
        else EnableCursor();
    }
    if (IsKeyPressed(KEY_M)) WildernessAudioToggleMute(&g->audio);
    if (IsKeyPressed(KEY_R)) WeatherToggleRain(&g->weather);
    if (IsKeyPressed(KEY_F1)) g->show_hud = !g->show_hud;
    if (IsKeyPressed(KEY_F2)) g->wireframe = !g->wireframe;
    if (IsKeyPressed(KEY_F3)) {
        g->free_fly = !g->free_fly;
        if (!g->free_fly) {
            PlayerInit(&g->player, g->camera.position.x, g->camera.position.z, g->player.yaw, WORLD_SEED);
        }
    }
    if (IsKeyPressed(KEY_P)) g->time_paused = !g->time_paused;
    if (IsKeyDown(KEY_LEFT_BRACKET)) g->time_of_day -= (float)frame_dt * 0.08f;
    if (IsKeyDown(KEY_RIGHT_BRACKET)) g->time_of_day += (float)frame_dt * 0.08f;
    if (IsKeyPressed(KEY_SPACE)) g->jump_queued = true;

    if (IsKeyPressed(KEY_F12)) {
        char shot_path[128];
        SaveTimestampedScreenshot(shot_path, sizeof(shot_path));
        snprintf(g->toast_text, sizeof(g->toast_text), "Saved: %s", shot_path);
        g->toast_timer = 2.5f;
    }
    if (g->toast_timer > 0.0f) g->toast_timer -= (float)frame_dt;

    if (!g->time_paused) {
        g->time_of_day += (float)frame_dt / DAY_CYCLE_SECONDS;
    }

    if (!g->free_fly && !g->survival.crafting_open) {
        if (g->mouse_captured && !g->touch.enabled) {
            Vector2 md = GetMouseDelta();
            PlayerApplyLook(&g->player, md.x * 0.0024f, -md.y * 0.0024f);
        }
        if (fabsf(g->touch.look_delta_yaw) > 0.0f || fabsf(g->touch.look_delta_pitch) > 0.0f) {
            PlayerApplyLook(&g->player, g->touch.look_delta_yaw, g->touch.look_delta_pitch);
        }
    }

    int ticks = SimAdvance(&g->sim, frame_dt);

    float prev_px = g->player.x;
    float prev_pz = g->player.z;
    bool active_sprint = false;

    if (!g->free_fly) {
        PlayerInput input = { 0 };
        if (!g->survival.crafting_open) {
            if (IsKeyDown(KEY_W)) input.forward += 1.0f;
            if (IsKeyDown(KEY_S)) input.forward -= 1.0f;
            if (IsKeyDown(KEY_D)) input.right += 1.0f;
            if (IsKeyDown(KEY_A)) input.right -= 1.0f;
            if (IsKeyDown(KEY_SPACE)) input.swim_up += 1.0f;
            if (IsKeyDown(KEY_C) || IsKeyDown(KEY_LEFT_CONTROL)) input.swim_up -= 1.0f;
            input.sprint = IsKeyDown(KEY_LEFT_SHIFT);

            TouchControlsApplyToPlayer(&g->touch, &input, g->player.swimming);
            active_sprint = input.sprint;
        }

        for (int t = 0; t < ticks; t++) {
            input.jump_pressed = !g->survival.crafting_open && (g->jump_queued || (t == 0 && g->touch.jump_just_pressed));
            g->jump_queued = false;
            PlayerStep(&g->player, input, (float)SIM_DT, WORLD_SEED);
            AnimalSimStep(&g->animal_sim, (float)SIM_DT, g->player.x, g->player.y, g->player.z, input.sprint, WORLD_SEED);
        }

        Vector3 forward = {
            cosf(g->player.pitch) * sinf(g->player.yaw),
            sinf(g->player.pitch),
            -cosf(g->player.pitch) * cosf(g->player.yaw)
        };
        g->camera.position = (Vector3){ g->player.x, g->player.eye_y, g->player.z };
        g->camera.target = Vector3Add(g->camera.position, Vector3Normalize(forward));
    } else {
        g->jump_queued = false;
        UpdateDebugFlyCamera(&g->camera, &g->player.yaw, &g->player.pitch, (float)frame_dt, g->mouse_captured);
        for (int t = 0; t < ticks; t++) {
            AnimalSimStep(&g->animal_sim, (float)SIM_DT, g->camera.position.x, g->camera.position.y, g->camera.position.z, false, WORLD_SEED);
        }
    }

    bool toggle_craft = IsKeyPressed(KEY_I) || g->touch.bag_just_pressed;
    bool primary_act = (!g->survival.crafting_open && !sound_clicked) &&
        ((g->mouse_captured && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsKeyPressed(KEY_E) || g->touch.use_just_pressed);
    bool secondary_act = (!g->survival.crafting_open && !sound_clicked) &&
        (g->mouse_captured && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT));

    SurvivalUpdate(&g->survival, &g->player, g->camera, (float)frame_dt, WORLD_SEED, primary_act, secondary_act, toggle_craft);

    if (toggle_craft) {
        if (g->survival.crafting_open) {
            g->mouse_captured = false;
            EnableCursor();
        } else if (!g->touch.enabled) {
            g->mouse_captured = true;
            DisableCursor();
        }
    }

    WeatherStep(&g->weather, (float)frame_dt, g->camera.position.x, g->camera.position.y, g->camera.position.z);
    float sky_dim = WeatherGetSkyDimming(&g->weather);

    float move_dx = g->player.x - prev_px;
    float move_dz = g->player.z - prev_pz;
    float horiz_speed = (frame_dt > 0.0001) ? (sqrtf(move_dx * move_dx + move_dz * move_dz) / (float)frame_dt) : 0.0f;
    WildernessAudioUpdate(&g->audio, &g->player, horiz_speed, active_sprint, g->time_of_day, g->weather.rain_intensity, (float)frame_dt, WORLD_SEED);

    AtmosphereState atm = AtmosphereEvaluate(g->time_of_day);
    atm.sky_horizon.x *= sky_dim;
    atm.sky_horizon.y *= sky_dim;
    atm.sky_horizon.z *= sky_dim;
    atm.sky_zenith.x *= sky_dim;
    atm.sky_zenith.y *= sky_dim;
    atm.sky_zenith.z *= sky_dim;

    Vector3 sun_dir = { atm.sun_dir.x, atm.sun_dir.y, atm.sun_dir.z };
    Vector3 sky_hor = { atm.sky_horizon.x, atm.sky_horizon.y, atm.sky_horizon.z };
    Vector3 sky_zen = { atm.sky_zenith.x, atm.sky_zenith.y, atm.sky_zenith.z };

    bool is_submerged = (!g->free_fly && g->player.underwater) || (g->free_fly && g->camera.position.y < WATER_LEVEL);
    float sim_sec = (float)g->sim.sim_time;

    // Gather flickering torch & campfire point lights for terrain & foliage shaders
    PointLightData pt_lights[MAX_POINT_LIGHTS];
    int pt_light_count = SurvivalGatherPointLights(
        &g->survival,
        g->camera.position.x,
        g->camera.position.y,
        g->camera.position.z,
        g->player.yaw,
        sim_sec,
        pt_lights,
        MAX_POINT_LIGHTS
    );
    UploadPointLightsToShader(g->terrain.shader, pt_lights, pt_light_count);

    BeginDrawing();
    if (is_submerged) {
        ClearBackground((Color){ 20, 68, 82, 255 });
    } else {
        ClearBackground((Color){
            (unsigned char)(sky_hor.x * 255.0f),
            (unsigned char)(sky_hor.y * 255.0f),
            (unsigned char)(sky_hor.z * 255.0f),
            255
        });
    }

    BeginMode3D(g->camera);
        if (!is_submerged) {
            AtmosphereSkyDraw(&g->sky, &atm, g->camera, sim_sec);
        }
        if (g->wireframe) rlEnableWireMode();
        int drawn_chunks = TerrainWorldDraw(&g->terrain, g->camera, sun_dir, sky_hor, sky_zen);
        int drawn_trees = FoliageWorldDraw(&g->foliage, g->camera, sun_dir, sky_hor, sky_zen, sim_sec, &g->survival);
        int drawn_animals = AnimalWorldDraw(&g->animal_world, &g->animal_sim, g->camera, sun_dir, sky_hor, sky_zen);
        SurvivalDrawWorldObjects(&g->survival, g->camera, sim_sec);
        int drawn_water = WaterWorldDraw(&g->water, g->camera, sun_dir, sky_hor, sky_zen, sim_sec);
        WeatherDraw(&g->weather, g->camera, atm.sun_elevation, is_submerged);
        if (g->wireframe) rlDisableWireMode();

        if (!g->free_fly) {
            SurvivalDrawFirstPersonHands(&g->survival, &g->player, g->camera, sim_sec);
        }
    EndMode3D();

    if (is_submerged) {
        DrawRectangle(0, 0, screen_w, screen_h, Fade((Color){ 12, 68, 84, 255 }, 0.34f));
    }

    DrawCompassHUD(g->player.yaw, atm.time_of_day, g->time_paused, g->weather.raining);
    WildernessAudioDrawToggle(&g->audio, screen_w);
    TouchControlsDraw(&g->touch, screen_w, screen_h, g->player.swimming);
    SurvivalDrawHUD(&g->survival, screen_w, screen_h, g->touch.enabled);

    if (g->show_hud && !g->touch.enabled && screen_w >= 820) {
        int fps = GetFPS();
        float frame_ms = (float)(frame_dt * 1000.0);

        DrawRectangle(12, 12, 435, 132, Fade(BLACK, 0.58f));
        DrawText("WILDERNESS 3D", 22, 20, 16, RAYWHITE);
        DrawText(TextFormat("FPS: %d (%.2f ms) | Chunks: %d | Trees: %d | Fauna: %d", fps, frame_ms, drawn_chunks + drawn_water, drawn_trees, drawn_animals), 22, 44, 14, GREEN);
        DrawText("Click/E: Harvest & Swing | R-Click: Place | I: Craft Menu", 22, 68, 13, YELLOW);
        DrawText("1-8 / Scroll: Hotbar | R: Rain | M: Mute | P: Pause Sun", 22, 88, 13, YELLOW);
        DrawText("F1: Hide HUD | Tab: Unlock Mouse | Top-right: Touch", 22, 108, 13, SKYBLUE);
    }

    if (g->toast_timer > 0.0f) {
        DrawRectangle(12, screen_h - 96, 420, 32, Fade(BLACK, 0.75f));
        DrawText(g->toast_text, 22, screen_h - 88, 16, SKYBLUE);
    }

    EndDrawing();
}

int main(void) {
    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, WINDOW_TITLE);
#if !defined(PLATFORM_WEB)
    SetExitKey(KEY_ESCAPE);
#endif

    SimInit(&g_game.sim);
    WildernessAudioInit(&g_game.audio, WORLD_SEED);
    WeatherInit(&g_game.weather, WORLD_SEED);
    SurvivalInit(&g_game.survival);

    if (!AtmosphereSkyInit(&g_game.sky)) return 1;
    if (!TerrainWorldInit(&g_game.terrain, WORLD_SEED)) return 1;
    if (!WaterWorldInit(&g_game.water, WORLD_SEED)) return 1;
    if (!FoliageWorldInit(&g_game.foliage, WORLD_SEED)) return 1;
    if (!AnimalWorldInit(&g_game.animal_world)) return 1;

    AnimalSimInit(&g_game.animal_sim, WORLD_SEED);

    float spawn_z = -40.0f;
    float spawn_x = TerrainGetRiverCenterX(spawn_z) - 42.0f;
    PlayerInit(&g_game.player, spawn_x, spawn_z, 2.35f, WORLD_SEED);

    g_game.camera.position = (Vector3){ g_game.player.x, g_game.player.eye_y, g_game.player.z };
    g_game.camera.target = (Vector3){ g_game.player.x + 1.0f, g_game.player.eye_y, g_game.player.z };
    g_game.camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    g_game.camera.fovy = 68.0f;
    g_game.camera.projection = CAMERA_PERSPECTIVE;

    g_game.time_of_day = START_TIME_OF_DAY;
    g_game.show_hud = true;

    TouchControlsInit(&g_game.touch, false);

#if defined(PLATFORM_WEB)
    g_game.mouse_captured = false;
    emscripten_set_main_loop(UpdateDrawFrame, 0, 1);
#else
    g_game.mouse_captured = true;
    DisableCursor();
    while (!WindowShouldClose()) {
        UpdateDrawFrame();
    }
#endif

    AnimalWorldUnload(&g_game.animal_world);
    FoliageWorldUnload(&g_game.foliage);
    WaterWorldUnload(&g_game.water);
    TerrainWorldUnload(&g_game.terrain);
    AtmosphereSkyUnload(&g_game.sky);
    WildernessAudioUnload(&g_game.audio);
    CloseWindow();
    return 0;
}
