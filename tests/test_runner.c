#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>

#include "../src/config.h"
#include "../src/sim.h"
#include "../src/terrain.h"
#include "../src/player.h"
#include "../src/water.h"
#include "../src/foliage.h"
#include "../src/animals.h"
#include "../src/atmosphere.h"
#include "../src/touch_controls.h"
#include "../src/audio_synth.h"
#include "../src/weather.h"
#include "../src/survival.h"

static int g_failures = 0;

#define ASSERT_TRUE(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "  [FAIL] %s:%d: %s\n", __FILE__, __LINE__, (msg)); \
        g_failures++; \
    } \
} while (0)

#define ASSERT_EQ_INT(actual, expected, msg) do { \
    int _a = (actual); \
    int _e = (expected); \
    if (_a != _e) { \
        fprintf(stderr, "  [FAIL] %s:%d: %s (got %d, expected %d)\n", __FILE__, __LINE__, (msg), _a, _e); \
        g_failures++; \
    } \
} while (0)

#define ASSERT_NEAR(actual, expected, eps, msg) do { \
    double _a = (double)(actual); \
    double _e = (double)(expected); \
    if (fabs(_a - _e) > (eps)) { \
        fprintf(stderr, "  [FAIL] %s:%d: %s (got %.6f, expected %.6f)\n", __FILE__, __LINE__, (msg), _a, _e); \
        g_failures++; \
    } \
} while (0)

static void TestSimAndWorld(void) {
    ASSERT_NEAR(CHUNK_SIZE * (float)CHUNKS_PER_SIDE, WORLD_SIZE, 0.001, "Chunk grid matches world size");

    SimClock clock;
    SimInit(&clock);
    int ticks = SimAdvance(&clock, SIM_DT * 2.5);
    ASSERT_EQ_INT(ticks, 2, "SimAdvance executes 2 ticks on 2.5x step");
    ASSERT_NEAR(clock.alpha, 0.5, 1e-4, "Interpolation alpha = 0.5");

    float h1 = TerrainGetHeight(85.0f, -120.0f, WORLD_SEED);
    float h2 = TerrainGetHeight(85.0f, -120.0f, WORLD_SEED);
    ASSERT_NEAR(h1, h2, 1e-6, "Terrain height is deterministic");

    float rx = TerrainGetRiverCenterX(0.0f);
    ASSERT_TRUE(WaterGetDepth(rx, 0.0f, WORLD_SEED) > 1.5f, "River carves below water level");
    ASSERT_TRUE(WaterGetDepth(190.0f, 120.0f, WORLD_SEED) > 3.0f, "Lake basin carves below water level");
}

static void TestFoliageAndWildlife(void) {
    FoliageInstance items[FOLIAGE_MAX_PER_CHUNK];
    int n = FoliageGenerateChunkInstances(16, 16, WORLD_SEED, items, FOLIAGE_MAX_PER_CHUNK);
    for (int i = 0; i < n; i++) {
        ASSERT_TRUE(TerrainGetHeight(items[i].x, items[i].z, WORLD_SEED) > WATER_LEVEL, "Tree spawns above water");
    }

    AnimalSim sim;
    AnimalSimInit(&sim, WORLD_SEED);
    ASSERT_EQ_INT(sim.count, ANIMAL_MAX_COUNT, "All wildlife archetypes spawned");

    Animal *deer = &sim.items[0];
    deer->state = ASTATE_IDLE;
    AnimalSimStep(&sim, (float)SIM_DT, deer->x + 5.0f, deer->y, deer->z + 5.0f, false, WORLD_SEED);
    ASSERT_EQ_INT(deer->state, ASTATE_FLEE, "Deer flees when player approaches");
}

static void TestAtmosphereCycle(void) {
    AtmosphereState noon = AtmosphereEvaluate(0.50f);
    AtmosphereState midnight = AtmosphereEvaluate(0.00f);
    AtmosphereState wrapped = AtmosphereEvaluate(1.50f);

    ASSERT_TRUE(noon.sun_elevation > 0.9f, "Noon sun elevation is near zenith");
    ASSERT_TRUE(midnight.sun_elevation < -0.9f, "Midnight sun elevation is below horizon");
    ASSERT_TRUE(noon.sky_horizon.x > midnight.sky_horizon.x, "Daytime sky is brighter than night sky");
    ASSERT_NEAR(noon.sun_dir.y, wrapped.sun_dir.y, 1e-5, "Time-of-day wraps cleanly across 1.0");

    char clock_buf[16];
    AtmosphereFormatClock(0.50f, clock_buf, sizeof(clock_buf));
    ASSERT_TRUE(strcmp(clock_buf, "12:00") == 0, "0.50 time-of-day formats as 12:00");
}

static void TestTouchControls(void) {
    TouchLayout layout = TouchComputeLayout(1280, 720);
    ASSERT_TRUE(TouchPointInRect(layout.btn_jump.x + 10.0f, layout.btn_jump.y + 10.0f, layout.btn_jump), "Jump button hit detection works");
    ASSERT_TRUE(TouchPointInRect(layout.btn_use.x + 10.0f, layout.btn_use.y + 10.0f, layout.btn_use), "USE button hit detection works");
    ASSERT_TRUE(!TouchPointInRect(10.0f, 10.0f, layout.btn_jump), "Point outside Jump button returns false");

    float right = 0.0f, fwd = 0.0f;
    bool auto_sprint = false;
    TouchEvaluateStick(100.0f, 500.0f, 103.0f, 498.0f, 80.0f, &right, &fwd, &auto_sprint, NULL, NULL);
    ASSERT_NEAR(fwd, 0.0, 1e-4, "Stick deadzone suppresses micro-jitter");
    ASSERT_TRUE(!auto_sprint, "Deadzone does not trigger sprint");

    TouchEvaluateStick(100.0f, 500.0f, 100.0f, 420.0f, 80.0f, &right, &fwd, &auto_sprint, NULL, NULL);
    ASSERT_NEAR(fwd, 1.0, 1e-4, "Full upward drag gives forward = 1.0");
    ASSERT_TRUE(auto_sprint, "Pushing stick past 78% radius engages auto-sprint");
}

static void TestAudioMixLogic(void) {
    float rx = TerrainGetRiverCenterX(0.0f);
    float river_prox = AudioComputeWaterProximity(rx, 0.0f, WORLD_SEED);
    ASSERT_NEAR(river_prox, 1.0, 1e-4, "River centerline reports maximum water proximity");

    AudioMixTargets day_mix = AudioComputeMixTargets(12.0f, 0.9f, 0.50f, 0.0f, false, false);
    ASSERT_TRUE(day_mix.vol_birds > 0.3f, "Birds play during midday");
    ASSERT_NEAR(day_mix.vol_crickets, 0.0, 1e-4, "Crickets are silent at midday");

    AudioMixTargets night_mix = AudioComputeMixTargets(12.0f, 0.2f, 0.00f, 0.0f, false, false);
    ASSERT_TRUE(night_mix.vol_crickets > 0.3f, "Crickets play at midnight");

    AudioMixTargets sub_mix = AudioComputeMixTargets(-2.0f, 1.0f, 0.50f, 0.0f, true, false);
    ASSERT_TRUE(sub_mix.vol_underwater > 0.6f, "Underwater loop activates when submerged");

    AudioMixTargets muted_mix = AudioComputeMixTargets(25.0f, 1.0f, 0.50f, 0.0f, false, true);
    ASSERT_NEAR(muted_mix.vol_wind + muted_mix.vol_river + muted_mix.vol_birds, 0.0, 1e-5, "Mute zeroes all ambient volumes");
}

static void TestWeatherSystem(void) {
    WeatherSystem ws;
    WeatherInit(&ws, WORLD_SEED);
    ASSERT_TRUE(!ws.raining, "Weather starts clear");
    ASSERT_NEAR(WeatherGetSkyDimming(&ws), 1.0, 1e-5, "Clear weather has full sky brightness");

    WeatherToggleRain(&ws);
    for (int i = 0; i < 60; i++) {
        WeatherStep(&ws, 0.1f, 0.0f, 10.0f, 0.0f);
    }
    ASSERT_TRUE(ws.rain_intensity > 0.85f, "Rain intensity ramps up smoothly");
}

static void TestSurvivalAndCrafting(void) {
    SurvivalState surv;
    SurvivalInit(&surv);

    ASSERT_EQ_INT(SurvivalCountItem(&surv, ITEM_WOOD), 0, "Inventory starts empty");
    ASSERT_TRUE(!SurvivalCanCraft(&surv, 0, false), "Cannot craft Torch without Wood and Fiber");

    SurvivalAddItem(&surv, ITEM_WOOD, 4);
    SurvivalAddItem(&surv, ITEM_FIBER, 3);
    ASSERT_TRUE(SurvivalCanCraft(&surv, 0, false), "Can craft Torch with Wood + Fiber");

    ASSERT_TRUE(SurvivalCraft(&surv, 0, false), "Crafting Torch succeeds");
    ASSERT_EQ_INT(SurvivalCountItem(&surv, ITEM_TORCH), 2, "Crafting Torch yields 2 torches");
    ASSERT_TRUE(SurvivalHasTorchAvailable(&surv), "Hotbar detects available Torch for lighting");

    PointLightData lights[MAX_POINT_LIGHTS];
    int lcount = SurvivalGatherPointLights(&surv, 0.0f, 10.0f, 0.0f, 0.0f, 1.0f, lights, MAX_POINT_LIGHTS);
    ASSERT_EQ_INT(lcount, 1, "Held torch emits 1 dynamic point light");

    SurvivalPlaceObject(&surv, PLACE_LADDER, 10.0f, 5.0f, 10.0f, 0.0f);
    float lyaw = 0.0f;
    ASSERT_TRUE(SurvivalCheckLadderClimb(&surv, 10.2f, 6.0f, 10.1f, &lyaw), "Player detects placed ladder for climbing");
}

int main(void) {
    printf("=== Running Full Phase 0-9 Regression Tests ===\n");

    TestSimAndWorld();
    TestFoliageAndWildlife();
    TestAtmosphereCycle();
    TestTouchControls();
    TestAudioMixLogic();
    TestWeatherSystem();
    TestSurvivalAndCrafting();

    if (g_failures == 0) {
        printf("=== ALL PHASE 0-9 TESTS PASSED ===\n");
        return 0;
    }

    fprintf(stderr, "=== %d TEST(S) FAILED ===\n", g_failures);
    return 1;
}
