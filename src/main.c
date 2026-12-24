#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <io.h>
#define TC_ISATTY _isatty
#define TC_FILENO _fileno
#else
#include <unistd.h>
#define TC_ISATTY isatty
#define TC_FILENO fileno
#endif

#include "ui.h"

#ifndef TERMINAL_CITY_VERSION
#define TERMINAL_CITY_VERSION "0.1.0"
#endif

static void print_usage(FILE *stream, const char *program) {
    fprintf(stream,
            "用法：%s [选项]\n"
            "\n"
            "Terminal City 终端之城 —— 在 24 小时里，活下去。\n"
            "\n"
            "选项：\n"
            "  -h, --help     显示本帮助\n"
            "  -v, --version  显示版本号\n",
            program);
}

int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage(stdout, argv[0]);
            return EXIT_SUCCESS;
        }
        if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--version") == 0) {
            printf("Terminal City %s\n", TERMINAL_CITY_VERSION);
            return EXIT_SUCCESS;
        }
        fprintf(stderr, "未知选项：%s\n\n", argv[i]);
        print_usage(stderr, argv[0]);
        return EXIT_FAILURE;
    }

    setlocale(LC_ALL, "");

    if (!TC_ISATTY(TC_FILENO(stdin)) || !TC_ISATTY(TC_FILENO(stdout))) {
        fprintf(stderr, "Terminal City 需要在交互式终端中运行。\n");
        return EXIT_FAILURE;
    }

    const char *term = getenv("TERM");
    if (term == NULL || term[0] == '\0' || strcmp(term, "dumb") == 0) {
        fprintf(stderr,
                "当前终端类型（TERM=%s）不支持 curses 交互界面。\n"
                "请换用支持方向键的终端，或设置 TERM=xterm-256color 后重试。\n",
                term != NULL ? term : "");
        return EXIT_FAILURE;
    }

    return ui_run();
}
