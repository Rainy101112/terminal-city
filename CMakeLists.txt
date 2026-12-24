cmake_minimum_required(VERSION 3.16)

project(terminal_city VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(MSVC)
    set(TERMINAL_CITY_WARNINGS /W4)
else()
    set(TERMINAL_CITY_WARNINGS -Wall -Wextra -Wpedantic)
endif()

find_package(Python3 COMPONENTS Interpreter REQUIRED)

set(TERMINAL_CITY_CONTENT_JSON ${CMAKE_CURRENT_SOURCE_DIR}/data/content.json)
set(TERMINAL_CITY_CONTENT_GENERATOR ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_content.py)
set(TERMINAL_CITY_GENERATED_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated)
set(TERMINAL_CITY_CONTENT_C ${TERMINAL_CITY_GENERATED_DIR}/content_generated.c)
set(TERMINAL_CITY_CONTENT_H ${TERMINAL_CITY_GENERATED_DIR}/content_generated.h)

add_custom_command(
    OUTPUT ${TERMINAL_CITY_CONTENT_C} ${TERMINAL_CITY_CONTENT_H}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${TERMINAL_CITY_GENERATED_DIR}
    COMMAND ${Python3_EXECUTABLE} ${TERMINAL_CITY_CONTENT_GENERATOR}
            --input ${TERMINAL_CITY_CONTENT_JSON}
            --output-c ${TERMINAL_CITY_CONTENT_C}
            --output-h ${TERMINAL_CITY_CONTENT_H}
    DEPENDS ${TERMINAL_CITY_CONTENT_JSON} ${TERMINAL_CITY_CONTENT_GENERATOR}
    COMMENT "Generating content tables from data/content.json"
    VERBATIM
)
add_custom_target(content_generated
    DEPENDS ${TERMINAL_CITY_CONTENT_C} ${TERMINAL_CITY_CONTENT_H}
)

# 核心规则不依赖 curses，方便单独测试，也方便以后接入 SDL。
add_library(tc_core STATIC
    src/player.c
    src/game.c
    src/save.c
    src/content.c
    ${TERMINAL_CITY_CONTENT_C}
)
add_dependencies(tc_core content_generated)
target_include_directories(tc_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${TERMINAL_CITY_GENERATED_DIR}
)
target_compile_options(tc_core PRIVATE ${TERMINAL_CITY_WARNINGS})

# 中文界面需要宽字符版 curses（ncursesw / PDCursesW）。
set(CURSES_NEED_WIDE TRUE)
find_package(Curses REQUIRED)

add_executable(terminal-city
    src/main.c
    src/ui.c
)
target_link_libraries(terminal-city PRIVATE tc_core ${CURSES_LIBRARIES})
target_include_directories(terminal-city PRIVATE ${CURSES_INCLUDE_DIRS})
target_compile_options(terminal-city PRIVATE ${TERMINAL_CITY_WARNINGS})
add_dependencies(terminal-city content_generated)
target_compile_definitions(terminal-city PRIVATE
    TERMINAL_CITY_VERSION="${PROJECT_VERSION}"
)

include(CTest)
if(BUILD_TESTING)
    add_executable(terminal_city_tests tests/test_game.c)
    target_link_libraries(terminal_city_tests PRIVATE tc_core)
    target_compile_options(terminal_city_tests PRIVATE ${TERMINAL_CITY_WARNINGS})
    add_dependencies(terminal_city_tests content_generated)
    add_test(NAME terminal_city_tests COMMAND terminal_city_tests)

    add_executable(terminal_city_save_tests tests/test_save.c)
    target_link_libraries(terminal_city_save_tests PRIVATE tc_core)
    target_compile_options(terminal_city_save_tests PRIVATE ${TERMINAL_CITY_WARNINGS})
    add_dependencies(terminal_city_save_tests content_generated)
    add_test(NAME terminal_city_save_tests COMMAND terminal_city_save_tests)

    add_executable(terminal_city_content_tests tests/test_content.c)
    target_link_libraries(terminal_city_content_tests PRIVATE tc_core)
    target_compile_options(terminal_city_content_tests PRIVATE ${TERMINAL_CITY_WARNINGS})
    add_dependencies(terminal_city_content_tests content_generated)
    add_test(NAME terminal_city_content_tests COMMAND terminal_city_content_tests)
endif()
