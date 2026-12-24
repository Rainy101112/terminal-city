#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define TEST_REMOVE_DIR _rmdir
#define TEST_SET_ENV(name, value) _putenv_s((name), (value))
#define TEST_CLEAR_ENV(name) _putenv_s((name), "")
#else
#include <unistd.h>
#define TEST_REMOVE_DIR rmdir
#define TEST_SET_ENV(name, value) setenv((name), (value), 1)
#define TEST_CLEAR_ENV(name) unsetenv((name))
#endif

#include "content.h"
#include "content_generated.h"
#include "game.h"
#include "save.h"

static int failures = 0;

#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__,          \
                    #condition);                                             \
            failures++;                                                      \
        }                                                                    \
    } while (0)

static void build_sample_game(game_t *game) {
    game_init(game);
    game->day = 4;
    game->minute = 13 * 60 + 25;
    game->location = LOCATION_RESTAURANT;
    game->player.health = 77;
    game->player.mood = 61;
    game->player.hunger = 42;
    game->player.fatigue = 38;
    game->player.money = 345;
    game->game_over = false;
    game->message_count = 3;
    snprintf(game->messages[0], GAME_MESSAGE_MAX, "完成「上白班」：金钱 +120。");
    snprintf(game->messages[1], GAME_MESSAGE_MAX, "带\\反斜杠和=等号的消息");
    snprintf(game->messages[2], GAME_MESSAGE_MAX, "第一行\n第二行");
    snprintf(game->story, GAME_STORY_MAX, "剧情第一行\n剧情第二行带\\反斜杠和=等号。");
}

static bool games_equal(const game_t *left, const game_t *right) {
    if (left->day != right->day || left->minute != right->minute ||
        left->location != right->location || left->game_over != right->game_over) {
        return false;
    }
    if (left->player.health != right->player.health ||
        left->player.mood != right->player.mood ||
        left->player.hunger != right->player.hunger ||
        left->player.fatigue != right->player.fatigue ||
        left->player.money != right->player.money) {
        return false;
    }
    if (left->message_count != right->message_count) {
        return false;
    }
    for (int i = 0; i < left->message_count; i++) {
        if (strcmp(left->messages[i], right->messages[i]) != 0) {
            return false;
        }
    }
    if (strcmp(left->story, right->story) != 0) {
        return false;
    }
    return true;
}

static bool write_text_file(const char *path, const char *text) {
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        return false;
    }
    bool ok = fputs(text, file) != EOF;
    if (fclose(file) != 0) {
        ok = false;
    }
    return ok;
}

static void test_roundtrip(void) {
    const char *path = "terminal_city_save_roundtrip.txt";
    remove(path);

    game_t original;
    build_sample_game(&original);
    char error[SAVE_ERROR_MAX] = "";
    CHECK(save_write(&original, path, error, sizeof(error)));
    CHECK(error[0] == '\0');
    CHECK(save_exists(path));

    char temp_path[SAVE_PATH_MAX + 8];
    snprintf(temp_path, sizeof(temp_path), "%s.tmp", path);
    CHECK(!save_exists(temp_path));

    game_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    loaded.day = 99;
    error[0] = '\0';
    CHECK(save_read(&loaded, path, error, sizeof(error)));
    CHECK(error[0] == '\0');
    CHECK(games_equal(&original, &loaded));

    // 同一路径再次保存应覆盖旧存档。
    original.day = 5;
    original.player.money = 500;
    original.message_count = 1;
    snprintf(original.messages[0], GAME_MESSAGE_MAX, "覆盖保存");
    snprintf(original.story, GAME_STORY_MAX, "覆盖后的剧情");
    error[0] = '\0';
    CHECK(save_write(&original, path, error, sizeof(error)));
    CHECK(error[0] == '\0');
    memset(&loaded, 0, sizeof(loaded));
    error[0] = '\0';
    CHECK(save_read(&loaded, path, error, sizeof(error)));
    CHECK(games_equal(&original, &loaded));

    remove(path);
}

static void test_missing_file_keeps_game_unchanged(void) {
    const char *path = "terminal_city_save_missing.txt";
    remove(path);

    game_t game;
    build_sample_game(&game);
    game_t before = game;
    char error[SAVE_ERROR_MAX] = "";
    CHECK(!save_read(&game, path, error, sizeof(error)));
    CHECK(error[0] != '\0');
    CHECK(games_equal(&game, &before));
    CHECK(!save_exists(path));
}

static void test_legacy_save_without_story(void) {
    static const char *const legacy =
        "TERMINAL_CITY_SAVE 1\n"
        "day=2\n"
        "minute=600\n"
        "location=1\n"
        "health=90\n"
        "mood=70\n"
        "hunger=60\n"
        "fatigue=50\n"
        "money=200\n"
        "message=旧存档里的消息\n";
    const char *path = "terminal_city_save_legacy.txt";
    CHECK(write_text_file(path, legacy));

    game_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    char error[SAVE_ERROR_MAX] = "";
    CHECK(save_read(&loaded, path, error, sizeof(error)));
    CHECK(error[0] == '\0');
    CHECK(loaded.day == 2);
    CHECK(loaded.minute == 600);
    CHECK(loaded.player.money == 200);
    CHECK(loaded.message_count == 1);
    CHECK(strcmp(loaded.messages[0], "旧存档里的消息") == 0);
    const char *fallback = content_text(CONTENT_KEY_STORY_LEGACY_SAVE);
    CHECK(fallback != NULL);
    if (fallback != NULL) {
        CHECK(strcmp(loaded.story, fallback) == 0);
    }
    CHECK(!loaded.game_over);
    remove(path);
}

static void test_invalid_files(void) {
    static const char *const invalid_time =
        "TERMINAL_CITY_SAVE 1\n"
        "day=2\n"
        "minute=1440\n"
        "location=1\n"
        "health=90\n"
        "mood=70\n"
        "hunger=60\n"
        "fatigue=50\n"
        "money=200\n";
    static const char *const dead_character =
        "TERMINAL_CITY_SAVE 1\n"
        "day=2\n"
        "minute=600\n"
        "location=1\n"
        "health=0\n"
        "mood=70\n"
        "hunger=60\n"
        "fatigue=50\n"
        "money=200\n";
    static const char *const bad_story_escape =
        "TERMINAL_CITY_SAVE 1\n"
        "day=2\n"
        "minute=600\n"
        "location=1\n"
        "health=90\n"
        "mood=70\n"
        "hunger=60\n"
        "fatigue=50\n"
        "money=200\n"
        "story=bad\\q\n";

    const struct {
        const char *text;
        const char *needle;
    } cases[] = {
        {"not a save file\n", "格式"},
        {"TERMINAL_CITY_SAVE 2\nday=2\n", "版本"},
        {"TERMINAL_CITY_SAVE 1\nday=2\n", "不完整"},
        {invalid_time, "时间"},
        {dead_character, "倒下"},
        {bad_story_escape, "剧情"},
    };

    const char *path = "terminal_city_save_invalid.txt";
    game_t game;
    build_sample_game(&game);
    game_t before = game;

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        CHECK(write_text_file(path, cases[i].text));
        char error[SAVE_ERROR_MAX] = "";
        CHECK(!save_read(&game, path, error, sizeof(error)));
        CHECK(error[0] != '\0');
        CHECK(strstr(error, cases[i].needle) != NULL);
        CHECK(games_equal(&game, &before));
    }
    remove(path);
}

static void test_dead_or_invalid_game_not_saved(void) {
    const char *path = "terminal_city_save_refused.txt";
    remove(path);

    game_t game;
    game_init(&game);
    game.player.health = 0;
    game.game_over = true;
    char error[SAVE_ERROR_MAX] = "";
    CHECK(!save_write(&game, path, error, sizeof(error)));
    CHECK(error[0] != '\0');
    CHECK(!save_exists(path));

    game_init(&game);
    game.minute = 24 * 60;
    error[0] = '\0';
    CHECK(!save_write(&game, path, error, sizeof(error)));
    CHECK(error[0] != '\0');
    CHECK(!save_exists(path));
}

#ifndef _WIN32
static void test_default_path_fallbacks(void) {
    CHECK(TEST_CLEAR_ENV("TERMINAL_CITY_SAVE") == 0);
    CHECK(TEST_SET_ENV("XDG_DATA_HOME", "/tmp/tc-xdg-test") == 0);

    char path[SAVE_PATH_MAX];
#ifdef __APPLE__
    CHECK(TEST_SET_ENV("HOME", "/tmp/tc-home-test") == 0);
    CHECK(save_default_path(path, sizeof(path)));
    CHECK(strcmp(path,
                 "/tmp/tc-home-test/Library/Application Support/terminal-city/save.txt") == 0);
#else
    CHECK(save_default_path(path, sizeof(path)));
    CHECK(strcmp(path, "/tmp/tc-xdg-test/terminal-city/save.txt") == 0);

    CHECK(TEST_CLEAR_ENV("XDG_DATA_HOME") == 0);
    CHECK(TEST_SET_ENV("HOME", "/tmp/tc-home-test") == 0);
    CHECK(save_default_path(path, sizeof(path)));
    CHECK(strcmp(path, "/tmp/tc-home-test/.local/share/terminal-city/save.txt") == 0);
#endif
}
#endif

static void test_default_path_override(void) {
    const char *custom = "custom_save_dir/custom_save.txt";
    CHECK(TEST_SET_ENV("TERMINAL_CITY_SAVE", custom) == 0);

    char path[SAVE_PATH_MAX];
    CHECK(save_default_path(path, sizeof(path)));
    CHECK(strcmp(path, custom) == 0);

    char tiny[4];
    CHECK(!save_default_path(tiny, sizeof(tiny)));
}

static void test_creates_nested_directories(void) {
    const char *directory = "terminal_city_save_test_dir";
    const char *nested = "terminal_city_save_test_dir/nested";
    const char *path = "terminal_city_save_test_dir/nested/save.txt";

    remove(path);
    TEST_REMOVE_DIR(nested);
    TEST_REMOVE_DIR(directory);

    game_t game;
    build_sample_game(&game);
    char error[SAVE_ERROR_MAX] = "";
    CHECK(save_write(&game, path, error, sizeof(error)));
    CHECK(save_exists(path));

    game_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    error[0] = '\0';
    CHECK(save_read(&loaded, path, error, sizeof(error)));
    CHECK(games_equal(&game, &loaded));

    remove(path);
    TEST_REMOVE_DIR(nested);
    TEST_REMOVE_DIR(directory);
}

int main(void) {
    test_roundtrip();
    test_missing_file_keeps_game_unchanged();
    test_legacy_save_without_story();
    test_invalid_files();
    test_dead_or_invalid_game_not_saved();
#ifndef _WIN32
    test_default_path_fallbacks();
#endif
    test_default_path_override();
    test_creates_nested_directories();

    if (failures > 0) {
        fprintf(stderr, "%d check(s) failed.\n", failures);
        return 1;
    }
    printf("All Terminal City save checks passed.\n");
    return 0;
}
