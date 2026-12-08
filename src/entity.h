#ifndef FARMER_ENTITY_H
#define FARMER_ENTITY_H

#include "player.h"

#include <stdbool.h>
#include <stddef.h>

struct Map;

typedef enum EntityType {
    ENT_TREE = 0,
    ENT_ROCK,
    ENT_HEAL,
    ENT_MONSTER,
    ENT_NATURE_ENT
} EntityType;

typedef struct Entity {
    EntityType type;
    char symbol;
    int x;
    int y;
    int hp;
    int max_hp;
    int attack;
    int defense;
    int drop_item_id;
    int reward_gold;
    bool is_alive;
} Entity;

typedef struct EntitySystem {
    Entity *items;
    size_t count;
    size_t capacity;
    size_t resource_total;
    size_t resources_harvested;
    size_t monsters_killed;
    unsigned int nature_anger;
    bool rebellion_triggered;
} EntitySystem;

typedef enum EntityInteractionResult {
    ENTITY_INTERACTION_NONE = 0,
    ENTITY_INTERACTION_DONE,
    ENTITY_INTERACTION_EXHAUSTED,
    ENTITY_INTERACTION_PLAYER_DEAD,
    ENTITY_INTERACTION_INVALID
} EntityInteractionResult;

bool entity_system_generate(EntitySystem *system, const struct Map *map,
                            int floor, int spawn_x, int spawn_y,
                            bool double_healing_objects);
void entity_system_destroy(EntitySystem *system);
int entity_system_find_at(const EntitySystem *system, int x, int y);
bool entity_system_has_entity_at(const EntitySystem *system, int x, int y);
const Entity *entity_system_get_at(const EntitySystem *system, int x, int y);
bool entity_system_is_prudent(const EntitySystem *system);
EntityInteractionResult entity_system_interact(
    EntitySystem *system, struct Map *map, Player *player, int target_x,
    int target_y, char item_names[MAX_ITEMS][MAX_NAME_LEN],
    char *event_buffer, size_t event_buffer_size);

#endif
