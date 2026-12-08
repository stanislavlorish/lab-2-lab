#ifndef FARMER_DIARY_H
#define FARMER_DIARY_H

#include "player.h"

#include <stddef.h>

void diary_append(const Player *player, int day, int hour,
                  char item_names[MAX_ITEMS][MAX_NAME_LEN]);
void diary_append_expedition(const Player *player, int day, int hour, int floor,
                             size_t resources_harvested, size_t monsters_killed,
                             const char *outcome);

#endif
