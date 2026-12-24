#include <stdio.h>
#include <string.h>

#include "content.h"
#include "content_generated.h"
#include "game.h"

static int failures = 0;

#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__,          \
                    #condition);                                             \
            failures++;                                                      \
        }                                                                    \
    } while (0)

static const action_t *find_action(const game_t *game, const char *text_id) {
    int count = 0;
    const action_t *actions = game_actions(game, &count);
    for (int i = 0; i < count; i++) {
        if (strcmp(actions[i].text_id, text_id) == 0) {
            return &actions[i];
        }
    }
    return NULL;
}

static const content_action_text_t *action_text(const action_t *action) {
    return action != NULL ? content_action(action->text_id) : NULL;
}

static const char *last_message(const game_t *game) {
    if (game->message_count == 0) {
        return "";
    }
    return game->messages[game->message_count - 1];
}

static void test_initial_state(void) {
    game_t game;
    game_init(&game);

    CHECK(game.day == 1);
    CHECK(game.minute == 8 * 60);
    CHECK(game.location == LOCATION_HOME);
    CHECK(game.player.health == 100);
    CHECK(game.player.mood == 80);
    CHECK(game.player.hunger == 80);
    CHECK(game.player.fatigue == 80);
    CHECK(game.player.money == 100);
    CHECK(!game.game_over);
    CHECK(game.message_count > 0);
    const char *initial_story = content_text(CONTENT_KEY_STORY_INITIAL);
    CHECK(initial_story != NULL);
    if (initial_story != NULL) {
        CHECK(strcmp(game.story, initial_story) == 0);
    }

    int count = 0;
    CHECK(game_actions(&game, &count) != NULL);
    CHECK(count == 3);
    const char *park_name = content_location_name(CONTENT_KEY_LOCATION_PARK);
    CHECK(park_name != NULL);
    if (park_name != NULL) {
        CHECK(strcmp(game_location_name(LOCATION_PARK), park_name) == 0);
    }
}

static void test_locations_have_actions(void) {
    game_t game;
    game_init(&game);

    const struct {
        location_t location;
        int expected;
        const char *content_id;
    } cases[] = {
        {LOCATION_HOME, 3, CONTENT_KEY_LOCATION_HOME},
        {LOCATION_STREET, 5, CONTENT_KEY_LOCATION_STREET},
        {LOCATION_WORK, 3, CONTENT_KEY_LOCATION_WORK},
        {LOCATION_RESTAURANT, 3, CONTENT_KEY_LOCATION_RESTAURANT},
        {LOCATION_PARK, 3, CONTENT_KEY_LOCATION_PARK},
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        game.location = cases[i].location;
        int count = 0;
        const action_t *actions = game_actions(&game, &count);
        CHECK(actions != NULL);
        CHECK(count == cases[i].expected);
        const char *expected_name = content_location_name(cases[i].content_id);
        CHECK(expected_name != NULL);
        if (expected_name != NULL) {
            CHECK(strcmp(game_location_name(cases[i].location), expected_name) == 0);
        }
        for (int j = 0; j < count; j++) {
            const content_action_text_t *text = action_text(&actions[j]);
            CHECK(text != NULL);
            if (text != NULL) {
                CHECK(text->name != NULL && text->name[0] != '\0');
                CHECK(text->short_name != NULL && text->short_name[0] != '\0');
                CHECK(text->hint != NULL && text->hint[0] != '\0');
                CHECK(text->story != NULL && text->story[0] != '\0');
            }
        }
    }

    const char *unknown = content_text(CONTENT_KEY_LABEL_UNKNOWN_LOCATION);
    CHECK(unknown != NULL);
    if (unknown != NULL) {
        CHECK(strcmp(game_location_name((location_t)LOCATION_COUNT), unknown) == 0);
    }
}

static void test_day_flow(void) {
    game_t game;
    game_init(&game);

    const action_t *nap = find_action(&game, CONTENT_KEY_ACTION_HOME_NAP);
    CHECK(nap != NULL);
    if (nap == NULL) {
        return;
    }
    game_perform_action(&game, nap);
    const content_action_text_t *nap_text = action_text(nap);
    CHECK(nap_text != NULL);
    if (nap_text != NULL) {
        CHECK(strcmp(game.story, nap_text->story) == 0);
    }
    CHECK(game.minute == 9 * 60);
    CHECK(game.player.health == 100);
    CHECK(game.player.mood == 82);
    CHECK(game.player.hunger == 77);
    CHECK(game.player.fatigue == 95);
    CHECK(game.player.money == 100);

    const action_t *out = find_action(&game, CONTENT_KEY_ACTION_HOME_OUT);
    CHECK(out != NULL);
    if (out == NULL) {
        return;
    }
    game_perform_action(&game, out);
    CHECK(game.location == LOCATION_STREET);
    CHECK(game.minute == 9 * 60 + 15);
    CHECK(game.player.mood == 82);
    CHECK(game.player.hunger == 76);
    CHECK(game.player.fatigue == 93);

    const action_t *to_work = find_action(&game, CONTENT_KEY_ACTION_STREET_TO_WORK);
    CHECK(to_work != NULL);
    if (to_work == NULL) {
        return;
    }
    game_perform_action(&game, to_work);
    CHECK(game.location == LOCATION_WORK);
    CHECK(game.minute == 9 * 60 + 30);
    CHECK(game.player.hunger == 75);
    CHECK(game.player.fatigue == 91);

    const action_t *work = find_action(&game, CONTENT_KEY_ACTION_WORK_DAY_SHIFT);
    CHECK(work != NULL);
    if (work == NULL) {
        return;
    }
    char reason[128] = "";
    CHECK(game_action_available(&game, work, reason, sizeof(reason)));
    game_perform_action(&game, work);
    const content_action_text_t *work_text = action_text(work);
    CHECK(work_text != NULL);
    if (work_text != NULL) {
        CHECK(strcmp(game.story, work_text->story) == 0);
    }
    CHECK(game.minute == 13 * 60 + 30);
    CHECK(game.player.health == 100);
    CHECK(game.player.mood == 77);
    CHECK(game.player.hunger == 55);
    CHECK(game.player.fatigue == 61);
    CHECK(game.player.money == 220);
    if (work_text != NULL) {
        CHECK(strstr(last_message(&game), work_text->short_name) != NULL);
    }
}

static void test_work_windows(void) {
    game_t game;
    game_init(&game);
    game.location = LOCATION_WORK;

    const action_t *work = find_action(&game, CONTENT_KEY_ACTION_WORK_DAY_SHIFT);
    const action_t *overtime = find_action(&game, CONTENT_KEY_ACTION_WORK_OVERTIME);
    CHECK(work != NULL);
    CHECK(overtime != NULL);
    if (work == NULL || overtime == NULL) {
        return;
    }

    char reason[128] = "";
    game.minute = 14 * 60 + 1;
    CHECK(!game_action_available(&game, work, reason, sizeof(reason)));
    const char *work_reason = content_text(CONTENT_KEY_REASON_WORK_WINDOW);
    CHECK(work_reason != NULL);
    if (work_reason != NULL) {
        CHECK(strcmp(reason, work_reason) == 0);
    }
    char story_before[GAME_STORY_MAX];
    snprintf(story_before, sizeof(story_before), "%s", game.story);
    game_perform_action(&game, work); // 不可用时调用应当无副作用。
    CHECK(game.minute == 14 * 60 + 1);
    CHECK(game.player.money == 100);
    CHECK(game.player.fatigue == 80);
    CHECK(strcmp(game.story, story_before) == 0);
    game.minute = 14 * 60;
    CHECK(game_action_available(&game, work, reason, sizeof(reason)));
    game.minute = 8 * 60;
    CHECK(game_action_available(&game, work, reason, sizeof(reason)));
    game.minute = 7 * 60 + 59;
    CHECK(!game_action_available(&game, work, reason, sizeof(reason)));

    game.minute = 18 * 60;
    CHECK(game_action_available(&game, overtime, reason, sizeof(reason)));
    game.minute = 20 * 60;
    CHECK(game_action_available(&game, overtime, reason, sizeof(reason)));
    game.minute = 20 * 60 + 1;
    CHECK(!game_action_available(&game, overtime, reason, sizeof(reason)));
    const char *overtime_reason = content_text(CONTENT_KEY_REASON_OVERTIME_WINDOW);
    CHECK(overtime_reason != NULL);
    if (overtime_reason != NULL) {
        CHECK(strcmp(reason, overtime_reason) == 0);
    }
    game.minute = 17 * 60 + 59;
    CHECK(!game_action_available(&game, overtime, reason, sizeof(reason)));
}

static void test_food(void) {
    game_t game;
    game_init(&game);
    game.location = LOCATION_RESTAURANT;
    game.minute = 12 * 60;
    game.player.hunger = 40;

    const action_t *meal = find_action(&game, CONTENT_KEY_ACTION_RESTAURANT_MEAL);
    const action_t *snack = find_action(&game, CONTENT_KEY_ACTION_RESTAURANT_SNACK);
    CHECK(meal != NULL);
    CHECK(snack != NULL);
    if (meal == NULL || snack == NULL) {
        return;
    }

    char reason[128] = "";
    CHECK(game_action_available(&game, meal, reason, sizeof(reason)));
    game_perform_action(&game, meal);
    CHECK(game.player.money == 65);
    CHECK(game.player.hunger == 95);
    CHECK(game.player.mood == 85);
    CHECK(game.player.health == 100);
    CHECK(game.minute == 12 * 60 + 30);

    game.player.hunger = 100;
    CHECK(!game_action_available(&game, meal, reason, sizeof(reason)));
    const char *not_hungry = content_text(CONTENT_KEY_REASON_NOT_HUNGRY);
    CHECK(not_hungry != NULL);
    if (not_hungry != NULL) {
        CHECK(strcmp(reason, not_hungry) == 0);
    }

    game.player.money = 5;
    game.player.hunger = 10;
    CHECK(!game_action_available(&game, meal, reason, sizeof(reason)));
    char cost_text[16];
    char expected_reason[GAME_MESSAGE_MAX];
    snprintf(cost_text, sizeof(cost_text), "%d", meal->cost);
    CHECK(content_format(expected_reason, sizeof(expected_reason),
                         CONTENT_KEY_REASON_NOT_ENOUGH_MONEY, 1,
                         "cost", cost_text));
    CHECK(strcmp(reason, expected_reason) == 0);
    CHECK(!game_action_available(&game, snack, reason, sizeof(reason)));
}

static void test_faint(void) {
    game_t game;
    game_init(&game);
    game.location = LOCATION_WORK;
    game.minute = 10 * 60;
    game.player.health = 80;
    game.player.mood = 50;
    game.player.hunger = 60;
    game.player.fatigue = 0;

    const action_t *work = find_action(&game, CONTENT_KEY_ACTION_WORK_DAY_SHIFT);
    CHECK(work != NULL);
    if (work == NULL) {
        return;
    }
    int money = game.player.money;
    game_perform_action(&game, work);

    CHECK(game.location == LOCATION_HOME);
    CHECK(game.day == 1);
    CHECK(game.minute == 16 * 60);
    CHECK(game.player.health == 70);
    CHECK(game.player.mood == 40);
    CHECK(game.player.hunger == 50);
    CHECK(game.player.fatigue == 30);
    CHECK(game.player.money == money);
    CHECK(!game.game_over);
    const char *faint_story = content_text(CONTENT_KEY_STORY_FAINT);
    CHECK(faint_story != NULL);
    if (faint_story != NULL) {
        CHECK(strcmp(game.story, faint_story) == 0);
    }
    char day_text[16];
    char time_text[16];
    char expected_message[GAME_MESSAGE_MAX];
    snprintf(day_text, sizeof(day_text), "%d", game.day);
    snprintf(time_text, sizeof(time_text), "%02d:%02d",
             game.minute / 60, game.minute % 60);
    CHECK(content_format(expected_message, sizeof(expected_message),
                         CONTENT_KEY_MESSAGE_FAINT, 2,
                         "day", day_text, "time", time_text));
    CHECK(strcmp(last_message(&game), expected_message) == 0);
}

static void test_hunger_and_death(void) {
    game_t game;
    game_init(&game);
    game.player.hunger = 0;

    const action_t *nap = find_action(&game, CONTENT_KEY_ACTION_HOME_NAP);
    CHECK(nap != NULL);
    if (nap == NULL) {
        return;
    }
    game_perform_action(&game, nap);
    CHECK(game.player.health == 95);
    CHECK(game.player.hunger == 0);
    CHECK(!game.game_over);

    game.player.health = 3;
    game.player.hunger = 0;
    game_perform_action(&game, nap);
    CHECK(game.player.health == 0);
    CHECK(game.game_over);
    const char *death_message = content_text(CONTENT_KEY_MESSAGE_DEATH);
    CHECK(death_message != NULL);
    if (death_message != NULL) {
        CHECK(strcmp(last_message(&game), death_message) == 0);
    }
}

static void test_mood_penalties(void) {
    game_t game;
    game_init(&game);
    game.location = LOCATION_PARK;
    game.minute = 9 * 60;
    game.player.health = 50;
    game.player.mood = 0;
    game.player.hunger = 50;
    game.player.fatigue = 80;

    const action_t *stroll = find_action(&game, CONTENT_KEY_ACTION_PARK_STROLL);
    CHECK(stroll != NULL);
    if (stroll == NULL) {
        return;
    }
    game_perform_action(&game, stroll);
    CHECK(game.player.health == 52);
    CHECK(game.player.mood == 6);
    CHECK(game.player.hunger == 46);
    CHECK(game.player.fatigue == 72);

    game_t work_game;
    game_init(&work_game);
    work_game.location = LOCATION_WORK;
    work_game.minute = 9 * 60;
    work_game.player.mood = 0;
    work_game.player.fatigue = 80;

    const action_t *work = find_action(&work_game, CONTENT_KEY_ACTION_WORK_DAY_SHIFT);
    CHECK(work != NULL);
    if (work == NULL) {
        return;
    }
    game_perform_action(&work_game, work);
    CHECK(work_game.player.money == 160); // 收入减半。
    CHECK(work_game.player.mood == 0);
    CHECK(work_game.player.hunger == 60);
    CHECK(work_game.player.fatigue == 50);
}

static void test_overtime(void) {
    game_t game;
    game_init(&game);
    game.location = LOCATION_WORK;
    game.minute = 18 * 60;
    game.player.health = 80;

    const action_t *overtime = find_action(&game, CONTENT_KEY_ACTION_WORK_OVERTIME);
    CHECK(overtime != NULL);
    if (overtime == NULL) {
        return;
    }
    char reason[128] = "";
    CHECK(game_action_available(&game, overtime, reason, sizeof(reason)));
    game_perform_action(&game, overtime);
    CHECK(game.minute == 21 * 60);
    CHECK(game.player.health == 78);
    CHECK(game.player.mood == 72);
    CHECK(game.player.hunger == 65);
    CHECK(game.player.fatigue == 45);
    CHECK(game.player.money == 180);
}

static void test_low_fatigue_wage(void) {
    game_t game;
    game_init(&game);
    game.location = LOCATION_WORK;
    game.minute = 9 * 60;
    game.player.mood = 80;
    game.player.fatigue = 20;

    const action_t *work = find_action(&game, CONTENT_KEY_ACTION_WORK_DAY_SHIFT);
    CHECK(work != NULL);
    if (work == NULL) {
        return;
    }
    game_perform_action(&game, work);
    CHECK(game.player.money == 160); // 120 * 50%.
    CHECK(game.player.mood == 75);
    CHECK(game.player.hunger == 60);
    CHECK(game.player.fatigue == 0);

    game_t both;
    game_init(&both);
    both.location = LOCATION_WORK;
    both.minute = 9 * 60;
    both.player.mood = 0;
    both.player.fatigue = 20;

    const action_t *work2 = find_action(&both, CONTENT_KEY_ACTION_WORK_DAY_SHIFT);
    CHECK(work2 != NULL);
    if (work2 == NULL) {
        return;
    }
    game_perform_action(&both, work2);
    CHECK(both.player.money == 130); // 120 * 25%.
}

static void test_sleep(void) {
    game_t game;
    game_init(&game);
    game.day = 1;
    game.minute = 23 * 60;
    game.player.health = 80;
    game.player.mood = 50;
    game.player.hunger = 50;
    game.player.fatigue = 20;

    const action_t *sleep = find_action(&game, CONTENT_KEY_ACTION_HOME_SLEEP);
    CHECK(sleep != NULL);
    if (sleep == NULL) {
        return;
    }
    char reason[128] = "";
    CHECK(game_action_available(&game, sleep, reason, sizeof(reason)));
    game_perform_action(&game, sleep);
    CHECK(game.day == 2);
    CHECK(game.minute == 7 * 60);
    CHECK(game.player.health == 85);
    CHECK(game.player.mood == 55);
    CHECK(game.player.hunger == 18);
    CHECK(game.player.fatigue == 100);
    const content_action_text_t *sleep_text = action_text(sleep);
    CHECK(sleep_text != NULL);
    if (sleep_text != NULL) {
        CHECK(strcmp(game.story, sleep_text->story) == 0);
    }

    game_t short_sleep;
    game_init(&short_sleep);
    short_sleep.minute = 3 * 60;
    short_sleep.player.health = 80;
    short_sleep.player.mood = 50;
    short_sleep.player.hunger = 50;
    short_sleep.player.fatigue = 20;

    const action_t *sleep2 = find_action(&short_sleep, CONTENT_KEY_ACTION_HOME_SLEEP);
    CHECK(sleep2 != NULL);
    if (sleep2 == NULL) {
        return;
    }
    game_perform_action(&short_sleep, sleep2);
    CHECK(short_sleep.day == 1);
    CHECK(short_sleep.minute == 7 * 60);
    CHECK(short_sleep.player.health == 80);
    CHECK(short_sleep.player.mood == 50);
    CHECK(short_sleep.player.hunger == 34);
    CHECK(short_sleep.player.fatigue == 80);

    game.minute = 7 * 60;
    CHECK(!game_action_available(&game, sleep, reason, sizeof(reason)));
    const char *sleep_reason = content_text(CONTENT_KEY_REASON_SLEEP_WINDOW);
    CHECK(sleep_reason != NULL);
    if (sleep_reason != NULL) {
        CHECK(strcmp(reason, sleep_reason) == 0);
    }
    game.minute = 20 * 60;
    CHECK(game_action_available(&game, sleep, reason, sizeof(reason)));
    game.minute = 6 * 60 + 59;
    CHECK(game_action_available(&game, sleep, reason, sizeof(reason)));
}

static void test_faint_crosses_midnight(void) {
    game_t game;
    game_init(&game);
    game.minute = 22 * 60;
    game.player.health = 80;
    game.player.mood = 50;
    game.player.hunger = 5;
    game.player.fatigue = 0;

    const action_t *out = find_action(&game, CONTENT_KEY_ACTION_HOME_OUT);
    CHECK(out != NULL);
    if (out == NULL) {
        return;
    }
    int money = game.player.money;
    game_perform_action(&game, out);

    CHECK(game.location == LOCATION_HOME);
    CHECK(game.day == 2);
    CHECK(game.minute == 4 * 60);
    CHECK(game.player.health == 65); // 昏迷 -10，随后饥饿 -5。
    CHECK(game.player.mood == 40);
    CHECK(game.player.hunger == 0);
    CHECK(game.player.fatigue == 30);
    CHECK(game.player.money == money);
    CHECK(!game.game_over);
}

static void test_message_log_is_bounded(void) {
    game_t game;
    game_init(&game);

    for (int i = 0; i < 10; i++) {
        const action_t *nap = find_action(&game, CONTENT_KEY_ACTION_HOME_NAP);
        CHECK(nap != NULL);
        if (nap == NULL) {
            return;
        }
        game_perform_action(&game, nap);
    }
    CHECK(game.message_count == GAME_MESSAGE_LOG);
    const action_t *nap = find_action(&game, CONTENT_KEY_ACTION_HOME_NAP);
    CHECK(nap != NULL);
    const content_action_text_t *nap_text = action_text(nap);
    CHECK(nap_text != NULL);
    if (nap_text != NULL) {
        CHECK(strstr(last_message(&game), nap_text->short_name) != NULL);
    }
    CHECK(game.player.hunger == 50);
    CHECK(!game.game_over);
}

int main(void) {
    test_initial_state();
    test_locations_have_actions();
    test_day_flow();
    test_work_windows();
    test_food();
    test_faint();
    test_hunger_and_death();
    test_mood_penalties();
    test_overtime();
    test_low_fatigue_wage();
    test_sleep();
    test_faint_crosses_midnight();
    test_message_log_is_bounded();

    if (failures > 0) {
        fprintf(stderr, "%d check(s) failed.\n", failures);
        return 1;
    }
    printf("All Terminal City logic checks passed.\n");
    return 0;
}
