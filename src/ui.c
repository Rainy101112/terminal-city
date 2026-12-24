// wcwidth() 需要 X/Open 特性宏；必须在包含系统头文件之前定义。
#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 700
#endif

#include "ui.h"

#include <curses.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include "content.h"
#include "game.h"
#include "save.h"

#define UI_MIN_WIDTH 56
#define UI_MIN_HEIGHT 24

enum {
    UI_PAIR_TITLE = 1,
    UI_PAIR_GOOD,
    UI_PAIR_WARN,
    UI_PAIR_DANGER,
};

typedef enum ui_confirm {
    UI_CONFIRM_NONE = 0,
    UI_CONFIRM_QUIT,
    UI_CONFIRM_LOAD
} ui_confirm_t;

typedef struct ui_state {
    int selected;
    ui_confirm_t confirm;
    bool notice_error;
    char notice[GAME_MESSAGE_MAX];
} ui_state_t;

static bool ui_has_color = false;

static void ui_init_colors(void) {
    if (!has_colors() || start_color() != OK) {
        return;
    }

    short background = COLOR_BLACK;
#ifdef NCURSES_VERSION
    if (use_default_colors() == OK) {
        background = -1;
    }
#endif

    init_pair(UI_PAIR_TITLE, COLOR_CYAN, background);
    init_pair(UI_PAIR_GOOD, COLOR_GREEN, background);
    init_pair(UI_PAIR_WARN, COLOR_YELLOW, background);
    init_pair(UI_PAIR_DANGER, COLOR_RED, background);
    ui_has_color = true;
}

static attr_t title_attr(void) {
    if (ui_has_color) {
        return A_BOLD | COLOR_PAIR(UI_PAIR_TITLE);
    }
    return A_BOLD;
}

static attr_t warn_attr(void) {
    if (ui_has_color) {
        return A_BOLD | COLOR_PAIR(UI_PAIR_WARN);
    }
    return A_BOLD;
}

static attr_t good_attr(void) {
    if (ui_has_color) {
        return A_BOLD | COLOR_PAIR(UI_PAIR_GOOD);
    }
    return A_BOLD;
}

static attr_t danger_attr(void) {
    if (ui_has_color) {
        return A_BOLD | COLOR_PAIR(UI_PAIR_DANGER);
    }
    return A_BOLD;
}

static attr_t stat_attr(int value) {
    if (!ui_has_color) {
        return value <= 20 ? A_BOLD : A_NORMAL;
    }
    if (value <= 20) {
        return A_BOLD | COLOR_PAIR(UI_PAIR_DANGER);
    }
    if (value <= 50) {
        return COLOR_PAIR(UI_PAIR_WARN);
    }
    return COLOR_PAIR(UI_PAIR_GOOD);
}

static void ui_set_notice(ui_state_t *state, bool is_error, const char *format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(state->notice, sizeof(state->notice), format, args);
    va_end(args);
    state->notice_error = is_error;
}

static int char_cells(wchar_t wc) {
    int width = wcwidth(wc);
    return width < 0 ? 1 : width;
}

// 返回字符串在终端中占用的列数（中文等宽字符占 2 列）。
static int text_width(const char *text) {
    int width = 0;
    size_t remaining = strlen(text);
    mbstate_t state;
    memset(&state, 0, sizeof(state));

    while (remaining > 0) {
        wchar_t wc;
        size_t n = mbrtowc(&wc, text, remaining, &state);
        if (n == (size_t)-1 || n == (size_t)-2) {
            memset(&state, 0, sizeof(state));
            text++;
            remaining--;
            width++;
            continue;
        }
        if (n == 0) {
            break;
        }
        width += char_cells(wc);
        text += n;
        remaining -= n;
    }
    return width;
}

// 找出不超过 max_width 列的最长前缀所占的字节数。
static size_t fit_bytes(const char *text, int max_width) {
    if (max_width <= 0) {
        return 0;
    }
    size_t remaining = strlen(text);
    size_t used = 0;
    int width = 0;
    mbstate_t state;
    memset(&state, 0, sizeof(state));

    while (remaining > 0) {
        wchar_t wc;
        size_t n = mbrtowc(&wc, text, remaining, &state);
        if (n == (size_t)-1 || n == (size_t)-2) {
            memset(&state, 0, sizeof(state));
            if (width + 1 > max_width) {
                break;
            }
            width++;
            used++;
            text++;
            remaining--;
            continue;
        }
        if (n == 0) {
            break;
        }
        int cells = char_cells(wc);
        if (width + cells > max_width) {
            break;
        }
        width += cells;
        used += n;
        text += n;
        remaining -= n;
    }
    return used;
}

static void draw_text(int y, int x, int max_width, const char *text, attr_t attr) {
    if (y < 0 || y >= LINES || x < 0 || x >= COLS || max_width <= 0 || text == NULL) {
        return;
    }
    if (x + max_width > COLS) {
        max_width = COLS - x;
    }
    attrset(attr);
    size_t bytes = fit_bytes(text, max_width);
    if (bytes > 0) {
        mvaddnstr(y, x, text, (int)bytes);
    }
}

// 按显示宽度换行绘制，返回实际占用的行数（不超过 max_lines）。
static int draw_wrapped(int y, int x, int width, int max_lines,
                        const char *text, attr_t attr) {
    if (text == NULL || width <= 0 || max_lines <= 0) {
        return 0;
    }

    int line = 0;
    int column = 0;
    size_t remaining = strlen(text);
    mbstate_t state;
    memset(&state, 0, sizeof(state));
    attrset(attr);

    while (remaining > 0 && line < max_lines) {
        wchar_t wc;
        size_t n = mbrtowc(&wc, text, remaining, &state);
        if (n == (size_t)-1 || n == (size_t)-2) {
            memset(&state, 0, sizeof(state));
            text++;
            remaining--;
            continue;
        }
        if (n == 0) {
            break;
        }
        if (wc == L'\n') {
            line++;
            column = 0;
            text += n;
            remaining -= n;
            continue;
        }
        int cells = char_cells(wc);
        if (column + cells > width) {
            line++;
            column = 0;
            if (line >= max_lines) {
                break;
            }
        }
        mvaddnstr(y + line, x + column, text, (int)n);
        column += cells;
        text += n;
        remaining -= n;
    }
    return line + 1;
}

static void draw_hline(int row) {
    if (row < 0 || row >= LINES) {
        return;
    }
    attrset(ui_has_color ? COLOR_PAIR(UI_PAIR_TITLE) : A_NORMAL);
    // 界面本身依赖 UTF-8，直接用宽字符画分隔线，保证与标题中的横线风格一致。
    for (int x = 0; x < COLS; x++) {
        mvaddstr(row, x, "─");
    }
}

static void draw_vline(int column, int top, int bottom) {
    if (column < 0 || column >= COLS) {
        return;
    }
    if (top < 0) {
        top = 0;
    }
    if (bottom >= LINES) {
        bottom = LINES - 1;
    }
    attrset(ui_has_color ? COLOR_PAIR(UI_PAIR_TITLE) : A_NORMAL);
    for (int y = top; y <= bottom; y++) {
        mvaddstr(y, column, "│");
    }
}

static void draw_stat(int y, int x, const char *label, int value) {
    if (value < 0) {
        value = 0;
    }
    if (value > PLAYER_STAT_MAX) {
        value = PLAYER_STAT_MAX;
    }
    int filled = value * 10 / PLAYER_STAT_MAX;
    attr_t value_attr = stat_attr(value);

    attrset(A_NORMAL);
    mvaddstr(y, x, label);
    mvaddstr(y, x + 4, " ");
    mvaddstr(y, x + 5, "[");
    attrset(value_attr);
    for (int i = 0; i < 10; i++) {
        mvaddch(y, x + 6 + i, i < filled ? '#' : '-');
    }
    attrset(A_NORMAL);
    mvaddstr(y, x + 16, "] ");
    char buffer[8];
    snprintf(buffer, sizeof(buffer), "%3d", value);
    attrset(value <= 20 ? value_attr : A_NORMAL);
    mvaddstr(y, x + 18, buffer);
    attrset(A_NORMAL);
}

static void draw_size_warning(void) {
    erase();
    if (LINES <= 0 || COLS <= 0) {
        refresh();
        return;
    }

    char message[160];
    snprintf(message, sizeof(message),
             "终端窗口太小：至少需要 %d 列 × %d 行（当前 %d × %d）",
             UI_MIN_WIDTH, UI_MIN_HEIGHT, COLS, LINES);
    int y = LINES / 2 - 2;
    if (y < 0) {
        y = 0;
    }
    int width = COLS - 2;
    if (width < 1) {
        width = 1;
    }
    draw_wrapped(y, 1, width, 2, message, A_BOLD);
    if (y + 2 < LINES) {
        draw_text(y + 2, 1, width, "请放大窗口；按 q 退出。", A_DIM);
    }
    refresh();
}

static void draw_game(const game_t *game, const ui_state_t *state) {
    erase();
    const int height = LINES;
    const int width = COLS;

    char clock[64];
    snprintf(clock, sizeof(clock), "第 %d 天  %02d:%02d",
             game->day, game->minute / 60, game->minute % 60);
    draw_text(0, 1, width - 2, "TERMINAL CITY · 终端之城", title_attr());
    int clock_width = text_width(clock);
    draw_text(0, width - 1 - clock_width, clock_width, clock, title_attr());
    draw_hline(1);

    char location_line[160];
    snprintf(location_line, sizeof(location_line), " 位置：%s    金钱：¥%d",
             game_location_name(game->location), game->player.money);
    draw_text(2, 0, width, location_line, A_NORMAL);

    int column_width = (width - 2) / 2;
    draw_stat(3, 1, "健康", game->player.health);
    draw_stat(3, 1 + column_width, "心情", game->player.mood);
    draw_stat(4, 1, "饥饿", game->player.hunger);
    draw_stat(4, 1 + column_width, "疲劳", game->player.fatigue);
    draw_hline(5);

    int action_count = 0;
    const action_t *actions = game_actions(game, &action_count);
    int help_row = height - 1;
    int hint_row = height - 2;
    int actions_top = height - 2 - action_count;
    int menu_title_row = actions_top - 1;
    int menu_sep_row = menu_title_row - 1;
    int panel_bottom = menu_sep_row - 1;
    int panel_top = 7;

    // 中间区域分两栏：左侧“最近发生”，右侧“剧情”。
    int panel_width = width - 2;
    int left_width = panel_width * 45 / 100;
    if (left_width < 18) {
        left_width = 18;
    }
    int divider_x = 1 + left_width;
    int story_x = divider_x + 2;
    int story_width = width - 1 - story_x;
    if (story_width < 1) {
        story_width = 1;
    }

    draw_text(6, 1, left_width, "最近发生", title_attr());
    draw_text(6, story_x, story_width, "剧情", title_attr());
    draw_vline(divider_x, 6, panel_bottom);

    int y = panel_top;
    for (int i = game->message_count - 1; i >= 0 && y <= panel_bottom; i--) {
        attr_t attr = (i == game->message_count - 1) ? title_attr() : A_NORMAL;
        attrset(attr);
        mvaddstr(y, 1, "›");
        y += draw_wrapped(y, 3, left_width - 3, panel_bottom - y + 1,
                          game->messages[i], attr);
    }

    if (game->story[0] != '\0') {
        draw_wrapped(panel_top, story_x, story_width,
                     panel_bottom - panel_top + 1, game->story, A_NORMAL);
    } else {
        draw_text(panel_top, story_x, story_width, "（暂无剧情）", A_DIM);
    }

    draw_hline(menu_sep_row);
    draw_text(menu_title_row, 1, width - 2, "选择行动", title_attr());

    int selected = state->selected;
    if (selected < 0) {
        selected = 0;
    }
    if (selected >= action_count) {
        selected = action_count > 0 ? action_count - 1 : 0;
    }

    char selected_reason[160] = "";
    bool selected_available = true;

    for (int i = 0; i < action_count; i++) {
        int row = actions_top + i;
        bool is_selected = (i == selected);
        char reason[160] = "";
        bool available = game_action_available(game, &actions[i], reason, sizeof(reason));
        if (is_selected) {
            selected_available = available;
            snprintf(selected_reason, sizeof(selected_reason), "%s", reason);
        }

        const content_action_text_t *text = content_action(actions[i].text_id);
        const char *action_name = text != NULL ? text->name : actions[i].text_id;
        char label[256];
        snprintf(label, sizeof(label), "%s%s",
                 action_name != NULL ? action_name : "",
                 available ? "" : "  [不可用]");
        attr_t attr;
        if (is_selected) {
            attr = A_REVERSE | A_BOLD;
            attrset(attr);
            mvhline(row, 0, ' ', width);
        } else if (!available) {
            attr = A_DIM;
        } else {
            attr = A_NORMAL;
        }
        draw_text(row, 1, width - 2, is_selected ? "›" : " ", attr);
        draw_text(row, 3, width - 4, label, attr);
    }

    char hint[GAME_MESSAGE_MAX + 64];
    attr_t hint_attr = A_DIM;
    hint[0] = '\0';
    if (state->confirm == UI_CONFIRM_QUIT) {
        snprintf(hint, sizeof(hint), "确定退出游戏？按 y 确认，其他键取消");
        hint_attr = warn_attr();
    } else if (state->confirm == UI_CONFIRM_LOAD) {
        snprintf(hint, sizeof(hint), "读取存档将覆盖当前进度，按 y 确认，其他键取消");
        hint_attr = warn_attr();
    } else if (state->notice[0] != '\0') {
        snprintf(hint, sizeof(hint), "%s", state->notice);
        hint_attr = state->notice_error ? danger_attr() : good_attr();
    } else if (!selected_available) {
        snprintf(hint, sizeof(hint), "不可用：%s", selected_reason);
        hint_attr = danger_attr();
    } else if (action_count > 0) {
        const content_action_text_t *text = content_action(actions[selected].text_id);
        const char *action_hint = text != NULL ? text->hint : "";
        snprintf(hint, sizeof(hint), "提示：%s",
                 action_hint != NULL ? action_hint : "");
    }
    draw_text(hint_row, 1, width - 2, hint, hint_attr);

    draw_text(help_row, 1, width - 2,
              "↑↓ 选择   Enter 确认   s 存档   l 读档   q 退出", A_DIM);
    refresh();
}

// 居中菜单。返回选中的序号；按 q 或取消时返回 -1。
static int ui_run_menu(const char *const *decor, int decor_count,
                       const char *const *items, int item_count,
                       const char *hint) {
    if (item_count <= 0) {
        return -1;
    }

    int selected = 0;
    for (;;) {
        if (COLS < UI_MIN_WIDTH || LINES < UI_MIN_HEIGHT) {
            draw_size_warning();
            int ch = getch();
            if (ch == 'q' || ch == 'Q' || ch == 3) {
                return -1;
            }
            continue;
        }

        erase();
        int block_height = decor_count + 1 + item_count;
        int top = (LINES - block_height) / 2;
        if (top < 1) {
            top = 1;
        }

        for (int i = 0; i < decor_count; i++) {
            if (decor[i][0] == '\0') {
                continue;
            }
            int line_width = text_width(decor[i]);
            int x = (COLS - line_width) / 2;
            if (x < 1) {
                x = 1;
            }
            draw_text(top + i, x, COLS - x, decor[i],
                      i == 0 ? title_attr() : A_NORMAL);
        }

        int items_top = top + decor_count + 1;
        for (int i = 0; i < item_count; i++) {
            int row = items_top + i;
            bool is_selected = (i == selected);
            attr_t attr = is_selected ? (A_REVERSE | A_BOLD) : A_NORMAL;
            if (is_selected) {
                attrset(attr);
                mvhline(row, 0, ' ', COLS);
            }
            int item_width = text_width(items[i]);
            int x = (COLS - item_width) / 2;
            if (x < 1) {
                x = 1;
            }
            draw_text(row, x, COLS - x, items[i], attr);
        }

        int hint_width = text_width(hint);
        int hint_x = (COLS - hint_width) / 2;
        if (hint_x < 1) {
            hint_x = 1;
        }
        draw_text(LINES - 1, hint_x, COLS - hint_x, hint, A_DIM);
        refresh();

        int ch = getch();
        if (ch == ERR || ch == KEY_RESIZE) {
            continue;
        }
        if (ch == KEY_UP) {
            selected = (selected + item_count - 1) % item_count;
        } else if (ch == KEY_DOWN) {
            selected = (selected + 1) % item_count;
        } else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
            return selected;
        } else if (ch == 'q' || ch == 'Q' || ch == 3) {
            return -1;
        }
    }
}

typedef enum title_choice {
    TITLE_START = 0,
    TITLE_CONTINUE,
    TITLE_QUIT
} title_choice_t;

static title_choice_t ui_title(game_t *continue_game) {
    char path[SAVE_PATH_MAX];
    char error[SAVE_ERROR_MAX] = "";
    char continue_label[160];
    char error_line[SAVE_ERROR_MAX + 32] = "";
    game_t loaded;
    bool has_save = save_default_path(path, sizeof(path)) && save_exists(path);
    bool save_valid = false;
    if (has_save) {
        save_valid = save_read(&loaded, path, error, sizeof(error));
    }

    const char *decor[5];
    int decor_count = 0;
    decor[decor_count++] = "TERMINAL CITY";
    decor[decor_count++] = "终 端 之 城";
    decor[decor_count++] = "────────────────────────";
    decor[decor_count++] = "在 24 小时里，活下去。";
    if (has_save && !save_valid) {
        snprintf(error_line, sizeof(error_line), "存档无法读取：%s", error);
        decor[decor_count++] = error_line;
    }

    const char *items[3];
    int item_count = 0;
    if (save_valid) {
        snprintf(continue_label, sizeof(continue_label),
                 "继续游戏（第 %d 天 %02d:%02d）",
                 loaded.day, loaded.minute / 60, loaded.minute % 60);
        items[item_count++] = continue_label;
    }
    items[item_count++] = "开始新的游戏";
    items[item_count++] = "退出游戏";

    int choice = ui_run_menu(decor, decor_count, items, item_count,
                             "↑↓ 选择   Enter 确认   q 退出");
    if (choice < 0) {
        return TITLE_QUIT;
    }
    if (save_valid) {
        if (choice == 0) {
            *continue_game = loaded;
            return TITLE_CONTINUE;
        }
        choice--;
    }
    if (choice == 0) {
        return TITLE_START;
    }
    return TITLE_QUIT;
}

// 返回 true 表示重新开始，false 表示退出。
static bool ui_game_over(const game_t *game) {
    char line1[128];
    char line2[160];
    snprintf(line1, sizeof(line1), "你撑到了第 %d 天。", game->day);
    snprintf(line2, sizeof(line2), "留下了 ¥%d，然后倒在了这座城里。",
             game->player.money);
    const char *decor[] = {"你倒下了", line1, line2};
    static const char *const items[] = {"重新开始", "退出游戏"};
    int choice = ui_run_menu(decor, 3, items, 2, "↑↓ 选择   Enter 确认");
    return choice == 0;
}

// 返回 0 表示游戏结束（死亡），返回 1 表示玩家主动退出。
static int ui_play_game(game_t *game) {
    ui_state_t state;
    memset(&state, 0, sizeof(state));

    for (;;) {
        if (game->game_over) {
            return 0;
        }
        if (COLS < UI_MIN_WIDTH || LINES < UI_MIN_HEIGHT) {
            draw_size_warning();
            int ch = getch();
            if (ch == 'q' || ch == 'Q' || ch == 3) {
                return 1;
            }
            continue;
        }

        draw_game(game, &state);
        int ch = getch();
        if (ch == ERR || ch == KEY_RESIZE) {
            continue;
        }
        state.notice[0] = '\0';
        state.notice_error = false;

        if (state.confirm != UI_CONFIRM_NONE) {
            ui_confirm_t pending = state.confirm;
            state.confirm = UI_CONFIRM_NONE;
            if (ch != 'y' && ch != 'Y') {
                continue;
            }
            if (pending == UI_CONFIRM_QUIT) {
                return 1;
            }
            if (pending == UI_CONFIRM_LOAD) {
                char path[SAVE_PATH_MAX];
                char error[SAVE_ERROR_MAX] = "";
                if (!save_default_path(path, sizeof(path))) {
                    ui_set_notice(&state, true, "读取失败：无法确定存档路径");
                } else {
                    game_t loaded;
                    if (save_read(&loaded, path, error, sizeof(error))) {
                        *game = loaded;
                        state.selected = 0;
                        ui_set_notice(&state, false, "已读取存档。");
                    } else {
                        ui_set_notice(&state, true, "读取失败：%s", error);
                    }
                }
            }
            continue;
        }

        if (ch == 's' || ch == 'S') {
            char path[SAVE_PATH_MAX];
            char error[SAVE_ERROR_MAX] = "";
            if (!save_default_path(path, sizeof(path))) {
                ui_set_notice(&state, true, "保存失败：无法确定存档路径");
            } else if (save_write(game, path, error, sizeof(error))) {
                ui_set_notice(&state, false, "进度已保存。");
            } else {
                ui_set_notice(&state, true, "保存失败：%s", error);
            }
            continue;
        }
        if (ch == 'l' || ch == 'L') {
            char path[SAVE_PATH_MAX];
            if (!save_default_path(path, sizeof(path))) {
                ui_set_notice(&state, true, "读取失败：无法确定存档路径");
            } else if (!save_exists(path)) {
                ui_set_notice(&state, true, "没有找到存档。");
            } else {
                state.confirm = UI_CONFIRM_LOAD;
            }
            continue;
        }
        if (ch == 'q' || ch == 'Q' || ch == 3) {
            state.confirm = UI_CONFIRM_QUIT;
            continue;
        }

        int count = 0;
        const action_t *actions = game_actions(game, &count);
        if (count <= 0) {
            continue;
        }
        if (state.selected < 0 || state.selected >= count) {
            state.selected = 0;
        }

        if (ch == KEY_UP) {
            state.selected = (state.selected + count - 1) % count;
        } else if (ch == KEY_DOWN) {
            state.selected = (state.selected + 1) % count;
        } else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
            const action_t *action = &actions[state.selected];
            char reason[160];
            if (!game_action_available(game, action, reason, sizeof(reason))) {
                ui_set_notice(&state, true, "无法执行：%s", reason);
                continue;
            }
            location_t previous = game->location;
            game_perform_action(game, action);
            if (game->game_over) {
                return 0;
            }
            if (game->location != previous) {
                state.selected = 0;
            } else {
                int new_count = 0;
                game_actions(game, &new_count);
                if (new_count > 0 && state.selected >= new_count) {
                    state.selected = new_count - 1;
                }
            }
        }
    }
}

int ui_run(void) {
    initscr();
    raw();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);
    scrollok(stdscr, FALSE);
    ui_init_colors();

    game_t game;
    title_choice_t choice = ui_title(&game);
    if (choice == TITLE_START) {
        game_init(&game);
    }

    if (choice != TITLE_QUIT) {
        for (;;) {
            int result = ui_play_game(&game);
            if (result != 0) {
                break;
            }
            if (!ui_game_over(&game)) {
                break;
            }
            game_init(&game);
        }
    }

    endwin();
    return 0;
}
