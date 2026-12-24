#include "player.h"

#include <stddef.h>

static int clamp_int(int value, int low, int high) {
    if (value < low) {
        return low;
    }
    if (value > high) {
        return high;
    }
    return value;
}

void player_init(player_t *player) {
    if (player == NULL) {
        return;
    }
    player->health = PLAYER_STAT_MAX;
    player->mood = 80;
    player->hunger = 80;
    player->fatigue = 80;
    player->money = 100;
}

void player_clamp(player_t *player) {
    if (player == NULL) {
        return;
    }
    player->health = clamp_int(player->health, 0, PLAYER_STAT_MAX);
    player->mood = clamp_int(player->mood, 0, PLAYER_STAT_MAX);
    player->hunger = clamp_int(player->hunger, 0, PLAYER_STAT_MAX);
    player->fatigue = clamp_int(player->fatigue, 0, PLAYER_STAT_MAX);
    if (player->money < 0) {
        player->money = 0;
    }
}

void player_apply_delta(player_t *player, const player_delta_t *delta) {
    if (player == NULL || delta == NULL) {
        return;
    }
    player->health += delta->health;
    player->mood += delta->mood;
    player->hunger += delta->hunger;
    player->fatigue += delta->fatigue;
    player->money += delta->money;
    player_clamp(player);
}

bool player_is_dead(const player_t *player) {
    return player == NULL || player->health <= 0;
}
