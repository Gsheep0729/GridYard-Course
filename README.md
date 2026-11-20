<div align="center">

# GridYard — 鸽邮

局域网双机单文件交接工具 · 课程版

| 项目版本 | v0.3.2 |
| :--- | :--- |

</div>

## 目录

- [核心特性](#核心特性)
- [技术栈](#技术栈)
- [从源码构建](#从源码构建)
- [开发路线](#开发路线)
- [文档索引](#文档索引)
- [团队](#团队)
- [许可证](#许可证)

## 核心特性

当前版本提供三栏窗口，显示程序版本、接收路径和检查结果；界面跟随系统深浅色主题。默认路径为 `~/GridYard/document`，启动时尝试创建接收目录；可在设置中输入绝对路径或选择目录后保存，可点击「重新检查」更新结果。目录存在仅表示检测到目录，不代表可写。

查询结果区分目录存在、路径缺失、其他文件对象和查询失败。`HOME` 未设置或为空时，程序尝试以当前工作目录代替用户主目录。

启动时监听 TCP 端口 35100。点击「发送文件」后输入对端 IP 地址和端口，选择本地文件；对方确认后开始传输。接收端检查大小和摘要，写入临时文件并避让同名文件，保存成功后发送回执。每端同时处理一笔任务，窗口显示当前或最近一笔的结果。

设置中可保存开发者模式开关并启动隔离实例；也可用 `--instance=1` 或 `--instance=2` 分别启动监听 35110、35120 的窗口。配置、日志、默认接收目录与数据库路径按实例区分。可在实例启动时追加 `--connect=127.0.0.1:35110` 向指定数字地址主动连接，结果写入本实例日志。设置页显示各项路径和监听状态。`--version` 和 `--help` 可在没有显示服务时输出版本和用法。终态写入各实例的 SQLite 数据库，可用任务卡中的会话标识查询历史；存储故障会提示历史可能缺失，不改变传输结果。任务卡显示已处理字节与进度，发送成功以对方保存回执为准；发送方和接收方可取消当前任务，等待确认时接收方可拒绝请求。

## 技术栈

| 类别 | 选型 |
| :--- | :--- |
| 语言标准 | C++23 |
| 界面 | Qt 6 Quick/QML |
| 构建系统 | CMake 4.2.3 及以上、Ninja |
| 编译器 | GCC 15 |
| 平台 | Linux |

## 从源码构建

### 环境要求

安装 GCC 15、CMake 4.2.3 及以上版本、Ninja 和 Qt 6.11。Qt 不在系统路径时通过 `CMAKE_PREFIX_PATH` 指定其安装前缀；以下示例使用本机路径，并将构建目录放在仓库之外。

### 构建与运行

```bash
cmake -S src -B ../gridyard-build -G Ninja \
    -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_PREFIX_PATH=/opt/QT/6.11.1/gcc_64
cmake --build ../gridyard-build
../gridyard-build/client/appGridYard
```

命令行查询版本可运行 `../gridyard-build/client/appGridYard --version`。窗口显示默认路径及检查结果；在外部改变路径后，可点击「重新检查」更新状态，关闭窗口即可退出。

### 运行测试

```bash
ctest --test-dir ../gridyard-build --no-tests=error --output-on-failure
python3 -B src/scripts/check_versions.py
python3 -B src/scripts/check_code_style.py
```

CTest 按顺序运行，不使用并行参数。

## 开发路线

课程版逐步完善单文件交接、传输历史、进度与双端取消。各阶段范围和验收条件见[课程版开发路线](doc/课程版开发路线.md)。

## 文档索引

| 文档 | 路径 |
| :--- | :--- |
| 需求规格说明书 | [PDF](doc/需求规格说明书.pdf) · [Markdown](doc/需求规格说明书.md) |
| 开发路线 | [课程版开发路线](doc/课程版开发路线.md) |
| 架构与心得 | [四层架构图](doc/diagrams/课程版四层架构.mmd) · [开发心得](doc/dev-manual/开发心得/开发心得_从架构设计到踩坑记录.md) |
| 版本记录 | [更新日志](CHANGELOG.md) |

## 团队

| 成员 | 分工 |
| :--- | :--- |
| 高扬 | 核心成员、全阶段参与、架构收口 |
| 冯春霖 | 网络、传输、多线程、持久化联调 |
| 杜若贤 | QML 界面、交互体验、可视化呈现 |

## 许可证

项目许可证见 [LICENSE](LICENSE)。内置 Boost.Asio 1.38.2 使用 [Boost Software License 1.0](third_party/asio/LICENSE_1_0.txt)，SQLite 3.45.0 属于公共领域，校验值见 [checksums.txt](third_party/checksums.txt)。
