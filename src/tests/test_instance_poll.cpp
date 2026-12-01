/**
* @file    test_instance_poll.cpp
* @version 1.1.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   控制器轮询、拉起闸门与清空缓存边界测试
*
* 五种运行模式各自独立进程：默认模式逐条验证四条闸门、失败重试预算、请求消费、
* 本机实例同步与清空缓存；其余模式分别让某一条闸门不成立，确认都不会派生。
*/

#include "core/AppController.h"
#include "storage/InstanceConfig.h"
#include "storage/InstanceRegistry.h"
#include "storage/TransferHistory.h"
#include "StorageWorker.h"
#include "TransferService.h"
#include "support/poll_host.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QUrl>

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <optional>

// 供测试触及控制器内部状态，类名与头文件中的友元一致
class ControllerTransferProbe {
public:
    // 注入子实例派发，避免测试真的派生进程
    static std::function<bool(const QStringList &)> &launcher(AppController *controller)
    {
        return controller->_childLauncher;
    }
    // 四条闸门是否同时成立
    static bool allowed(AppController *controller) { return controller->fixtureLaunchAllowed(); }
    // 触发一次自动拉起
    static void launch(AppController *controller) { controller->maybeLaunchFixture(); }
    // 拉起是否仍在途
    static bool pending(AppController *controller) { return controller->_launchPending; }
    // 立即结束在途拉起
    static void finish(AppController *controller, const QString &reason) { controller->finishChildLaunch(reason); }
    // 自动拉起已记录的失败次数
    static int failures(AppController *controller) { return controller->_fixtureFailures; }
    // 停掉两秒定时器，让轮询节奏完全由测试控制
    static void stopPolling(AppController *controller) { controller->_pollTimer->stop(); }
    // 手动跑一轮轮询
    static void poll(AppController *controller) { controller->pollInstances(); }
    // 模拟任务在途
    static void setBusy(AppController *controller, bool busy) { controller->_transferBusy = busy; }
    // 经控制器自己的存储 Worker 排队写一笔历史
    static void writeHistory(AppController *controller, const HistoryRecord &record) { controller->_storageWorker->write(record); }
    // 经控制器自己的存储 Worker 排队查询
    static void queryHistory(AppController *controller, const std::string &session, TransferHistory::QueryCallback callback)
    {
        controller->_storageWorker->query(session, std::move(callback));
    }
};

namespace {

// 等待条件成立，同时保持事件循环可执行
bool waitUntil(const std::function<bool()> &condition, int limit = 5000)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < limit) {
        QCoreApplication::processEvents();
        if (condition()) return true;
        QThread::msleep(10);
    }
    return condition();
}

// 查询一笔历史，超时按缺失处理
std::optional<HistoryRecord> queryRecord(AppController *controller, const QString &session)
{
    auto promise = std::make_shared<std::promise<std::optional<HistoryRecord>>>();
    auto future = promise->get_future();
    ControllerTransferProbe::queryHistory(controller, session.toStdString(),
        [promise](std::optional<HistoryRecord> record, const std::string &) {
            promise->set_value(std::move(record));
        });
    if (future.wait_for(std::chrono::seconds{10}) != std::future_status::ready) return std::nullopt;
    return future.get();
}

// 在 35100 上占位，让控制器监听失败
int occupyPort()
{
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    const int reuse = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(35100);
    if (::bind(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0) {
        ::close(fd);
        return -1;
    }
    ::listen(fd, 1);
    return fd;
}

// 默认模式：请求消费、本机实例同步、闸门去抖与清空缓存
int runDefaultMode(QGuiApplication &application)
{
    application.setProperty("instanceNumber", 0);
    application.setProperty("fixture", false);
    auto *controller = AppController::singleton();
    if (!controller->uiReady()) return 2;
    // 定时器自行轮询会插入额外拉起，测试统一改为手动跑轮询
    ControllerTransferProbe::stopPolling(controller);
    if (controller->networkStatus().contains(QStringLiteral("失败"))) return 3;
    // 缺省配置按开启处理
    if (!controller->developerEnabled()) return 4;
    // 四闸门齐备：普通实例、开关开启、监听成功、无其他存活实例
    if (!ControllerTransferProbe::allowed(controller)) return 5;

    InstanceRegistry registry;
    if (!registry.available()) return 13;
    // 注入派发：回执内容为空表示迟迟不到，用来检查在途去抖
    int launches = 0;
    QString reportResult;
    ControllerTransferProbe::launcher(controller) = [&launches, &reportResult](const QStringList &arguments) {
        ++launches;
        if (reportResult.isEmpty()) return true;
        for (const auto &argument : arguments) {
            if (!argument.startsWith(QStringLiteral("--launch-report="))) continue;
            QFile report{argument.mid(16)};
            if (report.open(QIODevice::WriteOnly)) {
                report.write(reportResult.toUtf8());
                report.close();
            }
        }
        return true;
    };

    // 闸门四：注册表里已有存活实例时不派生
    QProcess probe;
    probe.start(QStringLiteral("sleep"), {QStringLiteral("30")});
    if (!probe.waitForStarted(5000)) return 100;
    RegistryEntry probeEntry;
    probeEntry.instance = 1;
    probeEntry.pid = static_cast<long>(probe.processId());
    probeEntry.procStart = InstanceRegistry::processStart(probeEntry.pid);
    probeEntry.bootId = InstanceRegistry::currentBootId();
    probeEntry.name = "instance-1";
    probeEntry.port = 35111;
    probeEntry.startedAt = 1764232800;
    if (probeEntry.procStart == 0 || !registry.writeEntry(probeEntry)) return 101;
    if (ControllerTransferProbe::allowed(controller)) return 102;
    ControllerTransferProbe::launch(controller);
    if (launches != 0) return 103;
    // 条目删掉后闸门重新成立；轮询清理在后面的真实进程退出用例里另测
    probe.kill();
    if (!probe.waitForFinished(5000)) return 104;
    if (!registry.removeEntry(1)) return 105;
    if (!ControllerTransferProbe::allowed(controller)) return 122;

    // 在途去抖：回执未到时不再发起第二次
    ControllerTransferProbe::launch(controller);
    if (launches != 1) return 106;
    ControllerTransferProbe::launch(controller);
    if (launches != 1) return 107;
    ControllerTransferProbe::finish(controller, {});
    if (!waitUntil([controller] { return !ControllerTransferProbe::pending(controller); }, 3000)) return 108;
    if (ControllerTransferProbe::failures(controller) != 0) return 109;

    // 失败预算：连续两次失败后停止，并把原因留给设置页
    reportResult = QStringLiteral("exhausted\n");
    ControllerTransferProbe::launch(controller);
    if (launches != 2) return 110;
    if (!waitUntil([controller] { return !ControllerTransferProbe::pending(controller); }, 3000)) return 111;
    if (ControllerTransferProbe::failures(controller) != 1) return 112;
    if (controller->instanceLimitReason().isEmpty()) return 113;
    if (!ControllerTransferProbe::allowed(controller)) return 114;
    ControllerTransferProbe::launch(controller);
    if (launches != 3) return 115;
    if (!waitUntil([controller] { return !ControllerTransferProbe::pending(controller); }, 3000)) return 116;
    if (ControllerTransferProbe::failures(controller) != 2) return 117;
    if (ControllerTransferProbe::allowed(controller)) return 118;
    ControllerTransferProbe::launch(controller);
    if (launches != 3) return 119;
    if (controller->instanceLimitReason().isEmpty()) return 120;

    // 打开请求：写一次只响应一次并删掉文件
    int handled = 0;
    QObject::connect(controller, &AppController::openRequestHandled, &application, [&handled] { ++handled; });
    if (!registry.writeOpenRequest()) return 130;
    ControllerTransferProbe::poll(controller);
    if (handled != 1) return 14;
    if (!registry.readOpenRequests().empty()) return 15;
    // 文件删掉后重复轮询不再触发
    ControllerTransferProbe::poll(controller);
    if (handled != 1) return 16;
    if (!registry.writeOpenRequest()) return 17;
    ControllerTransferProbe::poll(controller);
    if (handled != 2) return 18;

    // 存活的其他实例同步为中栏条目，与手填条目分开
    QProcess foreign;
    foreign.start(QStringLiteral("sleep"), {QStringLiteral("30")});
    if (!foreign.waitForStarted(5000)) return 19;
    RegistryEntry entry;
    entry.instance = 1;
    entry.pid = static_cast<long>(foreign.processId());
    entry.procStart = InstanceRegistry::processStart(entry.pid);
    entry.bootId = InstanceRegistry::currentBootId();
    entry.name = "instance-1";
    entry.port = 35170;
    entry.startedAt = 1764232800;
    if (entry.procStart == 0 || !registry.writeEntry(entry)) return 20;
    ControllerTransferProbe::poll(controller);
    if (controller->localInstances().size() != 1) return 21;
    const auto local = controller->localInstances().at(0).toMap();
    if (local.value(QStringLiteral("name")).toString() != QStringLiteral("实例 #1")) return 22;
    if (local.value(QStringLiteral("section")).toString() != QStringLiteral("local")) return 23;
    if (!controller->devices().isEmpty()) return 24;
    controller->selectDevice(local.value(QStringLiteral("key")).toString());
    if (controller->selectedName() != QStringLiteral("实例 #1")) return 25;
    if (controller->selectedStatus() != QStringLiteral("运行中")) return 26;
    // 选中本机条目后能真实发送：对端用真实接收服务接住文件
    const auto homePath = QString::fromLocal8Bit(qgetenv("HOME"));
    const auto receiveDir = homePath + QStringLiteral("/foreign-receive");
    if (!QDir{}.mkpath(receiveDir)) return 60;
    const auto sourcePath = homePath + QStringLiteral("/sample.txt");
    {
        QFile source{sourcePath};
        if (!source.open(QIODevice::WriteOnly)) return 61;
        source.write("gridyard");
        source.close();
    }
    TransferService *receiverRaw = nullptr;
    TransferService receiver{35170, receiveDir.toStdString(),
        [&application, &receiverRaw](const TransferService::Offer &) {
            // 接收决定回到界面线程再投递，服务线程里直接调用会堵住自己的任务队列
            QMetaObject::invokeMethod(&application, [&receiverRaw] {
                if (receiverRaw != nullptr) receiverRaw->decide(true);
            }, Qt::QueuedConnection);
        },
        TransferService::ResultCallback{}};
    receiverRaw = &receiver;
    PollHost host;
    host.add([&] { return receiver.poll(); });
    if (!receiver.error().empty()) return 68;
    if (!controller->beginPickFile()) return 62;
    if (!controller->setPendingFile(QUrl::fromLocalFile(sourcePath)).isEmpty()) return 63;
    if (controller->pendingTargetKey() != local.value(QStringLiteral("key")).toString()) return 64;
    if (!controller->sendPendingFile().isEmpty()) return 69;
    if (!waitUntil([controller] { return !controller->transferBusy(); }, 15000)) return 65;
    if (controller->transferState() != QStringLiteral("已完成")) {
        std::cerr << "发送错误：" << controller->sendError().toStdString() << '\n';
        std::cerr << "发送终态：" << controller->transferState().toStdString() << '\n';
        return 66;
    }
    if (!QFile::exists(receiveDir + QStringLiteral("/sample.txt"))) return 67;
    foreign.kill();
    if (!foreign.waitForFinished(5000)) return 27;
    // 进程退出后条目在下一轮清理中消失，选中也随之清空
    ControllerTransferProbe::poll(controller);
    if (!controller->localInstances().isEmpty()) return 28;
    if (!controller->selectedKey().isEmpty()) return 29;

    // 清空缓存：接收目录文件不动，历史清空，开关回到缺省开启
    const auto receiveRoot = controller->receiveRootPath();
    for (const auto &name : {QStringLiteral("keep-1.txt"), QStringLiteral("keep-2.txt")}) {
        QFile file{receiveRoot + QLatin1Char('/') + name};
        if (!file.open(QIODevice::WriteOnly)) return 30;
        file.write("keep");
        file.close();
    }
    HistoryRecord record;
    record.session = "cache-session";
    record.name = "keep-1.txt";
    record.size = 4;
    record.direction = "receive";
    record.peer = "self";
    record.time = 1764232800;
    record.state = "saved";
    ControllerTransferProbe::writeHistory(controller, record);
    if (!queryRecord(controller, QStringLiteral("cache-session"))) return 31;
    if (!controller->clearCache(false).isEmpty()) return 32;
    if (!QFile::exists(receiveRoot + QStringLiteral("/keep-1.txt"))
        || !QFile::exists(receiveRoot + QStringLiteral("/keep-2.txt"))) return 33;
    if (queryRecord(controller, QStringLiteral("cache-session"))) return 34;
    if (!controller->developerEnabled()) return 35;
    if (QFile::exists(QString::fromStdString(InstanceConfig{0}.configPath().string()))) return 36;
    // 连续点两次不报错
    if (!controller->clearCache(false).isEmpty()) return 37;
    // 有在途任务时拒绝，且接收目录文件数不变
    ControllerTransferProbe::setBusy(controller, true);
    if (controller->clearCache(false).isEmpty()) return 38;
    ControllerTransferProbe::setBusy(controller, false);
    if (!QFile::exists(receiveRoot + QStringLiteral("/keep-1.txt"))) return 39;

    // 关闭开发者模式：先落盘 developer=0，再终止子实例，最后请求重启
    QProcess child;
    child.start(QStringLiteral("sleep"), {QStringLiteral("30")});
    if (!child.waitForStarted(5000)) return 50;
    RegistryEntry childEntry;
    childEntry.instance = 2;
    childEntry.pid = static_cast<long>(child.processId());
    childEntry.procStart = InstanceRegistry::processStart(childEntry.pid);
    childEntry.bootId = InstanceRegistry::currentBootId();
    childEntry.name = "instance-2";
    childEntry.port = 35120;
    childEntry.startedAt = 1764232800;
    if (childEntry.procStart == 0 || !registry.writeEntry(childEntry)) return 51;
    ControllerTransferProbe::poll(controller);
    if (controller->localInstances().size() != 1) return 52;
    if (!controller->saveSettings(false, receiveRoot).isEmpty()) return 53;
    // 子实例收到 SIGTERM 后退出
    if (!child.waitForFinished(6000)) {
        child.kill();
        child.waitForFinished(2000);
        return 54;
    }
    // 配置首行是显式关闭值
    QFile config{QString::fromStdString(InstanceConfig{0}.configPath().string())};
    if (!config.open(QIODevice::ReadOnly)) return 55;
    const auto firstLine = config.readLine();
    config.close();
    if (!firstLine.startsWith("developer=0")) return 56;
    // 注册表条目被清掉，数据本身保留
    for (const auto &item : registry.readAll()) {
        if (item.instance == 2) return 57;
    }
    // 关闭后本机段消失，但手写请求仍能被消费
    QCoreApplication::processEvents();
    if (controller->developerEnabled()) return 58;
    ControllerTransferProbe::poll(controller);
    if (!controller->localInstances().isEmpty()) return 59;
    if (!registry.writeOpenRequest()) return 60;
    ControllerTransferProbe::poll(controller);
    if (handled != 3) return 61;
    if (!AppController::takeRestartRequest()) return 62;
    AppController::shutdown();
    return 0;
}

// 关闭开发者模式：既不派生，也不显示本机测试段
int runDeveloperOffMode(QGuiApplication &application)
{
    application.setProperty("instanceNumber", 0);
    InstanceConfig config{0};
    if (!config.saveSettings(false, config.receivePath())) return 2;
    if (config.developerEnabled()) return 3;
    // 即使注册表里有存活条目，关闭状态也不派生、不显示
    QProcess foreign;
    foreign.start(QStringLiteral("sleep"), {QStringLiteral("30")});
    if (!foreign.waitForStarted(5000)) return 4;
    InstanceRegistry registry;
    RegistryEntry entry;
    entry.instance = 1;
    entry.pid = static_cast<long>(foreign.processId());
    entry.procStart = InstanceRegistry::processStart(entry.pid);
    entry.bootId = InstanceRegistry::currentBootId();
    entry.name = "instance-1";
    entry.port = 35110;
    entry.startedAt = 1764232800;
    if (entry.procStart == 0 || !registry.writeEntry(entry)) return 5;
    auto *controller = AppController::singleton();
    if (!controller->uiReady()) return 6;
    if (controller->developerEnabled()) return 7;
    if (ControllerTransferProbe::allowed(controller)) return 8;
    int launches = 0;
    ControllerTransferProbe::launcher(controller) = [&launches](const QStringList &) {
        ++launches;
        return true;
    };
    ControllerTransferProbe::launch(controller);
    if (launches != 0) return 9;
    ControllerTransferProbe::poll(controller);
    if (!controller->localInstances().isEmpty()) return 10;
    foreign.kill();
    if (!foreign.waitForFinished(5000)) return 11;
    AppController::shutdown();
    return 0;
}

// 非 0 号实例不自动拉起
int runOtherInstanceMode(QGuiApplication &application)
{
    application.setProperty("instanceNumber", 1);
    auto *controller = AppController::singleton();
    if (!controller->uiReady()) return 2;
    if (ControllerTransferProbe::allowed(controller)) return 3;
    AppController::shutdown();
    return 0;
}

// 测试实例自身不再拉起
int runFixtureMode(QGuiApplication &application)
{
    application.setProperty("instanceNumber", 0);
    application.setProperty("fixture", true);
    InstanceConfig config{0};
    if (!config.saveSettings(true, config.receivePath())) return 2;
    auto *controller = AppController::singleton();
    if (!controller->uiReady()) return 3;
    if (!controller->developerEnabled()) return 4;
    if (ControllerTransferProbe::allowed(controller)) return 5;
    AppController::shutdown();
    return 0;
}

// 监听失败时四闸门不成立
int runOccupiedMode(QGuiApplication &application)
{
    const int holder = occupyPort();
    if (holder < 0) return 2;
    application.setProperty("instanceNumber", 0);
    auto *controller = AppController::singleton();
    if (!controller->uiReady()) {
        ::close(holder);
        return 3;
    }
    const bool failed = controller->networkStatus().contains(QStringLiteral("失败"));
    const bool allowed = ControllerTransferProbe::allowed(controller);
    AppController::shutdown();
    ::close(holder);
    if (!failed) return 4;
    if (allowed) return 5;
    return 0;
}

}

// 编排四种模式，各自在独立进程里跑，避免单例与端口互相干扰
int main(int argc, char *argv[])
{
    if (argc > 1) {
        const QByteArray mode{argv[1]};
        QGuiApplication application{argc, argv};
        if (mode == "--developer-off") return runDeveloperOffMode(application);
        if (mode == "--other-instance") return runOtherInstanceMode(application);
        if (mode == "--fixture-flag") return runFixtureMode(application);
        if (mode == "--occupied-port") return runOccupiedMode(application);
        return runDefaultMode(application);
    }

    QCoreApplication application{argc, argv};
    QTemporaryDir home;
    if (!home.isValid()) return 1;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + "/config").toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + "/data").toUtf8());
    qputenv("XDG_STATE_HOME", (home.path() + "/state").toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home.path() + "/runtime").toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + "/cache").toUtf8());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QUICK_BACKEND", "software");
    QDir{}.mkpath(home.path() + "/runtime");

    const QStringList modes{QStringLiteral("--default"), QStringLiteral("--developer-off"),
                            QStringLiteral("--other-instance"), QStringLiteral("--fixture-flag"),
                            QStringLiteral("--occupied-port")};
    for (const auto &mode : modes) {
        QProcess child;
        child.start(QCoreApplication::applicationFilePath(), {mode});
        if (!child.waitForStarted(5000)) return 2;
        if (!child.waitForFinished(120000)) {
            child.kill();
            child.waitForFinished(5000);
            return 3;
        }
        if (child.exitStatus() != QProcess::NormalExit) return 4;
        if (child.exitCode() != 0) {
            std::cerr << mode.toStdString() << " 失败，退出码 " << child.exitCode() << '\n';
            return static_cast<int>(child.exitCode());
        }
    }
    return 0;
}
