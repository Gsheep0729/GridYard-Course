# 鸽邮（GridYard）课程版

局域网双机单文件交接工具的课程交付版本：两台可互通的 Linux 电脑运行同一程序，
发送方选择文件并填写对端地址，接收方确认后接收，双方看到进度与结果。课程版按
用况 UC-2 裁取范围，界面延续三栏布局，技术栈为 Qt Quick/QML 界面与 C++23 核心，
网络层采用 Boost.Asio。

| 项目版本 | v0.1.0 |
| --- | --- |

## 团队成员

| 成员 | 分工 |
|---|---|
| 高扬 | 核心成员、全阶段参与、架构收口 |
| 冯春霖 | 网络、传输、多线程、持久化联调 |
| 杜若贤 | QML 界面、交互体验、可视化呈现 |

## 构建

依赖 GCC 15、CMake 4.2.3 及以上的构建系统与 Qt 6。Qt 不在系统路径时用
`CMAKE_PREFIX_PATH` 指定前缀，本机实测前缀为 `/opt/QT/6.11.1/gcc_64`；构建目录
放在仓库之外，下面的示例与之同级。

```bash
cmake -S src -B ../gridyard-build -G Ninja \
    -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_PREFIX_PATH=/opt/QT/6.11.1/gcc_64
cmake --build ../gridyard-build
```

## 运行

```bash
../gridyard-build/client/appGridYard
```

`--version` 输出版本号后退出，不需要显示服务；`--help` 输出用法说明。

## 测试

测试注册在 CTest 上，按顺序逐个运行（不加并行参数）：

```bash
ctest --test-dir ../gridyard-build --no-tests=error --output-on-failure
```

版本声明与更新日志的一致性由 `python3 -B src/scripts/check_versions.py` 核对，
源码风格守卫由 `python3 -B src/scripts/check_code_style.py` 检查；两个脚本都能在
仓库根目录直接运行，发现问题时退出码为 1。

## 文档

- [需求规格说明书](doc/需求规格说明书.pdf)：第一部分业务与需求分析 +
  第二部分需求规格。[同名 Markdown](doc/需求规格说明书.md) 为同版文本。
- [课程版开发路线](doc/课程版开发路线.md)：课程范围裁剪表与阶段计划。
