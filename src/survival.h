#ifndef SURVIVAL_H
#define SURVIVAL_H

#include <stdbool.h>
#include <stdint.h>
#include "player.h"

#define HOTBAR_SLOTS        8
#define INVENTORY_SLOTS     24
#define MAX_PLACED_OBJECTS  256
#define MAX_HARVESTED_NODES 512
#define MAX_POINT_LIGHTS    16
#define INTERACT_RANGE      4.6f

typedef enum ItemId {
    ITEM_NONE = 0,
    // Tier 1 Raw Resources
    ITEM_WOOD,
    ITEM_STONE,
    ITEM_FLINT,
    ITEM_FIBER,
    // Tier 1 Craftables (Hand-Crafted)
    ITEM_HATCHET,
    ITEM_PICKAXE,
    ITEM_SPEAR,
    ITEM_TORCH,
    ITEM_LADDER,
    ITEM_CAMPFIRE,
    ITEM_WORKBENCH,
    ITEM_COUNT
} ItemId;

typedef enum PlaceableType {
    PLACE_NONE = 0,
    PLACE_TORCH,
    PLACE_LADDER,
    PLACE_CAMPFIRE,
    PLACE_WORKBENCH
} PlaceableType;

typedef enum HarvestTargetType {
    HARVEST_NONE = 0,
    HARVEST_TREE,
    HARVEST_BOULDER,
    HARVEST_FIBER_REED
} HarvestTargetType;

typedef struct InventorySlot {
    ItemId item;
    int count;
} InventorySlot;

typedef struct CraftRecipe {
    ItemId result;
    int result_count;
    ItemId req_items[3];
    int req_counts[3];
    int req_count;
    bool requires_workbench;
    const char *name;
    const char *category;
} CraftRecipe;

typedef struct PlacedObject {
    bool active;
    PlaceableType type;
    float x;
    float y;
    float z;
    float yaw;
} PlacedObject;

typedef struct HarvestNodeHit {
    HarvestTargetType type;
    uint32_t node_id;
    float x;
    float y;
    float z;
    float dist;
    const char *label;
} HarvestNodeHit;

typedef struct PointLightData {
    float x;
    float y;
    float z;
    float r;
    float g;
    float b;
    float radius;
} PointLightData;

typedef struct SurvivalState {
    InventorySlot slots[INVENTORY_SLOTS];
    int selected_hotbar;
    bool crafting_open;

    // Track harvested world nodes so felled trees/rocks stay cleared
    uint32_t harvested_ids[MAX_HARVESTED_NODES];
    int harvested_count;

    // Player-placed torches, ladders, campfires, workbenches
    PlacedObject placed[MAX_PLACED_OBJECTS];
    int placed_count;

    // First-person hand swing & look sway state
    float swing_timer;
    float swing_duration;
    float sway_yaw;
    float sway_pitch;
    float prev_cam_yaw;
    float prev_cam_pitch;
    float anim_time;

    // Current look-at target & placement preview
    HarvestNodeHit look_target;
    bool has_place_preview;
    PlaceableType preview_type;
    float preview_x;
    float preview_y;
    float preview_z;
    float preview_yaw;

    // Status message banner
    char action_msg[96];
    float action_msg_timer;
} SurvivalState;

// Item metadata & inventory helpers (available in both headless tests and runtime)
const char *ItemGetName(ItemId id);
const char *ItemGetShortTag(ItemId id);
bool ItemIsStackable(ItemId id);
PlaceableType ItemGetPlaceableType(ItemId id);

void SurvivalInit(SurvivalState *s);
int SurvivalCountItem(const SurvivalState *s, ItemId id);
bool SurvivalAddItem(SurvivalState *s, ItemId id, int count);
bool SurvivalRemoveItem(SurvivalState *s, ItemId id, int count);
ItemId SurvivalGetEquippedItem(const SurvivalState *s);
bool SurvivalHasTorchAvailable(const SurvivalState *s);

// Progressive 1-click crafting
int SurvivalGetRecipeCount(void);
const CraftRecipe *SurvivalGetRecipe(int index);
bool SurvivalIsNearWorkbench(const SurvivalState *s, float px, float py, float pz);
bool SurvivalCanCraft(const SurvivalState *s, int recipe_index, bool near_workbench);
bool SurvivalCraft(SurvivalState *s, int recipe_index, bool near_workbench);

// World node harvesting, placement, ladders & point lights
uint32_t SurvivalMakeNodeId(int kind, int cx, int cz, int local_idx);
bool SurvivalIsNodeHarvested(const SurvivalState *s, uint32_t node_id);
void SurvivalMarkNodeHarvested(SurvivalState *s, uint32_t node_id);
bool SurvivalPlaceObject(SurvivalState *s, PlaceableType type, float x, float y, float z, float yaw);
bool SurvivalCheckLadderClimb(const SurvivalState *s, float px, float py, float pz, float *out_yaw);
int SurvivalGatherPointLights(
    const SurvivalState *s,
    float cam_x,
    float cam_y,
    float cam_z,
    float cam_yaw,
    float sim_time,
    PointLightData *out_lights,
    int max_lights
);

#ifndef HEADLESS_TEST
#include "raylib.h"

void SurvivalUpdate(
    SurvivalState *s,
    Player *player,
    Camera3D camera,
    float dt,
    uint32_t seed,
    bool primary_pressed,
    bool secondary_pressed,
    bool toggle_craft_pressed
);
void SurvivalDrawWorldObjects(const SurvivalState *s, Camera3D camera, float sim_time);
void SurvivalDrawFirstPersonHands(const SurvivalState *s, const Player *player, Camera3D camera, float sim_time);
void SurvivalDrawHUD(const SurvivalState *s, int screen_w, int screen_h, bool touch_enabled);
#endif // HEADLESS_TEST

#endif // SURVIVAL_H
