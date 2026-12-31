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

两台电脑上都有一份 `报告.pdf`，怎样把新稿交给同学，又不覆盖他手里的旧稿？用 GridYard（鸽邮）时，发送方填入对方的 IPv4 地址和端口，选中一个文件。接收方看到来件后可以接收或拒绝。同名时，接收端另存为 `报告 (1).pdf` 等新名字，并把实际路径显示在任务卡上。

传输进度到 100% 只说明文件内容已交给发送队列。接收端还要核对大小和 SHA-256 摘要，保存成功后回送回执。发送端核对本次回执后才显示「已完成」。双方可以凭同一个会话标识查询各自的结果。

本版供可直接互通的 Linux 主机使用，无须账号和中转服务器。[交付验收摘要](doc/02-开发与验收/交付验收摘要.md)分别列出本机回环实测、早期 Manjaro 安装记录和待做的双机联调。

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

在 Ubuntu 的两个本机实例间发送 `report.pdf`。中栏选中实例 2，右侧显示发送结果及会话标识。

![课程版窗口及已完成的文件传输](doc/02-开发与验收/截图/课程版传输完成.png)

---

## 主要功能

- 普通实例默认监听 TCP `35100`。手动添加的对端在本次运行中有效。开发者模式还可以列出同机的编号实例，方便回环测试。
- 接收目录可以在偏好设置中更改。收到的内容先写入临时文件，校验通过后通过同目录硬链接生成正式文件名，原有文件不动。
- 发送时依次提示「正在准备」「正在连接」「等待对方确认」。有文件内容进入发送队列后显示「正在发送」。小文件可能很快完成，空文件也有一个末块。
- 每个实例一次只处理一笔交接。双方均可申请取消，任务结束后保留本端结果。历史库不可用时，界面会提示记录可能缺失。

---

## 技术栈

| 类别 | 选型 |
| :--- | :--- |
| 语言标准 | C++23 |
| 界面框架 | Qt 6 Quick / QML |
| 网络层 | Boost.Asio 1.38.2（随源码提供） |
| 本地存储 | SQLite 3.45.0（随源码提供） |
| 摘要校验 | PicoSHA2 增量 SHA-256（随源码提供） |
| 构建工具 | CMake 4.2.3+、Ninja、GCC 15 或 Clang 20 |
| 运行平台 | Linux，图形测试使用 X11 |

---

## 从源码构建

### 构建与运行

在仓库根目录执行。下面以 Qt 6.11.1 为例。使用系统 Qt 6.11 时可省去 `CMAKE_PREFIX_PATH`。完整测试还需 Qt Test 和 Python 3。两套编译器各用一个新的仓外目录。

```bash
cmake -S src -B ../gridyard-build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON \
    -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ \
    -DCMAKE_PREFIX_PATH=/opt/QT/6.11.1/gcc_64
cmake --build ../gridyard-build
../gridyard-build/client/appGridYard --version
```

改用 Clang 时，同时指定 C 与 C++ 编译器。

```bash
cmake -S src -B ../gridyard-clang -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON \
    -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
    -DCMAKE_PREFIX_PATH=/opt/QT/6.11.1/gcc_64
cmake --build ../gridyard-clang
```

### 运行测试与检查

先关掉测试实例，核实本机端口占用。两套测试分别串行运行。只建了一套时，执行对应的 `ctest` 命令即可。

```bash
python3 -B src/scripts/check_versions.py
python3 -B src/scripts/check_code_style.py
ss -antu | grep -E ':351[0-9]{2}\b' || true
unset CTEST_PARALLEL_LEVEL
ctest --test-dir ../gridyard-build --no-tests=error --output-on-failure
ctest --test-dir ../gridyard-clang --no-tests=error --output-on-failure
```

2026 年 12 月 26 日在 Ubuntu 上，GCC 15.2.0 通过 38/38 项，Clang 20.1.2 通过 37/37 项。`test_history_order` 借助 Linux 下 GNU 链接器的 `--wrap`，只在本项目的 Linux + GNU 配置中注册。只构建程序时可设 `-DBUILD_TESTING=OFF`，此时不注册测试。

运行 `../gridyard-build/client/appGridYard` 可打开普通实例。系统安装参见 [PKGBUILD](src/scripts/PKGBUILD) 和 [Manjaro 打包与部署指南](doc/02-开发与验收/Manjaro打包与部署指南.md)。打包默认用 GCC，可用 `GRIDYARD_COMPILER=clang` 选择 Clang。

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

更详细的双向操作与故障排查见[单机双实例测试手册](doc/02-开发与验收/单机双实例测试手册.md)。启动参数 `--connect=127.0.0.1:端口` 仅用于探测端口可达性，发送文件时会重新发起连接。

### 开发者模式（默认开启）

普通实例监听成功、注册表可用且没有其他存活实例时，可自动启动一个编号实例。客户端约每两秒检查登记信息。同一编号不能同时打开两个工作区，重复启动普通实例会尝试唤起原窗口。

「清空缓存」会清理历史、日志和设置，保留接收文件。「实例管理」里的「删除」另有确认框。若列出某个独占的默认接收目录，确认后其中所有文件都在删除范围内，先把需要保留的文件移走。

关闭开发者模式并保存，会请求其他已登记且仍存活的编号实例退出，随后本端请求关窗并在正常退出后尝试重启普通实例。先结束各窗口的传输，再切换此项。

---

## 双机演示

1. 在两台局域网互通的 Linux 主机上安装由同一份源码构建的程序，核对 `appGridYard --version` 一致，分别确认本机监听端口（普通实例默认 `35100`）与接收目录可写。
2. 发送方点击「添加设备」填入接收方 IPv4 地址与端口，选择文件后点击「发送文件」；接收方在弹窗中核对名称与大小并选择「接收」。
3. 待两端状态变为「已完成」后，分别对源文件和接收目录中的文件执行 `sha256sum` 比对摘要；记录任务卡上的会话标识，重启程序后在「查询历史」中输入该标识核对终态记录。
4. 可另测一次「拒绝」、传输途中任意一端点击「取消」，以及写入中途直接关闭窗口并确认退出，检查临时半成品清理和后续重新发送是否正常。

---

## 系统架构

QML 将界面操作交给 `AppController`。网络和数据库由纯 C++ 代码处理。三个 Qt 工作对象分开承担耗时操作。

| 工作对象 | 在线程中处理的工作 |
| :--- | :--- |
| `FileWorker` | 发送前检查源文件、计算摘要，接收前创建临时文件 |
| `TransferWorker` | 轮询网络、推进会话，发送时逐块读，接收时逐块写、校验并发布文件 |
| `StorageWorker` | 持有 SQLite 连接，执行历史查询、写入以及排队的清理操作 |

查历史时，控制器把会话标识交给 `StorageBroker`，经回调转交存储线程。会话结束时，`TransferWorker` 直接向 `StorageWorker` 投递记录。

```mermaid
graph TD
    UI["表现层（Main.qml / ui/*.qml）"]
    APP["应用逻辑层（AppController 与三个 Worker）"]
    CORE["核心业务层（TransferService / SendSession / ReceiveSession）"]
    DATA["数据与基础设施层（StorageBroker / 文件 / SQLite / NetReactor）"]

    UI --> APP
    APP --> CORE
    APP --> DATA
    CORE --> DATA
```

完整类关系与依赖方向见[四层架构图](doc/01-项目成果/模型与图表/图表/04-类图-课程版四层架构.png)。

---

## 文件传输流程

```mermaid
sequenceDiagram
    participant A as 发送端
    participant B as 接收端
    A->>A: 检查文件并计算摘要
    A->>B: 建立连接，发送单文件请求
    alt 接收方同意且临时文件就绪
        B-->>A: 接受响应
        A->>B: 按顺序提交数据块和末块
        B->>B: 写入临时文件，核对大小和摘要
        B->>B: 生成可用的正式文件名
        B-->>A: 保存成功回执
        A->>A: 核对会话、文件索引和保存结果
    else 接收方拒绝
        B-->>A: 拒绝响应
    end
```

接收端可能已经保存文件，而发送端因回执丢失只看到连接中断。遇到这种情况，先请对方核对新文件和会话记录，再决定是否重发。消息和状态分支见[收发时序图](doc/01-项目成果/模型与图表/图表/05-时序图-单文件收发.svg)和[任务状态图](doc/01-项目成果/模型与图表/图表/06-状态图-单个传输任务状态.svg)。

---

## 运行时数据目录

普通实例（`default`）默认接收目录为 `~/GridYard/document`，配置、日志和 SQLite 数据库分别保存在 `$XDG_CONFIG_HOME/GridYard/default/settings.conf`、`$XDG_STATE_HOME/GridYard/default/gridyard.log` 和 `$XDG_DATA_HOME/GridYard/default/history.sqlite`；编号实例（1–9）使用对应 `instance-N` 子目录，默认接收目录为 `~/GridYard/instance-N/document`。

运行目录依次取 `$XDG_RUNTIME_DIR`、`$XDG_CACHE_HOME` 和 `$HOME/.cache`。只有前一项的环境变量未设置或为空时才尝试下一项。已选目录不可写时不会改用其他路径。三个变量都缺失或为空时，停用实例登记。

在选定的运行目录下，`GridYard/instances/<编号>.json` 登记同机实例，`GridYard/requests/` 存放唤起原窗口的请求。

---

## 仓库目录结构

```text
GridYard/
├── README.md                  # 项目说明、构建与测试方法
├── CHANGELOG.md               # 版本变更记录
├── LICENSE                    # 项目许可证
├── doc/                       # 项目成果、开发与验收资料
│   ├── 01-项目成果/           # 需求规格、模型图表、答辩课件与展示视频
│   │   ├── 模型与图表/        # Visual Paradigm 工程、11 张图与模型说明
│   │   └── 展示视频/          # 4 支展示视频
│   └── 02-开发与验收/         # 开发说明、交付指南、测试资料与验收截图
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
| 超时规则 | 等待人工决定不计时。进入传输、等待回执或发起取消协商后，连续 30 秒无有效网络进展会超时 |
| 文件保护 | 核验摘要后硬链接发布，遇到同名自动加编号避让 |
| 历史追溯 | 按会话标识查询单条终态摘要，不设全量历史浏览页 |
| 适用范围 | 手填地址，单文件直传。无自动发现、中继、聊天、目录群发、断点续传、自动接收或托盘常驻 |

---

## 文档索引

| 文档 | 说明与路径 |
| :--- | :--- |
| 需求规格与课件 | [GridYard（鸽邮）需求规格说明书 PDF](doc/01-项目成果/需求规格说明书.pdf) · [现场答辩 18 页 PPTX](doc/01-项目成果/GridYard-课程版v1.2.0-现场答辩-18页.pptx) · [PDF 备用版](doc/01-项目成果/GridYard-课程版v1.2.0-现场答辩-18页.pdf) |
| 设计图表 | [模型与图表索引](doc/01-项目成果/模型与图表/模型说明.md) · [四层架构图](doc/01-项目成果/模型与图表/图表/04-类图-课程版四层架构.png) · [收发时序图](doc/01-项目成果/模型与图表/图表/05-时序图-单文件收发.png) · [状态图](doc/01-项目成果/模型与图表/图表/06-状态图-单个传输任务状态.png) · [答辩专题图（09–11）](doc/01-项目成果/模型与图表/图表/) |
| 展示视频 | [01 小组作品展示](doc/01-项目成果/展示视频/01-小组作品展示视频-GridYard.mp4) · [02 冯春霖](doc/01-项目成果/展示视频/02-个人工作视频-冯春霖.mp4) · [03 高扬](doc/01-项目成果/展示视频/03-个人工作视频-高扬.mp4) · [04 杜若贤](doc/01-项目成果/展示视频/04-个人工作视频-杜若贤.mp4) |
| 测试指南 | [单机双实例测试手册](doc/02-开发与验收/单机双实例测试手册.md) · [开发者模式与多实例测试参考](doc/02-开发与验收/测试参考.md) |
| 课程与验收 | [课程范围对照](doc/02-开发与验收/课程范围对照.md) · [课程版开发路线](doc/02-开发与验收/课程版开发路线.md) · [交付验收摘要](doc/02-开发与验收/交付验收摘要.md) · [Manjaro 打包与部署指南](doc/02-开发与验收/Manjaro打包与部署指南.md) |
| 开发记录 | [开发心得与排障记录](doc/02-开发与验收/开发心得_从架构设计到踩坑记录.md) · [团队分工说明](doc/02-开发与验收/团队分工说明.md) · [更新日志](CHANGELOG.md) |

---

## 团队分工

| 成员 | 学号 | 主要职责 |
| :--- | :--- | :--- |
| 高扬 | 2024051604085 | 总体架构分层、TLV 协议编解码、构建脚本、生命周期与停机控制 |
| 冯春霖（组长） | 2024051604119 | Boost.Asio 网络与多实例联调、三个后台 Worker 拆分、SQLite 持久化、用况建模 |
| 杜若贤 | 2024051604062 | Qt Quick/QML 三栏界面与交互、Visual Paradigm 设计图绘制、说明书排版 |

---

## 许可证

项目许可证见 [LICENSE](LICENSE)。第三方源码依赖位于 `third_party/` 与 `src/core/storage/`：Boost.Asio 1.38.2 使用 [Boost Software License 1.0](third_party/asio/LICENSE_1_0.txt)，SQLite 3.45.0 属于公共领域，PicoSHA2 使用 MIT License（版权声明保留于 [PicoSha2.h](src/core/storage/PicoSha2.h)）；完整性校验见 [checksums.txt](third_party/checksums.txt)。
