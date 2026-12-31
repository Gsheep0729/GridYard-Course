/**
* @file    main.cpp
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   GridYard 客户端程序入口
*
* 入口只做启动准备：设置应用身份、解析启动参数、引导组合根。
* 版本与用法参数在构造图形应用之前处理，因此没有显示服务时也能正常输出并退出。
* 窗口与各层对象都由 AppController 装配，入口不持有引擎。
*/

#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTimer>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QLockFile>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQuickStyle>

#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "core/AppController.h"
#include "storage/InstanceConfig.h"
#include "storage/InstanceRegistry.h"

namespace {

// 判断参数是否请求版本或帮助，这两种请求都不需要图形环境
bool isInformationalRequest(int argc, char *argv[], bool &showVersion)
{
    showVersion = false;
    for (int index = 1; index < argc; ++index) {
        if (std::strcmp(argv[index], "--version") == 0 || std::strcmp(argv[index], "-v") == 0) {
            showVersion = true;
            return true;
        }
        if (std::strcmp(argv[index], "--help") == 0 || std::strcmp(argv[index], "-h") == 0) {
            return true;
        }
    }
    return false;
}

// 输出版本或用法，均为纯文本，不触碰窗口系统
void printInformational(bool showVersion, const char *programName)
{
    if (showVersion) {
        std::printf("%s %s\n", qPrintable(QGuiApplication::applicationName()),
                    qPrintable(QGuiApplication::applicationVersion()));
    } else {
        std::printf("用法：%s [--version]\n", programName);
        std::printf("  --version, -v   输出程序版本后退出\n");
        std::printf("  --help, -h      输出本说明后退出\n");
        std::printf("  --instance=N    启动编号为 1 至 9 的隔离实例\n");
        std::printf("  --connect=地址:端口  启动后连接数字地址\n");
    }
    std::fflush(stdout);
}

// 向启动窗口回报编号领取结果，不创建不存在的结果文件
void reportLaunch(const QString &path, const char *result)
{
    if (path.isEmpty()) return;
    QFile file{path};
    if (file.open(QIODevice::WriteOnly | QIODevice::ExistingOnly)) file.write(result);
}

// 已有实例在运行时展示最小提示窗口；窗口不可用时退化为一行 stderr
int showInstanceNotice()
{
    const auto platform = QGuiApplication::platformName();
    if (platform.contains(QStringLiteral("offscreen")) || platform.contains(QStringLiteral("minimal"))) {
        std::fprintf(stderr, "已有一个 GridYard 在本机运行\n");
        return 1;
    }
    QQmlApplicationEngine engine;
    engine.loadFromModule("cqnu.gridyard.client", "InstanceNotice");
    if (engine.rootObjects().isEmpty()) {
        std::fprintf(stderr, "已有一个 GridYard 在本机运行\n");
        return 1;
    }
    return QCoreApplication::exec();
}

// 编号对应的实例名，与配置目录同名
std::string instanceName(int instance)
{
    return instance == 0 ? std::string{"default"} : "instance-" + std::to_string(instance);
}

}

// 程序主入口，完成启动准备后把窗口生命周期交给组合根
int main(int argc, char *argv[])
{
    // 这两行同时是版本声明的读取位置，与工程、README、打包脚本四处对齐
    QCoreApplication::setApplicationName("GridYard");
    QCoreApplication::setApplicationVersion("1.2.0");

    // 参数必须先于 QGuiApplication 构造处理：没有显示服务时也要输出版本并退出 0
    bool showVersion = false;
    if (isInformationalRequest(argc, argv, showVersion)) {
        printInformational(showVersion, argv[0]);
        return 0;
    }

    int instance = 0;
    bool automaticInstance = false;
    bool instanceSpecified = false;
    bool fixture = false;
    int peerPort = 0;
    std::string_view peerAddress;
    QString launchReport;
    for (int index = 1; index < argc; ++index) {
        const std::string_view arg{argv[index]};
        // 测试实例标记只供自动拉起使用，刻意不写进用法说明
        if (arg == "--fixture") {
            fixture = true;
            continue;
        }
        if (arg.starts_with("--connect=")) {
            const auto endpoint = arg.substr(10);
            const auto separator = endpoint.rfind(':');
            if (separator == std::string_view::npos || separator == 0 || separator + 1 == endpoint.size()) {
                std::fprintf(stderr, "连接参数必须为数字地址:端口\n");
                return 2;
            }
            peerAddress = endpoint.substr(0, separator);
            const auto number = endpoint.substr(separator + 1);
            const auto parsed = std::from_chars(number.data(), number.data() + number.size(), peerPort);
            if (parsed.ec != std::errc{} || parsed.ptr != number.data() + number.size() || peerPort < 1 || peerPort > 65535) {
                std::fprintf(stderr, "连接端口必须为 1 至 65535\n");
                return 2;
            }
            continue;
        }
        if (arg.starts_with("--launch-report=")) {
            const auto path = arg.substr(16);
            if (path.empty() || !launchReport.isEmpty()) {
                std::fprintf(stderr, "启动结果路径无效\n");
                return 2;
            }
            launchReport = QString::fromUtf8(path.data(), static_cast<qsizetype>(path.size()));
            continue;
        }
        if (!arg.starts_with("--instance=")) {
            std::fprintf(stderr, "未知参数：%s\n", argv[index]);
            return 2;
        }
        if (instanceSpecified) {
            std::fprintf(stderr, "实例参数只能指定一次\n");
            return 2;
        }
        instanceSpecified = true;
        const auto number = arg.substr(11);
        if (number == "auto") {
            automaticInstance = true;
            continue;
        }
        const auto parsed = std::from_chars(number.data(), number.data() + number.size(), instance);
        if (parsed.ec != std::errc{} || parsed.ptr != number.data() + number.size() || instance < 1 || instance > 9) {
            std::fprintf(stderr, "实例号必须为 1 至 9\n");
            return 2;
        }
    }

    if (!launchReport.isEmpty() && !automaticInstance) {
        std::fprintf(stderr, "启动结果仅用于自动编号\n");
        return 2;
    }
    // 测试实例标记与自动编号同用：孤立的标记没有意义，也不该被当作普通启动
    if (fixture && !automaticInstance) {
        std::fprintf(stderr, "测试实例标记仅用于自动编号\n");
        return 2;
    }
    QGuiApplication app{argc, argv};
    // 控件统一走 Material 外观，按钮、输入框和进度条与界面其他部分同一形制
    QQuickStyle::setStyle(QStringLiteral("Material"));
    const auto lockRoot = QString::fromStdString(InstanceConfig::lockDirectory().string());
    if (!QDir{}.mkpath(lockRoot)) {
        reportLaunch(launchReport, "error\n");
        std::fprintf(stderr, "无法创建实例锁目录\n");
        return 1;
    }
    std::unique_ptr<QLockFile> instanceLock;
    const bool ordinaryInstance = !automaticInstance && instance == 0;
    const int first = automaticInstance ? 1 : instance;
    const int last = automaticInstance ? 9 : instance;
    for (int candidate = first; candidate <= last; ++candidate) {
        auto lock = std::make_unique<QLockFile>(lockRoot + QStringLiteral("/%1.lock").arg(candidate));
        lock->setStaleLockTime(0);
        bool locked = lock->tryLock(0);
        if (!locked && ordinaryInstance) {
            // 普通实例等到旧进程退出释放 0 号锁，总时限 5 秒
            QElapsedTimer retry;
            retry.start();
            QEventLoop wait;
            while (!locked && retry.elapsed() < 5000 && lock->error() == QLockFile::LockFailedError) {
                QTimer::singleShot(50, &wait, &QEventLoop::quit);
                wait.exec();
                locked = lock->tryLock(0);
            }
        }
        if (locked) {
            instance = candidate;
            instanceLock = std::move(lock);
            break;
        }
        if (lock->error() != QLockFile::LockFailedError) {
            reportLaunch(launchReport, "error\n");
            std::fprintf(stderr, "无法领取实例编号锁\n");
            return 1;
        }
    }
    if (!instanceLock) {
        if (automaticInstance) {
            reportLaunch(launchReport, "exhausted\n");
            std::fprintf(stderr, "实例编号已用尽\n");
            return 1;
        }
        if (ordinaryInstance) {
            // 先留请求再弹窗：已运行实例轮询到请求后把窗口唤到前台
            InstanceRegistry registry;
            registry.writeOpenRequest();
            return showInstanceNotice();
        }
        std::fprintf(stderr, "实例编号 %d 已被使用\n", instance);
        return 1;
    }
    app.setProperty("instanceNumber", instance);
    app.setProperty("fixture", fixture);
    // 先清过期条目再登记自身，顺序反了会把自己的条目当过期清掉
    InstanceRegistry registry;
    registry.pruneExpired();
    QGuiApplication::setDesktopFileName(QStringLiteral("gridyard"));
    QGuiApplication::setWindowIcon(QIcon(":/qt/qml/cqnu/gridyard/client/icons/gridyard.png"));

    AppController *controller = AppController::singleton();
    if (!controller->uiReady()) {
        // 根窗口没建起来也要按同一次序收尾，否则引擎仍会在应用对象析构途中拆解
        reportLaunch(launchReport, "error\n");
        AppController::shutdown();
        return -1;
    }
    RegistryEntry entry;
    entry.instance = instance;
    entry.pid = InstanceRegistry::currentPid();
    entry.procStart = InstanceRegistry::processStart(entry.pid);
    entry.bootId = InstanceRegistry::currentBootId();
    entry.name = instanceName(instance);
    entry.port = controller->boundPort();
    entry.startedAt = std::chrono::duration_cast<std::chrono::seconds>(
                          std::chrono::system_clock::now().time_since_epoch()).count();
    registry.writeEntry(entry);
    reportLaunch(launchReport, "ok\n");

    if (!peerAddress.empty()) {
        controller->connectToPeer(QString::fromUtf8(peerAddress.data(), static_cast<qsizetype>(peerAddress.size())), peerPort);
    }

    const int exitCode = app.exec();
    // 先拆组合根再让应用对象析构，退出顺序与启动顺序相反
    AppController::shutdown();
    // 关闭开发者模式触发的重启：锁已随 main 返回释放，新进程靠 5 秒重试接上
    const bool restart = AppController::takeRestartRequest();
    registry.removeEntry(instance);
    if (restart) QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
    return exitCode;
}
