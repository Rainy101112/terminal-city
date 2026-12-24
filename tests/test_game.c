#include <stdio.h>
#include <string.h>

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

static const action_t *find_action(const game_t *game, const char *needle) {
    int count = 0;
    const action_t *actions = game_actions(game, &count);
    for (int i = 0; i < count; i++) {
        if (strstr(actions[i].name, needle) != NULL) {
            return &actions[i];
        }
    }
    return NULL;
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
    CHECK(game.story[0] != '\0');

    int count = 0;
    CHECK(game_actions(&game, &count) != NULL);
    CHECK(count == 3);
    CHECK(strcmp(game_location_name(LOCATION_PARK), "公园") == 0);
}

static void test_locations_have_actions(void) {
    game_t game;
    game_init(&game);

    const struct {
        location_t location;
        int expected;
    } cases[] = {
        {LOCATION_HOME, 3},
        {LOCATION_STREET, 5},
        {LOCATION_WORK, 3},
        {LOCATION_RESTAURANT, 3},
        {LOCATION_PARK, 3},
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        game.location = cases[i].location;
        int count = 0;
        const action_t *actions = game_actions(&game, &count);
        CHECK(actions != NULL);
        CHECK(count == cases[i].expected);
        CHECK(strcmp(game_location_name(cases[i].location), "未知") != 0);
        for (int j = 0; j < count; j++) {
            CHECK(actions[j].story != NULL);
            if (actions[j].story != NULL) {
                CHECK(actions[j].story[0] != '\0');
            }
        }
    }
}

static void test_day_flow(void) {
    game_t game;
    game_init(&game);

    const action_t *nap = find_action(&game, "小睡");
    CHECK(nap != NULL);
    if (nap == NULL) {
        return;
    }
    game_perform_action(&game, nap);
    CHECK(nap->story != NULL);
    if (nap->story != NULL) {
        CHECK(strcmp(game.story, nap->story) == 0);
    }
    CHECK(game.minute == 9 * 60);
    CHECK(game.player.health == 100);
    CHECK(game.player.mood == 82);
    CHECK(game.player.hunger == 77);
    CHECK(game.player.fatigue == 95);
    CHECK(game.player.money == 100);

    const action_t *out = find_action(&game, "出门");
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

    const action_t *to_work = find_action(&game, "前往工厂");
    CHECK(to_work != NULL);
    if (to_work == NULL) {
        return;
    }
    game_perform_action(&game, to_work);
    CHECK(game.location == LOCATION_WORK);
    CHECK(game.minute == 9 * 60 + 30);
    CHECK(game.player.hunger == 75);
    CHECK(game.player.fatigue == 91);

    const action_t *work = find_action(&game, "上白班");
    CHECK(work != NULL);
    if (work == NULL) {
        return;
    }
    char reason[128] = "";
    CHECK(game_action_available(&game, work, reason, sizeof(reason)));
    game_perform_action(&game, work);
    CHECK(work->story != NULL);
    if (work->story != NULL) {
        CHECK(strcmp(game.story, work->story) == 0);
    }
    CHECK(game.minute == 13 * 60 + 30);
    CHECK(game.player.health == 100);
    CHECK(game.player.mood == 77);
    CHECK(game.player.hunger == 55);
    CHECK(game.player.fatigue == 61);
    CHECK(game.player.money == 220);
    CHECK(strstr(last_message(&game), "上白班") != NULL);
}

static void test_work_windows(void) {
    game_t game;
    game_init(&game);
    game.location = LOCATION_WORK;

    const action_t *work = find_action(&game, "上白班");
    const action_t *overtime = find_action(&game, "加班");
    CHECK(work != NULL);
    CHECK(overtime != NULL);
    if (work == NULL || overtime == NULL) {
        return;
    }

    char reason[128] = "";
    game.minute = 14 * 60 + 1;
    CHECK(!game_action_available(&game, work, reason, sizeof(reason)));
    CHECK(strstr(reason, "白班") != NULL);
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
    CHECK(strstr(reason, "加班") != NULL);
    game.minute = 17 * 60 + 59;
    CHECK(!game_action_available(&game, overtime, reason, sizeof(reason)));
}

static void test_food(void) {
    game_t game;
    game_init(&game);
    game.location = LOCATION_RESTAURANT;
    game.minute = 12 * 60;
    game.player.hunger = 40;

    const action_t *meal = find_action(&game, "吃顿正餐");
    const action_t *snack = find_action(&game, "吃份简餐");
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
    CHECK(strstr(reason, "不饿") != NULL);

    game.player.money = 5;
    game.player.hunger = 10;
    CHECK(!game_action_available(&game, meal, reason, sizeof(reason)));
    CHECK(strstr(reason, "钱不够") != NULL);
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

    const action_t *work = find_action(&game, "上白班");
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
    CHECK(strstr(last_message(&game), "昏") != NULL);
    CHECK(strstr(game.story, "眼前一黑") != NULL);
}

static void test_hunger_and_death(void) {
    game_t game;
    game_init(&game);
    game.player.hunger = 0;

    const action_t *nap = find_action(&game, "小睡");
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
    CHECK(strstr(last_message(&game), "倒下") != NULL);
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

    const action_t *stroll = find_action(&game, "散步");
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

    const action_t *work = find_action(&work_game, "上白班");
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

    const action_t *overtime = find_action(&game, "加班");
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

    const action_t *work = find_action(&game, "上白班");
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

    const action_t *work2 = find_action(&both, "上白班");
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

    const action_t *sleep = find_action(&game, "睡觉");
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
    CHECK(strstr(last_message(&game), "8 小时") != NULL);

    game_t short_sleep;
    game_init(&short_sleep);
    short_sleep.minute = 3 * 60;
    short_sleep.player.health = 80;
    short_sleep.player.mood = 50;
    short_sleep.player.hunger = 50;
    short_sleep.player.fatigue = 20;

    const action_t *sleep2 = find_action(&short_sleep, "睡觉");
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
    CHECK(strstr(reason, "20:00") != NULL);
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

    const action_t *out = find_action(&game, "出门");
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
        const action_t *nap = find_action(&game, "小睡");
        CHECK(nap != NULL);
        if (nap == NULL) {
            return;
        }
        game_perform_action(&game, nap);
    }
    CHECK(game.message_count == GAME_MESSAGE_LOG);
    CHECK(strstr(last_message(&game), "小睡片刻") != NULL);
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
