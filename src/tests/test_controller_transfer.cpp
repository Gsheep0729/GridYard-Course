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

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QSocketNotifier>
#include <QTemporaryDir>
#include <QThread>
#include <QUrl>

#include <functional>
#include <future>
#include <iostream>
#include <unistd.h>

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
int receive(QGuiApplication &application, const QString &directory)
{
    application.setProperty("instanceNumber", 2);
    auto *controller = AppController::singleton();
    if (controller->networkStatus().contains(QStringLiteral("失败"))) return 2;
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
        if (!controller->offerPending()) return;
        ++offers;
        controller->decideOffer(offers != 4);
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
    const bool childMode = argc == 3 && QByteArray{argv[1]} == "--receiver";
    if (!childMode) {
        qputenv("HOME", home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", (home.path() + "/config").toUtf8());
        qputenv("XDG_DATA_HOME", (home.path() + "/data").toUtf8());
        qputenv("XDG_STATE_HOME", (home.path() + "/state").toUtf8());
        qputenv("QT_QPA_PLATFORM", "offscreen");
        qputenv("QT_QUICK_BACKEND", "software");
    }
    QGuiApplication application{argc, argv};
    if (childMode) return receive(application, QString::fromLocal8Bit(argv[2]));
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
    child.process.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--receiver"), receivePath});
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
        return waitUntil([&] { return !sender->transferBusy(); }) && sender->transferState() == expected;
    };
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
    return result;
}
