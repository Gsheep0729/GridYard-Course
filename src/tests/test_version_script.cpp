/**
* @file    test_version_script.cpp
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   版本检查脚本的正负例
*
* 在临时目录里拼出最小仓库结构，逐条制造漂移，断言脚本的退出码与提示，
* 从而确认脚本不会对真实仓库的版本漂移失去判断力。
*/

#include <QtTest>

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextStream>

#ifndef GRIDYARD_SRC_DIR
#    error "构建系统应提供 GRIDYARD_SRC_DIR"
#endif

namespace {

const QString kScriptPath = QStringLiteral(GRIDYARD_SRC_DIR) + "/scripts/check_versions.py";

// 按给定版本写入最小仓库结构，用于构造正负例
bool writeFixture(const QString &root, const QString &cmakeVersion, const QString &appVersion,
                  const QString &readmeVersion, const QString &pkgbuildVersion,
                  const QString &changelogVersion)
{
    const QDir dir{root};
    if (!dir.mkpath(QStringLiteral("src/client")) || !dir.mkpath(QStringLiteral("src/scripts"))) {
        return false;
    }

    auto writeFile = [](const QString &path, const QString &text) {
        QFile file{path};
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            return false;
        }
        QTextStream stream{&file};
        stream << text;
        return true;
    };

    const bool written =
        writeFile(dir.filePath(QStringLiteral("src/CMakeLists.txt")),
                  QStringLiteral("project(GridYard VERSION %1 LANGUAGES CXX)\n").arg(cmakeVersion))
        && writeFile(dir.filePath(QStringLiteral("src/client/main.cpp")),
                     QStringLiteral("int main() { QCoreApplication::setApplicationVersion(\"%1\"); }\n")
                         .arg(appVersion))
        && writeFile(dir.filePath(QStringLiteral("README.md")),
                     QStringLiteral("| 项目版本 | v%1 |\n").arg(readmeVersion))
        && writeFile(dir.filePath(QStringLiteral("src/scripts/PKGBUILD")),
                     QStringLiteral("pkgname=gridyard\npkgver=%1\n").arg(pkgbuildVersion))
        && writeFile(dir.filePath(QStringLiteral("CHANGELOG.md")),
                     QStringLiteral("## [v%1] - 2026-11-24\n").arg(changelogVersion));
    return written;
}

// 运行脚本并返回退出码
int runScript(const QString &root, QString *output = nullptr)
{
    QProcess process;
    process.start(QStringLiteral("python3"),
                  {QStringLiteral("-B"), kScriptPath, QStringLiteral("--root"), root});
    if (!process.waitForFinished(20000)) {
        return -100;
    }
    if (output != nullptr) {
        *output = QString::fromLocal8Bit(process.readAllStandardOutput())
                  + QString::fromLocal8Bit(process.readAllStandardError());
    }
    return process.exitCode();
}

}

class VersionScriptTest : public QObject {
private:
    Q_OBJECT

private slots:
    // 四处一致且日志条目齐备时通过
    void consistentTreePasses();
    // 单处声明漂移即失败，并指摘到文件
    void driftingDeclarationFails();
    // 缺少对应日志条目即失败
    void missingChangelogEntryFails();
    // 重复声明或更新日志首条版本不一致都必须失败
    void duplicateOrStaleVersionFails();
    // 非三段数字版本不被接受
    void malformedVersionFails();
};

// 四处一致且日志条目齐备时通过
void VersionScriptTest::consistentTreePasses()
{
    QVERIFY2(!QStandardPaths::findExecutable(QStringLiteral("python3")).isEmpty(),
             "未找到 python3，无法运行版本检查脚本");

    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeFixture(sandbox.path(), QStringLiteral("0.1.0"), QStringLiteral("0.1.0"),
                         QStringLiteral("0.1.0"), QStringLiteral("0.1.0"), QStringLiteral("0.1.0")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 0);
    QVERIFY(output.contains(QStringLiteral("v0.1.0")));
}

// 单处声明漂移即失败，并指摘到文件
void VersionScriptTest::driftingDeclarationFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeFixture(sandbox.path(), QStringLiteral("0.1.0"), QStringLiteral("0.1.1"),
                         QStringLiteral("0.1.0"), QStringLiteral("0.1.0"), QStringLiteral("0.1.0")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 1);
    QVERIFY(output.contains(QStringLiteral("src/client/main.cpp")));
}

// 缺少对应日志条目即失败
void VersionScriptTest::missingChangelogEntryFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeFixture(sandbox.path(), QStringLiteral("0.1.0"), QStringLiteral("0.1.0"),
                         QStringLiteral("0.1.0"), QStringLiteral("0.1.0"), QStringLiteral("0.0.9")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 1);
    QVERIFY(output.contains(QStringLiteral("CHANGELOG.md")));
}

// 防止仅靠旧条目或两处相同的声明通过检查
void VersionScriptTest::duplicateOrStaleVersionFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    const QString version = QStringLiteral("0.1.0");
    QVERIFY(writeFixture(sandbox.path(), version, version, version, version, version));
    QFile readme{sandbox.filePath(QStringLiteral("README.md"))};
    QVERIFY(readme.open(QIODevice::WriteOnly | QIODevice::Append));
    QVERIFY(readme.write("| 项目版本 | v0.1.0 |\n") > 0);
    readme.close();
    QCOMPARE(runScript(sandbox.path()), 1);
    QVERIFY(writeFixture(sandbox.path(), version, version, version, version, version));
    QFile changelog{sandbox.filePath(QStringLiteral("CHANGELOG.md"))};
    QVERIFY(changelog.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QVERIFY(changelog.write("## [v0.1.1] - 2026-11-26\n## [v0.1.0] - 2026-11-24\n") > 0);
    changelog.close();
    QCOMPARE(runScript(sandbox.path()), 1);
}

// 非三段数字版本不被接受
void VersionScriptTest::malformedVersionFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeFixture(sandbox.path(), QStringLiteral("0.1.0"), QStringLiteral("0.1.0"),
                         QStringLiteral("0.1.0"), QStringLiteral("0.1.0-dev"), QStringLiteral("0.1.0")));

    QCOMPARE(runScript(sandbox.path()), 1);
}

QTEST_APPLESS_MAIN(VersionScriptTest)

#include "test_version_script.moc"
