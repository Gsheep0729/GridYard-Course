/**
* @file    test_receive_path.cpp
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   默认接收路径构造的回归测试
*
* 用隔离的临时目录验证路径取值、查询结果和只读行为。
*/

#include <QtTest>

#include <QByteArray>
#include <QFile>
#include <QTemporaryDir>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include "ReceiveDesk.h"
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
    // 四类查询及刷新不修改路径对象
    void inspectionIsReadOnly();
};

// 拼接规则：主目录下固定两级子目录
void ReceivePathTest::pathUnderHome()
{
    const std::filesystem::path home{"/tmp/gridyard-home-sample"};
    QCOMPARE(ReceiveDirectory::defaultRootPathUnder(home), home / "GridYard" / "document");
}

// 隔离主目录下取值正确且目录不存在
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
    // 只读构造不能留下目录：构造只读，不自动建目录
    QVERIFY2(!std::filesystem::exists(expected.parent_path()), "构造过程不应创建任何目录");
}

// 显式路径原样保存，构造不访问文件系统
void ReceivePathTest::rootPathIsStoredAsGiven()
{
    const std::filesystem::path given{"/tmp/gridyard-demo/receive"};
    const ReceiveDirectory directory{given};
    QCOMPARE(directory.rootPath(), given);
    QVERIFY(!std::filesystem::exists(given));
}

// 四类查询及刷新不修改路径对象
void ReceivePathTest::inspectionIsReadOnly()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    const std::filesystem::path base{sandbox.path().toStdString()};
    const auto target = base / "receive";
    const ReceiveDirectory directory{target};
    ReceiveDesk desk{directory};

    desk.refresh();
    QCOMPARE(desk.status(), ReceiveStatus::Missing);
    QVERIFY(!std::filesystem::exists(target));

    QVERIFY(std::filesystem::create_directory(target));
    const auto directoryBefore = std::filesystem::status(target);
    desk.refresh();
    QCOMPARE(desk.status(), ReceiveStatus::Directory);
    QCOMPARE(std::filesystem::status(target).type(), directoryBefore.type());
    QCOMPARE(std::filesystem::status(target).permissions(), directoryBefore.permissions());
    QVERIFY(std::filesystem::is_empty(target));

    QVERIFY(std::filesystem::remove(target));
    {
        std::ofstream file{target};
        file << "keep";
        QVERIFY(file.good());
    }
    const auto fileBefore = std::filesystem::status(target);
    const auto sizeBefore = std::filesystem::file_size(target);
    desk.refresh();
    QCOMPARE(desk.status(), ReceiveStatus::Other);
    QCOMPARE(std::filesystem::status(target).type(), fileBefore.type());
    QCOMPARE(std::filesystem::status(target).permissions(), fileBefore.permissions());
    QCOMPARE(std::filesystem::file_size(target), sizeBefore);
    std::ifstream file{target};
    std::string contents;
    file >> contents;
    QCOMPARE(contents, std::string{"keep"});

    QFile beforeError{QString::fromStdString(target.string())};
    QVERIFY(beforeError.open(QIODevice::ReadOnly));
    const QByteArray contentsBeforeError = beforeError.readAll();
    QCOMPARE(beforeError.error(), QFileDevice::NoError);
    QCOMPARE(contentsBeforeError, QByteArray{"keep"});
    beforeError.close();

    const auto invalid = target / "child";
    const ReceiveDirectory invalidDirectory{invalid};
    ReceiveDesk invalidDesk{invalidDirectory};
    invalidDesk.refresh();
    QCOMPARE(invalidDesk.status(), ReceiveStatus::Error);
    QCOMPARE(std::filesystem::status(target).type(), fileBefore.type());
    QCOMPARE(std::filesystem::status(target).permissions(), fileBefore.permissions());
    QCOMPARE(std::filesystem::file_size(target), sizeBefore);
    QFile afterError{QString::fromStdString(target.string())};
    QVERIFY(afterError.open(QIODevice::ReadOnly));
    const QByteArray contentsAfterError = afterError.readAll();
    QCOMPARE(afterError.error(), QFileDevice::NoError);
    QCOMPARE(contentsAfterError, contentsBeforeError);
    QCOMPARE(directory.rootPath(), target);
    QCOMPARE(invalidDirectory.rootPath(), invalid);
}

QTEST_APPLESS_MAIN(ReceivePathTest)

#include "test_receive_path.moc"
