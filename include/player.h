#ifndef TERMINAL_CITY_PLAYER_H
#define TERMINAL_CITY_PLAYER_H

#include <stdbool.h>

#define PLAYER_STAT_MAX 100

typedef struct player {
    int health;     // 健康：0..100，归零时死亡。
    int mood;       // 心情：0..100，归零时产生负面效果。
    int hunger;     // 饥饿：0..100，归零时每次行动损失健康。
    int fatigue;    // 疲劳：0..100，归零时昏迷。
    int money;      // 金钱，没有上限。
} player_t;

typedef struct player_delta {
    int health;
    int mood;
    int hunger;
    int fatigue;
    int money;
} player_delta_t;

void player_init(player_t *player);
void player_clamp(player_t *player);
void player_apply_delta(player_t *player, const player_delta_t *delta);
bool player_is_dead(const player_t *player);

#endif // TERMINAL_CITY_PLAYER_H
