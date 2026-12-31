/**
* @file    test_controller_transfer.cpp
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   两进程控制器收发回归
*
* 经实际控制器接口发送与确认文件，不替代产品窗口交互验收。
*/

#include "core/AppController.h"
#include "storage/TransferHistory.h"
#include "TransferService.h"
#include "TransferWorker.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QSocketNotifier>
#include <QTemporaryDir>
#include <QThread>
#include <QUrl>

#include <sqlite3.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <unistd.h>

class ControllerTransferProbe {
public:
    // 模拟回执入队失败
    static void failReceipt(AppController *controller)
    {
        QMetaObject::invokeMethod(controller->_transferWorker,
                                  [worker = controller->_transferWorker] {
                                      worker->setReceiptSender([](const auto &) { return false; });
                                  },
                                  Qt::BlockingQueuedConnection);
    }
    // 在界面线程建立一笔待验证任务
    static void begin(AppController *controller, const QString &session)
    {
        controller->_progress.begin(session, 10);
        controller->_transferSession = session;
        controller->_transferDirection = QStringLiteral("发送");
        controller->_transferState = QStringLiteral("等待对方确认");
        controller->_transferBusy = true;
        controller->_offerPending = false;
        controller->_prepareProcessed = 0;
        controller->_prepareTotal = 0;
        controller->_sendStageRank = 0;
        controller->_transferPath.clear();
    }
    // 模拟发送准备阶段及零字节进度回调，验证阶段单调推进
    static void beginPreparing(AppController *controller, const QString &session)
    {
        controller->_progress.begin(session, 0);
        controller->_transferSession = session;
        controller->_transferDirection = QStringLiteral("发送");
        controller->_transferState = QStringLiteral("正在准备");
        controller->_transferBusy = true;
        controller->_offerPending = false;
        controller->_prepareProcessed = 0;
        controller->_prepareTotal = 0;
        controller->_sendStageRank = 0;
        controller->_transferPath.clear();
    }
    // 模拟发送准备阶段的阶段推进
    static void applyStage(AppController *controller, const QString &session, int stage, quint64 processed, quint64 total)
    {
        controller->onTransferStage(session, stage, processed, total);
    }
    // 模拟准备期间到达的零字节或非零字节进度回调
    static void postProgress(AppController *controller, const QString &session, quint64 processed, quint64 total)
    {
        controller->postTransferProgress(session, processed, total);
    }
    // 模拟指定会话到达终态
    static void postSaved(AppController *controller, const QString &session, quint64 total)
    {
        controller->postTransferTerminal(session, QStringLiteral("saved"), total, total, true, false);
    }
    // 模拟取消后的迟到终态和进度
    static void postCancelled(AppController *controller)
    {
        controller->postTransferTerminal(QStringLiteral("cancelled"), {}, 4, 10, false, false, false, true);
        controller->postTransferTerminal(QStringLiteral("cancelled"), QStringLiteral("late"), 10, 10, true, false);
        controller->postTransferProgress(QStringLiteral("cancelled"), 10, 10);
    }
    // 模拟业务线程投递的旧事件及终态后的事件
    static void post(AppController *controller)
    {
        controller->postTransferProgress(QStringLiteral("old"), 5, 10);
        controller->postTransferTerminal(QStringLiteral("old"), {}, 10, 10, true, false);
        controller->postTransferProgress(QStringLiteral("current"), 4, 10);
        controller->postTransferTerminal(QStringLiteral("current"), QStringLiteral("saved"), 10, 10, true, false);
        controller->postTransferProgress(QStringLiteral("current"), 10, 10);
        controller->postTransferTerminal(QStringLiteral("current"), QStringLiteral("wrong"), 10, 10, false, false);
    }
};

namespace {
// 等待控制器状态更新并保持事件循环可执行
bool waitUntil(const std::function<bool()> &condition)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 20000) {
        QCoreApplication::processEvents();
        if (condition()) return true;
        QThread::msleep(5);
    }
    return false;
}

// 子进程在独立实例中自动处理指定顺序的接收请求
int receive(QGuiApplication &application, const QString &directory, bool failReceipt)
{
    application.setProperty("instanceNumber", 2);
    auto *controller = AppController::singleton();
    if (controller->networkStatus().contains(QStringLiteral("失败"))) return 2;
    if (failReceipt) ControllerTransferProbe::failReceipt(controller);
    controller->beginSettings();
    const auto original = controller->settingsDraftPath();
    controller->setSettingsDraftFolder(QUrl{QStringLiteral("https://example.invalid/path")});
    if (controller->settingsDraftPath() != original) return 3;
    controller->setSettingsDraftFolder(QUrl::fromLocalFile(directory));
    if (controller->settingsDraftPath() != directory || controller->settingsDraftFolder().toLocalFile() != directory) return 3;
    controller->beginSettings();
    if (controller->settingsDraftPath() != original) return 3;
    controller->setSettingsDraftFolder(QUrl::fromLocalFile(directory));
    if (!controller->saveSettings(false, controller->settingsDraftPath()).isEmpty()) return 3;
    controller->beginSettings();
    if (controller->settingsDraftPath() != directory) return 3;
    int offers = 0;
    QObject::connect(controller, &AppController::transferChanged, &application, [&] {
        if (controller->offerPending()) {
            ++offers;
            controller->decideOffer(offers != 4, controller->currentOfferGeneration());
        } else if (failReceipt && !controller->transferBusy() && offers > 0) {
            std::cout << (controller->transferState() == QStringLiteral("已完成")
                          && controller->transferPath() == directory + QStringLiteral("/sample.bin")
                          ? "receiver-saved\n" : "receiver-failed\n") << std::flush;
        }
    });
    QSocketNotifier input{STDIN_FILENO, QSocketNotifier::Read};
    QObject::connect(&input, &QSocketNotifier::activated, &application, [&] {
        char command = 0;
        if (::read(STDIN_FILENO, &command, 1) <= 0 || command == 'q') application.quit();
    });
    std::cout << "ready\n" << std::flush;
    const auto result = application.exec();
    AppController::shutdown();
    return result;
}

// 只清理本测试启动的子进程
struct Child {
    QProcess process;  // 隔离接收进程
    ~Child()
    {
        if (process.state() != QProcess::NotRunning) {
            process.kill();
            process.waitForFinished(5000);
        }
    }
};
}

// 使用两个控制器进程检查收发、拒绝和失败后重发
int main(int argc, char *argv[])
{
    QTemporaryDir home;
    if (!home.isValid()) return 1;
    const bool childMode = argc == 3 && (QByteArray{argv[1]} == "--receiver" || QByteArray{argv[1]} == "--receiver-fail");
    const bool failReceipt = argc > 1 && (QByteArray{argv[1]} == "--receipt-failure" || QByteArray{argv[1]} == "--receiver-fail");
    if (!childMode) {
        qputenv("HOME", home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", (home.path() + "/config").toUtf8());
        qputenv("XDG_DATA_HOME", (home.path() + "/data").toUtf8());
        qputenv("XDG_STATE_HOME", (home.path() + "/state").toUtf8());
        qputenv("XDG_RUNTIME_DIR", (home.path() + "/runtime").toUtf8());
        qputenv("XDG_CACHE_HOME", (home.path() + "/cache").toUtf8());
        QDir{}.mkpath(home.path() + "/runtime");
        // 接收子进程稍后会保存开关，先落盘关闭，避免触发关闭模式的终止与重启
        QDir{}.mkpath(home.path() + "/config/GridYard/instance-2");
        QFile seed{home.path() + "/config/GridYard/instance-2/settings.conf"};
        if (!seed.open(QIODevice::WriteOnly)) return 1;
        seed.write("developer=0\n");
        seed.close();
        qputenv("QT_QPA_PLATFORM", "offscreen");
        qputenv("QT_QUICK_BACKEND", "software");
    }
    QGuiApplication application{argc, argv};
    if (childMode) return receive(application, QString::fromLocal8Bit(argv[2]), failReceipt);
    application.setProperty("instanceNumber", 1);
    const QString receivePath = home.path() + "/chosen";
    const QString samplePath = home.path() + "/sample.bin";
    const QString emptyPath = home.path() + "/empty.bin";
    const QByteArray content(1024 * 1024 + 17, 'x');
    QFile sample{samplePath};
    if (!sample.open(QIODevice::WriteOnly) || sample.write(content) != content.size()) return 4;
    sample.close();
    QFile empty{emptyPath};
    if (!empty.open(QIODevice::WriteOnly)) return 5;
    empty.close();
    Child child;
    child.process.start(QCoreApplication::applicationFilePath(),
                        {failReceipt ? QStringLiteral("--receiver-fail") : QStringLiteral("--receiver"), receivePath});
    if (!child.process.waitForStarted(5000)) return 6;
    QElapsedTimer startup;
    startup.start();
    QByteArray output;
    while (startup.elapsed() < 10000 && !output.contains("ready\n")
           && child.process.state() != QProcess::NotRunning) {
        child.process.waitForReadyRead(100);
        output += child.process.readAllStandardOutput();
    }
    if (!output.contains("ready\n")) return 6;
    auto *sender = AppController::singleton();
    if (sender->networkStatus().contains(QStringLiteral("失败"))) return 7;
    const auto send = [&](const QString &address, const QString &path, const QString &expected) {
        if (!sender->sendFile(address, 35120, QUrl::fromLocalFile(path)).isEmpty()) return false;
        if (!waitUntil([&] { return !sender->transferBusy(); }) || sender->transferState() != expected) return false;
        if (expected != QStringLiteral("已完成")) return true;
        const auto size = QFileInfo{path}.size();
        return sender->transferRatio() == 1.0
            && sender->transferBytes() == QStringLiteral("%1 / %1 字节").arg(size);
    };
    if (failReceipt) {
        int failureResult = 0;
        if (!send(QStringLiteral("127.0.0.1"), samplePath, QStringLiteral("连接中断"))) failureResult = 20;
        const auto session = sender->transferSession().toStdString();
        QElapsedTimer receiverWait;
        receiverWait.start();
        QByteArray receiverOutput;
        while (receiverWait.elapsed() < 10000 && !receiverOutput.contains("receiver-saved\n")
               && child.process.state() != QProcess::NotRunning) {
            child.process.waitForReadyRead(100);
            receiverOutput += child.process.readAllStandardOutput();
        }
        QFile saved{receivePath + "/sample.bin"};
        if (!receiverOutput.contains("receiver-saved\n") || !saved.open(QIODevice::ReadOnly)
            || saved.readAll() != content) failureResult = 21;
        AppController::shutdown();
        if (child.process.write("q", 1) != 1 || !child.process.waitForFinished(10000)
            || child.process.exitStatus() != QProcess::NormalExit || child.process.exitCode() != 0) failureResult = 22;
        const auto checkHistory = [&](int instance, const std::string &state) {
            const auto db = home.path().toStdString() + "/data/GridYard/instance-" + std::to_string(instance) + "/history.sqlite";
            TransferHistory history{db, {}};
            auto promise = std::make_shared<std::promise<std::optional<HistoryRecord>>>();
            auto future = promise->get_future();
            history.query(session, [promise](auto record, const auto &) { promise->set_value(std::move(record)); });
            if (future.wait_for(std::chrono::seconds(10)) != std::future_status::ready) return false;
            const auto record = future.get();
            return record && record->state == state && record->size == static_cast<std::uint64_t>(content.size());
        };
        if (session.empty() || !checkHistory(1, "disconnected") || !checkHistory(2, "saved")) failureResult = 23;
        return failureResult;
    }
    int result = 0;
    if (!send(QStringLiteral("127.0.0.1"), samplePath, QStringLiteral("已完成"))) result = 8;
    else if (!send(QStringLiteral("127.0.0.1"), emptyPath, QStringLiteral("已完成"))) result = 9;
    else if (!send(QStringLiteral("127.0.0.1"), samplePath, QStringLiteral("已完成"))) result = 10;
    else if (!send(QStringLiteral("127.0.0.1"), emptyPath, QStringLiteral("已拒绝"))) result = 11;
    else if (!send(QStringLiteral("invalid"), samplePath, QStringLiteral("传输失败"))) result = 12;
    else if (!send(QStringLiteral("127.0.0.1"), emptyPath, QStringLiteral("已完成"))) result = 13;
    if (result == 0) {
        QFile first{receivePath + "/sample.bin"};
        QFile second{receivePath + "/sample (1).bin"};
        QFile zero{receivePath + "/empty.bin"};
        QFile retry{receivePath + "/empty (1).bin"};
        if (!first.open(QIODevice::ReadOnly) || first.readAll() != content
            || !second.open(QIODevice::ReadOnly) || second.readAll() != content
            || !zero.open(QIODevice::ReadOnly) || !zero.readAll().isEmpty()
            || !retry.open(QIODevice::ReadOnly) || !retry.readAll().isEmpty()) result = 14;
    }
    const auto session = sender->transferSession().toStdString();
    std::string missingSession;
    if (result == 0) {
        if (!send(QStringLiteral("127.0.0.1"), home.path() + "/missing.bin", QStringLiteral("传输失败"))) result = 24;
        missingSession = sender->transferSession().toStdString();
    }
    if (result == 0) {
        QCoreApplication::processEvents();
        ControllerTransferProbe::begin(sender, QStringLiteral("current"));
        int notifications = 0;
        const auto connection = QObject::connect(sender, &AppController::transferChanged, &application,
                                                  [&] { ++notifications; });
        std::thread worker{[&] { ControllerTransferProbe::post(sender); }};
        worker.join();
        QCoreApplication::processEvents();
        QObject::disconnect(connection);
        if (notifications != 2 || sender->transferBusy() || sender->transferSession() != QStringLiteral("current")
            || sender->transferState() != QStringLiteral("已完成") || sender->transferPath() != QStringLiteral("saved")
            || sender->transferBytes() != QStringLiteral("10 / 10 字节") || sender->transferRatio() != 1.0) result = 17;
    }
    if (result == 0) {
        ControllerTransferProbe::begin(sender, QStringLiteral("cancelled"));
        ControllerTransferProbe::postCancelled(sender);
        QCoreApplication::processEvents();
        if (sender->transferBusy() || sender->transferState() != QStringLiteral("已取消")
            || !sender->transferPath().isEmpty() || sender->transferBytes() != QStringLiteral("4 / 10 字节")) result = 18;
    }
    if (result == 0) {
        ControllerTransferProbe::beginPreparing(sender, QStringLiteral("staged"));
        ControllerTransferProbe::postProgress(sender, QStringLiteral("staged"), 0, 10);
        QCoreApplication::processEvents();
        if (sender->transferState() != QStringLiteral("正在准备")
            || sender->transferPhase() != QStringLiteral("preparing")
            || sender->transferTotal() != 10) result = 26;
        ControllerTransferProbe::applyStage(sender, QStringLiteral("staged"), 0, 4, 10);
        if (sender->prepareProcessed() != 4 || sender->prepareRatio() != 0.4
            || sender->transferProcessed() != 0
            || sender->transferState() != QStringLiteral("正在准备")) result = 27;
        ControllerTransferProbe::applyStage(sender, QStringLiteral("staged"), 1, 0, 10);
        ControllerTransferProbe::applyStage(sender, QStringLiteral("staged"), 0, 10, 10);
        if (sender->transferState() != QStringLiteral("正在连接")
            || sender->transferPhase() != QStringLiteral("connecting")
            || sender->prepareRatio() != 1.0) result = 28;
        ControllerTransferProbe::applyStage(sender, QStringLiteral("staged"), 2, 0, 10);
        ControllerTransferProbe::applyStage(sender, QStringLiteral("staged"), 1, 0, 10);
        if (sender->transferState() != QStringLiteral("等待对方确认")
            || sender->transferPhase() != QStringLiteral("waiting_confirm")) result = 29;
        ControllerTransferProbe::applyStage(sender, QStringLiteral("other"), 0, 1, 10);
        if (sender->transferState() != QStringLiteral("等待对方确认")) result = 30;
        ControllerTransferProbe::postProgress(sender, QStringLiteral("staged"), 5, 10);
        QCoreApplication::processEvents();
        ControllerTransferProbe::applyStage(sender, QStringLiteral("staged"), 2, 0, 10);
        if (sender->transferState() != QStringLiteral("正在发送")
            || sender->transferPhase() != QStringLiteral("transferring")) result = 31;
        ControllerTransferProbe::postSaved(sender, QStringLiteral("staged"), 10);
        QCoreApplication::processEvents();
        if (sender->transferBusy() || sender->transferState() != QStringLiteral("已完成")
            || sender->prepareProcessed() != 0 || sender->prepareRatio() != 0.0) result = 32;
    }
    AppController::shutdown();
    if (child.process.write("q", 1) != 1 || !child.process.waitForFinished(10000)
        || child.process.exitStatus() != QProcess::NormalExit || child.process.exitCode() != 0) result = 15;
    if (result == 0) {
        const auto check = [&](int instance, const std::string &direction) {
            const auto db = home.path().toStdString() + "/data/GridYard/instance-" + std::to_string(instance) + "/history.sqlite";
            TransferHistory history{db, {}};
            auto promise = std::make_shared<std::promise<std::optional<HistoryRecord>>>();
            auto future = promise->get_future();
            history.query(session, [promise](auto record, const auto &) { promise->set_value(std::move(record)); });
            if (future.wait_for(std::chrono::seconds(10)) != std::future_status::ready) return false;
            const auto record = future.get();
            return record && record->state == "saved" && record->direction == direction;
        };
        if (session.empty() || !check(1, "send") || !check(2, "receive")) result = 16;
    }
    if (result == 0) {
        const auto db = home.path().toStdString() + "/data/GridYard/instance-1/history.sqlite";
        sqlite3 *connection = nullptr;
        sqlite3_stmt *statement = nullptr;
        if (missingSession.empty() || sqlite3_open_v2(db.c_str(), &connection, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK
            || sqlite3_prepare_v2(connection, "SELECT state, direction, size, count(*) FROM transfer_history WHERE session_id=?",
                                  -1, &statement, nullptr) != SQLITE_OK
            || sqlite3_bind_text(statement, 1, missingSession.c_str(), -1, SQLITE_TRANSIENT) != SQLITE_OK
            || sqlite3_step(statement) != SQLITE_ROW
            || sqlite3_column_type(statement, 0) == SQLITE_NULL
            || std::string{reinterpret_cast<const char *>(sqlite3_column_text(statement, 0))} != "failed"
            || std::string{reinterpret_cast<const char *>(sqlite3_column_text(statement, 1))} != "send"
            || sqlite3_column_int64(statement, 2) != 0 || sqlite3_column_int(statement, 3) != 1) {
            std::cerr << "缺失文件终态未按会话保存\n";
            result = 25;
        }
        if (statement) sqlite3_finalize(statement);
        if (connection) sqlite3_close(connection);
    }
    return result;
}
