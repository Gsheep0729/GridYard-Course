/**
* @file    test_gui_not_blocked.cpp
* @version 1.2.0
* @date    2026-12-01
* @author  GridYard Team
* @brief   会话线程被占住时界面入口仍立即返回
*
* 会话 Worker 人为阻塞时，关窗准入与发送输入校验都不得等待会话线程；
* 两项均在 50 ms 内返回，且输入错误仍同步给出文字。
*/

#include "core/AppController.h"
#include "TransferWorker.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QUrl>

#include <iostream>
#include <memory>

class ControllerTransferProbe {
public:
    // 暴露会话 Worker 以便人为占住其线程
    static TransferWorker *worker(AppController *controller) { return controller->_transferWorker; }
};

// 占住会话线程后检查界面入口是否仍立即返回
int main(int argc, char *argv[])
{
    QTemporaryDir home;
    if (!home.isValid()) return 1;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + "/config").toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + "/data").toUtf8());
    qputenv("XDG_STATE_HOME", (home.path() + "/state").toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home.path() + "/runtime").toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + "/cache").toUtf8());
    QDir{}.mkpath(home.path() + "/runtime");
    // 先落盘关闭开发者开关，避免关闭模式触发终止与重启
    if (!QDir{}.mkpath(home.path() + "/config/GridYard/default")) return 6;
    {
        QFile seed{home.path() + "/config/GridYard/default/settings.conf"};
        if (!seed.open(QIODevice::WriteOnly)) return 6;
        seed.write("developer=0\n");
        seed.close();
    }
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QUICK_BACKEND", "software");
    QGuiApplication application{argc, argv};
    const bool timeoutChild = argc > 1 && QByteArray{argv[1]} == "--startup-timeout-child";
    if (timeoutChild) {
        application.setProperty("instanceNumber", 1);
        auto *controller = AppController::singleton();
        std::printf("boundPort=%u\n", static_cast<unsigned>(controller->boundPort()));
        std::fflush(stdout);
        AppController::shutdown();
        return 0;
    }
    application.setProperty("instanceNumber", 0);
    auto *controller = AppController::singleton();
    auto *worker = ControllerTransferProbe::worker(controller);
    if (!worker) return 2;
    // 两个定时器必须属于会话线程而不是界面线程
    const auto timers = worker->findChildren<QTimer *>();
    if (timers.size() < 2) return 7;
    for (const auto *timer : timers) {
        if (timer->thread() != worker->thread()) return 8;
    }
    if (worker->thread() == QCoreApplication::instance()->thread()) return 9;
    // 占住会话线程 1 s，模拟耗时的进度或文件回调
    auto started = std::make_shared<QSemaphore>();
    QMetaObject::invokeMethod(worker, [started] {
        started->release();
        QThread::msleep(1000);
    }, Qt::QueuedConnection);
    if (!started->tryAcquire(1, 3000)) return 3;
    QElapsedTimer timer;
    timer.start();
    const bool idle = controller->beginCloseIfIdle();
    const qint64 closeMs = timer.elapsed();
    if (!idle || closeMs > 50) {
        std::cerr << "关窗准入阻塞：" << closeMs << " ms\n";
        return 4;
    }
    timer.restart();
    const auto error = controller->sendFile(QStringLiteral("127.0.0.1"), 0,
                                            QUrl::fromLocalFile(home.path() + "/missing"));
    const qint64 sendMs = timer.elapsed();
    if (error.isEmpty() || sendMs > 50) {
        std::cerr << "发送校验阻塞：" << sendMs << " ms\n";
        return 5;
    }
    AppController::shutdown();
    return 0;
}
