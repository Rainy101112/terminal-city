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

static void test_actions(void) {
    CHECK(content_generated_actions_count > 0);
    for (size_t i = 0; i < content_generated_actions_count; i++) {
        const content_action_text_t *entry = &content_generated_actions[i];
        const content_action_text_t *found = content_action(entry->id);
        CHECK(found == entry);
        if (found == NULL) {
            continue;
        }
        CHECK(found->name != NULL && found->name[0] != '\0');
        CHECK(found->short_name != NULL && found->short_name[0] != '\0');
        CHECK(found->hint != NULL && found->hint[0] != '\0');
        CHECK(found->story != NULL && found->story[0] != '\0');
        if (found->story != NULL) {
            CHECK(strlen(found->story) < GAME_STORY_MAX);
        }
    }
    CHECK(content_action("no.such.action") == NULL);
    CHECK(content_action(NULL) == NULL);
}

static void test_locations(void) {
    CHECK(content_generated_locations_count > 0);
    for (size_t i = 0; i < content_generated_locations_count; i++) {
        const content_generated_location_entry_t *entry =
            &content_generated_locations[i];
        const char *name = content_location_name(entry->id);
        CHECK(name == entry->name);
        CHECK(name != NULL && name[0] != '\0');
    }
    CHECK(content_location_name("no-such-location") == NULL);
    CHECK(content_location_name(NULL) == NULL);
}

static void test_text_table(void) {
    CHECK(content_generated_texts_count > 0);
    for (size_t i = 0; i < content_generated_texts_count; i++) {
        const content_generated_text_entry_t *entry = &content_generated_texts[i];
        const char *text = content_text(entry->key);
        CHECK(text == entry->text);
        CHECK(text != NULL && text[0] != '\0');
    }
    CHECK(content_text("messages.no_such_key") == NULL);
    CHECK(content_text(NULL) == NULL);
}

static void test_format(void) {
    char buffer[GAME_MESSAGE_MAX];
    const char *head_token = "HEAD_TOKEN";
    const char *changes_token = "CHANGES_TOKEN";

    CHECK(content_format(buffer, sizeof(buffer),
                         CONTENT_KEY_MESSAGE_RESULT_WITH_CHANGES, 2,
                         "head", head_token, "changes", changes_token));
    CHECK(strstr(buffer, head_token) != NULL);
    CHECK(strstr(buffer, changes_token) != NULL);
    CHECK(strchr(buffer, '{') == NULL);
    CHECK(strchr(buffer, '}') == NULL);

    CHECK(content_format(buffer, sizeof(buffer),
                         CONTENT_KEY_REASON_NOT_ENOUGH_MONEY, 1,
                         "cost", "35"));
    CHECK(strstr(buffer, "35") != NULL);
    CHECK(strchr(buffer, '{') == NULL);

    CHECK(content_format(buffer, sizeof(buffer),
                         CONTENT_KEY_MESSAGE_DEATH, 0));
    CHECK(strcmp(buffer, content_text(CONTENT_KEY_MESSAGE_DEATH)) == 0);

    /* 缺少参数、参数名错误、未知键和缓冲区不足都应失败并清空输出。 */
    CHECK(!content_format(buffer, sizeof(buffer),
                          CONTENT_KEY_MESSAGE_RESULT_WITH_CHANGES, 1,
                          "head", head_token));
    CHECK(buffer[0] == '\0');

    CHECK(!content_format(buffer, sizeof(buffer),
                          CONTENT_KEY_REASON_NOT_ENOUGH_MONEY, 1,
                          "money", "35"));
    CHECK(buffer[0] == '\0');

    CHECK(!content_format(buffer, sizeof(buffer),
                          "messages.no_such_key", 0));
    CHECK(buffer[0] == '\0');

    char tiny[4];
    CHECK(!content_format(tiny, sizeof(tiny),
                          CONTENT_KEY_MESSAGE_COMPLETE_HEAD, 1,
                          "action", "occupation"));
    CHECK(tiny[0] == '\0');
}

int main(void) {
    test_actions();
    test_locations();
    test_text_table();
    test_format();

    if (failures > 0) {
        fprintf(stderr, "%d check(s) failed.\n", failures);
        return 1;
    }
    printf("All Terminal City content checks passed.\n");
    return 0;
}
