#!/usr/bin/env python3
"""课程版源码风格守卫：覆盖十二条可自动判定的红线。

1. 客户端源码不得引入 Qt 网络类符号（网络由 Asio 承担）；
2. 文件头之外的注释不得出现 @brief/@param/@return 等类内 Doxygen 标签；
3. 头文件必须写 #pragma once；缺 pragma once 时，整文件被同名宏卫哨
   包住也算违规（已有 pragma once 时不再判卫哨，理由见下）；
4. 文件头不得残留 Change Log 段（逐版变更写在根目录 CHANGELOG.md）；
5. QML/JS 不得出现 MouseArea，交互统一用 TapHandler 等输入处理器；
6. QML property 名必须以小写字母开头，不得以下划线开头；
7. QML/JS 的 JavaScript 变量只允许 let 与 const，property var 是类型
   声明而非变量，不在此列；
8. 信号槽连接只用函数指针语法，禁 SIGNAL/SLOT 宏；
9. lambda connect 必须带上下文对象，禁三参数形态；
10. 重写虚函数必须同时写 virtual 与 override；
11. 指针初始化使用 nullptr，禁 NULL 与字面 0；
12. 不使用 connectSlotsByName 按对象名自动连接。

判定前先把每一行拆成「代码」与「注释」两部分：注释里出现的类名不算引用，
字符串里的文字不算注释，因此引号与注释两侧都不会互相误判。`#if 0` 区域内
的指令按无效处理。

判定口径的几处取舍：
- 文件头里提到 CHANGELOG.md 不算变更段：整行带冒号的标题直接识别，
  无冒号标题还须结合相同注释块中的段落边界或紧邻版本条目判断；
- 头文件的自动判定只看 #pragma once 是否缺失：已写 #pragma once 就放行，
  文件里出现 #ifndef/#if !defined 条件块（含延伸到文件尾的特性开关）都不报；
  没有 #pragma once 且整文件被同名宏卫哨包住时失败；
- 由此带来的限制：仅凭预处理指令结构，文件尾特性条件块与冗余的整文件卫哨
  完全同形，脚本无法自行区分。已写 #pragma once 又额外套一层整文件卫哨的
  情况会被放行，须由人工或独立扫描甄别；
- 文件头按课程规范带 @file 等字段：带 @file 的文档块即使被前置的空行、
  #pragma once、#include 或普通注释包住，也按文件头对待；没有 @file 的
  文档块不认作文件头，其中的标签仍按类内标签处理；
- 变更段检查不依赖上面的文件头识别：文件开头连续的注释与预处理区（直到
  第一行真正的代码）都在检查范围内，因此漏写 @file 的候选块里的真实
  Change Log 段同样会被拦下，调整注释顺序绕不过去。

扫描范围是 src/ 下的 C/C++ 与 QML/JS 源文件，构建产物目录自动跳过。
用法（仓库根目录）：python3 -B src/scripts/check_code_style.py [--root 目录]
退出码：0 通过；1 发现违规。
"""

import argparse
import re
import sys
from pathlib import Path

DEFAULT_ROOT = Path(__file__).resolve().parents[2]
SCAN_SUFFIXES = {".h", ".hpp", ".hxx", ".c", ".cc", ".cpp", ".cxx", ".qml", ".js"}
SKIP_DIRS = {"build", "build-ninja", "dist", "release", "node_modules", ".git"}

# Qt 网络头与类：网络层用 Asio，客户端出现这些符号即视为越界
RE_QT_NETWORK_HEADER = re.compile(r"#\s*include\s*<(QtNetwork|Q(Tcp|Udp|Host|Ssl|Network))[^>]*>")
RE_QT_NETWORK_SYMBOL = re.compile(
    r"\b(QAbstractSocket|QTcpSocket|QTcpServer|QUdpSocket|QLocalSocket|QLocalServer"
    r"|QSslSocket|QSslCertificate|QSslKey|QSslConfiguration"
    r"|QHostAddress|QHostInfo|QDnsLookup"
    r"|QNetworkAccessManager|QNetworkReply|QNetworkRequest|QNetworkInterface"
    r"|QNetworkConfiguration|QNetworkConfigurationManager|QNetworkProxy"
    r"|QNetworkProxyFactory|QNetworkDatagram|QNetworkCookie|QNetworkCookieJar)\b"
)
# 类内 Doxygen 标签：注释前缀形式很多，///、//!、///<、/**<、/*!、* 都要拦
RE_DOXYGEN_TAG = re.compile(r"(?://[/!]*<*|/\*+[*!<]*|\*+[!<]?)?[ \t]*@(brief|param|return)\b")
# 卫哨的两种开头写法，宏名放在第一组
RE_IFNDEF = re.compile(r"^\s*#\s*ifndef\s+([A-Za-z_]\w*)\s*$")
RE_IF_NOT_DEFINED = re.compile(r"^\s*#\s*if\s+!\s*defined\s*\(\s*([A-Za-z_]\w*)\s*\)\s*$")
RE_DEFINE_SAME = re.compile(r"^\s*#\s*define\s+([A-Za-z_]\w*)\b")
RE_CONDITIONAL_OPEN = re.compile(r"^\s*#\s*if(n?def)?\b")
RE_ENDIF = re.compile(r"^\s*#\s*endif\b")
RE_IF_ZERO = re.compile(r"^\s*#\s*if\s+0\s*$")
RE_PRAGMA_ONCE = re.compile(r"^\s*#\s*pragma\s+once\b")
# 文件头里的变更记录段：整行标题结合段落上下文识别
RE_CHANGE_LOG_SECTION = re.compile(r"(?i)^\s*(?:\*+|//)?\s*(?:change\s*log|变更历史)\s*([:：]?)\s*$")
RE_VERSION_ENTRY = re.compile(r"(?i)^\[?\s*v?\d+(?:\.\d+)+\b")
# 文件头允许被前置的包含指令包住，只用于定位注释块
RE_INCLUDE = re.compile(r"^\s*#\s*include\b")
# 课程要求 QML 禁用 MouseArea，统一用 TapHandler/DragHandler/HoverHandler
RE_MOUSE_AREA = re.compile(r"\bMouseArea\b")
# QML property 名必须小写字母开头，下划线开头不合规
RE_PRIVATE_PROPERTY = re.compile(r"\bproperty\s+[A-Za-z_][\w.]*\s+(_[A-Za-z_]\w*)")
# JavaScript 变量声明只认 let/const；property var 是类型，不是变量声明
RE_VAR_STATEMENT = re.compile(r"\bvar\s+[A-Za-z_$]")
# 信号槽只认函数指针语法，SIGNAL/SLOT 宏不允许出现
RE_SIGNAL_MACRO = re.compile(r"\b(SIGNAL|SLOT)\s*\(")
# 自动连接按对象名匹配，本仓一律显式 connect
RE_CONNECT_SLOTS_BY_NAME = re.compile(r"\bconnectSlotsByName\s*\(")
# 指针初始化用 nullptr；NULL 记号整体禁用
RE_NULL_TOKEN = re.compile(r"\bNULL\b")
RE_POINTER_ZERO_INIT = re.compile(
    r"(?<!\breturn\s)(?<!\bdelete\s)\b[A-Za-z_]\w*(?:::\w+)*(?:\s*<[^;{}()]*>)?"
    r"\s*\*\s*[A-Za-z_]\w*\s*=\s*(?:NULL|0)\b"
)
# 重写虚函数必须 virtual 与 override 双写
RE_OVERRIDE = re.compile(r"\boverride\b")
RE_VIRTUAL = re.compile(r"\bvirtual\b")
RE_CONNECT_CALL = re.compile(r"\bconnect\s*\(")
# 声明边界：遇到分号或花括号即认为上一段声明结束
RE_DECLARATION_BREAK = re.compile(r"[;{}]")


def lex_line(line: str, in_block_comment: bool):
    """把一行拆成（代码部分, 注释部分, 行末是否仍在块注释内）

    代码部分去掉注释与字符串内容，注释部分只保留注释文字。这样注释里的
    类名不会被当成真实引用，字符串里的话语也不会被当成注释。
    """
    code = []
    comment = []
    state = "block" if in_block_comment else "code"
    quote = ""
    index = 0
    length = len(line)
    while index < length:
        char = line[index]
        if state == "block":
            if char == "*" and index + 1 < length and line[index + 1] == "/":
                comment.append("*/")
                index += 2
                state = "code"
                continue
            comment.append(char)
            index += 1
            continue
        if state == "string":
            if char == "\\" and index + 1 < length:
                index += 2
                continue
            if char == quote:
                index += 1
                state = "code"
                continue
            index += 1
            continue
        if char == "/" and index + 1 < length and line[index + 1] == "/":
            comment.append(line[index:])
            index = length
            continue
        if char == "/" and index + 1 < length and line[index + 1] == "*":
            comment.append("/*")
            index += 2
            state = "block"
            continue
        if char in "\"'`":
            quote = char
            code.append(char)
            index += 1
            state = "string"
            continue
        code.append(char)
        index += 1
    return "".join(code), "".join(comment), state == "block"


def analyze_text(text: str):
    """逐行调用 lex_line，返回（代码行列表, 注释行列表）"""
    code_lines = []
    comment_lines = []
    in_block = False
    for line in text.splitlines():
        code, comment, in_block = lex_line(line, in_block)
        code_lines.append(code)
        comment_lines.append(comment)
    return code_lines, comment_lines


def live_code_lines(code_lines: list) -> list:
    """去掉 #if 0 区域里的行，返回 (行号, 代码) 列表

    条件为字面 0 的分支整段视为死代码，其中的指令不参与判定；其他条件
    一律按有效处理，避免把正常条件编译误判为不需要的代码。
    """
    result = []
    if_depth = 0
    dead_from = -1
    for index, code in enumerate(code_lines, 1):
        stripped = code.strip()
        if stripped and dead_from < 0:
            result.append((index, stripped))
        if RE_IF_ZERO.match(stripped):
            if_depth += 1
            if dead_from < 0:
                dead_from = if_depth
            continue
        if RE_CONDITIONAL_OPEN.match(stripped):
            if_depth += 1
            continue
        if RE_ENDIF.match(stripped):
            if if_depth > 0:
                if dead_from == if_depth:
                    dead_from = -1
                if_depth -= 1
            continue
    return result


def has_pragma_once(code_lines: list) -> bool:
    """是否写了有效的 #pragma once（注释内与 #if 0 内不算）"""
    return any(RE_PRAGMA_ONCE.match(code) for _, code in live_code_lines(code_lines))


def has_include_guard(code_lines: list) -> bool:
    """判断文件是否被三段式宏卫哨包住

    要求第一段有效代码是 #ifndef NAME 或 #if !defined(NAME)，紧接同名
    #define，且配对的 #endif 是最后一段有效代码。只在文件中间出现的同名宏
    属于条件编译或默认值，不算卫哨。

    文件尾的特性条件块与冗余整文件卫哨在指令结构上完全同形，
    本函数无法区分，调用方须先用 #pragma once 是否存在作前置判断。
    """
    body = live_code_lines(code_lines)
    if len(body) < 3:
        return False

    first_index, first_line = body[0]
    match = RE_IFNDEF.match(first_line) or RE_IF_NOT_DEFINED.match(first_line)
    if match is None:
        return False
    guard_name = match.group(1)

    second_index, second_line = body[1]
    define_match = RE_DEFINE_SAME.match(second_line)
    if define_match is None or define_match.group(1) != guard_name:
        return False
    if second_index <= first_index:
        return False

    depth = 0
    closing_index = -1
    for index, line in body:
        if index < first_index:
            continue
        if RE_CONDITIONAL_OPEN.match(line):
            depth += 1
            continue
        if RE_ENDIF.match(line):
            depth -= 1
            if depth == 0:
                closing_index = index
                break

    if closing_index < 0:
        return False
    return body[-1][0] == closing_index


def leading_region_end_line(code_lines: list, comment_lines: list) -> int:
    """返回文件开头注释与预处理行的末行行号（1 起），没有时返回 0

    这段区域由空行、预处理行与注释组成，遇到第一行真正的代码就停止。
    变更段检查覆盖整个区域，目的是让排在前置 include 或备注之后、又漏写
    @file 的候选文档块也逃不掉，避免调整注释顺序就能绕过防线。
    """
    last = 0
    for index, code in enumerate(code_lines, 1):
        stripped = code.strip()
        if not stripped or stripped.startswith("#"):
            if stripped or comment_lines[index - 1].strip():
                last = index
            continue
        break
    return last


def header_change_log_line(comment_lines: list, code_lines: list) -> int:
    """返回文件开头注释区里变更记录小标题的行号（1 起），没有时返回 0

    只看注释文字，因此字符串里被折行写出的 `* Change Log:` 不会被误判；
    只认整行就是小标题的写法，`* 变更历史：见根目录 CHANGELOG.md。` 属正文引用。
    """
    end_line = leading_region_end_line(code_lines, comment_lines)
    if end_line <= 0:
        return 0
    # 仅相邻且属于同一块注释（或连续行注释）的文字能构成同一段。
    groups = []
    group = 0
    in_block = False
    previous_line_comment = False
    for comment in comment_lines[:end_line]:
        stripped = comment.strip()
        line_comment = stripped.startswith("//") and not in_block
        if not in_block and not (line_comment and previous_line_comment):
            group += 1
        groups.append(group)
        if not in_block and stripped.startswith("/*"):
            in_block = "*/" not in stripped
        elif in_block and "*/" in stripped:
            in_block = False
        previous_line_comment = line_comment

    def adjacent_text(index: int, neighbor: int) -> str:
        if neighbor < 0 or neighbor >= end_line or groups[index] != groups[neighbor]:
            return ""
        text = comment_lines[neighbor].strip().removesuffix("*/").strip()
        return re.sub(r"^(?://+|/\*+|\*+)[!<]?\s*", "", text).strip()

    for index, comment in enumerate(comment_lines[:end_line]):
        match = RE_CHANGE_LOG_SECTION.match(comment)
        if not match:
            continue
        before = adjacent_text(index, index - 1)
        after = adjacent_text(index, index + 1)
        if match.group(1) or not before or not after or RE_VERSION_ENTRY.match(after):
            return index + 1
    return 0


def header_end_line(text: str) -> int:
    """返回文件头注释块结束行号（1 起），没有可识别的文件头时返回 0

    课程规范的文件头带 @file 字段，因此只认带 @file 的文档块：它即使被
    前置的空行、#pragma once、#include 与普通注释包住也按文件头对待。
    没有 @file 的文档块不认作文件头，其中的标签仍按类内标签检查。
    """
    lines = text.splitlines()
    index = 0
    has_prefix = False
    while index < len(lines):
        stripped = lines[index].strip()
        if not stripped:
            index += 1
            continue
        if RE_PRAGMA_ONCE.match(lines[index]) or RE_INCLUDE.match(lines[index]) or stripped.startswith("//"):
            has_prefix = True
            index += 1
            continue
        if stripped.startswith("/**") and not stripped.startswith("/**<"):
            close = -1
            for scan in range(index, len(lines)):
                if "*/" in lines[scan]:
                    close = scan
                    break
            if close < 0:
                return 0
            block = "\n".join(lines[index : close + 1])
            # 带 @file 标识就是文件头，前面有多少前缀都认；没有标识时只认
            # 位于文件最前面的那一块，避免把代码中间的文档注释当文件头
            if "@file" in block or not has_prefix:
                return close + 1
            return 0
        if stripped.startswith("/*"):
            closed = -1
            for scan in range(index, len(lines)):
                if "*/" in lines[scan]:
                    closed = scan
                    break
            if closed < 0:
                return 0
            has_prefix = True
            index = closed + 1
            continue
        return 0
    return 0


def check_qml_script(relative: Path, code_lines: list) -> list:
    """QML/JS 专属规则：禁 MouseArea、property 下划线、非 property var 的 var"""
    errors = []
    for number, code in enumerate(code_lines, 1):
        if RE_MOUSE_AREA.search(code):
            errors.append(
                f"{relative}:{number}: 使用 MouseArea，改用 TapHandler 等输入处理器: {code.strip()}"
            )
        for match in RE_PRIVATE_PROPERTY.finditer(code):
            errors.append(f"{relative}:{number}: property 名不得以下划线开头: {match.group(0).strip()}")
        if "property var" not in code and RE_VAR_STATEMENT.search(code):
            errors.append(
                f"{relative}:{number}: JavaScript 变量应使用 let 或 const，禁用 var: {code.strip()}"
            )
    return errors


def call_arguments(text: str, open_index: int):
    """从 text 的左括号位置起切出顶层逗号分隔的实参列表，未闭合时返回 None"""
    depth = 0
    arguments = []
    current = []
    index = open_index
    while index < len(text):
        char = text[index]
        if char == "(":
            depth += 1
            if depth == 1:
                index += 1
                continue
        elif char == ")":
            depth -= 1
            if depth == 0:
                arguments.append("".join(current))
                return arguments
        elif char == "," and depth == 1:
            arguments.append("".join(current))
            current = []
            index += 1
            continue
        current.append(char)
        index += 1
    return None


def declaration_text(live_lines: list, position: int) -> str:
    """向前回溯到声明边界，拼出包含 position 行的整段声明文字"""
    text = live_lines[position][1]
    back = position - 1
    while back >= 0 and not RE_DECLARATION_BREAK.search(live_lines[back][1]):
        text = live_lines[back][1] + " " + text
        back -= 1
    return text


def check_cpp_audit(relative: Path, code_lines: list) -> list:
    """C++ 专属规则：信号槽宏、lambda 上下文、虚函数双写与指针初始化"""
    errors = []
    live = live_code_lines(code_lines)
    for position, (number, code) in enumerate(live):
        if RE_SIGNAL_MACRO.search(code):
            errors.append(
                f"{relative}:{number}: 使用 SIGNAL/SLOT 宏，改用函数指针 connect: {code}"
            )
        if RE_CONNECT_SLOTS_BY_NAME.search(code):
            errors.append(
                f"{relative}:{number}: 使用 connectSlotsByName 自动连接，改为显式 connect: {code}"
            )
        if RE_NULL_TOKEN.search(code) or RE_POINTER_ZERO_INIT.search(code):
            errors.append(
                f"{relative}:{number}: 指针初始化不得使用 NULL 或 0，应使用 nullptr: {code}"
            )
        if RE_OVERRIDE.search(code) and not RE_VIRTUAL.search(declaration_text(live, position)):
            errors.append(
                f"{relative}:{number}: 重写虚函数缺少 virtual，应同时写 virtual 与 override: {code}"
            )
    for position, (number, code) in enumerate(live):
        if not RE_CONNECT_CALL.search(code):
            continue
        text = code
        following = position + 1
        while text.count("(") > text.count(")") and following < len(live):
            text += " " + live[following][1]
            following += 1
        match = RE_CONNECT_CALL.search(text)
        arguments = call_arguments(text, text.index("(", match.start()))
        if arguments is None:
            continue
        for index, argument in enumerate(arguments):
            if argument.strip().startswith("["):
                if index < 3:
                    errors.append(
                        f"{relative}:{number}: lambda connect 缺少上下文对象，应在信号后传 this: {code}"
                    )
                break
    return errors


def check_file(path: Path, root: Path) -> list:
    """扫描单个文件，返回违规描述列表"""
    errors = []
    relative = path.relative_to(root)
    text = path.read_text(encoding="utf-8", errors="ignore")
    code_lines, comment_lines = analyze_text(text)
    body_start = header_end_line(text)

    change_log_line = header_change_log_line(comment_lines, code_lines)
    if change_log_line:
        errors.append(
            f"{relative}:{change_log_line}: 文件头包含 Change Log 段，逐版变更应写入 CHANGELOG.md"
        )

    if path.suffix in {".h", ".hpp", ".hxx"}:
        if not has_pragma_once(code_lines):
            # 已有 pragma once 时不再校验卫哨：文件尾的特性条件块与冗余
            # 整文件卫哨在指令结构上同形，脚本无法自行区分
            if has_include_guard(code_lines):
                errors.append(f"{relative}: 头文件用三段式宏卫哨包住整个文件，应改为 #pragma once")
            else:
                errors.append(f"{relative}: 头文件缺少 #pragma once")

    for number, code in enumerate(code_lines, 1):
        if RE_QT_NETWORK_HEADER.search(code) or RE_QT_NETWORK_SYMBOL.search(code):
            errors.append(f"{relative}:{number}: 引入 Qt 网络类符号，网络层应使用 Asio: {code.strip()}")
        if number <= body_start:
            continue
        comment = comment_lines[number - 1]
        code = code_lines[number - 1].strip()
        # 行首以星号开头的注释体不属于块注释时也按注释看，与块注释写法等价
        stray = code if code.startswith(("*", "@")) else ""
        if RE_DOXYGEN_TAG.search(comment) or RE_DOXYGEN_TAG.search(stray):
            detail = (comment.strip() or stray)
            errors.append(f"{relative}:{number}: 类内出现 Doxygen 标签，改用 // 说明: {detail}")

    if path.suffix in {".h", ".hpp", ".hxx", ".c", ".cc", ".cpp", ".cxx"}:
        errors.extend(check_cpp_audit(relative, code_lines))

    if path.suffix in {".qml", ".js"}:
        errors.extend(check_qml_script(relative, code_lines))

    return errors


def iter_sources(root: Path):
    """遍历 src/ 下的源码文件，跳过构建产物目录"""
    source_root = root / "src"
    for path in source_root.rglob("*"):
        if not path.is_file() or path.suffix not in SCAN_SUFFIXES:
            continue
        if any(part in SKIP_DIRS for part in path.relative_to(root).parts):
            continue
        yield path


def main() -> int:
    parser = argparse.ArgumentParser(description="课程版源码风格守卫")
    parser.add_argument("--root", type=Path, default=DEFAULT_ROOT, help="仓库根目录，默认为脚本所在仓")
    args = parser.parse_args()

    root = args.root.resolve()
    if not (root / "src").is_dir():
        print(f"未找到源码目录：{root / 'src'}")
        return 1

    errors = []
    scanned = 0
    for path in iter_sources(root):
        scanned += 1
        errors.extend(check_file(path, root))

    if errors:
        print(f"风格检查未通过，共 {len(errors)} 处违规（扫描 {scanned} 个文件）：")
        for error in errors:
            print(f"  - {error}")
        return 1

    print(f"风格检查通过：扫描 {scanned} 个文件，未发现违规")
    return 0


if __name__ == "__main__":
    sys.exit(main())
