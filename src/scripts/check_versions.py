#!/usr/bin/env python3
"""核对课程版版本声明与更新日志的一致性。

校验范围是课程版的三段数字版本：src/CMakeLists.txt 的 project VERSION 为
权威来源，src/client/main.cpp 的应用版本、README.md 的项目版本行和
src/scripts/PKGBUILD 的 pkgver 三处必须与之一致；根目录 CHANGELOG.md 必须
以该版本作为首条更新记录。

源码文件头的 @version 只表明该文件编写时的版本，升版时不要求改写，因此脚本
不扫描文件头，也不据此判断失败。

用法（仓库根目录）：python3 -B src/scripts/check_versions.py [--root 目录]
退出码：0 全部一致；1 存在缺失、格式错误或不一致。
"""

import argparse
import re
import sys
from pathlib import Path

# 从脚本位置推到仓库根目录，供不带参数运行
DEFAULT_ROOT = Path(__file__).resolve().parents[2]

# 三段数字版本，拒绝两位段、预发布后缀与构建元数据
VERSION_PATTERN = r"\d+\.\d+\.\d+"

RE_PROJECT = re.compile(rf"project\(\s*GridYard\s+VERSION\s+({VERSION_PATTERN})(?=\s|\))")
RE_APP_VERSION = re.compile(rf'setApplicationVersion\(\s*"({VERSION_PATTERN})"\s*\)')
RE_README_VERSION = re.compile(rf"\|\s*项目版本\s*\|\s*v({VERSION_PATTERN})\s*\|")
RE_PKGBUILD_VERSION = re.compile(rf"^pkgver=({VERSION_PATTERN})\s*$", re.MULTILINE)
RE_CHANGELOG_ENTRY = re.compile(rf"^##\s*\[v({VERSION_PATTERN})\]\s+-\s+\d{{4}}-\d{{2}}-\d{{2}}\s*$", re.MULTILINE)


def read_text(path: Path) -> str:
    """按 UTF-8 读取文件，缺失时返回空串"""
    try:
        return path.read_text(encoding="utf-8")
    except FileNotFoundError:
        return ""


def single_match(path: Path, pattern: re.Pattern, label: str, errors: list) -> str:
    """取出唯一一处版本号，缺失或重复都记为错误"""
    text = read_text(path)
    if not text:
        errors.append(f"{path}: 文件缺失或为空，无法读取{label}")
        return ""
    found = pattern.findall(text)
    if not found:
        errors.append(f"{path}: 未找到{label}（应为三段数字版本）")
        return ""
    if len(found) > 1:
        errors.append(f"{path}: {label}重复出现 {len(found)} 次")
        return ""
    return found[0]


def collect(root: Path, errors: list) -> str:
    """汇总四处声明与更新日志条目，返回权威版本"""
    cmake_path = root / "src" / "CMakeLists.txt"
    main_path = root / "src" / "client" / "main.cpp"
    readme_path = root / "README.md"
    pkgbuild_path = root / "src" / "scripts" / "PKGBUILD"
    changelog_path = root / "CHANGELOG.md"

    authoritative = single_match(cmake_path, RE_PROJECT, "工程版本声明", errors)
    declarations = {
        "src/client/main.cpp": single_match(main_path, RE_APP_VERSION, "应用版本声明", errors),
        "README.md": single_match(readme_path, RE_README_VERSION, "项目版本行", errors),
        "src/scripts/PKGBUILD": single_match(pkgbuild_path, RE_PKGBUILD_VERSION, "包版本声明", errors),
    }

    for path, version in declarations.items():
        if version and authoritative and version != authoritative:
            errors.append(f"{path}: 版本 {version} 与工程版本 {authoritative} 不一致")

    changelog_text = read_text(changelog_path)
    if not changelog_text:
        errors.append(f"{changelog_path}: 更新日志缺失或为空")
    elif authoritative:
        headings = re.findall(r"^##[ \t]+.*$", changelog_text, re.MULTILINE)
        first = RE_CHANGELOG_ENTRY.fullmatch(headings[0]) if headings else None
        if not first or first.group(1) != authoritative:
            errors.append(f"{changelog_path}: 首条应为 ## [v{authoritative}] - YYYY-MM-DD")
        elif RE_CHANGELOG_ENTRY.findall(changelog_text).count(authoritative) > 1:
            errors.append(f"{changelog_path}: 版本 {authoritative} 重复出现")

    return authoritative


def main() -> int:
    parser = argparse.ArgumentParser(description="核对课程版四处版本声明与更新日志条目")
    parser.add_argument("--root", type=Path, default=DEFAULT_ROOT, help="仓库根目录，默认为脚本所在仓")
    args = parser.parse_args()

    errors: list = []
    version = collect(args.root.resolve(), errors)

    if errors:
        print(f"版本检查未通过，共 {len(errors)} 处问题：")
        for error in errors:
            print(f"  - {error}")
        return 1

    print(f"版本检查通过：四处声明与更新日志条目均为 v{version}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
