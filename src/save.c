#include "save.h"

#include "content.h"
#include "content_generated.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifdef _WIN32
#include <direct.h>
#define SAVE_MKDIR(path) _mkdir(path)
#else
#define SAVE_MKDIR(path) mkdir((path), 0700)
#endif

#define SAVE_VERSION 1
#define SAVE_MAGIC "TERMINAL_CITY_SAVE"
#define SAVE_LINE_MAX 4096

static void save_set_error(char *error, size_t error_size, const char *format, ...) {
    if (error == NULL || error_size == 0) {
        return;
    }
    va_list args;
    va_start(args, format);
    vsnprintf(error, error_size, format, args);
    va_end(args);
}

static bool save_parse_int(const char *text, int *out) {
    if (text == NULL || text[0] == '\0') {
        return false;
    }
    errno = 0;
    char *end = NULL;
    long value = strtol(text, &end, 10);
    if (errno == ERANGE || end == text || *end != '\0' ||
        value < INT_MIN || value > INT_MAX) {
        return false;
    }
    *out = (int)value;
    return true;
}

static bool save_path_join(char *buffer, size_t buffer_size,
                           const char *base, const char *child) {
    if (buffer == NULL || buffer_size == 0 || base == NULL || base[0] == '\0' ||
        child == NULL) {
        return false;
    }
    size_t base_length = strlen(base);
    bool has_separator = base[base_length - 1] == '/';
#ifdef _WIN32
    has_separator = has_separator || base[base_length - 1] == '\\';
#endif
    int written = snprintf(buffer, buffer_size, "%s%s%s",
                           base, has_separator ? "" : "/", child);
    return written > 0 && (size_t)written < buffer_size;
}

bool save_default_path(char *buffer, size_t buffer_size) {
    if (buffer == NULL || buffer_size == 0) {
        return false;
    }

    const char *override = getenv("TERMINAL_CITY_SAVE");
    if (override != NULL && override[0] != '\0') {
        int written = snprintf(buffer, buffer_size, "%s", override);
        return written > 0 && (size_t)written < buffer_size;
    }

#ifdef _WIN32
    const char *appdata = getenv("APPDATA");
    if (appdata != NULL && appdata[0] != '\0') {
        return save_path_join(buffer, buffer_size, appdata, "terminal-city/save.txt");
    }
    const char *profile = getenv("USERPROFILE");
    if (profile != NULL && profile[0] != '\0') {
        return save_path_join(buffer, buffer_size, profile, ".terminal-city/save.txt");
    }
    return false;
#elif defined(__APPLE__)
    const char *home = getenv("HOME");
    if (home != NULL && home[0] != '\0') {
        return save_path_join(buffer, buffer_size, home,
                              "Library/Application Support/terminal-city/save.txt");
    }
    const char *xdg = getenv("XDG_DATA_HOME");
    if (xdg != NULL && xdg[0] != '\0') {
        return save_path_join(buffer, buffer_size, xdg, "terminal-city/save.txt");
    }
    return false;
#else
    const char *xdg = getenv("XDG_DATA_HOME");
    if (xdg != NULL && xdg[0] != '\0') {
        return save_path_join(buffer, buffer_size, xdg, "terminal-city/save.txt");
    }
    const char *home = getenv("HOME");
    if (home != NULL && home[0] != '\0') {
        return save_path_join(buffer, buffer_size, home,
                              ".local/share/terminal-city/save.txt");
    }
    return false;
#endif
}

static bool save_directory_exists(const char *path) {
#ifdef _WIN32
    struct _stat info;
    return _stat(path, &info) == 0 && (info.st_mode & _S_IFDIR) != 0;
#else
    struct stat info;
    return stat(path, &info) == 0 && S_ISDIR(info.st_mode);
#endif
}

static bool save_make_directory(const char *path) {
    if (SAVE_MKDIR(path) == 0) {
        return true;
    }
    return errno == EEXIST;
}

static bool save_ensure_parent_directory(const char *path, char *error, size_t error_size) {
    char directory[SAVE_PATH_MAX];
    int written = snprintf(directory, sizeof(directory), "%s", path);
    if (written <= 0 || (size_t)written >= sizeof(directory)) {
        save_set_error(error, error_size, "存档路径过长");
        return false;
    }

    char *last_separator = NULL;
    for (char *cursor = directory; *cursor != '\0'; cursor++) {
#ifdef _WIN32
        if (*cursor == '/' || *cursor == '\\') {
#else
        if (*cursor == '/') {
#endif
            last_separator = cursor;
        }
    }
    if (last_separator == NULL || last_separator == directory) {
        return true;
    }
    *last_separator = '\0';

    if (directory[0] == '\0' || save_directory_exists(directory)) {
        return true;
    }
#ifdef _WIN32
    if (strlen(directory) == 2 && isalpha((unsigned char)directory[0]) &&
        directory[1] == ':') {
        return true;
    }
#endif

    char *cursor = directory;
    if (*cursor == '/') {
        cursor++;
    }
#ifdef _WIN32
    if (isalpha((unsigned char)cursor[0]) && cursor[1] == ':') {
        cursor += 2;
        if (*cursor == '/' || *cursor == '\\') {
            cursor++;
        }
    }
#endif
    for (; *cursor != '\0'; cursor++) {
#ifdef _WIN32
        if (*cursor == '/' || *cursor == '\\') {
#else
        if (*cursor == '/') {
#endif
            char saved = *cursor;
            *cursor = '\0';
            bool ok = save_make_directory(directory);
            *cursor = saved;
            if (!ok) {
                save_set_error(error, error_size, "无法创建存档目录");
                return false;
            }
        }
    }
    if (!save_make_directory(directory)) {
        save_set_error(error, error_size, "无法创建存档目录");
        return false;
    }
    return true;
}

bool save_exists(const char *path) {
    if (path == NULL || path[0] == '\0') {
        return false;
    }
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return false;
    }
    fclose(file);
    return true;
}

static bool save_state_valid(const game_t *game) {
    return game->day >= 1 &&
           game->minute >= 0 && game->minute < 24 * 60 &&
           (unsigned)game->location < (unsigned)LOCATION_COUNT &&
           game->player.health > 0 && game->player.health <= PLAYER_STAT_MAX &&
           game->player.mood >= 0 && game->player.mood <= PLAYER_STAT_MAX &&
           game->player.hunger >= 0 && game->player.hunger <= PLAYER_STAT_MAX &&
           game->player.fatigue >= 0 && game->player.fatigue <= PLAYER_STAT_MAX &&
           game->player.money >= 0 &&
           game->message_count >= 0 && game->message_count <= GAME_MESSAGE_LOG &&
           !game->game_over;
}

static bool save_write_escaped(FILE *file, const char *text) {
    for (const char *cursor = text; *cursor != '\0'; cursor++) {
        switch (*cursor) {
        case '\\':
            if (fputs("\\\\", file) == EOF) {
                return false;
            }
            break;
        case '\n':
            if (fputs("\\n", file) == EOF) {
                return false;
            }
            break;
        case '\r':
            if (fputs("\\r", file) == EOF) {
                return false;
            }
            break;
        default:
            if (fputc((unsigned char)*cursor, file) == EOF) {
                return false;
            }
            break;
        }
    }
    return true;
}

static bool save_write_fields(FILE *file, const game_t *game) {
    if (fprintf(file, "%s %d\n", SAVE_MAGIC, SAVE_VERSION) < 0) {
        return false;
    }
    if (fprintf(file, "day=%d\n", game->day) < 0) {
        return false;
    }
    if (fprintf(file, "minute=%d\n", game->minute) < 0) {
        return false;
    }
    if (fprintf(file, "location=%d\n", (int)game->location) < 0) {
        return false;
    }
    if (fprintf(file, "health=%d\n", game->player.health) < 0) {
        return false;
    }
    if (fprintf(file, "mood=%d\n", game->player.mood) < 0) {
        return false;
    }
    if (fprintf(file, "hunger=%d\n", game->player.hunger) < 0) {
        return false;
    }
    if (fprintf(file, "fatigue=%d\n", game->player.fatigue) < 0) {
        return false;
    }
    if (fprintf(file, "money=%d\n", game->player.money) < 0) {
        return false;
    }
    if (fputs("story=", file) == EOF) {
        return false;
    }
    if (!save_write_escaped(file, game->story)) {
        return false;
    }
    if (fputc('\n', file) == EOF) {
        return false;
    }
    for (int i = 0; i < game->message_count; i++) {
        if (fputs("message=", file) == EOF) {
            return false;
        }
        if (!save_write_escaped(file, game->messages[i])) {
            return false;
        }
        if (fputc('\n', file) == EOF) {
            return false;
        }
    }
    return true;
}

bool save_write(const game_t *game, const char *path, char *error, size_t error_size) {
    if (error != NULL && error_size > 0) {
        error[0] = '\0';
    }
    if (game == NULL || path == NULL || path[0] == '\0') {
        save_set_error(error, error_size, "无效的存档");
        return false;
    }
    if (game->game_over || game->player.health <= 0) {
        save_set_error(error, error_size, "角色已经倒下，无法保存");
        return false;
    }
    if (!save_state_valid(game)) {
        save_set_error(error, error_size, "当前状态无效，无法保存");
        return false;
    }
    if (strlen(path) >= SAVE_PATH_MAX) {
        save_set_error(error, error_size, "存档路径过长");
        return false;
    }
    if (!save_ensure_parent_directory(path, error, error_size)) {
        return false;
    }

    char temp_path[SAVE_PATH_MAX + 8];
    int written = snprintf(temp_path, sizeof(temp_path), "%s.tmp", path);
    if (written <= 0 || (size_t)written >= sizeof(temp_path)) {
        save_set_error(error, error_size, "存档路径过长");
        return false;
    }

    FILE *file = fopen(temp_path, "wb");
    if (file == NULL) {
        save_set_error(error, error_size, "无法写入存档文件");
        return false;
    }
    bool ok = save_write_fields(file, game);
    if (ok && fflush(file) != 0) {
        ok = false;
    }
    if (fclose(file) != 0) {
        ok = false;
    }
    if (!ok) {
        remove(temp_path);
        save_set_error(error, error_size, "无法写入存档文件");
        return false;
    }

#ifdef _WIN32
    remove(path); // Windows 的 rename 不能覆盖已有文件。
#endif
    if (rename(temp_path, path) != 0) {
        remove(temp_path);
        save_set_error(error, error_size, "无法替换存档文件");
        return false;
    }
    return true;
}

static bool save_unescape(const char *text, char *out, size_t out_size) {
    size_t used = 0;
    for (const char *cursor = text; *cursor != '\0'; cursor++) {
        char output = *cursor;
        if (output == '\\') {
            cursor++;
            if (*cursor == '\0') {
                return false;
            }
            if (*cursor == 'n') {
                output = '\n';
            } else if (*cursor == 'r') {
                output = '\r';
            } else if (*cursor == '\\') {
                output = '\\';
            } else {
                return false;
            }
        }
        if (used + 1 >= out_size) {
            return false;
        }
        out[used++] = output;
    }
    out[used] = '\0';
    return true;
}

typedef enum line_result {
    LINE_OK = 0,
    LINE_EOF,
    LINE_TOO_LONG,
    LINE_ERROR
} line_result_t;

static line_result_t save_read_line(FILE *file, char *buffer, size_t buffer_size) {
    if (fgets(buffer, (int)buffer_size, file) == NULL) {
        return ferror(file) ? LINE_ERROR : LINE_EOF;
    }
    size_t length = strlen(buffer);
    if (length == buffer_size - 1 && buffer[length - 1] != '\n') {
        return LINE_TOO_LONG;
    }
    while (length > 0 && (buffer[length - 1] == '\n' || buffer[length - 1] == '\r')) {
        buffer[--length] = '\0';
    }
    return LINE_OK;
}

static bool save_parse_file(FILE *file, game_t *loaded, char *error, size_t error_size) {
    char line[SAVE_LINE_MAX];
    line_result_t result = save_read_line(file, line, sizeof(line));
    if (result != LINE_OK) {
        save_set_error(error, error_size, "存档格式无效");
        return false;
    }

    const char *prefix = SAVE_MAGIC " ";
    size_t prefix_length = strlen(prefix);
    if (strncmp(line, prefix, prefix_length) != 0) {
        save_set_error(error, error_size, "存档格式无效");
        return false;
    }
    int version = 0;
    if (!save_parse_int(line + prefix_length, &version)) {
        save_set_error(error, error_size, "存档格式无效");
        return false;
    }
    if (version != SAVE_VERSION) {
        save_set_error(error, error_size,
                       "存档版本不受支持（需要版本 %d）", SAVE_VERSION);
        return false;
    }

    struct {
        bool day;
        bool minute;
        bool location;
        bool health;
        bool mood;
        bool hunger;
        bool fatigue;
        bool money;
    } seen = {0};

    int line_number = 1;
    while ((result = save_read_line(file, line, sizeof(line))) != LINE_EOF) {
        line_number++;
        if (result != LINE_OK) {
            save_set_error(error, error_size, "存档格式无效（第 %d 行）", line_number);
            return false;
        }
        if (line[0] == '\0') {
            continue;
        }

        char *equals = strchr(line, '=');
        if (equals == NULL || equals == line) {
            save_set_error(error, error_size, "存档格式无效（第 %d 行）", line_number);
            return false;
        }
        *equals = '\0';
        const char *key = line;
        const char *value = equals + 1;

        if (strcmp(key, "story") == 0) {
            if (!save_unescape(value, loaded->story, GAME_STORY_MAX)) {
                save_set_error(error, error_size, "存档剧情无效（第 %d 行）", line_number);
                return false;
            }
            continue;
        }
        if (strcmp(key, "message") == 0) {
            if (loaded->message_count >= GAME_MESSAGE_LOG) {
                save_set_error(error, error_size, "存档中的消息过多（第 %d 行）",
                               line_number);
                return false;
            }
            if (!save_unescape(value, loaded->messages[loaded->message_count],
                               GAME_MESSAGE_MAX)) {
                save_set_error(error, error_size, "存档消息无效（第 %d 行）", line_number);
                return false;
            }
            loaded->message_count++;
            continue;
        }

        if (strcmp(key, "location") == 0) {
            int location = 0;
            if (!save_parse_int(value, &location)) {
                save_set_error(error, error_size, "存档格式无效（第 %d 行）", line_number);
                return false;
            }
            loaded->location = (location_t)location;
            seen.location = true;
            continue;
        }

        int *target = NULL;
        bool *flag = NULL;
        if (strcmp(key, "day") == 0) {
            target = &loaded->day;
            flag = &seen.day;
        } else if (strcmp(key, "minute") == 0) {
            target = &loaded->minute;
            flag = &seen.minute;
        } else if (strcmp(key, "health") == 0) {
            target = &loaded->player.health;
            flag = &seen.health;
        } else if (strcmp(key, "mood") == 0) {
            target = &loaded->player.mood;
            flag = &seen.mood;
        } else if (strcmp(key, "hunger") == 0) {
            target = &loaded->player.hunger;
            flag = &seen.hunger;
        } else if (strcmp(key, "fatigue") == 0) {
            target = &loaded->player.fatigue;
            flag = &seen.fatigue;
        } else if (strcmp(key, "money") == 0) {
            target = &loaded->player.money;
            flag = &seen.money;
        } else {
            save_set_error(error, error_size, "未知字段 %s（第 %d 行）",
                           key, line_number);
            return false;
        }

        if (!save_parse_int(value, target)) {
            save_set_error(error, error_size, "存档格式无效（第 %d 行）", line_number);
            return false;
        }
        *flag = true;
    }

    if (result == LINE_ERROR) {
        save_set_error(error, error_size, "无法读取存档文件");
        return false;
    }
    if (!seen.day || !seen.minute || !seen.location || !seen.health ||
        !seen.mood || !seen.hunger || !seen.fatigue || !seen.money) {
        save_set_error(error, error_size, "存档内容不完整");
        return false;
    }
    if (loaded->day < 1) {
        save_set_error(error, error_size, "存档中的天数无效");
        return false;
    }
    if (loaded->minute < 0 || loaded->minute >= 24 * 60) {
        save_set_error(error, error_size, "存档中的时间无效");
        return false;
    }
    if ((unsigned)loaded->location >= (unsigned)LOCATION_COUNT) {
        save_set_error(error, error_size, "存档中的地点无效");
        return false;
    }
    if (loaded->player.health <= 0) {
        save_set_error(error, error_size, "存档中的角色已经倒下");
        return false;
    }
    if (loaded->player.health > PLAYER_STAT_MAX ||
        loaded->player.mood < 0 || loaded->player.mood > PLAYER_STAT_MAX ||
        loaded->player.hunger < 0 || loaded->player.hunger > PLAYER_STAT_MAX ||
        loaded->player.fatigue < 0 || loaded->player.fatigue > PLAYER_STAT_MAX) {
        save_set_error(error, error_size, "存档中的数值超出范围");
        return false;
    }
    if (loaded->player.money < 0) {
        save_set_error(error, error_size, "存档中的金钱无效");
        return false;
    }
    if (loaded->story[0] == '\0') {
        const char *fallback = content_text(CONTENT_KEY_STORY_LEGACY_SAVE);
        snprintf(loaded->story, sizeof(loaded->story), "%s",
                 fallback != NULL ? fallback : "");
    }
    loaded->game_over = false;
    return true;
}

bool save_read(game_t *game, const char *path, char *error, size_t error_size) {
    if (error != NULL && error_size > 0) {
        error[0] = '\0';
    }
    if (game == NULL || path == NULL || path[0] == '\0') {
        save_set_error(error, error_size, "无效的存档");
        return false;
    }
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        save_set_error(error, error_size, "无法读取存档文件");
        return false;
    }

    game_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    bool ok = save_parse_file(file, &loaded, error, error_size);
    if (fclose(file) != 0 && ok) {
        save_set_error(error, error_size, "无法读取存档文件");
        ok = false;
    }
    if (!ok) {
        return false;
    }
    *game = loaded;
    return true;
}
