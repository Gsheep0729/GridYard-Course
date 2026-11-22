/**
* @file    test_close_window.cpp
* @version 0.3.2
* @date    2026-11-20
* @author  GridYard Team
* @brief   在途关窗及退出落库测试
*
* 使用隔离窗口和真实回环请求检查返回、确认及退出后的历史。
*/

#include "core/AppController.h"
#include "TransferService.h"
#include "storage/TransferHistory.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>

#include <sqlite3.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <mutex>
#include <thread>

class ControllerTransferProbe {
public:
    // 返回控制器拥有的真实窗口
    static QObject *window(AppController *controller)
    {
        return controller->_engine && !controller->_engine->rootObjects().isEmpty()
            ? controller->_engine->rootObjects().front() : nullptr;
    }
    // 保留控制器进度通知并在接收文件的业务边界加入测试屏障
    static void setProgress(AppController *controller, TransferService::ProgressCallback callback)
    {
        controller->_transfer->setProgressCallback(std::move(callback));
    }
    // 将业务线程进度继续投递给界面
    static void postProgress(AppController *controller, const std::u16string &session, std::uint64_t processed,
                             std::uint64_t total)
    {
        controller->postTransferProgress(QString::fromStdU16String(session), processed, total);
    }
};

struct ProgressGate {
    std::mutex mutex;
    std::condition_variable changed;
    bool entered = false;
    bool released = false;
    bool expired = false;
};

// 等待排队事件，同时避免测试永久挂起
static bool waitUntil(const std::function<bool()> &condition)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 10000) {
        QCoreApplication::processEvents();
        if (condition()) return true;
        QThread::msleep(5);
    }
    return false;
}

// 模拟两次关窗，先返回继续任务，再确认退出并查询终态
int main(int argc, char *argv[])
{
    QTemporaryDir home;
    if (!home.isValid()) return 1;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + "/config").toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + "/data").toUtf8());
    qputenv("XDG_STATE_HOME", (home.path() + "/state").toUtf8());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QUICK_BACKEND", "software");
    QGuiApplication application{argc, argv};
    application.setProperty("instanceNumber", 0);
    auto *controller = AppController::singleton();
    auto *window = qobject_cast<QQuickWindow *>(ControllerTransferProbe::window(controller));
    if (!window || controller->networkStatus().contains(QStringLiteral("失败"))) return 2;
    const auto fileName = home.path() + "/source.txt";
    const QByteArray content(4 * 1024 * 1024 + 17, 'x');
    QFile source{fileName};
    if (!source.open(QIODevice::WriteOnly) || source.write(content) != content.size()) return 3;
    source.close();
    const auto receivePath = home.path() + "/receive";
    if (!QDir{}.mkpath(receivePath)) return 14;
    controller->beginSettings();
    controller->setSettingsDraftPath(receivePath);
    if (!controller->saveSettings(false, receivePath).isEmpty()) return 15;
    auto *dialog = window->findChild<QObject *>(QStringLiteral("closeConfirmDialog"));
    auto *cancel = window->findChild<QObject *>(QStringLiteral("cancelQuitButton"));
    auto *confirm = window->findChild<QObject *>(QStringLiteral("confirmQuitButton"));
    auto *acceptDialog = window->findChild<QObject *>(QStringLiteral("acceptDialog"));
    auto *accept = window->findChild<QObject *>(QStringLiteral("acceptTransferButton"));
    if (!dialog || !cancel || !confirm || !acceptDialog || !accept) return 16;
    int completed = 0;
    int disconnected = 0;
    QObject::connect(controller, &AppController::transferChanged, &application, [&] {
        if (!controller->transferBusy() && controller->transferSession() == QStringLiteral("return-session")
            && controller->transferState() == QStringLiteral("已完成")) ++completed;
        if (!controller->transferBusy() && controller->transferSession() == QStringLiteral("disconnect-session")
            && controller->transferState() == QStringLiteral("连接中断")) ++disconnected;
    });
    {
        std::atomic<int> senderTerminal{0};
        std::atomic<bool> senderSaved{false};
        TransferService sender{0, std::filesystem::path{home.path().toStdString()}, {}, {}};
        sender.setTerminalCallback([&](const auto &terminal) {
            senderSaved = terminal.result == TransferService::Result::Saved;
            ++senderTerminal;
        });
        if (!sender.send("127.0.0.1", 35100, fileName.toStdString(), u"return-session", u"device", u"sender")) return 17;
        if (!waitUntil([&] { return controller->offerPending() && acceptDialog->property("visible").toBool(); })) return 18;
        window->close();
        if (!waitUntil([&] { return dialog->property("visible").toBool(); })
            || !QMetaObject::invokeMethod(cancel, "clicked")
            || !waitUntil([&] { return !dialog->property("visible").toBool(); })
            || !controller->offerPending() || !window->isVisible()) return 19;
        auto gate = std::make_shared<ProgressGate>();
        ControllerTransferProbe::setProgress(controller, [controller, gate](const auto &session, auto processed, auto total) {
            ControllerTransferProbe::postProgress(controller, session, processed, total);
            if (session != u"return-session" || processed == 0) return;
            std::unique_lock lock{gate->mutex};
            gate->entered = true;
            gate->changed.notify_all();
            if (!gate->changed.wait_for(lock, std::chrono::seconds{8}, [&] { return gate->released; })) gate->expired = true;
        });
        if (!QMetaObject::invokeMethod(accept, "clicked")) return 29;
        const bool entered = waitUntil([&] {
            std::lock_guard lock{gate->mutex};
            return gate->entered;
        });
        bool returned = false;
        if (entered) {
            window->close();
            returned = waitUntil([&] { return dialog->property("visible").toBool(); })
                && QMetaObject::invokeMethod(cancel, "clicked")
                && waitUntil([&] { return !dialog->property("visible").toBool(); }) && window->isVisible();
        }
        {
            std::lock_guard lock{gate->mutex};
            returned = returned && gate->entered && !gate->expired && !gate->released;
            gate->released = true;
        }
        gate->changed.notify_all();
        if (!returned || !waitUntil([&] { return completed == 1 && senderTerminal == 1; }) || !senderSaved) return 20;
        ControllerTransferProbe::setProgress(controller, [controller](const auto &session, auto processed, auto total) {
            ControllerTransferProbe::postProgress(controller, session, processed, total);
        });
        QFile saved{receivePath + "/source.txt"};
        if (!saved.open(QIODevice::ReadOnly) || saved.readAll() != content) return 21;
    }
    {
        auto sender = std::make_unique<TransferService>(0, std::filesystem::path{home.path().toStdString()},
                                                        TransferService::OfferCallback{}, TransferService::ResultCallback{});
        if (!sender->send("127.0.0.1", 35100, fileName.toStdString(), u"disconnect-session", u"device", u"sender")) return 22;
        if (!waitUntil([&] { return controller->offerPending() && acceptDialog->property("visible").toBool(); })) return 23;
        sender.reset();
        if (!waitUntil([&] { return disconnected == 1 && !acceptDialog->property("visible").toBool(); })
            || controller->offerPending() || controller->transferBusy() || !window->isVisible()) return 24;
    }
    int result = 0;
    {
        TransferService sender{0, std::filesystem::path{home.path().toStdString()}, {}, {}};
        if (!sender.send("127.0.0.1", 35100, fileName.toStdString(), u"close-session", u"device", u"sender")) return 4;
        if (!waitUntil([&] { return controller->offerPending(); })) return 5;
        auto gate = std::make_shared<ProgressGate>();
        auto written = std::make_shared<std::atomic<std::uint64_t>>(0);
        ControllerTransferProbe::setProgress(controller, [controller, gate, written](const auto &session, auto processed, auto total) {
            ControllerTransferProbe::postProgress(controller, session, processed, total);
            if (session != u"close-session" || processed == 0 || processed >= total) return;
            written->store(processed);
            std::unique_lock lock{gate->mutex};
            gate->entered = true;
            gate->changed.notify_all();
            if (!gate->changed.wait_for(lock, std::chrono::seconds{8}, [&] { return gate->released; })) gate->expired = true;
        });
        if (!QMetaObject::invokeMethod(accept, "clicked")) return 6;
        if (!waitUntil([&] { std::lock_guard lock{gate->mutex}; return gate->entered; })) return 7;
        bool partial = false;
        for (const auto &entry : std::filesystem::directory_iterator(receivePath.toStdString())) {
            if (!entry.path().filename().string().starts_with(".gridyard-")) continue;
            const auto size = entry.file_size();
            partial = size == written->load() && size > 0 && size < static_cast<std::uint64_t>(content.size());
        }
        window->close();
        if (!partial || !waitUntil([&] { return dialog->property("visible").toBool(); })) {
            std::lock_guard lock{gate->mutex};
            gate->released = true;
            gate->changed.notify_all();
            return 8;
        }
        bool expired = false;
        QTimer::singleShot(0, &application, [confirm] { QMetaObject::invokeMethod(confirm, "clicked"); });
        QTimer::singleShot(10000, &application, [&] { expired = true; application.exit(10); });
        application.exec();
        if (expired) result = 10;
        std::thread release{[gate] {
            std::this_thread::sleep_for(std::chrono::milliseconds{200});
            std::lock_guard lock{gate->mutex};
            gate->released = true;
            gate->changed.notify_all();
        }};
        AppController::shutdown();
        release.join();
        if (gate->expired) result = 30;
        QFile published{receivePath + "/source.txt"};
        if (!published.open(QIODevice::ReadOnly) || published.readAll() != content
            || std::filesystem::exists(std::filesystem::path{receivePath.toStdString()} / "source (1).txt")) result = 31;
        for (const auto &entry : std::filesystem::directory_iterator(receivePath.toStdString())) {
            if (entry.path().filename().string().starts_with(".gridyard-")) result = 32;
        }
    }
    {
        TransferService probe{35100, std::filesystem::path{home.path().toStdString()}, {}, {}};
        if (!probe.error().empty()) return 13;
    }
    const auto db = std::filesystem::path{home.path().toStdString()} / "data/GridYard/default/history.sqlite";
    {
        TransferHistory history{db, {}};
        auto found = std::make_shared<std::promise<std::optional<HistoryRecord>>>();
        auto future = found->get_future();
        history.query("close-session", [found](auto record, const auto &) { found->set_value(std::move(record)); });
        if (future.wait_for(std::chrono::seconds{10}) != std::future_status::ready) return 11;
        const auto record = future.get();
        if (!record || record->state != "failed" || record->direction != "receive") {
            std::cerr << "close-session history=" << (record ? record->state : "missing") << '\n';
            return 12;
        }
    }
    sqlite3 *connection = nullptr;
    if (sqlite3_open_v2(db.c_str(), &connection, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
        if (connection) sqlite3_close(connection);
        return 25;
    }
    sqlite3_stmt *statement = nullptr;
    const char *sql = "SELECT session_id, state, direction, COUNT(*) FROM transfer_history "
                      "WHERE session_id IN ('return-session', 'disconnect-session', 'close-session') GROUP BY session_id, state, direction";
    if (sqlite3_prepare_v2(connection, sql, -1, &statement, nullptr) != SQLITE_OK) {
        sqlite3_close(connection);
        return 26;
    }
    int rows = 0;
    int step = SQLITE_OK;
    while ((step = sqlite3_step(statement)) == SQLITE_ROW) {
        const std::string session{reinterpret_cast<const char *>(sqlite3_column_text(statement, 0))};
        const std::string state{reinterpret_cast<const char *>(sqlite3_column_text(statement, 1))};
        const std::string direction{reinterpret_cast<const char *>(sqlite3_column_text(statement, 2))};
        if (direction != "receive" || sqlite3_column_int(statement, 3) != 1
            || (session == "return-session" && state != "saved")
            || (session == "disconnect-session" && state != "disconnected")
            || (session == "close-session" && state != "failed")) result = 27;
        ++rows;
    }
    sqlite3_finalize(statement);
    sqlite3_close(connection);
    if (step != SQLITE_DONE || rows != 3 || completed != 1 || disconnected != 1) result = 28;
    return result;
}
