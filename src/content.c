#include "content.h"
#include "content_generated.h"

#include <stdarg.h>
#include <string.h>

#define CONTENT_MAX_ARGS 16

const content_action_text_t *content_action(const char *id) {
    if (id == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < content_generated_actions_count; i++) {
        if (strcmp(content_generated_actions[i].id, id) == 0) {
            return &content_generated_actions[i];
        }
    }
    return NULL;
}

const char *content_location_name(const char *id) {
    if (id == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < content_generated_locations_count; i++) {
        if (strcmp(content_generated_locations[i].id, id) == 0) {
            return content_generated_locations[i].name;
        }
    }
    return NULL;
}

const char *content_text(const char *key) {
    if (key == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < content_generated_texts_count; i++) {
        if (strcmp(content_generated_texts[i].key, key) == 0) {
            return content_generated_texts[i].text;
        }
    }
    return NULL;
}

bool content_format(char *buffer, size_t buffer_size, const char *key,
                    size_t arg_count, ...) {
    if (buffer == NULL || buffer_size == 0) {
        return false;
    }
    buffer[0] = '\0';
    if (arg_count > CONTENT_MAX_ARGS) {
        return false;
    }

    const char *template = content_text(key);
    if (template == NULL) {
        return false;
    }

    const char *names[CONTENT_MAX_ARGS];
    const char *values[CONTENT_MAX_ARGS];
    va_list args;
    va_start(args, arg_count);
    for (size_t i = 0; i < arg_count; i++) {
        names[i] = va_arg(args, const char *);
        values[i] = va_arg(args, const char *);
    }
    va_end(args);
    for (size_t i = 0; i < arg_count; i++) {
        if (names[i] == NULL || values[i] == NULL) {
            return false;
        }
    }

    size_t used = 0;
    const char *cursor = template;
    while (*cursor != '\0') {
        if (*cursor == '{') {
            const char *closing = strchr(cursor + 1, '}');
            if (closing == NULL) {
                buffer[0] = '\0';
                return false;
            }
            size_t name_length = (size_t)(closing - (cursor + 1));
            const char *value = NULL;
            for (size_t i = 0; i < arg_count; i++) {
                if (strlen(names[i]) == name_length &&
                    strncmp(names[i], cursor + 1, name_length) == 0) {
                    value = values[i];
                    break;
                }
            }
            if (value == NULL) {
                buffer[0] = '\0';
                return false;
            }
            size_t value_length = strlen(value);
            if (buffer_size - used <= value_length) {
                buffer[0] = '\0';
                return false;
            }
            memcpy(buffer + used, value, value_length);
            used += value_length;
            cursor = closing + 1;
        } else {
            if (buffer_size - used <= 1) {
                buffer[0] = '\0';
                return false;
            }
            buffer[used++] = *cursor++;
        }
    }
    buffer[used] = '\0';
    return true;
}
