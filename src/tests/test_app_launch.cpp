/**
* @file    test_app_launch.cpp
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   应用启动参数的回归测试
*
* 在没有显示服务的环境里断言 --version 的输出与退出码，保证版本查询
* 不依赖图形环境；同时核对 --help 的退出码。
*/

#include <QtTest>

#include <QProcess>
#include <QStringList>

#ifndef GRIDYARD_APP_PATH
#    error "构建系统应提供 GRIDYARD_APP_PATH"
#endif

#ifndef GRIDYARD_VERSION
#    error "构建系统应提供 GRIDYARD_VERSION"
#endif

namespace {

// 清掉显示相关的环境变量，模拟无显示服务的终端
QProcessEnvironment headlessEnvironment()
{
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.remove(QStringLiteral("DISPLAY"));
    environment.remove(QStringLiteral("WAYLAND_DISPLAY"));
    return environment;
}

}

class AppLaunchTest : public QObject {
private:
    Q_OBJECT

private slots:
    // 版本输出的文字与退出码
    void versionFlagPrintsVersion();
    // 用法说明也应在无显示服务时正常退出
    void helpFlagExitsZero();
    // 连接参数错误时在创建窗口之前退出
    void invalidConnectionPort();
    // 孤立的测试实例标记不被接受
    void standaloneFixtureRejected();
};

// 版本输出的文字与退出码
void AppLaunchTest::versionFlagPrintsVersion()
{
    QProcess process;
    process.setProcessEnvironment(headlessEnvironment());
    process.start(QStringLiteral(GRIDYARD_APP_PATH), {QStringLiteral("--version")});
    QVERIFY2(process.waitForFinished(10000), "应用未在超时前退出");

    QCOMPARE(process.exitStatus(), QProcess::NormalExit);
    QCOMPARE(process.exitCode(), 0);

    const QString output = QString::fromLocal8Bit(process.readAllStandardOutput()).trimmed();
    QCOMPARE(output, QStringLiteral("GridYard %1").arg(QStringLiteral(GRIDYARD_VERSION)));
}

// 用法说明也应在无显示服务时正常退出
void AppLaunchTest::helpFlagExitsZero()
{
    QProcess process;
    process.setProcessEnvironment(headlessEnvironment());
    process.start(QStringLiteral(GRIDYARD_APP_PATH), {QStringLiteral("--help")});
    QVERIFY2(process.waitForFinished(10000), "应用未在超时前退出");

    QCOMPARE(process.exitStatus(), QProcess::NormalExit);
    QCOMPARE(process.exitCode(), 0);
    const auto output = process.readAllStandardOutput();
    QVERIFY(output.contains("--version"));
    // 测试实例标记只供自动拉起，不能出现在用法说明里
    QVERIFY(!output.contains("--fixture"));
}

// 非法端口不依赖显示环境即可拒绝
void AppLaunchTest::invalidConnectionPort()
{
    QProcess process;
    process.setProcessEnvironment(headlessEnvironment());
    process.start(QStringLiteral(GRIDYARD_APP_PATH), {QStringLiteral("--connect=127.0.0.1:0")});
    QVERIFY2(process.waitForFinished(10000), "应用未在超时前退出");
    QCOMPARE(process.exitStatus(), QProcess::NormalExit);
    QCOMPARE(process.exitCode(), 2);
}

// 测试实例标记必须与自动编号同用，孤立传入直接拒绝
void AppLaunchTest::standaloneFixtureRejected()
{
    QProcess process;
    process.setProcessEnvironment(headlessEnvironment());
    process.start(QStringLiteral(GRIDYARD_APP_PATH), {QStringLiteral("--fixture")});
    QVERIFY2(process.waitForFinished(10000), "应用未在超时前退出");
    QCOMPARE(process.exitStatus(), QProcess::NormalExit);
    QCOMPARE(process.exitCode(), 2);
    QVERIFY(process.readAllStandardError().contains(QStringLiteral("测试实例标记仅用于自动编号").toUtf8()));
}

QTEST_APPLESS_MAIN(AppLaunchTest)

#include "test_app_launch.moc"
