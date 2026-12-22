<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="src/client/icons/gridyard-dark.svg"/>
  <source media="(prefers-color-scheme: light)" srcset="src/client/icons/gridyard-light.svg"/>
  <img src="src/client/icons/gridyard.png" width="128" alt="GridYard 鸽邮应用图标"/>
</picture>

# GridYard（鸽邮）

**局域网点对点单文件传输桌面程序 · 课程版**

[![Platform](https://img.shields.io/badge/Platform-Linux-blue)](#技术栈)
[![C++23](https://img.shields.io/badge/C%2B%2B-23-blue)](#技术栈)
[![Qt](https://img.shields.io/badge/Qt-6.11-green)](#技术栈)
[![License](https://img.shields.io/badge/License-Custom-blue)](LICENSE)

</div>

| 项目版本 | v1.2.0 |
| :--- | :--- |

GridYard（鸽邮）用于在同一局域网内的两台 Linux 主机之间直传单个文件，无需账号体系或中转服务器。发送方填写对端 IPv4 地址与监听端口并选定文件，接收方核对来源、文件名和大小后决定接收或拒绝；传输过程中两端实时显示字节进度并支持随时取消，接收端核对字节数和 SHA-256 摘要通过后再保存文件、回送回执，两端各自把最终状态写入独立的 SQLite 历史库。

> 本课程版聚焦单文件点对点交接，不包含局域网 UDP 自动发现、持久设备列表、文字聊天、整目录传输和系统托盘功能。当前测试与验证记录见[交付验收摘要](doc/05-测试资料/交付验收摘要.md)。

---

## 目录

- [应用截图](#应用截图)
- [主要功能](#主要功能)
- [技术栈](#技术栈)
- [从源码构建](#从源码构建)
- [单机双实例测试](#单机双实例测试)
- [双机演示](#双机演示)
- [系统架构](#系统架构)
- [文件传输流程](#文件传输流程)
- [运行时数据目录](#运行时数据目录)
- [仓库目录结构](#仓库目录结构)
- [约束与说明](#约束与说明)
- [文档索引](#文档索引)
- [团队分工](#团队分工)
- [许可证](#许可证)

---

## 应用截图

主界面延续三栏布局，从左到右依次显示导航菜单、接收目录入口与设备列表、选中会话及当前传输任务卡。

![课程版窗口及已完成的文件传输](doc/05-测试资料/截图/课程版传输完成.png)

---

## 主要功能

- 手填对端 IPv4 地址和端口直接建连发文件，默认实例监听 TCP `35100` 端口。
- 启动时自动准备接收目录，可在偏好设置里修改并保存接收路径，也可只读重新检查目录状态。
- 接收端按流增量计算 SHA-256，先写入隐藏临时文件，核对大小和摘要无误后硬链接发布；目标目录若已有同名文件，自动按 `文件名 (n).扩展名` 顺序避让而不覆盖原文件。
- 传输期间双方任务卡实时更新已处理字节与百分比，任意一端均可取消，无网络进展满 30 秒自动超时结束。
- 每端独立维护 SQLite `transfer_history` 表记录每次传输终态，可通过任务卡上的会话标识追溯历史。
- 支持 `--instance=1..9` 多实例隔离启动，并在偏好设置中提供开发者模式，方便在同一台电脑上拉起测试实例做回环联调。

---

## 技术栈

| 类别 | 选型 |
| :--- | :--- |
| 语言标准 | C++23 |
| 界面框架 | Qt 6 Quick / QML |
| 网络层 | Boost.Asio 1.38.2（随源码提供） |
| 本地存储 | SQLite 3.45.0（随源码提供） |
| 摘要校验 | PicoSHA2 增量 SHA-256（随源码提供） |
| 构建工具 | CMake 4.2.3+、Ninja、GCC 15 |
| 运行平台 | Linux（X11 桌面环境） |

---

## 从源码构建

### 构建与运行

需要提前安装 GCC 15、CMake 4.2.3+、Ninja 与 Qt 6.11。若 Qt 不在系统默认搜索路径下，通过 `CMAKE_PREFIX_PATH` 指定路径即可。建议把构建目录建在仓库之外：

```bash
cmake -S src -B ../gridyard-build -G Ninja \
    -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_PREFIX_PATH=/opt/QT/6.11.1/gcc_64
cmake --build ../gridyard-build
../gridyard-build/client/appGridYard
```

可通过 `../gridyard-build/client/appGridYard --version` 查看版本号，该参数在无图形环境的终端中也可直接运行。

### 运行测试与检查

```bash
ctest --test-dir ../gridyard-build --no-tests=error --output-on-failure
python3 -B src/scripts/check_versions.py
python3 -B src/scripts/check_code_style.py
```

`ctest` 按串行方式依次运行全部单元与集成测试（若环境变量设置了 `CTEST_PARALLEL_LEVEL`，运行前需先取消）。Arch/Manjaro 打包脚本与部署说明见 [PKGBUILD](src/scripts/PKGBUILD) 和 [Manjaro 打包与部署指南](doc/04-项目交付/Manjaro打包与部署指南.md)。

---

## 单机双实例测试

在一台 Linux 主机上可以同时启动两个编号实例互发文件：

```bash
../gridyard-build/client/appGridYard --instance=1 &
../gridyard-build/client/appGridYard --instance=2 &
```

| 窗口 | 本机地址 | 监听端口 | 默认接收目录 |
| :--- | :--- | :--- | :--- |
| 实例 1 | `127.0.0.1` | `35110` | `~/GridYard/instance-1/document` |
| 实例 2 | `127.0.0.1` | `35120` | `~/GridYard/instance-2/document` |

更详细的双向操作与故障排查见[单机双实例测试手册](doc/05-测试资料/单机双实例测试手册.md)。启动参数 `--connect=127.0.0.1:端口` 仅用于探测端口可达性，发送文件时会重新发起连接。

### 开发者模式（默认开启）

首次运行尚无配置文件时，开发者模式默认处于开启状态：普通实例启动约两秒后会自动拉起一个编号测试实例，并列在中栏「本机测试实例」列表中供直接点击发送。若再次无参数启动普通实例，第二个进程会弹出提示并将已运行窗口置前，不会破坏单实例锁。

在「偏好设置 · 开发者模式」中可以手动启动新实例、管理已停止实例的目录数据，或清空当前实例的数据库与日志缓存（接收目录中已保存的文件不会被删除）。关闭开发者开关并保存后，已拉起的测试实例会随之退出，主窗口重启后保持关闭状态（`developer=0`）。

---

## 双机演示

1. 在两台局域网互通的 Linux 主机上构建同一版本源码，核对 `appGridYard --version` 一致，分别确认本机监听端口（普通实例默认 `35100`）与接收目录可写。
2. 发送方点击「添加设备」填入接收方 IPv4 地址与端口，选择文件后点击「发送文件」；接收方在弹窗中核对名称与大小并选择「接收」。
3. 待两端状态变为「已完成」后，分别对源文件和接收目录中的文件执行 `sha256sum` 比对摘要；记录任务卡上的会话标识，重启程序后在「查询历史」中输入该标识核对终态记录。
4. 可另测一次「拒绝接收」、传输途中任意一端点击「取消」，以及写入中途直接关闭窗口并确认退出，检查临时半成品清理和后续重新发送是否正常。

---

## 系统架构

整个工程分为四层，界面层与控制层使用 Qt，核心业务层、存储层与网络反应器完全采用纯 C++23 编写，不依赖 Qt 头文件。主线程只负责 QML 渲染与状态分发，阻塞文件和摘要计算交给 `FileWorker`，网络收发与状态机推进交给 `TransferWorker` 内的 `NetReactor`，历史写库和日志由 `StorageWorker` 在独立线程串行完成。

```mermaid
graph TD
    UI["表现层（Main.qml / ui/*.qml）"]
    APP["应用逻辑层（AppController 与三个 Worker）"]
    CORE["核心业务层（TransferService / ReceiveDesk）"]
    DATA["数据与基础设施层（StorageBroker / 文件 / SQLite / NetReactor）"]

    UI --> APP
    APP --> CORE
    APP --> DATA
    CORE --> DATA
```

完整类关系与依赖方向见[四层架构图](doc/01-设计模型/导出图/04-类图-课程版四层架构.png)。

---

## 文件传输流程

```mermaid
sequenceDiagram
    participant A as 发送方
    participant B as 接收方
    A->>B: 发起连接并发送单文件请求（含摘要）
    B-->>A: 接收或拒绝决定
    A->>B: 接收后分块发送文件数据
    B->>B: 写入隐藏临时文件并增量校验
    B->>B: 核对摘要并通过同名避让硬链接发布
    B-->>A: 回送保存回执
```

每台实例同一时间只受理一笔传输任务；接收端只有在文件实际落盘保存成功后才向发送端回送保存回执，发送端收到有效回执后才显示完成。详细消息时序与任务状态流转见[单文件收发时序图](doc/01-设计模型/导出图/05-时序图-单文件收发.png)与[单个传输任务状态图](doc/01-设计模型/导出图/06-状态图-单个传输任务状态.png)。

---

## 运行时数据目录

普通实例（`default`）默认接收目录为 `~/GridYard/document`，配置、日志和 SQLite 数据库分别保存在 `$XDG_CONFIG_HOME/GridYard/default/settings.conf`、`$XDG_STATE_HOME/GridYard/default/gridyard.log` 和 `$XDG_DATA_HOME/GridYard/default/history.sqlite`；编号实例（1–9）使用对应 `instance-N` 子目录，默认接收目录为 `~/GridYard/instance-N/document`。

运行期实例注册表位于 `$XDG_RUNTIME_DIR/GridYard/instances/<编号>.json`（若 `XDG_RUNTIME_DIR` 不可用则回退到 `XDG_CACHE_HOME` 或 `~/.cache`），用于展示同机存活的其他实例与传递前置窗口请求。

---

## 仓库目录结构

```text
GridYard/
├── README.md                  # 项目说明、构建与测试方法
├── CHANGELOG.md               # 版本变更记录
├── LICENSE                    # 项目许可证
├── doc/                       # 设计模型、需求规格、项目设计、交付与测试资料
│   ├── 01-设计模型/           # Visual Paradigm 工程与六张导出图
│   ├── 02-需求规格/           # 需求规格说明书 PDF
│   ├── 03-项目设计/           # 课程要求对照与开发心得
│   ├── 04-项目交付/           # 开发路线与团队分工
│   └── 05-测试资料/           # 测试手册、验收摘要与截图
├── src/
│   ├── client/                # Qt Quick/QML 界面、AppController 与 Worker
│   ├── core/                  # 纯 C++ 传输会话、协议编解码与本地存储
│   ├── shared/net/            # Boost.Asio 单线程事件反应器与 TCP 封装
│   ├── scripts/               # 版本/风格检查脚本与 PKGBUILD
│   └── tests/                 # 单元与集成测试用例
└── third_party/               # Boost.Asio、SQLite 及校验清单
```

---

## 约束与说明

| 项目 | 当前行为 |
| :--- | :--- |
| 任务并发度 | 每端同一时刻只处理一笔收发任务 |
| 交互控制 | 接收方可接受或拒绝请求，进行中任一方可取消 |
| 超时规则 | 接收响应或数据写入期间无进展满 30 秒自动结束 |
| 文件保护 | 核验摘要后硬链接发布，遇到同名自动加编号避让 |
| 历史追溯 | 按会话标识查询单条终态摘要，不设全量历史浏览页 |
| 适用范围 | 单文件直传，不含局域网发现、文字聊天、文件夹传输及托盘常驻 |

---

## 文档索引

| 文档 | 说明与路径 |
| :--- | :--- |
| 需求规格说明书 | [GridYard（鸽邮）需求规格说明书 PDF](doc/02-需求规格/需求规格说明书.pdf) |
| 设计图表 | [模型与图表索引](doc/01-设计模型/模型说明.md) · [四层架构图](doc/01-设计模型/导出图/04-类图-课程版四层架构.png) · [收发时序图](doc/01-设计模型/导出图/05-时序图-单文件收发.png) · [状态图](doc/01-设计模型/导出图/06-状态图-单个传输任务状态.png) |
| 测试指南 | [单机双实例测试手册](doc/05-测试资料/单机双实例测试手册.md) · [开发者模式与多实例测试参考](doc/05-测试资料/测试参考.md) |
| 课程与验收 | [课程范围对照](doc/03-项目设计/课程范围对照.md) · [课程版开发路线](doc/04-项目交付/课程版开发路线.md) · [交付验收摘要](doc/05-测试资料/交付验收摘要.md) · [Manjaro 打包与部署指南](doc/04-项目交付/Manjaro打包与部署指南.md) |
| 开发记录 | [开发心得：从架构设计到踩坑记录](doc/03-项目设计/开发心得_从架构设计到踩坑记录.md) · [团队分工说明](doc/04-项目交付/团队分工说明.md) · [更新日志](CHANGELOG.md) |

---

## 团队分工

| 成员 | 学号 | 主要职责 |
| :--- | :--- | :--- |
| 高扬 | 2024051604085 | 总体架构分层、TLV 协议编解码、构建脚本、生命周期与停机控制 |
| 冯春霖 | 2024051604119 | Boost.Asio 网络与多实例联调、三个后台 Worker 拆分、SQLite 持久化、用况建模 |
| 杜若贤 | 2024051604062 | Qt Quick/QML 三栏界面与交互、Visual Paradigm 设计图绘制、说明书排版 |

---

## 许可证

项目许可证见 [LICENSE](LICENSE)。第三方源码依赖位于 `third_party/` 与 `src/core/storage/`：Boost.Asio 1.38.2 使用 [Boost Software License 1.0](third_party/asio/LICENSE_1_0.txt)，SQLite 3.45.0 属于公共领域，PicoSHA2 使用 MIT License（版权声明保留于 [PicoSha2.h](src/core/storage/PicoSha2.h)）；完整性校验见 [checksums.txt](third_party/checksums.txt)。
