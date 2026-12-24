#ifndef TERMINAL_CITY_GAME_H
#define TERMINAL_CITY_GAME_H

#include <stdbool.h>
#include <stddef.h>

#include "player.h"

#define GAME_MESSAGE_MAX 256
#define GAME_MESSAGE_LOG 4
#define GAME_STORY_MAX 1024

typedef enum location {
    LOCATION_HOME = 0,
    LOCATION_STREET,
    LOCATION_WORK,
    LOCATION_RESTAURANT,
    LOCATION_PARK,
    LOCATION_COUNT
} location_t;

typedef enum action_effect {
    EFFECT_NONE = 0,
    EFFECT_SLEEP
} effect_t;

typedef enum action_window {
    WINDOW_ANY = 0,
    WINDOW_SLEEP,
    WINDOW_WORK,
    WINDOW_OVERTIME
} window_t;

typedef struct action {
    const char *name;
    const char *hint;
    const char *story;  // 行动完成后显示在剧情栏中的叙事文本。
    int minutes;
    int health_delta;
    int mood_delta;
    int hunger_delta;
    int fatigue_delta;
    int cost;           // 行动花费，0 表示免费。
    int wage;           // 基础收入，会根据行动前的状态打折。
    int destination;    // 行动结束后的地点，-1 表示原地不动。
    window_t window;
    effect_t effect;
    int hunger_limit;   // 大于 0 时，饥饿值达到该值后行动不可用。
} action_t;

typedef struct game {
    player_t player;
    int day;
    int minute;         // 当天已经过去的分钟数，0..1439。
    location_t location;
    bool game_over;
    char messages[GAME_MESSAGE_LOG][GAME_MESSAGE_MAX];
    int message_count;
    char story[GAME_STORY_MAX];  // 最近一次行动对应的剧情文本。
} game_t;

void game_init(game_t *game);
const action_t *game_actions(const game_t *game, int *count);
const char *game_location_name(location_t location);

// 行动不可用时返回 false，并把原因写入 reason（可为 NULL）。
bool game_action_available(const game_t *game, const action_t *action,
                           char *reason, size_t reason_size);
void game_perform_action(game_t *game, const action_t *action);

#endif // TERMINAL_CITY_GAME_H
