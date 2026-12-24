#ifndef TERMINAL_CITY_CONTENT_H
#define TERMINAL_CITY_CONTENT_H

#include <stdbool.h>
#include <stddef.h>

typedef struct content_action_text {
    const char *id;
    const char *name;
    const char *short_name;
    const char *hint;
    const char *story;
} content_action_text_t;

// 按稳定 ID 获取行动文案；找不到返回 NULL。
const content_action_text_t *content_action(const char *id);

// 按地点 ID 获取显示名称；找不到返回 NULL。
const char *content_location_name(const char *id);

// 按完整键名获取文本，例如 "labels.health"、"stories.initial"。
// 找不到返回 NULL。
const char *content_text(const char *key);

// 使用命名占位符 {name} 格式化文本。arg_count 是参数对数量，
// 其后依次传入 "name", "value" 字符串对。
// 文本缺失、缺少占位符参数或缓冲区不足时返回 false，并清空 buffer。
bool content_format(char *buffer, size_t buffer_size, const char *key,
                    size_t arg_count, ...);

#endif // TERMINAL_CITY_CONTENT_H
