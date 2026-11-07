/**
* @file    test_receive_path.cpp
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   默认接收路径构造的回归测试
*
* 用隔离的临时主目录验证取值，并核对构造过程不产生任何目录。
* 目录创建属于后续版本的业务，本步一旦发现目录出现即判失败。
*/

#include <QtTest>

#include <QByteArray>
#include <QTemporaryDir>

#include <cstdlib>
#include <filesystem>
#include <string>

#include "storage/ReceiveDirectory.h"

class ReceivePathTest : public QObject {
private:
    Q_OBJECT

private slots:
    // 拼接规则：主目录下固定两级子目录
    void pathUnderHome();
    // 隔离主目录下取值正确且目录不存在
    void pathFromHomeEnvironment();
    // 显式路径原样保存，构造不访问文件系统
    void rootPathIsStoredAsGiven();
};

void ReceivePathTest::pathUnderHome()
{
    const std::filesystem::path home{"/tmp/gridyard-home-sample"};
    QCOMPARE(ReceiveDirectory::defaultRootPathUnder(home), home / "GridYard" / "document");
}

void ReceivePathTest::pathFromHomeEnvironment()
{
    QTemporaryDir sandbox;
    QVERIFY2(sandbox.isValid(), "临时主目录创建失败");
    const std::string home = sandbox.path().toStdString();

    const QByteArray previous = qgetenv("HOME");
    QVERIFY(::setenv("HOME", home.c_str(), 1) == 0);

    const std::filesystem::path expected = std::filesystem::path{home} / "GridYard" / "document";
    const std::filesystem::path actual = ReceiveDirectory::defaultRootPath();

    if (previous.isEmpty()) {
        ::unsetenv("HOME");
    } else {
        ::setenv("HOME", previous.constData(), 1);
    }

    QCOMPARE(actual, expected);
    // 只读构造不能留下目录：本步约定绝不自动建目录
    QVERIFY2(!std::filesystem::exists(expected.parent_path()), "构造过程不应创建任何目录");
}

void ReceivePathTest::rootPathIsStoredAsGiven()
{
    const std::filesystem::path given{"/tmp/gridyard-demo/receive"};
    const ReceiveDirectory directory{given};
    QCOMPARE(directory.rootPath(), given);
    QVERIFY(!std::filesystem::exists(given));
}

QTEST_APPLESS_MAIN(ReceivePathTest)

#include "test_receive_path.moc"
