# 课程版顶层构建入口：统一 C++23 基线，按核心业务、存储与客户端分层组织目标。
# 各层源文件清单由子目录 CMakeLists 维护，本文件只做子目录装配与测试开关。

cmake_minimum_required(VERSION 4.2.3)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

project(GridYard VERSION 0.3.0 LANGUAGES CXX)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../third_party/sqlite ${CMAKE_CURRENT_BINARY_DIR}/sqlite)

find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2 Test)
# REQUIRES 让 Qt 一次性把 QML 模块相关策略设为当前版本口径：
# 资源前缀走 :/qt/qml/，子目录 QML 组件也生成 qmldir 条目
qt_standard_project_setup(REQUIRES 6.11)

# 核心业务层与存储层为纯 C++ 目标，由 core/ 一并建立
add_subdirectory(core)

# 客户端目标（可执行文件 + QML 模块）链接上面的纯 C++ 层
add_subdirectory(client)

enable_testing()
add_subdirectory(tests)
