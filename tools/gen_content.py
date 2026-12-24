#!/usr/bin/env python3
"""从 data/content.json 生成内嵌到游戏里的 C 数据表。

生成结果：
  - content_generated.h：文案键宏和内部数据表声明
  - content_generated.c：文案数据

生成时会校验 JSON 结构、ID、字段、文本长度和占位符格式。
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path
from typing import Any


SECTION_ORDER = ("locations", "actions", "stories", "messages", "labels", "reasons")
TEXT_SECTION_ORDER = ("labels", "stories", "messages", "reasons")
SECTION_PREFIX = {
    "locations": "LOCATION",
    "actions": "ACTION",
    "stories": "STORY",
    "messages": "MESSAGE",
    "labels": "LABEL",
    "reasons": "REASON",
}
MACRO_PREFIX = "CONTENT_KEY"

ID_PATTERN = re.compile(r"^[a-z][a-z0-9_]*(?:\.[a-z][a-z0-9_]*)*$")
SIMPLE_ID_PATTERN = re.compile(r"^[a-z][a-z0-9_]*$")
PLACEHOLDER_PATTERN = re.compile(r"^[a-z][a-z0-9_]*$")

# 这些字节上限需要与 C 侧的缓冲区保持一致。
MAX_ACTION_NAME_BYTES = 200
MAX_ACTION_SHORT_NAME_BYTES = 120
MAX_ACTION_HINT_BYTES = 240
MAX_ACTION_STORY_BYTES = 1023  # GAME_STORY_MAX - 1
MAX_LOCATION_NAME_BYTES = 100
MAX_LABEL_BYTES = 100
MAX_MESSAGE_BYTES = 255  # GAME_MESSAGE_MAX - 1
MAX_REASON_BYTES = 127   # 调用方的 reason 缓冲区为 128~160 字节
MAX_STORY_TEXT_BYTES = 1023  # GAME_STORY_MAX - 1


class ContentError(Exception):
    """内容校验失败。"""


def fail(message: str) -> None:
    raise ContentError(message)


def check_object(value: Any, where: str) -> dict[str, Any]:
    if not isinstance(value, dict):
        fail(f"{where} 必须是对象")
    if not value:
        fail(f"{where} 不能为空")
    return value


def check_id(value: str, where: str, simple: bool = False) -> None:
    pattern = SIMPLE_ID_PATTERN if simple else ID_PATTERN
    if pattern.fullmatch(value) is None:
        fail(f"{where} 的 ID “{value}” 无效（只允许小写字母、数字、下划线和“.”）")


def check_text(value: Any, where: str, max_bytes: int, allow_newline: bool) -> str:
    if not isinstance(value, str):
        fail(f"{where} 必须是字符串")
    if value == "":
        fail(f"{where} 不能为空")
    size = len(value.encode("utf-8"))
    if size > max_bytes:
        fail(f"{where} 为 {size} 字节，超过上限 {max_bytes} 字节")
    for char in value:
        code = ord(char)
        if char == "\n":
            if not allow_newline:
                fail(f"{where} 不能包含换行")
        elif code < 0x20 or code == 0x7F:
            fail(f"{where} 包含控制字符 U+{code:04X}")
    return value


def check_placeholders(value: str, where: str) -> None:
    index = 0
    while index < len(value):
        char = value[index]
        if char == "{":
            end = value.find("}", index + 1)
            if end == -1:
                fail(f"{where} 存在没有闭合的占位符")
            name = value[index + 1 : end]
            if PLACEHOLDER_PATTERN.fullmatch(name) is None:
                fail(f"{where} 的占位符 “{{{name}}}” 无效")
            index = end + 1
        elif char == "}":
            fail(f"{where} 存在没有对应左括号的 “}}”")
        else:
            index += 1


def check_fields(value: dict[str, Any], allowed: set[str], required: set[str],
                 where: str) -> None:
    unknown = set(value) - allowed
    if unknown:
        fail(f"{where} 包含未知字段：{', '.join(sorted(unknown))}")
    missing = required - set(value)
    if missing:
        fail(f"{where} 缺少字段：{', '.join(sorted(missing))}")


def make_macro(section: str, item_id: str) -> str:
    suffix = re.sub(r"[^A-Za-z0-9]+", "_", item_id).upper()
    return f"{MACRO_PREFIX}_{SECTION_PREFIX[section]}_{suffix}"


def c_string(value: str) -> str:
    output = ['"']
    for char in value:
        if char == "\\":
            output.append("\\\\")
        elif char == '"':
            output.append('\\"')
        elif char == "\n":
            output.append("\\n")
        elif char == "\r":
            output.append("\\r")
        elif char == "\t":
            output.append("\\t")
        else:
            output.append(char)
    output.append('"')
    return "".join(output)


def reject_duplicate_keys(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
    result: dict[str, Any] = {}
    for key, value in pairs:
        if key in result:
            fail(f"JSON 中存在重复的键 “{key}”")
        result[key] = value
    return result


def load_content(path: Path) -> dict[str, Any]:
    if not path.is_file():
        fail(f"找不到内容文件：{path}")
    try:
        with path.open("r", encoding="utf-8") as file:
            data = json.load(file, object_pairs_hook=reject_duplicate_keys)
    except json.JSONDecodeError as error:
        fail(f"JSON 解析失败：{error}")
    if not isinstance(data, dict):
        fail("内容文件顶层必须是对象")
    return data


def validate_content(data: dict[str, Any]) -> tuple[list[tuple[str, str]],
                                                    list[tuple[str, str, str, str, str]],
                                                    list[tuple[str, str]]]:
    unknown_sections = set(data) - set(SECTION_ORDER)
    if unknown_sections:
        fail(f"未知的顶层字段：{', '.join(sorted(unknown_sections))}")
    missing_sections = set(SECTION_ORDER) - set(data)
    if missing_sections:
        fail(f"缺少顶层字段：{', '.join(sorted(missing_sections))}")

    for section in SECTION_ORDER:
        check_object(data[section], section)

    locations = data["locations"]
    actions = data["actions"]

    text_entries: list[tuple[str, str]] = []
    action_entries: list[tuple[str, str, str, str, str]] = []
    location_entries: list[tuple[str, str]] = []
    macro_values: dict[str, str] = {}

    for location_id, location in locations.items():
        check_id(location_id, "locations", simple=True)
        check_fields(location, {"name"}, {"name"}, f"locations.{location_id}")
        name = check_text(location["name"], f"locations.{location_id}.name",
                          MAX_LOCATION_NAME_BYTES, allow_newline=False)
        location_entries.append((location_id, name))
        macro = make_macro("locations", location_id)
        if macro in macro_values:
            fail(f"宏名冲突：{macro}")
        macro_values[macro] = location_id

    for action_id, action in actions.items():
        check_id(action_id, "actions")
        where = f"actions.{action_id}"
        check_fields(action, {"name", "short_name", "hint", "story"},
                     {"name", "hint", "story"}, where)
        name = check_text(action["name"], f"{where}.name",
                          MAX_ACTION_NAME_BYTES, allow_newline=False)
        short_name = action.get("short_name", name)
        short_name = check_text(short_name, f"{where}.short_name",
                                MAX_ACTION_SHORT_NAME_BYTES, allow_newline=False)
        hint = check_text(action["hint"], f"{where}.hint",
                          MAX_ACTION_HINT_BYTES, allow_newline=False)
        story = check_text(action["story"], f"{where}.story",
                           MAX_ACTION_STORY_BYTES, allow_newline=True)
        action_entries.append((action_id, name, short_name, hint, story))
        macro = make_macro("actions", action_id)
        if macro in macro_values:
            fail(f"宏名冲突：{macro}")
        macro_values[macro] = action_id

    section_limits = {
        "stories": (MAX_STORY_TEXT_BYTES, False, True),
        "messages": (MAX_MESSAGE_BYTES, True, True),
        "labels": (MAX_LABEL_BYTES, False, False),
        "reasons": (MAX_REASON_BYTES, False, True),
    }

    for section in TEXT_SECTION_ORDER:
        items = data[section]
        max_bytes, allow_newline, is_template = section_limits[section]
        for item_id, text in items.items():
            check_id(item_id, section, simple=True)
            where = f"{section}.{item_id}"
            value = check_text(text, where, max_bytes, allow_newline)
            if is_template:
                check_placeholders(value, where)
            macro = make_macro(section, item_id)
            if macro in macro_values:
                fail(f"宏名冲突：{macro}")
            full_key = f"{section}.{item_id}"
            macro_values[macro] = full_key
            text_entries.append((full_key, value))

    return text_entries, action_entries, location_entries


def render_header(data: dict[str, Any]) -> str:
    """生成 content_generated.h。"""
    lines = [
        "/* 自动生成：由 tools/gen_content.py 从 data/content.json 生成，请勿手改。 */",
        "#ifndef TERMINAL_CITY_CONTENT_GENERATED_H",
        "#define TERMINAL_CITY_CONTENT_GENERATED_H",
        "",
        "#include <stddef.h>",
        "",
        '#include "content.h"',
        "",
        "/* 文案键。代码中用这些宏查询文案；缺少键会在编译期报错。 */",
    ]
    for section in SECTION_ORDER:
        items = data[section]
        lines.append(f"/* {section} */")
        for item_id in items:
            macro = make_macro(section, item_id)
            value = item_id if section in ("actions", "locations") else f"{section}.{item_id}"
            lines.append(f"#define {macro} {c_string(value)}")
        lines.append("")

    lines += [
        "typedef struct content_generated_text_entry {",
        "    const char *key;",
        "    const char *text;",
        "} content_generated_text_entry_t;",
        "",
        "typedef struct content_generated_location_entry {",
        "    const char *id;",
        "    const char *name;",
        "} content_generated_location_entry_t;",
        "",
        "extern const content_generated_text_entry_t content_generated_texts[];",
        "extern const size_t content_generated_texts_count;",
        "extern const content_generated_location_entry_t content_generated_locations[];",
        "extern const size_t content_generated_locations_count;",
        "extern const content_action_text_t content_generated_actions[];",
        "extern const size_t content_generated_actions_count;",
        "",
        "#endif /* TERMINAL_CITY_CONTENT_GENERATED_H */",
        "",
    ]
    return "\n".join(lines)


def render_source(text_entries: list[tuple[str, str]],
                  action_entries: list[tuple[str, str, str, str, str]],
                  location_entries: list[tuple[str, str]]) -> str:
    """生成 content_generated.c。"""
    lines = [
        "/* 自动生成：由 tools/gen_content.py 从 data/content.json 生成，请勿手改。 */",
        '#include "content_generated.h"',
        "",
        "const content_generated_text_entry_t content_generated_texts[] = {",
    ]
    for key, value in text_entries:
        section, item_id = key.split(".", 1)
        macro = make_macro(section, item_id)
        lines.append(f"    {{{macro}, {c_string(value)}}},")
    lines += [
        "};",
        "const size_t content_generated_texts_count =",
        "    sizeof(content_generated_texts) / sizeof(content_generated_texts[0]);",
        "",
        "const content_generated_location_entry_t content_generated_locations[] = {",
    ]
    for location_id, name in location_entries:
        lines.append(f"    {{{make_macro('locations', location_id)}, {c_string(name)}}},")
    lines += [
        "};",
        "const size_t content_generated_locations_count =",
        "    sizeof(content_generated_locations) / sizeof(content_generated_locations[0]);",
        "",
        "const content_action_text_t content_generated_actions[] = {",
    ]
    for action_id, name, short_name, hint, story in action_entries:
        macro = make_macro("actions", action_id)
        lines.append(
            f"    {{{macro}, {c_string(name)}, {c_string(short_name)}, "
            f"{c_string(hint)}, {c_string(story)}}},"
        )
    lines += [
        "};",
        "const size_t content_generated_actions_count =",
        "    sizeof(content_generated_actions) / sizeof(content_generated_actions[0]);",
        "",
    ]
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", required=True, type=Path, help="content.json 路径")
    parser.add_argument("--output-c", required=True, type=Path, help="生成的 .c 文件")
    parser.add_argument("--output-h", required=True, type=Path, help="生成的 .h 文件")
    args = parser.parse_args(argv)

    try:
        data = load_content(args.input)
        text_entries, action_entries, location_entries = validate_content(data)
        args.output_c.parent.mkdir(parents=True, exist_ok=True)
        args.output_h.parent.mkdir(parents=True, exist_ok=True)
        with args.output_h.open("w", encoding="utf-8", newline="\n") as file:
            file.write(render_header(data))
        with args.output_c.open("w", encoding="utf-8", newline="\n") as file:
            file.write(render_source(text_entries, action_entries, location_entries))
    except ContentError as error:
        print(f"gen_content.py: 错误：{error}", file=sys.stderr)
        return 1

    print(
        f"生成内容数据：{len(location_entries)} 个地点，{len(action_entries)} 个行动，"
        f"{len(text_entries)} 条文本"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
