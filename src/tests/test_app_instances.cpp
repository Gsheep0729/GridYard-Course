/**
* @file    test_app_instances.cpp
* @version 0.2.0
* @date    2026-11-12
* @author  GridYard Team
* @brief   双产品进程的本地连接回归
*
* 使用隔离目录和离屏窗口启动两个实例，检查监听、主动连接和端口释放。
*/

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QLockFile>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QThread>

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <iostream>
#include <memory>
#include <vector>

#define CHECK(condition) do { if (!(condition)) { std::cerr << "检查失败：" << __LINE__ << '\n'; return 1; } } while (false)

namespace {

// 保证失败路径也只清理本测试创建的子进程
struct Child {
    QProcess process;  // 当前测试启动的产品进程
    ~Child()
    {
        if (process.state() != QProcess::NotRunning) {
            process.kill();
            process.waitForFinished(5000);
        }
    }
};

// 等待日志出现预期记录，同时检查被测进程仍在运行
bool waitForLog(QProcess &process, const QString &path, const QByteArray &message)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 10000 && process.state() != QProcess::NotRunning) {
        if (process.waitForFinished(1)) return false;
        QFile file{path};
        if (file.open(QIODevice::ReadOnly) && file.readAll().contains(message)) return true;
        QThread::msleep(25);
    }
    return false;
}

// 用真实回环连接检查监听端口
int connectPort(unsigned short port)
{
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(port);
    if (::connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0) return fd;
    ::close(fd);
    return -1;
}

// 检查监听端口是否可以再次绑定
bool canBind(unsigned short port)
{
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return false;
    const int reuse = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port);
    const bool available = ::bind(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0;
    ::close(fd);
    return available;
}

}

// 在隔离环境中启动两次产品程序并验证两侧连接日志
int main(int argc, char *argv[])
{
    QCoreApplication application{argc, argv};
    QTemporaryDir home;
    CHECK(home.isValid());
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("HOME"), home.path());
    environment.insert(QStringLiteral("XDG_CONFIG_HOME"), home.path() + QStringLiteral("/config"));
    environment.insert(QStringLiteral("XDG_DATA_HOME"), home.path() + QStringLiteral("/data"));
    environment.insert(QStringLiteral("XDG_STATE_HOME"), home.path() + QStringLiteral("/state"));
    environment.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    environment.insert(QStringLiteral("QT_QUICK_BACKEND"), QStringLiteral("software"));

    CHECK(canBind(35110));
    CHECK(canBind(35120));
    CHECK(canBind(35130));
    CHECK(canBind(35140));
    CHECK(canBind(35150));
    Child first;
    Child second;
    Child third;
    Child fourth;
    Child fifth;
    Child duplicate;
    Child reused;
    first.process.setProcessEnvironment(environment);
    second.process.setProcessEnvironment(environment);
    third.process.setProcessEnvironment(environment);
    fourth.process.setProcessEnvironment(environment);
    fifth.process.setProcessEnvironment(environment);
    auto duplicateEnvironment = environment;
    duplicateEnvironment.insert(QStringLiteral("HOME"), home.path() + QStringLiteral("/other-home"));
    duplicateEnvironment.insert(QStringLiteral("XDG_CONFIG_HOME"), home.path() + QStringLiteral("/other-config"));
    duplicateEnvironment.insert(QStringLiteral("XDG_STATE_HOME"), home.path() + QStringLiteral("/other-state"));
    duplicate.process.setProcessEnvironment(duplicateEnvironment);
    reused.process.setProcessEnvironment(environment);
    const auto firstLog = home.path() + QStringLiteral("/state/GridYard/instance-1/gridyard.log");
    const auto secondLog = home.path() + QStringLiteral("/state/GridYard/instance-2/gridyard.log");
    first.process.start(QStringLiteral(GRIDYARD_APP_PATH), {QStringLiteral("--instance=1")});
    CHECK(first.process.waitForStarted(5000));
    CHECK(waitForLog(first.process, firstLog, QByteArrayLiteral("35110")));
    second.process.start(QStringLiteral(GRIDYARD_APP_PATH),
                         {QStringLiteral("--instance=2"), QStringLiteral("--connect=127.0.0.1:35110")});
    CHECK(second.process.waitForStarted(5000));
    CHECK(waitForLog(second.process, secondLog, QByteArrayLiteral("35120")));
    CHECK(QDir{home.path() + QStringLiteral("/GridYard/instance-1/document")}.exists());
    CHECK(QDir{home.path() + QStringLiteral("/GridYard/instance-2/document")}.exists());
    CHECK(waitForLog(first.process, firstLog, QStringLiteral("TCP 连接已建立").toUtf8()));
    CHECK(waitForLog(second.process, secondLog, QStringLiteral("TCP 连接已建立").toUtf8()));
    const int firstConnection = connectPort(35110);
    CHECK(firstConnection >= 0);
    const int secondConnection = connectPort(35120);
    if (secondConnection < 0) ::close(firstConnection);
    CHECK(secondConnection >= 0);
    ::close(firstConnection);
    ::close(secondConnection);

    QTemporaryFile successReport;
    CHECK(successReport.open());
    const auto successPath = successReport.fileName();
    successReport.close();
    third.process.start(QStringLiteral(GRIDYARD_APP_PATH),
                        {QStringLiteral("--instance=auto"), QStringLiteral("--launch-report=") + successPath});
    CHECK(third.process.waitForStarted(5000));
    CHECK(waitForLog(third.process, successPath, QByteArrayLiteral("ok\n")));
    CHECK(waitForLog(third.process, home.path() + QStringLiteral("/state/GridYard/instance-3/gridyard.log"),
                     QByteArrayLiteral("35130")));
    const auto firstConfigDir = home.path() + QStringLiteral("/config/GridYard/instance-1");
    CHECK(QDir{}.mkpath(firstConfigDir));
    QFile firstConfig{firstConfigDir + QStringLiteral("/settings.conf")};
    CHECK(firstConfig.open(QIODevice::WriteOnly));
    CHECK(firstConfig.write("developer=1\n") == 12);
    firstConfig.close();
    duplicate.process.start(QStringLiteral(GRIDYARD_APP_PATH), {QStringLiteral("--instance=1")});
    CHECK(duplicate.process.waitForFinished(10000));
    CHECK(duplicate.process.exitStatus() == QProcess::NormalExit);
    CHECK(duplicate.process.exitCode() == 1);
    CHECK(duplicate.process.readAllStandardError().contains(QStringLiteral("实例编号 1 已被使用").toUtf8()));
    CHECK(firstConfig.open(QIODevice::ReadOnly));
    CHECK(firstConfig.readAll() == QByteArrayLiteral("developer=1\n"));
    firstConfig.close();
    CHECK(!QFile::exists(home.path() + QStringLiteral("/other-config/GridYard")));
    CHECK(!QFile::exists(home.path() + QStringLiteral("/other-state/GridYard")));
    CHECK(!QFile::exists(home.path() + QStringLiteral("/other-home/GridYard")));
    CHECK(first.process.state() != QProcess::NotRunning);

    fourth.process.start(QStringLiteral(GRIDYARD_APP_PATH), {QStringLiteral("--instance=auto")});
    fifth.process.start(QStringLiteral(GRIDYARD_APP_PATH), {QStringLiteral("--instance=auto")});
    CHECK(fourth.process.waitForStarted(5000));
    CHECK(fifth.process.waitForStarted(5000));
    const auto fourthLog = home.path() + QStringLiteral("/state/GridYard/instance-4/gridyard.log");
    const auto fifthLog = home.path() + QStringLiteral("/state/GridYard/instance-5/gridyard.log");
    QElapsedTimer allocationTimer;
    allocationTimer.start();
    while (allocationTimer.elapsed() < 10000 && (!QFile::exists(fourthLog) || !QFile::exists(fifthLog))
           && fourth.process.state() != QProcess::NotRunning && fifth.process.state() != QProcess::NotRunning) {
        fourth.process.waitForFinished(1);
        fifth.process.waitForFinished(1);
        QThread::msleep(25);
    }
    CHECK(QFile::exists(fourthLog));
    CHECK(QFile::exists(fifthLog));
    CHECK(fourth.process.state() != QProcess::NotRunning);
    CHECK(fifth.process.state() != QProcess::NotRunning);

    // 强制结束只用于测试资源清理，正常关窗另行验收
    first.process.kill();
    CHECK(first.process.waitForFinished(5000));
    CHECK(QFile::remove(firstLog));
    reused.process.start(QStringLiteral(GRIDYARD_APP_PATH), {QStringLiteral("--instance=auto")});
    CHECK(reused.process.waitForStarted(5000));
    CHECK(waitForLog(reused.process, firstLog, QByteArrayLiteral("35110")));
    reused.process.kill();
    third.process.kill();
    fourth.process.kill();
    fifth.process.kill();
    CHECK(reused.process.waitForFinished(5000));
    CHECK(third.process.waitForFinished(5000));
    CHECK(fourth.process.waitForFinished(5000));
    CHECK(fifth.process.waitForFinished(5000));
    second.process.kill();
    CHECK(second.process.waitForFinished(5000));
    CHECK(canBind(35110));
    CHECK(canBind(35120));

    const auto lockRoot = home.path() + QStringLiteral("/data/GridYard/instance-locks");
    std::vector<std::unique_ptr<QLockFile>> locks;
    for (int number = 1; number <= 9; ++number) {
        auto lock = std::make_unique<QLockFile>(lockRoot + QStringLiteral("/%1.lock").arg(number));
        lock->setStaleLockTime(0);
        CHECK(lock->tryLock(0));
        locks.push_back(std::move(lock));
    }
    QTemporaryFile exhaustedReport;
    CHECK(exhaustedReport.open());
    const auto exhaustedPath = exhaustedReport.fileName();
    exhaustedReport.close();
    Child exhausted;
    exhausted.process.setProcessEnvironment(environment);
    exhausted.process.start(QStringLiteral(GRIDYARD_APP_PATH),
                            {QStringLiteral("--instance=auto"), QStringLiteral("--launch-report=") + exhaustedPath});
    CHECK(exhausted.process.waitForFinished(10000));
    CHECK(exhausted.process.exitStatus() == QProcess::NormalExit);
    CHECK(exhausted.process.exitCode() == 1);
    QFile exhaustedResult{exhaustedPath};
    CHECK(exhaustedResult.open(QIODevice::ReadOnly));
    CHECK(exhaustedResult.readAll() == QByteArrayLiteral("exhausted\n"));

    QFile blockedRoot{home.path() + QStringLiteral("/blocked-data")};
    CHECK(blockedRoot.open(QIODevice::WriteOnly));
    blockedRoot.close();
    auto blockedEnvironment = environment;
    blockedEnvironment.insert(QStringLiteral("XDG_DATA_HOME"), blockedRoot.fileName());
    QTemporaryFile errorReport;
    CHECK(errorReport.open());
    const auto errorPath = errorReport.fileName();
    errorReport.close();
    Child blocked;
    blocked.process.setProcessEnvironment(blockedEnvironment);
    blocked.process.start(QStringLiteral(GRIDYARD_APP_PATH),
                          {QStringLiteral("--instance=auto"), QStringLiteral("--launch-report=") + errorPath});
    CHECK(blocked.process.waitForFinished(10000));
    CHECK(blocked.process.exitStatus() == QProcess::NormalExit);
    CHECK(blocked.process.exitCode() == 1);
    QFile errorResult{errorPath};
    CHECK(errorResult.open(QIODevice::ReadOnly));
    CHECK(errorResult.readAll() == QByteArrayLiteral("error\n"));
    return 0;
}
