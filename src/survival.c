#include "survival.h"
#include "config.h"
#include "terrain.h"
#include "foliage.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static const CraftRecipe kRecipes[] = {
    {
        ITEM_TORCH, 2,
        { ITEM_WOOD, ITEM_FIBER, ITEM_NONE }, { 1, 1, 0 }, 2,
        false, "Torch (x2)", "Hand"
    },
    {
        ITEM_HATCHET, 1,
        { ITEM_WOOD, ITEM_STONE, ITEM_FIBER }, { 2, 2, 1 }, 3,
        false, "Stone Hatchet", "Hand"
    },
    {
        ITEM_PICKAXE, 1,
        { ITEM_WOOD, ITEM_STONE, ITEM_FIBER }, { 2, 3, 1 }, 3,
        false, "Stone Pickaxe", "Hand"
    },
    {
        ITEM_SPEAR, 1,
        { ITEM_WOOD, ITEM_FLINT, ITEM_FIBER }, { 3, 1, 1 }, 3,
        false, "Wooden Spear", "Hand"
    },
    {
        ITEM_LADDER, 2,
        { ITEM_WOOD, ITEM_FIBER, ITEM_NONE }, { 3, 2, 0 }, 2,
        false, "Wooden Ladder (x2)", "Hand"
    },
    {
        ITEM_CAMPFIRE, 1,
        { ITEM_WOOD, ITEM_STONE, ITEM_FLINT }, { 4, 4, 1 }, 3,
        false, "Campfire", "Hand"
    },
    {
        ITEM_WORKBENCH, 1,
        { ITEM_WOOD, ITEM_STONE, ITEM_NONE }, { 6, 2, 0 }, 2,
        false, "Workbench", "Hand"
    }
};

#define RECIPE_COUNT ((int)(sizeof(kRecipes) / sizeof(kRecipes[0])))

const char *ItemGetName(ItemId id) {
    switch (id) {
        case ITEM_WOOD:      return "Wood";
        case ITEM_STONE:     return "Stone";
        case ITEM_FLINT:     return "Flint";
        case ITEM_FIBER:     return "Plant Fiber";
        case ITEM_HATCHET:   return "Stone Hatchet";
        case ITEM_PICKAXE:   return "Stone Pickaxe";
        case ITEM_SPEAR:     return "Wooden Spear";
        case ITEM_TORCH:     return "Torch";
        case ITEM_LADDER:    return "Wooden Ladder";
        case ITEM_CAMPFIRE:  return "Campfire";
        case ITEM_WORKBENCH: return "Workbench";
        default:             return "Empty";
    }
}

const char *ItemGetShortTag(ItemId id) {
    switch (id) {
        case ITEM_WOOD:      return "WOOD";
        case ITEM_STONE:     return "STN";
        case ITEM_FLINT:     return "FLNT";
        case ITEM_FIBER:     return "FIBR";
        case ITEM_HATCHET:   return "AXE";
        case ITEM_PICKAXE:   return "PICK";
        case ITEM_SPEAR:     return "SPR";
        case ITEM_TORCH:     return "TRCH";
        case ITEM_LADDER:    return "LADR";
        case ITEM_CAMPFIRE:  return "FIRE";
        case ITEM_WORKBENCH: return "BNCH";
        default:             return "";
    }
}

bool ItemIsStackable(ItemId id) {
    switch (id) {
        case ITEM_HATCHET:
        case ITEM_PICKAXE:
        case ITEM_SPEAR:
            return false;
        default:
            return (id > ITEM_NONE && id < ITEM_COUNT);
    }
}

PlaceableType ItemGetPlaceableType(ItemId id) {
    switch (id) {
        case ITEM_TORCH:     return PLACE_TORCH;
        case ITEM_LADDER:    return PLACE_LADDER;
        case ITEM_CAMPFIRE:  return PLACE_CAMPFIRE;
        case ITEM_WORKBENCH: return PLACE_WORKBENCH;
        default:             return PLACE_NONE;
    }
}

void SurvivalInit(SurvivalState *s) {
    memset(s, 0, sizeof(SurvivalState));
    s->selected_hotbar = 0;
    s->swing_duration = 0.34f;
}

int SurvivalCountItem(const SurvivalState *s, ItemId id) {
    if (id <= ITEM_NONE || id >= ITEM_COUNT) return 0;
    int total = 0;
    for (int i = 0; i < INVENTORY_SLOTS; i++) {
        if (s->slots[i].item == id) {
            total += s->slots[i].count;
        }
    }
    return total;
}

bool SurvivalAddItem(SurvivalState *s, ItemId id, int count) {
    if (id <= ITEM_NONE || id >= ITEM_COUNT || count <= 0) return false;

    if (ItemIsStackable(id)) {
        for (int i = 0; i < INVENTORY_SLOTS; i++) {
            if (s->slots[i].item == id) {
                s->slots[i].count += count;
                return true;
            }
        }
    }

    int remaining = count;
    while (remaining > 0) {
        int empty_idx = -1;
        for (int i = 0; i < INVENTORY_SLOTS; i++) {
            if (s->slots[i].item == ITEM_NONE || s->slots[i].count <= 0) {
                empty_idx = i;
                break;
            }
        }
        if (empty_idx < 0) return false;

        if (ItemIsStackable(id)) {
            s->slots[empty_idx].item = id;
            s->slots[empty_idx].count = remaining;
            remaining = 0;
        } else {
            s->slots[empty_idx].item = id;
            s->slots[empty_idx].count = 1;
            remaining--;
        }
    }
    return true;
}

bool SurvivalRemoveItem(SurvivalState *s, ItemId id, int count) {
    if (count <= 0) return true;
    if (SurvivalCountItem(s, id) < count) return false;

    int left = count;
    for (int pass = 0; pass < 2 && left > 0; pass++) {
        for (int i = 0; i < INVENTORY_SLOTS && left > 0; i++) {
            if (pass == 0 && i == s->selected_hotbar) continue;
            if (s->slots[i].item == id) {
                int take = (s->slots[i].count < left) ? s->slots[i].count : left;
                s->slots[i].count -= take;
                left -= take;
                if (s->slots[i].count <= 0) {
                    s->slots[i].item = ITEM_NONE;
                    s->slots[i].count = 0;
                }
            }
        }
    }
    return true;
}

ItemId SurvivalGetEquippedItem(const SurvivalState *s) {
    if (s->selected_hotbar < 0 || s->selected_hotbar >= HOTBAR_SLOTS) return ITEM_NONE;
    if (s->slots[s->selected_hotbar].count <= 0) return ITEM_NONE;
    return s->slots[s->selected_hotbar].item;
}

bool SurvivalHasTorchAvailable(const SurvivalState *s) {
    for (int i = 0; i < HOTBAR_SLOTS; i++) {
        if (s->slots[i].item == ITEM_TORCH && s->slots[i].count > 0) {
            return true;
        }
    }
    return false;
}

int SurvivalGetRecipeCount(void) {
    return RECIPE_COUNT;
}

const CraftRecipe *SurvivalGetRecipe(int index) {
    if (index < 0 || index >= RECIPE_COUNT) return NULL;
    return &kRecipes[index];
}

bool SurvivalIsNearWorkbench(const SurvivalState *s, float px, float py, float pz) {
    for (int i = 0; i < s->placed_count; i++) {
        const PlacedObject *obj = &s->placed[i];
        if (!obj->active || obj->type != PLACE_WORKBENCH) continue;
        float dx = obj->x - px;
        float dy = obj->y - py;
        float dz = obj->z - pz;
        if ((dx * dx + dy * dy + dz * dz) <= 36.0f) {
            return true;
        }
    }
    return false;
}

bool SurvivalCanCraft(const SurvivalState *s, int recipe_index, bool near_workbench) {
    const CraftRecipe *r = SurvivalGetRecipe(recipe_index);
    if (r == NULL) return false;
    if (r->requires_workbench && !near_workbench) return false;

    for (int i = 0; i < r->req_count; i++) {
        if (SurvivalCountItem(s, r->req_items[i]) < r->req_counts[i]) {
            return false;
        }
    }
    return true;
}

bool SurvivalCraft(SurvivalState *s, int recipe_index, bool near_workbench) {
    if (!SurvivalCanCraft(s, recipe_index, near_workbench)) return false;
    const CraftRecipe *r = SurvivalGetRecipe(recipe_index);

    for (int i = 0; i < r->req_count; i++) {
        SurvivalRemoveItem(s, r->req_items[i], r->req_counts[i]);
    }
    SurvivalAddItem(s, r->result, r->result_count);

    snprintf(s->action_msg, sizeof(s->action_msg), "Crafted %s", r->name);
    s->action_msg_timer = 2.0f;
    return true;
}

uint32_t SurvivalMakeNodeId(int kind, int cx, int cz, int local_idx) {
    uint32_t h = (uint32_t)(kind & 0xF) << 28;
    h ^= ((uint32_t)(cx & 0x3FF) << 18);
    h ^= ((uint32_t)(cz & 0x3FF) << 8);
    h ^= (uint32_t)(local_idx & 0xFF);
    return (h == 0u) ? 1u : h;
}

bool SurvivalIsNodeHarvested(const SurvivalState *s, uint32_t node_id) {
    if (node_id == 0u) return false;
    for (int i = 0; i < s->harvested_count; i++) {
        if (s->harvested_ids[i] == node_id) return true;
    }
    return false;
}

void SurvivalMarkNodeHarvested(SurvivalState *s, uint32_t node_id) {
    if (node_id == 0u || SurvivalIsNodeHarvested(s, node_id)) return;
    if (s->harvested_count < MAX_HARVESTED_NODES) {
        s->harvested_ids[s->harvested_count++] = node_id;
    }
}

bool SurvivalPlaceObject(SurvivalState *s, PlaceableType type, float x, float y, float z, float yaw) {
    if (type == PLACE_NONE || s->placed_count >= MAX_PLACED_OBJECTS) return false;
    PlacedObject *obj = &s->placed[s->placed_count++];
    obj->active = true;
    obj->type = type;
    obj->x = x;
    obj->y = y;
    obj->z = z;
    obj->yaw = yaw;
    return true;
}

bool SurvivalCheckLadderClimb(const SurvivalState *s, float px, float py, float pz, float *out_yaw) {
    for (int i = 0; i < s->placed_count; i++) {
        const PlacedObject *obj = &s->placed[i];
        if (!obj->active || obj->type != PLACE_LADDER) continue;

        float dx = fabsf(px - obj->x);
        float dz = fabsf(pz - obj->z);
        if (dx <= 1.05f && dz <= 1.05f) {
            if (py >= obj->y - 0.5f && py <= obj->y + 3.2f) {
                if (out_yaw) *out_yaw = obj->yaw;
                return true;
            }
        }
    }
    return false;
}

int SurvivalGatherPointLights(
    const SurvivalState *s,
    float cam_x,
    float cam_y,
    float cam_z,
    float cam_yaw,
    float sim_time,
    PointLightData *out_lights,
    int max_lights
) {
    if (out_lights == NULL || max_lights <= 0) return 0;
    int count = 0;

    if (SurvivalHasTorchAvailable(s) && count < max_lights) {
        float flicker = 0.92f + 0.08f * sinf(sim_time * 13.7f) * cosf(sim_time * 8.3f);
        float fwd_x = sinf(cam_yaw);
        float fwd_z = -cosf(cam_yaw);
        float right_x = cosf(cam_yaw);
        float right_z = sinf(cam_yaw);

        out_lights[count].x = cam_x + fwd_x * 0.55f - right_x * 0.32f;
        out_lights[count].y = cam_y - 0.15f;
        out_lights[count].z = cam_z + fwd_z * 0.55f - right_z * 0.32f;
        out_lights[count].r = 1.00f * flicker;
        out_lights[count].g = 0.62f * flicker;
        out_lights[count].b = 0.24f * flicker;
        out_lights[count].radius = 18.0f * flicker;
        count++;
    }

    for (int i = 0; i < s->placed_count && count < max_lights; i++) {
        const PlacedObject *obj = &s->placed[i];
        if (!obj->active) continue;
        if (obj->type != PLACE_TORCH && obj->type != PLACE_CAMPFIRE) continue;

        float dx = obj->x - cam_x;
        float dy = obj->y - cam_y;
        float dz = obj->z - cam_z;
        if ((dx * dx + dy * dy + dz * dz) > 110.0f * 110.0f) continue;

        float phase = (float)i * 1.9f;
        float flicker = 0.90f + 0.10f * sinf(sim_time * 11.5f + phase);

        if (obj->type == PLACE_TORCH) {
            out_lights[count].x = obj->x;
            out_lights[count].y = obj->y + 1.15f;
            out_lights[count].z = obj->z;
            out_lights[count].r = 1.00f * flicker;
            out_lights[count].g = 0.60f * flicker;
            out_lights[count].b = 0.22f * flicker;
            out_lights[count].radius = 19.0f * flicker;
        } else {
            out_lights[count].x = obj->x;
            out_lights[count].y = obj->y + 0.55f;
            out_lights[count].z = obj->z;
            out_lights[count].r = 1.00f * flicker;
            out_lights[count].g = 0.52f * flicker;
            out_lights[count].b = 0.16f * flicker;
            out_lights[count].radius = 28.0f * flicker;
        }
        count++;
    }

    return count;
}

#ifndef HEADLESS_TEST
#include "raymath.h"
#include "rlgl.h"

typedef struct SurfaceBoulder {
    uint32_t node_id;
    float x;
    float y;
    float z;
    float scale;
    bool has_flint;
} SurfaceBoulder;

static uint32_t BoulderHash(int cx, int cz, int idx, uint32_t seed) {
    uint32_t h = (uint32_t)cx * 374761393u + (uint32_t)cz * 668265263u + (uint32_t)idx * 1442695041u + seed;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static int GenerateChunkBoulders(int cx, int cz, uint32_t seed, SurfaceBoulder *out_boulders, int max_count) {
    if (cx < 0 || cx >= CHUNKS_PER_SIDE || cz < 0 || cz >= CHUNKS_PER_SIDE) return 0;
    float origin_x = -WORLD_HALF + (float)cx * CHUNK_SIZE;
    float origin_z = -WORLD_HALF + (float)cz * CHUNK_SIZE;

    int count = 0;
    for (int i = 0; i < 4 && count < max_count; i++) {
        uint32_t h = BoulderHash(cx, cz, i, seed);
        float rx = (float)(h & 0xFFFFu) / 65535.0f;
        float rz = (float)((h >> 16) & 0xFFFFu) / 65535.0f;

        float wx = origin_x + 4.0f + rx * (CHUNK_SIZE - 8.0f);
        float wz = origin_z + 4.0f + rz * (CHUNK_SIZE - 8.0f);
        float wy = TerrainGetHeight(wx, wz, seed);
        if (wy < WATER_LEVEL + 0.3f) continue;

        out_boulders[count].node_id = SurvivalMakeNodeId(2, cx, cz, i);
        out_boulders[count].x = wx;
        out_boulders[count].y = wy;
        out_boulders[count].z = wz;
        out_boulders[count].scale = 0.65f + (float)((h >> 8) & 0xFFu) / 255.0f * 0.75f;
        out_boulders[count].has_flint = ((h & 3u) == 0u);
        count++;
    }
    return count;
}

static bool RaySphereIntersect(Vector3 ro, Vector3 rd, Vector3 center, float radius, float max_dist, float *out_dist) {
    Vector3 oc = Vector3Subtract(ro, center);
    float b = Vector3DotProduct(oc, rd);
    float c = Vector3DotProduct(oc, oc) - radius * radius;
    float disc = b * b - c;
    if (disc < 0.0f) return false;
    float t = -b - sqrtf(disc);
    if (t < 0.0f) t = -b + sqrtf(disc);
    if (t >= 0.0f && t <= max_dist) {
        if (out_dist) *out_dist = t;
        return true;
    }
    return false;
}

static void UpdateLookRaycast(SurvivalState *s, Camera3D camera, uint32_t seed) {
    s->look_target.type = HARVEST_NONE;
    s->look_target.dist = INTERACT_RANGE + 1.0f;

    Vector3 ro = camera.position;
    Vector3 rd = Vector3Normalize(Vector3Subtract(camera.target, camera.position));

    int pcx = (int)floorf((ro.x + WORLD_HALF) / CHUNK_SIZE);
    int pcz = (int)floorf((ro.z + WORLD_HALF) / CHUNK_SIZE);

    FoliageInstance foliage_buf[FOLIAGE_MAX_PER_CHUNK];
    SurfaceBoulder boulder_buf[4];

    for (int dz = -1; dz <= 1; dz++) {
        for (int dx = -1; dx <= 1; dx++) {
            int cx = pcx + dx;
            int cz = pcz + dz;
            if (cx < 0 || cx >= CHUNKS_PER_SIDE || cz < 0 || cz >= CHUNKS_PER_SIDE) continue;

            int fn = FoliageGenerateChunkInstances(cx, cz, seed, foliage_buf, FOLIAGE_MAX_PER_CHUNK);
            for (int i = 0; i < fn; i++) {
                const FoliageInstance *inst = &foliage_buf[i];
                bool is_reed = (inst->species == FOLIAGE_REED);
                uint32_t nid = SurvivalMakeNodeId(is_reed ? 3 : 1, cx, cz, i);
                if (SurvivalIsNodeHarvested(s, nid)) continue;

                Vector3 center = {
                    inst->x,
                    inst->y + (is_reed ? 0.8f : 1.7f * inst->scale),
                    inst->z
                };
                float hit_r = is_reed ? 0.85f : (1.15f * inst->scale);
                float hit_d = 0.0f;
                if (RaySphereIntersect(ro, rd, center, hit_r, INTERACT_RANGE, &hit_d)) {
                    if (hit_d < s->look_target.dist) {
                        s->look_target.type = is_reed ? HARVEST_FIBER_REED : HARVEST_TREE;
                        s->look_target.node_id = nid;
                        s->look_target.x = inst->x;
                        s->look_target.y = inst->y;
                        s->look_target.z = inst->z;
                        s->look_target.dist = hit_d;
                        s->look_target.label = is_reed ? "Harvest Plant Fiber" : "Chop Tree (Wood)";
                    }
                }
            }

            int bn = GenerateChunkBoulders(cx, cz, seed, boulder_buf, 4);
            for (int i = 0; i < bn; i++) {
                const SurfaceBoulder *b = &boulder_buf[i];
                if (SurvivalIsNodeHarvested(s, b->node_id)) continue;

                Vector3 center = { b->x, b->y + 0.45f * b->scale, b->z };
                float hit_d = 0.0f;
                if (RaySphereIntersect(ro, rd, center, 0.95f * b->scale, INTERACT_RANGE, &hit_d)) {
                    if (hit_d < s->look_target.dist) {
                        s->look_target.type = HARVEST_BOULDER;
                        s->look_target.node_id = b->node_id;
                        s->look_target.x = b->x;
                        s->look_target.y = b->y;
                        s->look_target.z = b->z;
                        s->look_target.dist = hit_d;
                        s->look_target.label = b->has_flint ? "Mine Rock (Stone + Flint)" : "Mine Rock (Stone)";
                    }
                }
            }
        }
    }
}

static void PerformHarvestAction(SurvivalState *s) {
    if (s->look_target.type == HARVEST_NONE) return;

    ItemId equipped = SurvivalGetEquippedItem(s);
    SurvivalMarkNodeHarvested(s, s->look_target.node_id);

    if (s->look_target.type == HARVEST_TREE) {
        int wood_gain = (equipped == ITEM_HATCHET) ? 4 : 2;
        SurvivalAddItem(s, ITEM_WOOD, wood_gain);
        snprintf(s->action_msg, sizeof(s->action_msg), "+%d Wood", wood_gain);
        s->action_msg_timer = 1.6f;
    } else if (s->look_target.type == HARVEST_BOULDER) {
        int stone_gain = (equipped == ITEM_PICKAXE) ? 4 : 2;
        int flint_gain = (equipped == ITEM_PICKAXE) ? 2 : 1;
        SurvivalAddItem(s, ITEM_STONE, stone_gain);
        SurvivalAddItem(s, ITEM_FLINT, flint_gain);
        snprintf(s->action_msg, sizeof(s->action_msg), "+%d Stone, +%d Flint", stone_gain, flint_gain);
        s->action_msg_timer = 1.6f;
    } else if (s->look_target.type == HARVEST_FIBER_REED) {
        SurvivalAddItem(s, ITEM_FIBER, 3);
        snprintf(s->action_msg, sizeof(s->action_msg), "+3 Plant Fiber");
        s->action_msg_timer = 1.6f;
    }
}

void SurvivalUpdate(
    SurvivalState *s,
    Player *player,
    Camera3D camera,
    float dt,
    uint32_t seed,
    bool primary_pressed,
    bool secondary_pressed,
    bool toggle_craft_pressed
) {
    s->anim_time += dt;
    if (s->action_msg_timer > 0.0f) {
        s->action_msg_timer -= dt;
    }

    for (int k = 0; k < HOTBAR_SLOTS; k++) {
        if (IsKeyPressed(KEY_ONE + k)) {
            s->selected_hotbar = k;
        }
    }
    float wheel = GetMouseWheelMove();
    if (wheel > 0.1f) {
        s->selected_hotbar = (s->selected_hotbar + HOTBAR_SLOTS - 1) % HOTBAR_SLOTS;
    } else if (wheel < -0.1f) {
        s->selected_hotbar = (s->selected_hotbar + 1) % HOTBAR_SLOTS;
    }

    if (toggle_craft_pressed) {
        s->crafting_open = !s->crafting_open;
    }

    float dyaw = player->yaw - s->prev_cam_yaw;
    float dpitch = player->pitch - s->prev_cam_pitch;
    s->prev_cam_yaw = player->yaw;
    s->prev_cam_pitch = player->pitch;

    s->sway_yaw += (-dyaw * 1.4f - s->sway_yaw) * fminf(dt * 12.0f, 1.0f);
    s->sway_pitch += (-dpitch * 1.4f - s->sway_pitch) * fminf(dt * 12.0f, 1.0f);

    if (s->swing_timer > 0.0f) {
        s->swing_timer -= dt;
        if (s->swing_timer < 0.0f) s->swing_timer = 0.0f;
    }

    float ladder_yaw = 0.0f;
    if (SurvivalCheckLadderClimb(s, player->x, player->y, player->z, &ladder_yaw)) {
        float climb_dir = 0.0f;
        if (IsKeyDown(KEY_W) || IsKeyDown(KEY_SPACE)) climb_dir += 1.0f;
        if (IsKeyDown(KEY_S) || IsKeyDown(KEY_C)) climb_dir -= 1.0f;

        if (fabsf(climb_dir) > 0.01f) {
            player->vy = climb_dir * 5.2f;
            player->y += player->vy * dt;
            player->eye_y = player->y + 1.68f;
            player->grounded = false;
        } else if (player->vy < 0.0f) {
            player->vy = 0.0f;
        }
    }

    UpdateLookRaycast(s, camera, seed);

    ItemId equipped = SurvivalGetEquippedItem(s);
    PlaceableType ptype = ItemGetPlaceableType(equipped);
    s->has_place_preview = false;

    if (ptype != PLACE_NONE && !s->crafting_open) {
        Vector3 rd = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
        float px = camera.position.x + rd.x * 2.6f;
        float pz = camera.position.z + rd.z * 2.6f;
        float py = TerrainGetHeight(px, pz, seed);
        if (py >= WATER_LEVEL - 0.2f) {
            s->has_place_preview = true;
            s->preview_type = ptype;
            s->preview_x = px;
            s->preview_y = py;
            s->preview_z = pz;
            s->preview_yaw = player->yaw;
        }
    }

    if (s->crafting_open) return;

    if (primary_pressed) {
        s->swing_timer = s->swing_duration;
        if (s->look_target.type != HARVEST_NONE) {
            PerformHarvestAction(s);
        }
    }

    bool do_place = secondary_pressed || (primary_pressed && s->has_place_preview && s->look_target.type == HARVEST_NONE);
    if (do_place && s->has_place_preview) {
        if (SurvivalPlaceObject(s, s->preview_type, s->preview_x, s->preview_y, s->preview_z, s->preview_yaw)) {
            SurvivalRemoveItem(s, equipped, 1);
            s->swing_timer = s->swing_duration;
            snprintf(s->action_msg, sizeof(s->action_msg), "Placed %s", ItemGetName(equipped));
            s->action_msg_timer = 1.6f;
        }
    }
}

void SurvivalDrawWorldObjects(const SurvivalState *s, Camera3D camera, float sim_time) {
    int pcx = (int)floorf((camera.position.x + WORLD_HALF) / CHUNK_SIZE);
    int pcz = (int)floorf((camera.position.z + WORLD_HALF) / CHUNK_SIZE);
    SurfaceBoulder boulders[4];

    for (int dz = -2; dz <= 2; dz++) {
        for (int dx = -2; dx <= 2; dx++) {
            int bn = GenerateChunkBoulders(pcx + dx, pcz + dz, WORLD_SEED, boulders, 4);
            for (int i = 0; i < bn; i++) {
                const SurfaceBoulder *b = &boulders[i];
                if (SurvivalIsNodeHarvested(s, b->node_id)) continue;

                Color rock_col = b->has_flint ? (Color){ 96, 102, 112, 255 } : (Color){ 126, 124, 118, 255 };
                DrawCube((Vector3){ b->x, b->y + 0.35f * b->scale, b->z }, 1.15f * b->scale, 0.75f * b->scale, 0.95f * b->scale, rock_col);
                if (b->has_flint) {
                    DrawCube((Vector3){ b->x + 0.25f * b->scale, b->y + 0.58f * b->scale, b->z }, 0.45f * b->scale, 0.35f * b->scale, 0.45f * b->scale, (Color){ 52, 58, 68, 255 });
                }
            }
        }
    }

    for (int i = 0; i < s->placed_count; i++) {
        const PlacedObject *obj = &s->placed[i];
        if (!obj->active) continue;

        if (obj->type == PLACE_TORCH) {
            DrawCube((Vector3){ obj->x, obj->y + 0.52f, obj->z }, 0.11f, 1.05f, 0.11f, (Color){ 115, 76, 42, 255 });
            float pulse = 0.85f + 0.15f * sinf(sim_time * 14.0f + (float)i);
            DrawSphere((Vector3){ obj->x, obj->y + 1.12f, obj->z }, 0.13f * pulse, (Color){ 255, 175, 45, 255 });
        } else if (obj->type == PLACE_LADDER) {
            float c = cosf(obj->yaw);
            float sn = sinf(obj->yaw);
            for (int rail = -1; rail <= 1; rail += 2) {
                float ox = c * 0.34f * (float)rail;
                float oz = sn * 0.34f * (float)rail;
                DrawCube((Vector3){ obj->x + ox, obj->y + 1.45f, obj->z + oz }, 0.10f, 2.90f, 0.10f, (Color){ 138, 94, 52, 255 });
            }
            for (int rung = 0; rung < 7; rung++) {
                float ry = obj->y + 0.30f + (float)rung * 0.38f;
                DrawCube((Vector3){ obj->x, ry, obj->z }, 0.72f, 0.08f, 0.08f, (Color){ 162, 114, 66, 255 });
            }
        } else if (obj->type == PLACE_CAMPFIRE) {
            for (int k = 0; k < 6; k++) {
                float a = (float)k * (6.2831853f / 6.0f);
                DrawCube((Vector3){ obj->x + cosf(a) * 0.58f, obj->y + 0.14f, obj->z + sinf(a) * 0.58f }, 0.28f, 0.24f, 0.28f, (Color){ 110, 108, 104, 255 });
            }
            DrawCube((Vector3){ obj->x, obj->y + 0.16f, obj->z }, 0.65f, 0.18f, 0.22f, (Color){ 88, 54, 28, 255 });
            DrawCube((Vector3){ obj->x, obj->y + 0.16f, obj->z }, 0.22f, 0.18f, 0.65f, (Color){ 88, 54, 28, 255 });
            float pulse = 0.85f + 0.15f * sinf(sim_time * 12.0f + (float)i);
            DrawSphere((Vector3){ obj->x, obj->y + 0.42f, obj->z }, 0.28f * pulse, (Color){ 255, 145, 32, 230 });
        } else if (obj->type == PLACE_WORKBENCH) {
            DrawCube((Vector3){ obj->x, obj->y + 0.42f, obj->z }, 1.25f, 0.84f, 0.85f, (Color){ 128, 86, 46, 255 });
            DrawCube((Vector3){ obj->x, obj->y + 0.88f, obj->z }, 1.35f, 0.12f, 0.95f, (Color){ 168, 118, 68, 255 });
        }
    }

    if (s->look_target.type != HARVEST_NONE) {
        DrawCylinderWires((Vector3){ s->look_target.x, s->look_target.y + 0.15f, s->look_target.z }, 0.85f, 0.85f, 0.35f, 12, GOLD);
    }

    if (s->has_place_preview) {
        BeginBlendMode(BLEND_ALPHA);
        DrawCube((Vector3){ s->preview_x, s->preview_y + 0.5f, s->preview_z }, 0.75f, 1.0f, 0.75f, Fade(LIME, 0.38f));
        DrawCubeWires((Vector3){ s->preview_x, s->preview_y + 0.5f, s->preview_z }, 0.75f, 1.0f, 0.75f, LIME);
        EndBlendMode();
    }
}

void SurvivalDrawFirstPersonHands(const SurvivalState *s, const Player *player, Camera3D camera, float sim_time) {
    (void)player->underwater;

    Vector3 fwd = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
    Vector3 world_up = { 0.0f, 1.0f, 0.0f };
    Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, world_up));
    Vector3 up = Vector3CrossProduct(right, fwd);

    float bob_x = cosf(player->bob_phase * 0.5f) * 0.022f;
    float bob_y = fabsf(sinf(player->bob_phase * 0.5f)) * -0.024f;

    float swing_t = (s->swing_duration > 0.001f) ? (s->swing_timer / s->swing_duration) : 0.0f;
    float swing_arc = sinf(swing_t * 3.14159265f);

    rlDrawRenderBatchActive();
    rlDisableDepthTest();

    Color skin_col = (Color){ 214, 168, 132, 255 };
    Color sleeve_col = (Color){ 64, 88, 72, 255 };

    Vector3 r_base = camera.position;
    r_base = Vector3Add(r_base, Vector3Scale(fwd, 0.52f + swing_arc * 0.16f));
    r_base = Vector3Add(r_base, Vector3Scale(right, 0.30f + bob_x + s->sway_yaw * 0.08f - swing_arc * 0.12f));
    r_base = Vector3Add(r_base, Vector3Scale(up, -0.25f + bob_y + s->sway_pitch * 0.08f - swing_arc * 0.14f));

    Vector3 r_arm = Vector3Subtract(r_base, Vector3Scale(fwd, 0.18f));
    r_arm = Vector3Subtract(r_arm, Vector3Scale(up, 0.08f));
    DrawSphere(r_arm, 0.068f, sleeve_col);
    DrawSphere(r_base, 0.058f, skin_col);

    ItemId equipped = SurvivalGetEquippedItem(s);
    if (equipped == ITEM_HATCHET || equipped == ITEM_PICKAXE) {
        for (int seg = 0; seg < 4; seg++) {
            float t = (float)seg * 0.085f;
            Vector3 hp = Vector3Add(r_base, Vector3Add(Vector3Scale(up, t), Vector3Scale(fwd, t * 0.45f + swing_arc * 0.08f)));
            DrawSphere(hp, 0.022f, (Color){ 135, 92, 48, 255 });
        }
        Vector3 head_pos = Vector3Add(r_base, Vector3Add(Vector3Scale(up, 0.28f), Vector3Scale(fwd, 0.14f + swing_arc * 0.10f)));
        if (equipped == ITEM_HATCHET) {
            DrawCube(head_pos, 0.05f, 0.11f, 0.16f, (Color){ 152, 158, 166, 255 });
        } else {
            DrawCube(head_pos, 0.26f, 0.045f, 0.055f, (Color){ 142, 148, 158, 255 });
        }
    } else if (equipped == ITEM_SPEAR) {
        for (int seg = -2; seg <= 6; seg++) {
            float t = (float)seg * 0.11f;
            Vector3 sp = Vector3Add(r_base, Vector3Add(Vector3Scale(fwd, t), Vector3Scale(up, t * 0.18f)));
            DrawSphere(sp, 0.018f, (Color){ 142, 98, 52, 255 });
        }
        Vector3 tip = Vector3Add(r_base, Vector3Add(Vector3Scale(fwd, 0.74f), Vector3Scale(up, 0.13f)));
        DrawSphere(tip, 0.032f, (Color){ 82, 90, 102, 255 });
    } else if (equipped == ITEM_TORCH) {
        Vector3 tp = Vector3Add(r_base, Vector3Add(Vector3Scale(up, 0.16f), Vector3Scale(fwd, 0.08f)));
        DrawCube(tp, 0.045f, 0.30f, 0.045f, (Color){ 122, 82, 44, 255 });
        Vector3 flame = Vector3Add(tp, Vector3Scale(up, 0.18f));
        float pulse = 0.85f + 0.15f * sinf(sim_time * 16.0f);
        DrawSphere(flame, 0.055f * pulse, (Color){ 255, 178, 42, 255 });
    } else if (equipped != ITEM_NONE) {
        Vector3 item_pos = Vector3Add(r_base, Vector3Add(Vector3Scale(up, 0.08f), Vector3Scale(fwd, 0.08f)));
        Color ic = (equipped == ITEM_WOOD) ? (Color){ 138, 92, 48, 255 }
                 : (equipped == ITEM_FIBER) ? (Color){ 95, 155, 68, 255 }
                 : (Color){ 135, 138, 144, 255 };
        DrawCube(item_pos, 0.11f, 0.11f, 0.11f, ic);
    }

    if (SurvivalHasTorchAvailable(s) && equipped != ITEM_TORCH) {
        Vector3 l_base = camera.position;
        l_base = Vector3Add(l_base, Vector3Scale(fwd, 0.48f));
        l_base = Vector3Add(l_base, Vector3Scale(right, -0.31f + bob_x * 0.7f + s->sway_yaw * 0.06f));
        l_base = Vector3Add(l_base, Vector3Scale(up, -0.24f - bob_y * 0.7f + s->sway_pitch * 0.06f));

        DrawSphere(l_base, 0.054f, skin_col);
        Vector3 tp = Vector3Add(l_base, Vector3Add(Vector3Scale(up, 0.15f), Vector3Scale(fwd, 0.06f)));
        DrawCube(tp, 0.042f, 0.28f, 0.042f, (Color){ 122, 82, 44, 255 });
        Vector3 flame = Vector3Add(tp, Vector3Scale(up, 0.17f));
        float pulse = 0.85f + 0.15f * sinf(sim_time * 16.0f);
        DrawSphere(flame, 0.052f * pulse, (Color){ 255, 178, 42, 255 });
    }

    rlDrawRenderBatchActive();
    rlEnableDepthTest();
}

void SurvivalDrawHUD(const SurvivalState *s, int screen_w, int screen_h, bool touch_enabled) {
    int cx = screen_w / 2;
    int cy = screen_h / 2;
    Color xhair = (s->look_target.type != HARVEST_NONE) ? GOLD : Fade(RAYWHITE, 0.75f);
    DrawLine(cx - 7, cy, cx + 7, cy, xhair);
    DrawLine(cx, cy - 7, cx, cy + 7, xhair);

    if (s->look_target.type != HARVEST_NONE && !s->crafting_open) {
        int lw = MeasureText(s->look_target.label, 15);
        DrawRectangle(cx - lw / 2 - 10, cy + 16, lw + 20, 26, Fade(BLACK, 0.65f));
        DrawText(s->look_target.label, cx - lw / 2, cy + 21, 15, GOLD);
    }

    if (s->action_msg_timer > 0.0f) {
        int mw = MeasureText(s->action_msg, 16);
        DrawRectangle(cx - mw / 2 - 12, cy - 48, mw + 24, 28, Fade(BLACK, 0.70f));
        DrawText(s->action_msg, cx - mw / 2, cy - 42, 16, LIME);
    }

    int slot_size = touch_enabled ? 46 : 52;
    int gap = 6;
    int total_w = HOTBAR_SLOTS * slot_size + (HOTBAR_SLOTS - 1) * gap;
    int start_x = (screen_w - total_w) / 2;
    int start_y = screen_h - slot_size - (touch_enabled ? 12 : 14);

    for (int i = 0; i < HOTBAR_SLOTS; i++) {
        int sx = start_x + i * (slot_size + gap);
        bool selected = (i == s->selected_hotbar);
        Rectangle r = { (float)sx, (float)start_y, (float)slot_size, (float)slot_size };

        DrawRectangleRounded(r, 0.22f, 6, selected ? Fade((Color){ 45, 72, 95, 255 }, 0.85f) : Fade(BLACK, 0.62f));
        DrawRectangleRoundedLinesEx(r, 0.22f, 6, selected ? 2.5f : 1.2f, selected ? GOLD : Fade(RAYWHITE, 0.45f));

        DrawText(TextFormat("%d", i + 1), sx + 5, start_y + 4, 11, Fade(RAYWHITE, 0.65f));

        if (s->slots[i].item != ITEM_NONE && s->slots[i].count > 0) {
            const char *tag = ItemGetShortTag(s->slots[i].item);
            int tw = MeasureText(tag, 12);
            DrawText(tag, sx + (slot_size - tw) / 2, start_y + slot_size / 2 - 6, 12, RAYWHITE);

            if (s->slots[i].count > 1) {
                const char *cnt = TextFormat("%d", s->slots[i].count);
                int cw = MeasureText(cnt, 12);
                DrawText(cnt, sx + slot_size - cw - 5, start_y + slot_size - 15, 12, SKYBLUE);
            }
        }
    }

    ItemId eq = SurvivalGetEquippedItem(s);
    if (eq != ITEM_NONE) {
        const char *ename = ItemGetName(eq);
        int ew = MeasureText(ename, 14);
        DrawText(ename, (screen_w - ew) / 2, start_y - 20, 14, RAYWHITE);
    }

    if (s->crafting_open) {
        int panel_w = 460;
        if (panel_w > screen_w - 24) panel_w = screen_w - 24;
        int panel_h = 370;
        int px = (screen_w - panel_w) / 2;
        int py = (screen_h - panel_h) / 2 - 15;

        Rectangle panel = { (float)px, (float)py, (float)panel_w, (float)panel_h };
        DrawRectangleRounded(panel, 0.08f, 8, Fade((Color){ 18, 24, 32, 255 }, 0.92f));
        DrawRectangleRoundedLinesEx(panel, 0.08f, 8, 2.0f, SKYBLUE);

        DrawText("PROGRESSIVE CRAFTING (1-Click)", px + 18, py + 14, 17, RAYWHITE);
        DrawText(
            TextFormat("Bag: Wood %d | Stone %d | Flint %d | Fiber %d",
                SurvivalCountItem(s, ITEM_WOOD),
                SurvivalCountItem(s, ITEM_STONE),
                SurvivalCountItem(s, ITEM_FLINT),
                SurvivalCountItem(s, ITEM_FIBER)),
            px + 18, py + 38, 13, YELLOW
        );

        Vector2 mp = GetMousePosition();
        bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);

        for (int r = 0; r < RECIPE_COUNT; r++) {
            const CraftRecipe *rec = &kRecipes[r];
            int row_y = py + 66 + r * 40;
            Rectangle row_rect = { (float)(px + 14), (float)row_y, (float)(panel_w - 28), 34.0f };

            bool can = SurvivalCanCraft(s, r, true);
            bool hover = CheckCollisionPointRec(mp, row_rect);

            Color bg = can
                ? (hover ? Fade((Color){ 46, 112, 74, 255 }, 0.90f) : Fade((Color){ 32, 78, 54, 255 }, 0.82f))
                : Fade((Color){ 36, 40, 48, 255 }, 0.72f);

            DrawRectangleRounded(row_rect, 0.25f, 6, bg);
            DrawRectangleRoundedLinesEx(row_rect, 0.25f, 6, 1.2f, can ? LIME : Fade(GRAY, 0.5f));

            DrawText(rec->name, px + 24, row_y + 9, 14, can ? RAYWHITE : GRAY);

            char req_str[96] = { 0 };
            int off = 0;
            for (int k = 0; k < rec->req_count; k++) {
                off += snprintf(req_str + off, sizeof(req_str) - (size_t)off, "%s%d %s",
                    (k > 0) ? " + " : "",
                    rec->req_counts[k],
                    ItemGetShortTag(rec->req_items[k]));
            }
            int rw = MeasureText(req_str, 13);
            DrawText(req_str, px + panel_w - rw - 24, row_y + 10, 13, can ? SKYBLUE : DARKGRAY);

            if (can && hover && click) {
                SurvivalCraft((SurvivalState *)s, r, true);
            }
        }
    }
}
#endif // HEADLESS_TEST
