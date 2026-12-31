/**
* @file    test_worker_shutdown.cpp
* @version 1.2.0
* @date    2026-12-01
* @author  GridYard Team
* @brief   Worker 线程归属与启动握手超时测试
*
* 三个 QObject Worker 按装配骨架 moveToThread，删除连接先于线程启动建立；
* 另用慢初始化对象复现启动握手超时，确认超时后不读取启动结果。
*/

#include <QDir>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>

#include <QtTest>

#include <atomic>
#include <chrono>
#include <memory>

namespace {

// 启动握手结果，端口为零表示尚未发布
struct Startup {
    QString error;  // 初始化未完成时不读取
    quint16 port{0};  // 等待完成通知后才能使用
};

// 探针 Worker：记录析构线程与定时器归属
class ProbeWorker : public QObject {
private:
    Q_OBJECT

public:
    ProbeWorker(QThread *owner, std::atomic<int> *destroyed, std::atomic<bool> *inWorker,
                std::atomic<bool> *timersOk, QSemaphore *ready)
        : _owner{owner}
        , _destroyed{destroyed}
        , _inWorker{inWorker}
        , _timersOk{timersOk}
        , _ready{ready}
    {
    }

    // 析构发生在所属线程时记录成功
    virtual ~ProbeWorker() override
    {
        if (QThread::currentThread() != _owner) _inWorker->store(false);
        _destroyed->fetch_add(1);
    }

    // 在所属线程创建两个定时器并登记线程归属
    void initialize()
    {
        Q_ASSERT(QThread::currentThread() == thread());
        auto *first = new QTimer{this};
        auto *second = new QTimer{this};
        if (first->thread() != thread() || second->thread() != thread()) _timersOk->store(false);
        _ready->release();
    }

private:
    QThread *_owner{nullptr};  // 预期所属线程
    std::atomic<int> *_destroyed{nullptr};  // 析构计数
    std::atomic<bool> *_inWorker{nullptr};  // 是否在所属线程析构
    std::atomic<bool> *_timersOk{nullptr};  // 定时器是否在所属线程创建
    QSemaphore *_ready{nullptr};  // 初始化完成通知
};

// 慢初始化 Worker：阻塞超过握手时限后才写入端口
class SlowWorker : public QObject {
private:
    Q_OBJECT

public:
    // 固定延时后发布端口
    void initialize(std::shared_ptr<Startup> startup, QSemaphore *ready)
    {
        QThread::sleep(1);
        startup->port = 12345;
        ready->release();
    }
};

// 阻塞槽 Worker：用于确认限时等待会返回而不是挂死
class BlockingWorker : public QObject {
private:
    Q_OBJECT

public:
    // 占住所属线程的槽
    void occupy(int milliseconds)
    {
        QThread::msleep(static_cast<unsigned long>(milliseconds));
    }
};

}

// Worker 线程归属与启动握手超时
class WorkerShutdownTest : public QObject {
    Q_OBJECT

private slots:
    // 三个 Worker 均在各自线程析构，定时器也属于各自线程
    void threeWorkersDestroyInTheirThreads();
    // 启动握手超时后不读启动结果，端口保持为零
    void startupHandshakeTimeoutKeepsPortZero();
    // 子进程复现控制器启动握手超时，断言 stderr、退出码与端口 0
    void startupHandshakeTimeoutSubprocess();
    // 文件工作延迟时，关窗仍要排空历史并清理临时文件
    void closeDuringPreparation();
    // 槽被占住时线程等待可按期限返回，而不是无限挂起
    void blockedSlotDoesNotHangWait();
};

// 三个 Worker 均在各自线程析构，定时器也属于各自线程
void WorkerShutdownTest::threeWorkersDestroyInTheirThreads()
{
    QThread threads[3];
    QSemaphore ready;
    std::atomic<int> destroyed{0};
    std::atomic<bool> inWorker{true};
    std::atomic<bool> timersOk{true};
    ProbeWorker *workers[3]{};
    for (int index = 0; index < 3; ++index) {
        workers[index] = new ProbeWorker{&threads[index], &destroyed, &inWorker, &timersOk, &ready};
        workers[index]->moveToThread(&threads[index]);
        // 删除连接必须先于线程启动建立
        connect(&threads[index], &QThread::finished, workers[index], &QObject::deleteLater);
        threads[index].start();
        QMetaObject::invokeMethod(workers[index], [worker = workers[index]] { worker->initialize(); },
                                  Qt::QueuedConnection);
    }
    QVERIFY(ready.tryAcquire(3, 3000));
    for (auto &thread : threads) thread.quit();
    for (auto &thread : threads) QVERIFY(thread.wait(3000));
    // wait 返回时 finished→deleteLater 应已在各自线程完成析构
    QCOMPARE(destroyed.load(), 3);
    QVERIFY(inWorker.load());
    QVERIFY(timersOk.load());
}

// 启动握手超时后不读启动结果，端口保持为零
void WorkerShutdownTest::startupHandshakeTimeoutKeepsPortZero()
{
    QThread thread;
    auto worker = new SlowWorker;
    worker->moveToThread(&thread);
    connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
    thread.start();
    auto startup = std::make_shared<Startup>();
    auto ready = std::make_shared<QSemaphore>();
    QMetaObject::invokeMethod(worker, [worker, startup, ready] { worker->initialize(startup, ready.get()); },
                              Qt::QueuedConnection);
    quint16 publishedPort = 0;
    if (ready->tryAcquire(1, 50)) publishedPort = startup->port;
    QCOMPARE(publishedPort, quint16{0});
    // 超时方保留本地默认值，等通知到达后才检查共享结果
    QVERIFY(ready->tryAcquire(1, 3000));
    QCOMPARE(startup->port, quint16{12345});
    thread.quit();
    QVERIFY(thread.wait(3000));
}

// 子进程复现控制器启动握手超时，断言 stderr、退出码与端口 0
void WorkerShutdownTest::startupHandshakeTimeoutSubprocess()
{
    QTemporaryDir home;
    QVERIFY(home.isValid());
    QVERIFY(QDir{}.mkpath(home.path() + "/runtime"));
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert("HOME", home.path());
    environment.insert("XDG_CONFIG_HOME", home.path() + "/config");
    environment.insert("XDG_DATA_HOME", home.path() + "/data");
    environment.insert("XDG_STATE_HOME", home.path() + "/state");
    environment.insert("XDG_CACHE_HOME", home.path() + "/cache");
    environment.insert("XDG_RUNTIME_DIR", home.path() + "/runtime");
    environment.insert("QT_QPA_PLATFORM", "offscreen");
    environment.insert("QT_QUICK_BACKEND", "software");
    environment.insert("GRIDYARD_STARTUP_TIMEOUT_MS", "1");
    environment.insert("GRIDYARD_STARTUP_DELAY_MS", "200");
    QProcess process;
    process.setProcessEnvironment(environment);
    process.start(QStringLiteral(GRIDYARD_GUI_TEST_PATH), {QStringLiteral("--startup-timeout-child")});
    QVERIFY(process.waitForStarted(5000));
    QVERIFY(process.waitForFinished(20000));
    const auto output = process.readAllStandardOutput();
    const auto error = process.readAllStandardError();
    QCOMPARE(process.exitStatus(), QProcess::NormalExit);
    QCOMPARE(process.exitCode(), 0);
    QVERIFY2(output.contains("boundPort=0"), output.constData());
    QVERIFY2(error.contains("网络初始化超时"), error.constData());
}

// 子进程退出码为零还不足以证明成功，必须确认最后一笔历史实际存在
void WorkerShutdownTest::closeDuringPreparation()
{
    for (const auto &mode : {QStringLiteral("--send-close"), QStringLiteral("--receive-close")}) {
        QProcess process;
        process.start(QStringLiteral(GRIDYARD_GUI_TEST_PATH), {mode});
        QVERIFY(process.waitForStarted(5000));
        QVERIFY(process.waitForFinished(15000));
        const auto error = process.readAllStandardError();
        QCOMPARE(process.exitStatus(), QProcess::NormalExit);
        QCOMPARE(process.exitCode(), 0);
        QVERIFY2(!error.contains("超时"), error.constData());
        QVERIFY(process.readAllStandardOutput().contains("preparation closed"));
    }
}

// 槽被占住时线程等待可按期限返回，而不是无限挂起
void WorkerShutdownTest::blockedSlotDoesNotHangWait()
{
    QThread thread;
    auto worker = new BlockingWorker;
    worker->moveToThread(&thread);
    connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
    thread.start();
    QMetaObject::invokeMethod(worker, [worker] { worker->occupy(500); }, Qt::QueuedConnection);
    QVERIFY(!thread.wait(100));
    thread.quit();
    QVERIFY(thread.wait(3000));
}

QTEST_GUILESS_MAIN(WorkerShutdownTest)

#include "test_worker_shutdown.moc"
