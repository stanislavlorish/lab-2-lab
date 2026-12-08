#include "entity.h"
#include "constants.h"
#include "item_catalog.h"
#include "map.h"

#include <limits.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct SpawnPoint {
    int x;
    int y;
} SpawnPoint;

static int random_between(int min_value, int max_value)
{
    return min_value + rand() % (max_value - min_value + RANDOM_INCLUSIVE_OFFSET);
}

static int scale_for_floor(int base_value, int floor)
{
    long long growth_percent;
    long long scaled_value;

    if (base_value <= 0) {
        return 0;
    }
    if (floor < STEP_UNIT) {
        floor = STEP_UNIT;
    }
    growth_percent = (long long)RANDOM_CHANCE_MAX +
        (long long)(floor - STEP_UNIT) * ENTITY_FLOOR_GROWTH_PERCENT;
    scaled_value = (long long)base_value * growth_percent / RANDOM_CHANCE_MAX;
    if (scaled_value > INT_MAX) {
        return INT_MAX;
    }
    return scaled_value < ENTITY_DAMAGE_MINIMUM
        ? ENTITY_DAMAGE_MINIMUM
        : (int)scaled_value;
}

static void append_event(char *buffer, size_t buffer_size, const char *format, ...)
{
    size_t used;
    va_list arguments;

    if (buffer == NULL || buffer_size == 0U || format == NULL) {
        return;
    }
    used = strlen(buffer);
    if (used >= buffer_size - STRING_TERMINATOR_SIZE) {
        return;
    }
    va_start(arguments, format);
    (void)vsnprintf(buffer + used, buffer_size - used, format, arguments);
    va_end(arguments);
}

static int scaled_floor_reward(int floor)
{
    long long reward = (long long)MONSTER_REWARD_GOLD_BASE +
        (long long)(floor - STEP_UNIT) * MONSTER_REWARD_GOLD_PER_FLOOR;

    return reward > INT_MAX ? INT_MAX : (int)reward;
}

static size_t count_for_percent(size_t available, int percentage)
{
    size_t count = available * (size_t)percentage / RANDOM_CHANCE_MAX;

    if (available > 0U && count < ENTITY_MINIMUM_COUNT_PER_TYPE) {
        count = ENTITY_MINIMUM_COUNT_PER_TYPE;
    }
    return count > available ? available : count;
}

static bool point_is_available(const struct Map *map, int x, int y,
                               int spawn_x, int spawn_y)
{
    return map->cells[y][x] == TILE_FLOOR && !(x == spawn_x && y == spawn_y);
}

static void initialize_entity(Entity *entity, EntityType type, int floor,
                              int x, int y)
{
    memset(entity, 0, sizeof(*entity));
    entity->type = type;
    entity->x = x;
    entity->y = y;
    entity->is_alive = true;

    switch (type) {
        case ENT_TREE:
            entity->symbol = TILE_TREE;
            entity->max_hp = scale_for_floor(RESOURCE_BASE_HP, floor);
            entity->drop_item_id = ITEM_TREE;
            break;
        case ENT_ROCK:
            entity->symbol = TILE_ROCK;
            entity->max_hp = scale_for_floor(RESOURCE_BASE_HP, floor);
            entity->drop_item_id = ITEM_STONE;
            break;
        case ENT_HEAL:
            entity->symbol = TILE_HEAL;
            entity->max_hp = STEP_UNIT;
            break;
        case ENT_MONSTER:
            entity->symbol = TILE_MONSTER;
            entity->max_hp = scale_for_floor(MONSTER_BASE_HP, floor);
            entity->attack = scale_for_floor(MONSTER_BASE_ATTACK, floor);
            entity->defense = scale_for_floor(MONSTER_BASE_DEFENSE, floor);
            entity->drop_item_id = MONSTER_TROPHY_ITEM_ID;
            entity->reward_gold = scaled_floor_reward(floor);
            break;
        case ENT_NATURE_ENT:
            entity->symbol = TILE_NATURE_ENT;
            entity->max_hp = scale_for_floor(NATURE_ENT_BASE_HP, floor);
            entity->attack = scale_for_floor(NATURE_ENT_BASE_ATTACK, floor);
            entity->defense = scale_for_floor(NATURE_ENT_BASE_DEFENSE, floor);
            entity->drop_item_id = ITEM_FIBER;
            entity->reward_gold = scaled_floor_reward(floor);
            break;
        default:
            entity->is_alive = false;
            break;
    }
    entity->hp = entity->max_hp;
}

static void place_generated_entity(EntitySystem *system, SpawnPoint *points,
                                   size_t *available_count, EntityType type,
                                   int floor)
{
    size_t selected_index;
    SpawnPoint selected_point;

    if (system->count >= system->capacity || available_count == NULL ||
        *available_count == 0U) {
        return;
    }
    selected_index = (size_t)random_between(MAP_INDEX_MIN,
                                             (int)*available_count - RANDOM_INCLUSIVE_OFFSET);
    selected_point = points[selected_index];
    points[selected_index] = points[*available_count - RANDOM_INCLUSIVE_OFFSET];
    --(*available_count);

    initialize_entity(&system->items[system->count], type, floor,
                      selected_point.x, selected_point.y);
    ++system->count;
}

bool entity_system_generate(EntitySystem *system, const struct Map *map,
                            int floor, int spawn_x, int spawn_y,
                            bool double_healing_objects)
{
    SpawnPoint *points;
    size_t available_count = 0U;
    size_t point_index = 0U;
    size_t resource_count;
    size_t heal_count;
    size_t monster_count;
    size_t total_count;
    size_t capacity;
    int row;
    int column;
    bool next_resource_is_tree = true;

    if (system == NULL || map == NULL || map->cells == NULL ||
        floor < STEP_UNIT) {
        return false;
    }
    memset(system, 0, sizeof(*system));

    for (row = MAP_INDEX_MIN; row < map->height; ++row) {
        for (column = MAP_INDEX_MIN; column < map->width; ++column) {
            if (point_is_available(map, column, row, spawn_x, spawn_y)) {
                ++available_count;
            }
        }
    }
    if (available_count == 0U) {
        return true;
    }
    if (available_count > SIZE_MAX / sizeof(*points)) {
        return false;
    }
    points = malloc(available_count * sizeof(*points));
    if (points == NULL) {
        return false;
    }
    for (row = MAP_INDEX_MIN; row < map->height; ++row) {
        for (column = MAP_INDEX_MIN; column < map->width; ++column) {
            if (point_is_available(map, column, row, spawn_x, spawn_y)) {
                points[point_index].x = column;
                points[point_index].y = row;
                ++point_index;
            }
        }
    }

    resource_count = count_for_percent(available_count,
                                       ENTITY_RESOURCE_SPAWN_PERCENT);
    heal_count = count_for_percent(available_count, ENTITY_HEAL_SPAWN_PERCENT);
    monster_count = count_for_percent(available_count, ENTITY_MONSTER_SPAWN_PERCENT);
    if (double_healing_objects && heal_count <= available_count / 2U) {
        heal_count *= 2U;
    }

    if (resource_count > available_count) {
        resource_count = available_count;
    }
    if (heal_count > available_count - resource_count) {
        heal_count = available_count - resource_count;
    }
    if (monster_count > available_count - resource_count - heal_count) {
        monster_count = available_count - resource_count - heal_count;
    }
    total_count = resource_count + heal_count + monster_count;
    if (total_count > SIZE_MAX - NATURE_ENT_SPAWN_COUNT) {
        free(points);
        return false;
    }
    capacity = total_count + NATURE_ENT_SPAWN_COUNT;
    system->items = calloc(capacity, sizeof(*system->items));
    if (system->items == NULL) {
        free(points);
        memset(system, 0, sizeof(*system));
        return false;
    }
    system->capacity = capacity;
    system->resource_total = resource_count;

    for (point_index = 0U; point_index < resource_count; ++point_index) {
        EntityType type = next_resource_is_tree ? ENT_TREE : ENT_ROCK;
        place_generated_entity(system, points, &available_count, type, floor);
        next_resource_is_tree = !next_resource_is_tree;
    }
    for (point_index = 0U; point_index < heal_count; ++point_index) {
        place_generated_entity(system, points, &available_count, ENT_HEAL, floor);
    }
    for (point_index = 0U; point_index < monster_count; ++point_index) {
        place_generated_entity(system, points, &available_count, ENT_MONSTER, floor);
    }
    free(points);
    return true;
}

void entity_system_destroy(EntitySystem *system)
{
    void *address;

    if (system == NULL) {
        return;
    }
    if (system->items != NULL) {
        address = system->items;
        printf("Память массива сущностей по адресу %p освобождена.\n", address);
        free(system->items);
    }
    memset(system, 0, sizeof(*system));
}

int entity_system_find_at(const EntitySystem *system, int x, int y)
{
    size_t index;

    if (system == NULL || system->items == NULL) {
        return -1;
    }
    for (index = 0U; index < system->count; ++index) {
        if (system->items[index].is_alive && system->items[index].x == x &&
            system->items[index].y == y) {
            return (int)index;
        }
    }
    return -1;
}

bool entity_system_has_entity_at(const EntitySystem *system, int x, int y)
{
    return entity_system_find_at(system, x, y) >= MAP_INDEX_MIN;
}

const Entity *entity_system_get_at(const EntitySystem *system, int x, int y)
{
    int index = entity_system_find_at(system, x, y);

    return index < MAP_INDEX_MIN ? NULL : &system->items[index];
}

bool entity_system_is_prudent(const EntitySystem *system)
{
    if (system == NULL || system->resource_total == 0U) {
        return false;
    }
    return system->resources_harvested * RANDOM_CHANCE_MAX <
           system->resource_total * NATURE_PRUDENT_PERCENT;
}

static int calculate_damage(int attack, int defense)
{
    int damage = attack - defense / DAMAGE_DEFENSE_DIVISOR;
    return damage < ENTITY_DAMAGE_MINIMUM ? ENTITY_DAMAGE_MINIMUM : damage;
}

static const char *entity_name(EntityType type)
{
    switch (type) {
        case ENT_TREE:
            return "дерево";
        case ENT_ROCK:
            return "камень";
        case ENT_HEAL:
            return "целебный куст";
        case ENT_MONSTER:
            return "монстр";
        case ENT_NATURE_ENT:
            return "энт";
        default:
            return "неизвестная сущность";
    }
}

static void increase_nature_anger(EntitySystem *system)
{
    if (system->nature_anger < UINT_MAX) {
        ++system->nature_anger;
    }
}

static bool spawn_nature_ent(EntitySystem *system, const struct Map *map,
                             const Player *player, int floor)
{
    int attempt;
    int max_attempts = map->width * map->height;

    if (system->count >= system->capacity) {
        return false;
    }
    for (attempt = MAP_INDEX_MIN; attempt < max_attempts; ++attempt) {
        int x = random_between(MAP_BOUNDARY_THICKNESS,
                               map->width - MAP_BOUNDARY_THICKNESS - STEP_UNIT);
        int y = random_between(MAP_BOUNDARY_THICKNESS,
                               map->height - MAP_BOUNDARY_THICKNESS - STEP_UNIT);

        if (map->cells[y][x] == TILE_FLOOR &&
            !(player->x == x && player->y == y) &&
            !entity_system_has_entity_at(system, x, y)) {
            initialize_entity(&system->items[system->count], ENT_NATURE_ENT,
                              floor, x, y);
            ++system->count;
            return true;
        }
    }
    return false;
}

static void maybe_trigger_rebellion(EntitySystem *system, const struct Map *map,
                                   const Player *player, int floor,
                                   char *event_buffer, size_t event_buffer_size)
{
    size_t spawned = 0U;
    size_t index;

    if (system->rebellion_triggered || system->resource_total == 0U ||
        system->resources_harvested * RANDOM_CHANCE_MAX <=
        system->resource_total * NATURE_REBELLION_PERCENT) {
        return;
    }
    system->rebellion_triggered = true;
    for (index = 0U; index < NATURE_ENT_SPAWN_COUNT; ++index) {
        if (spawn_nature_ent(system, map, player, floor)) {
            ++spawned;
        }
    }
    append_event(event_buffer, event_buffer_size,
                 " Гнев природы пробудил %zu энтов на этаже!", spawned);
}

static bool collect_drop(Player *player, const Entity *entity,
                         char item_names[MAX_ITEMS][MAX_NAME_LEN],
                         char *event_buffer, size_t event_buffer_size)
{
    const char *item_name;

    if (entity->drop_item_id <= ITEM_EMPTY || entity->drop_item_id > ITEM_ID_MAX) {
        return false;
    }
    item_name = item_catalog_get_name(item_names, entity->drop_item_id);
    if (!player_add_item(player, entity->drop_item_id)) {
        append_event(event_buffer, event_buffer_size, " Рюкзак полон: %s пропал.",
                     item_name);
        return false;
    }
    append_event(event_buffer, event_buffer_size, " Получено: %s.", item_name);
    return true;
}

static EntityInteractionResult result_after_action(const Player *player)
{
    if (player->hp <= 0) {
        return ENTITY_INTERACTION_PLAYER_DEAD;
    }
    if (player->stamina <= 0) {
        return ENTITY_INTERACTION_EXHAUSTED;
    }
    return ENTITY_INTERACTION_DONE;
}

EntityInteractionResult entity_system_interact(
    EntitySystem *system, struct Map *map, Player *player, int target_x,
    int target_y, char item_names[MAX_ITEMS][MAX_NAME_LEN],
    char *event_buffer, size_t event_buffer_size)
{
    int entity_index;
    Entity *entity;

    if (system == NULL || map == NULL || player == NULL || item_names == NULL ||
        event_buffer == NULL || event_buffer_size == 0U) {
        return ENTITY_INTERACTION_INVALID;
    }
    entity_index = entity_system_find_at(system, target_x, target_y);
    if (entity_index < MAP_INDEX_MIN) {
        return ENTITY_INTERACTION_NONE;
    }
    entity = &system->items[entity_index];
    (void)player_spend_stamina(player, ENTITY_INTERACTION_STAMINA_COST);

    switch (entity->type) {
        case ENT_TREE:
        case ENT_ROCK: {
            int damage = player->attack < ENTITY_DAMAGE_MINIMUM
                ? ENTITY_DAMAGE_MINIMUM
                : player->attack;
            const char *name = entity_name(entity->type);

            entity->hp -= damage;
            (void)snprintf(event_buffer, event_buffer_size,
                           "Удар по %s: -%d прочности, осталось %d/%d.",
                           name, damage, entity->hp > 0 ? entity->hp : 0,
                           entity->max_hp);
            if (entity->hp <= 0) {
                EntityType harvested_type = entity->type;
                entity->is_alive = false;
                map->cells[target_y][target_x] = TILE_FLOOR;
                ++system->resources_harvested;
                if (harvested_type == ENT_TREE) {
                    increase_nature_anger(system);
                }
                append_event(event_buffer, event_buffer_size,
                             " Объект добыт.");
                (void)collect_drop(player, entity, item_names,
                                   event_buffer, event_buffer_size);
                maybe_trigger_rebellion(system, map, player, map->floor,
                                        event_buffer, event_buffer_size);
            }
            break;
        }
        case ENT_HEAL: {
            int old_hp = player->hp;
            int old_stamina = player->stamina;
            int hp_restored;
            int stamina_restored;

            player->x = target_x;
            player->y = target_y;
            player->hp += player->max_hp - player->hp < HEAL_HP_AMOUNT
                ? player->max_hp - player->hp
                : HEAL_HP_AMOUNT;
            player->stamina += player->max_stamina - player->stamina <
                               HEAL_STAMINA_AMOUNT
                ? player->max_stamina - player->stamina
                : HEAL_STAMINA_AMOUNT;
            hp_restored = player->hp - old_hp;
            stamina_restored = player->stamina - old_stamina;
            entity->is_alive = false;
            map->cells[target_y][target_x] = TILE_FLOOR;
            (void)snprintf(event_buffer, event_buffer_size,
                           "Собран целебный куст: +%d HP, +%d выносливости.",
                           hp_restored, stamina_restored);
            break;
        }
        case ENT_MONSTER:
        case ENT_NATURE_ENT: {
            int player_damage = calculate_damage(player->attack, entity->defense);

            entity->hp -= player_damage;
            (void)snprintf(event_buffer, event_buffer_size,
                           "Вы ударили %s на %d урона.",
                           entity_name(entity->type), player_damage);
            if (entity->hp <= 0) {
                int reward = entity->reward_gold;
                int trophy_id = entity->drop_item_id;
                entity->is_alive = false;
                map->cells[target_y][target_x] = TILE_FLOOR;
                player_add_gold(player, reward);
                ++system->monsters_killed;
                increase_nature_anger(system);
                append_event(event_buffer, event_buffer_size,
                             " Противник побеждён, награда %d золота.", reward);
                if (random_between(RANDOM_INCLUSIVE_OFFSET, RANDOM_CHANCE_MAX) <=
                    MONSTER_TROPHY_CHANCE_PERCENT) {
                    Entity trophy = *entity;
                    trophy.drop_item_id = trophy_id;
                    (void)collect_drop(player, &trophy, item_names,
                                       event_buffer, event_buffer_size);
                }
                maybe_trigger_rebellion(system, map, player, map->floor,
                                        event_buffer, event_buffer_size);
            } else {
                int retaliation = calculate_damage(entity->attack, player->defense);
                player->hp = player->hp <= retaliation
                    ? MAP_INDEX_MIN
                    : player->hp - retaliation;
                append_event(event_buffer, event_buffer_size,
                             " %s ответил: -%d HP игрока.",
                             entity_name(entity->type), retaliation);
            }
            break;
        }
        default:
            return ENTITY_INTERACTION_INVALID;
    }

    return result_after_action(player);
}
