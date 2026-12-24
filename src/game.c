#include "game.h"

#include "content.h"
#include "content_generated.h"

#include <stdio.h>
#include <string.h>

#define ARRAY_LEN(array) ((int)(sizeof(array) / sizeof((array)[0])))

static const action_t home_actions[] = {
    {
        .text_id = CONTENT_KEY_ACTION_HOME_SLEEP,
        .minutes = 0, // 由 EFFECT_SLEEP 动态计算。
        .destination = -1,
        .window = WINDOW_SLEEP,
        .effect = EFFECT_SLEEP,
    },
    {
        .text_id = CONTENT_KEY_ACTION_HOME_NAP,
        .minutes = 60,
        .mood_delta = 2,
        .hunger_delta = -3,
        .fatigue_delta = 15,
        .destination = -1,
    },
    {
        .text_id = CONTENT_KEY_ACTION_HOME_OUT,
        .minutes = 15,
        .hunger_delta = -1,
        .fatigue_delta = -2,
        .destination = LOCATION_STREET,
    },
};

static const action_t street_actions[] = {
    {
        .text_id = CONTENT_KEY_ACTION_STREET_TO_WORK,
        .minutes = 15,
        .hunger_delta = -1,
        .fatigue_delta = -2,
        .destination = LOCATION_WORK,
    },
    {
        .text_id = CONTENT_KEY_ACTION_STREET_TO_RESTAURANT,
        .minutes = 10,
        .hunger_delta = -1,
        .fatigue_delta = -1,
        .destination = LOCATION_RESTAURANT,
    },
    {
        .text_id = CONTENT_KEY_ACTION_STREET_TO_PARK,
        .minutes = 15,
        .hunger_delta = -1,
        .fatigue_delta = -2,
        .destination = LOCATION_PARK,
    },
    {
        .text_id = CONTENT_KEY_ACTION_STREET_TO_HOME,
        .minutes = 15,
        .hunger_delta = -1,
        .fatigue_delta = -2,
        .destination = LOCATION_HOME,
    },
    {
        .text_id = CONTENT_KEY_ACTION_STREET_CHAT,
        .minutes = 30,
        .mood_delta = 5,
        .hunger_delta = -1,
        .fatigue_delta = -2,
        .destination = -1,
    },
};

static const action_t work_actions[] = {
    {
        .text_id = CONTENT_KEY_ACTION_WORK_DAY_SHIFT,
        .minutes = 240,
        .mood_delta = -5,
        .hunger_delta = -20,
        .fatigue_delta = -30,
        .wage = 120,
        .destination = -1,
        .window = WINDOW_WORK,
    },
    {
        .text_id = CONTENT_KEY_ACTION_WORK_OVERTIME,
        .minutes = 180,
        .health_delta = -2,
        .mood_delta = -8,
        .hunger_delta = -15,
        .fatigue_delta = -35,
        .wage = 80,
        .destination = -1,
        .window = WINDOW_OVERTIME,
    },
    {
        .text_id = CONTENT_KEY_ACTION_WORK_BACK_TO_STREET,
        .minutes = 15,
        .hunger_delta = -1,
        .fatigue_delta = -2,
        .destination = LOCATION_STREET,
    },
};

static const action_t restaurant_actions[] = {
    {
        .text_id = CONTENT_KEY_ACTION_RESTAURANT_MEAL,
        .minutes = 30,
        .health_delta = 3,
        .mood_delta = 5,
        .hunger_delta = 55,
        .cost = 35,
        .destination = -1,
        .hunger_limit = PLAYER_STAT_MAX,
    },
    {
        .text_id = CONTENT_KEY_ACTION_RESTAURANT_SNACK,
        .minutes = 15,
        .mood_delta = 1,
        .hunger_delta = 25,
        .cost = 12,
        .destination = -1,
        .hunger_limit = PLAYER_STAT_MAX,
    },
    {
        .text_id = CONTENT_KEY_ACTION_RESTAURANT_BACK_TO_STREET,
        .minutes = 15,
        .hunger_delta = -1,
        .fatigue_delta = -2,
        .destination = LOCATION_STREET,
    },
};

static const action_t park_actions[] = {
    {
        .text_id = CONTENT_KEY_ACTION_PARK_STROLL,
        .minutes = 60,
        .health_delta = 2,
        .mood_delta = 12,
        .hunger_delta = -4,
        .fatigue_delta = -8,
        .destination = -1,
    },
    {
        .text_id = CONTENT_KEY_ACTION_PARK_REST,
        .minutes = 30,
        .mood_delta = 5,
        .hunger_delta = -2,
        .fatigue_delta = 12,
        .destination = -1,
    },
    {
        .text_id = CONTENT_KEY_ACTION_PARK_BACK_TO_STREET,
        .minutes = 15,
        .hunger_delta = -1,
        .fatigue_delta = -2,
        .destination = LOCATION_STREET,
    },
};

static void game_add_message(game_t *game, const char *text) {
    if (game->message_count == GAME_MESSAGE_LOG) {
        memmove(game->messages[0], game->messages[1],
                (size_t)(GAME_MESSAGE_LOG - 1) * GAME_MESSAGE_MAX);
        game->message_count--;
    }
    snprintf(game->messages[game->message_count], GAME_MESSAGE_MAX, "%s", text);
    game->message_count++;
}

static bool append_text(char *buffer, size_t buffer_size, size_t *used,
                        const char *text) {
    if (text == NULL) {
        return false;
    }
    size_t length = strlen(text);
    if (*used >= buffer_size || length >= buffer_size - *used) {
        return false;
    }
    memcpy(buffer + *used, text, length);
    *used += length;
    buffer[*used] = '\0';
    return true;
}

static bool append_change(char *buffer, size_t buffer_size, size_t *used,
                          const char *label_key, int delta) {
    char delta_text[16];
    snprintf(delta_text, sizeof(delta_text), "%+d", delta);
    const char *label = content_text(label_key);
    if (label == NULL) {
        return false;
    }

    char item[GAME_MESSAGE_MAX];
    if (!content_format(item, sizeof(item), CONTENT_KEY_MESSAGE_CHANGE_ITEM,
                        2, "label", label, "delta", delta_text)) {
        return false;
    }
    if (*used > 0) {
        const char *separator = content_text(CONTENT_KEY_LABEL_CHANGE_SEPARATOR);
        if (separator == NULL ||
            !append_text(buffer, buffer_size, used, separator)) {
            return false;
        }
    }
    return append_text(buffer, buffer_size, used, item);
}

static bool format_changes(char *out, size_t out_size,
                           const player_t *before, const player_t *after) {
    out[0] = '\0';
    size_t used = 0;

    const struct {
        const char *label_key;
        int delta;
    } stats[] = {
        {CONTENT_KEY_LABEL_HEALTH, after->health - before->health},
        {CONTENT_KEY_LABEL_MOOD, after->mood - before->mood},
        {CONTENT_KEY_LABEL_HUNGER, after->hunger - before->hunger},
        {CONTENT_KEY_LABEL_FATIGUE, after->fatigue - before->fatigue},
    };

    for (size_t i = 0; i < sizeof(stats) / sizeof(stats[0]); i++) {
        if (stats[i].delta != 0 &&
            !append_change(out, out_size, &used, stats[i].label_key, stats[i].delta)) {
            out[0] = '\0';
            return false;
        }
    }

    int money_delta = after->money - before->money;
    if (money_delta != 0 &&
        !append_change(out, out_size, &used, CONTENT_KEY_LABEL_MONEY, money_delta)) {
        out[0] = '\0';
        return false;
    }
    return true;
}

static void game_announce_action(game_t *game, const action_t *action,
                                 const player_t *before, int minutes) {
    char head[GAME_MESSAGE_MAX];
    head[0] = '\0';
    bool head_ok = false;

    if (action->effect == EFFECT_SLEEP) {
        int hours = minutes / 60;
        int minute_part = minutes % 60;
        char hours_text[16];
        char minutes_text[16];
        snprintf(hours_text, sizeof(hours_text), "%d", hours);
        snprintf(minutes_text, sizeof(minutes_text), "%d", minute_part);
        if (hours > 0 && minute_part > 0) {
            head_ok = content_format(head, sizeof(head),
                                     CONTENT_KEY_MESSAGE_SLEEP_HEAD_HOURS_MINUTES,
                                     2, "hours", hours_text, "minutes", minutes_text);
        } else if (hours > 0) {
            head_ok = content_format(head, sizeof(head),
                                     CONTENT_KEY_MESSAGE_SLEEP_HEAD_HOURS,
                                     1, "hours", hours_text);
        } else {
            head_ok = content_format(head, sizeof(head),
                                     CONTENT_KEY_MESSAGE_SLEEP_HEAD_MINUTES,
                                     1, "minutes", minutes_text);
        }
    } else if (action->destination >= 0) {
        head_ok = content_format(head, sizeof(head),
                                 CONTENT_KEY_MESSAGE_ARRIVE_HEAD, 1,
                                 "location",
                                 game_location_name((location_t)action->destination));
    } else {
        const content_action_text_t *text = content_action(action->text_id);
        const char *action_name = text != NULL ? text->short_name : action->text_id;
        head_ok = content_format(head, sizeof(head),
                                 CONTENT_KEY_MESSAGE_COMPLETE_HEAD, 1,
                                 "action", action_name != NULL ? action_name : "");
    }
    if (!head_ok) {
        snprintf(head, sizeof(head), "%s",
                 action->text_id != NULL ? action->text_id : "");
    }

    char changes[GAME_MESSAGE_MAX];
    bool changes_ok = format_changes(changes, sizeof(changes), before, &game->player);

    char message[GAME_MESSAGE_MAX];
    bool message_ok;
    if (changes_ok && changes[0] != '\0') {
        message_ok = content_format(message, sizeof(message),
                                    CONTENT_KEY_MESSAGE_RESULT_WITH_CHANGES, 2,
                                    "head", head, "changes", changes);
    } else {
        message_ok = content_format(message, sizeof(message),
                                    CONTENT_KEY_MESSAGE_RESULT_WITHOUT_CHANGES, 1,
                                    "head", head);
    }
    if (!message_ok) {
        snprintf(message, sizeof(message), "%s", head);
    }
    game_add_message(game, message);
}

static const char *location_content_id(location_t location) {
    switch (location) {
    case LOCATION_HOME:
        return CONTENT_KEY_LOCATION_HOME;
    case LOCATION_STREET:
        return CONTENT_KEY_LOCATION_STREET;
    case LOCATION_WORK:
        return CONTENT_KEY_LOCATION_WORK;
    case LOCATION_RESTAURANT:
        return CONTENT_KEY_LOCATION_RESTAURANT;
    case LOCATION_PARK:
        return CONTENT_KEY_LOCATION_PARK;
    default:
        return NULL;
    }
}

const char *game_location_name(location_t location) {
    const char *id = location_content_id(location);
    const char *name = id != NULL ? content_location_name(id) : NULL;
    if (name != NULL) {
        return name;
    }
    const char *fallback = content_text(CONTENT_KEY_LABEL_UNKNOWN_LOCATION);
    return fallback != NULL ? fallback : "";
}

static void format_clock(char *buffer, size_t buffer_size, int minute) {
    snprintf(buffer, buffer_size, "%02d:%02d",
             (minute / 60) % 24, minute % 60);
}

void game_init(game_t *game) {
    if (game == NULL) {
        return;
    }
    memset(game, 0, sizeof(*game));
    player_init(&game->player);
    game->day = 1;
    game->minute = 8 * 60;
    game->location = LOCATION_HOME;
    game->game_over = false;

    char day_text[16];
    char time_text[16];
    char message[GAME_MESSAGE_MAX];
    snprintf(day_text, sizeof(day_text), "%d", game->day);
    format_clock(time_text, sizeof(time_text), game->minute);
    if (!content_format(message, sizeof(message), CONTENT_KEY_MESSAGE_GAME_START, 2,
                        "day", day_text, "time", time_text)) {
        message[0] = '\0';
    }
    game_add_message(game, message);

    const char *story = content_text(CONTENT_KEY_STORY_INITIAL);
    snprintf(game->story, sizeof(game->story), "%s", story != NULL ? story : "");
}

const action_t *game_actions(const game_t *game, int *count) {
    const action_t *actions = NULL;
    int n = 0;
    if (game == NULL) {
        if (count != NULL) {
            *count = 0;
        }
        return NULL;
    }
    switch (game->location) {
    case LOCATION_HOME:
        actions = home_actions;
        n = ARRAY_LEN(home_actions);
        break;
    case LOCATION_STREET:
        actions = street_actions;
        n = ARRAY_LEN(street_actions);
        break;
    case LOCATION_WORK:
        actions = work_actions;
        n = ARRAY_LEN(work_actions);
        break;
    case LOCATION_RESTAURANT:
        actions = restaurant_actions;
        n = ARRAY_LEN(restaurant_actions);
        break;
    case LOCATION_PARK:
        actions = park_actions;
        n = ARRAY_LEN(park_actions);
        break;
    default:
        break;
    }
    if (count != NULL) {
        *count = n;
    }
    return actions;
}

static bool window_allows(window_t window, int minute) {
    switch (window) {
    case WINDOW_ANY:
        return true;
    case WINDOW_SLEEP:
        return minute >= 20 * 60 || minute < 7 * 60;
    case WINDOW_WORK:
        return minute >= 8 * 60 && minute <= 14 * 60;
    case WINDOW_OVERTIME:
        return minute >= 18 * 60 && minute <= 20 * 60;
    }
    return false;
}

static const char *window_reason(window_t window) {
    switch (window) {
    case WINDOW_SLEEP:
        return content_text(CONTENT_KEY_REASON_SLEEP_WINDOW);
    case WINDOW_WORK:
        return content_text(CONTENT_KEY_REASON_WORK_WINDOW);
    case WINDOW_OVERTIME:
        return content_text(CONTENT_KEY_REASON_OVERTIME_WINDOW);
    case WINDOW_ANY:
    default:
        return NULL;
    }
}

static void set_reason(char *reason, size_t reason_size, const char *text) {
    if (reason != NULL && reason_size > 0) {
        snprintf(reason, reason_size, "%s", text != NULL ? text : "");
    }
}

bool game_action_available(const game_t *game, const action_t *action,
                           char *reason, size_t reason_size) {
    if (reason != NULL && reason_size > 0) {
        reason[0] = '\0';
    }
    if (game == NULL || action == NULL) {
        return false;
    }
    if (game->game_over) {
        set_reason(reason, reason_size, content_text(CONTENT_KEY_REASON_ALREADY_DOWN));
        return false;
    }
    if (!window_allows(action->window, game->minute)) {
        set_reason(reason, reason_size, window_reason(action->window));
        return false;
    }
    if (action->cost > game->player.money) {
        if (reason != NULL && reason_size > 0) {
            char cost_text[16];
            snprintf(cost_text, sizeof(cost_text), "%d", action->cost);
            if (!content_format(reason, reason_size, CONTENT_KEY_REASON_NOT_ENOUGH_MONEY,
                                1, "cost", cost_text)) {
                reason[0] = '\0';
            }
        }
        return false;
    }
    if (action->hunger_limit > 0 && game->player.hunger >= action->hunger_limit) {
        set_reason(reason, reason_size, content_text(CONTENT_KEY_REASON_NOT_HUNGRY));
        return false;
    }
    return true;
}

static void game_advance_time(game_t *game, int minutes) {
    if (minutes <= 0) {
        return;
    }
    int total = game->minute + minutes;
    game->day += total / (24 * 60);
    game->minute = total % (24 * 60);
}

// 距离下一个 07:00 还有多少分钟。调用前已由 WINDOW_SLEEP 保证不是 07:00 整。
static int sleep_minutes(const game_t *game) {
    const int wake = 7 * 60;
    if (game->minute < wake) {
        return wake - game->minute;
    }
    return 24 * 60 - game->minute + wake;
}

static void game_finish_or_die(game_t *game) {
    if (game->player.hunger <= 0) {
        game->player.health -= 5;
        player_clamp(&game->player);
        const char *message = content_text(CONTENT_KEY_MESSAGE_HUNGER_DAMAGE);
        if (message != NULL) {
            game_add_message(game, message);
        }
    }
    if (player_is_dead(&game->player)) {
        game->game_over = true;
        const char *message = content_text(CONTENT_KEY_MESSAGE_DEATH);
        if (message != NULL) {
            game_add_message(game, message);
        }
    }
}

static void game_faint(game_t *game) {
    game_advance_time(game, 6 * 60);
    game->location = LOCATION_HOME;
    game->player.health -= 10;
    game->player.mood -= 10;
    game->player.hunger -= 10;
    game->player.fatigue = 30;
    player_clamp(&game->player);
    const char *story = content_text(CONTENT_KEY_STORY_FAINT);
    snprintf(game->story, sizeof(game->story), "%s", story != NULL ? story : "");

    char day_text[16];
    char time_text[16];
    char message[GAME_MESSAGE_MAX];
    snprintf(day_text, sizeof(day_text), "%d", game->day);
    format_clock(time_text, sizeof(time_text), game->minute);
    if (!content_format(message, sizeof(message), CONTENT_KEY_MESSAGE_FAINT, 2,
                        "day", day_text, "time", time_text)) {
        message[0] = '\0';
    }
    game_add_message(game, message);
    game_finish_or_die(game);
}

void game_perform_action(game_t *game, const action_t *action) {
    if (game == NULL || action == NULL || game->game_over) {
        return;
    }
    char reason[160];
    if (!game_action_available(game, action, reason, sizeof(reason))) {
        return;
    }
    if (game->player.fatigue <= 0) {
        game_faint(game);
        return;
    }

    player_t before = game->player;

    int minutes = action->minutes;
    if (action->effect == EFFECT_SLEEP) {
        minutes = sleep_minutes(game);
    }

    int percent = 100;
    if (action->wage > 0) {
        if (game->player.fatigue < 30) {
            percent /= 2;
        }
        if (game->player.mood == 0) {
            percent /= 2;
        }
    }
    int wage = action->wage * percent / 100;

    int mood_before = game->player.mood;
    int mood_gain = 0;

    if (action->effect == EFFECT_SLEEP) {
        // 每睡 1 小时：疲劳 +15，饥饿 -4；睡足 6 小时额外恢复健康与心情。
        game->player.fatigue += minutes * 15 / 60;
        game->player.hunger -= minutes * 4 / 60;
        if (minutes >= 6 * 60) {
            game->player.health += 5;
            mood_gain = 5;
        }
    } else {
        game->player.health += action->health_delta;
        game->player.hunger += action->hunger_delta;
        game->player.fatigue += action->fatigue_delta;
        mood_gain = action->mood_delta;
    }

    bool mood_halved = mood_before == 0 && mood_gain > 0;
    if (mood_halved) {
        mood_gain = (mood_gain + 1) / 2;
    }
    game->player.mood += mood_gain;

    game->player.money += wage - action->cost;
    game_advance_time(game, minutes);
    if (action->destination >= 0) {
        game->location = (location_t)action->destination;
    }
    player_clamp(&game->player);

    if (percent < 100) {
        char percent_text[16];
        char note[GAME_MESSAGE_MAX];
        snprintf(percent_text, sizeof(percent_text), "%d", percent);
        if (content_format(note, sizeof(note), CONTENT_KEY_MESSAGE_WAGE_REDUCED, 1,
                           "percent", percent_text)) {
            game_add_message(game, note);
        }
    }
    if (mood_halved) {
        const char *message = content_text(CONTENT_KEY_MESSAGE_MOOD_HALVED);
        if (message != NULL) {
            game_add_message(game, message);
        }
    }
    game_announce_action(game, action, &before, minutes);
    const content_action_text_t *action_text = content_action(action->text_id);
    if (action_text != NULL) {
        snprintf(game->story, sizeof(game->story), "%s", action_text->story);
    }
    game_finish_or_die(game);
}
