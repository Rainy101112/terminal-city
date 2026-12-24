#ifndef TERMINAL_CITY_SAVE_H
#define TERMINAL_CITY_SAVE_H

#include <stdbool.h>
#include <stddef.h>

#include "game.h"

#define SAVE_PATH_MAX 4096
#define SAVE_ERROR_MAX 256

// 计算默认存档路径。优先使用 TERMINAL_CITY_SAVE 环境变量；
// 否则使用各平台的用户数据目录。缓冲区不足或无法确定目录时返回 false。
bool save_default_path(char *buffer, size_t buffer_size);

// 检查存档文件是否存在且可打开。
bool save_exists(const char *path);

// 保存 / 读取存档。失败时返回 false，并把错误信息写入 error（可为 NULL）。
// 保存会先写入临时文件再替换正式文件；读取失败不会修改 game。
bool save_write(const game_t *game, const char *path, char *error, size_t error_size);
bool save_read(game_t *game, const char *path, char *error, size_t error_size);

#endif // TERMINAL_CITY_SAVE_H
