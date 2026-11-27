/**
* @file    test_style_script.cpp
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   风格守卫脚本的正负例
*
* 各条防线各自构造违规样本，确认脚本能定位到文件与行；再用合规样本
* 确认不会误报：普通常量宏、带 #pragma once 的局部 #ifndef 默认值、
* 延伸到文件尾的特性条件块、前置 pragma 或前置 include 的文件头、
* 条件编译、字符串里的标签文字、文件头里的变更说明引用都要放行，
* 而各种注释前缀（含行尾写法）的类内 Doxygen 标签、缺 pragma 时两种
* 写法的整文件卫哨、真正的 Change Log 小标题都必须拦住。
*/

#include <QtTest>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextStream>

#ifndef GRIDYARD_SRC_DIR
#    error "构建系统应提供 GRIDYARD_SRC_DIR"
#endif

namespace {

const QString kScriptPath = QStringLiteral(GRIDYARD_SRC_DIR) + "/scripts/check_code_style.py";

// 写入样例文件，返回是否成功
bool writeSample(const QString &root, const QString &relativePath, const QString &text)
{
    QFileInfo info{QDir{root}.filePath(relativePath)};
    if (!QDir{}.mkpath(info.absolutePath())) {
        return false;
    }
    QFile file{info.absoluteFilePath()};
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return false;
    }
    QTextStream stream{&file};
    stream << text;
    return true;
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

// 合规样本：文件头规范、类内只用行注释、头文件带 #pragma once
QString cleanSample()
{
    return QStringLiteral("/**\n"
                          "* @file    Sample.h\n"
                          "* @version 0.1.0\n"
                          "* @date    2026-11-24\n"
                          "* @author  GridYard Team\n"
                          "* @brief   样例\n"
                          "*\n"
                          "* 说明文字。\n"
                          "*/\n"
                          "\n"
                          "#pragma once\n"
                          "\n"
                          "// 类说明\n"
                          "class Sample {\n"
                          "public:\n"
                          "    // 取名称\n"
                          "    int value() const;\n"
                          "};\n");
}

}

class StyleScriptTest : public QObject {
private:
    Q_OBJECT

private slots:
    // 合规样本通过
    void cleanSamplePasses();
    // Qt 网络类符号被拦下
    void qtNetworkSymbolFails();
    // 类内 Doxygen 标签被拦下
    void bodyDoxygenTagFails();
    // 各种注释写法的类内 Doxygen 标签全部被拦下
    void bodyDoxygenCommentFormsFail();
    // 行尾注释里的 Doxygen 标签被拦下
    void trailingDoxygenCommentFails();
    // 字符串里的标签文字不算注释
    void doxygenTextInStringPasses();
    // 头文件缺 #pragma once 被拦下
    void missingPragmaOnceFails();
    // 真正的三段式宏卫哨被拦下
    void ifndefGuardFails();
    // #if !defined 形式的卫哨同样被拦下
    void ifNotDefinedGuardFails();
    // 带 #pragma once 的局部 #ifndef 默认值不报卫哨
    void localIfndefDefaultPasses();
    // 已写 #pragma once 时，延伸到文件尾的特性条件块也放行
    void featureBlockAtEndOfFilePasses();
    // #pragma once 排在文件头注释之前时，头里的标签不算类内标签
    void pragmaBeforeHeaderPasses();
    // 前置 pragma 的排版下，类内标签仍要被拦住
    void pragmaBeforeHeaderBodyTagFails();
    // 普通常量宏不报卫哨
    void plainMacroPasses();
    // 条件编译块不报卫哨
    void conditionalCompilationPasses();
    // 文件头 Change Log 段被拦下
    void headerChangeLogFails();
    // 文件头里「变更历史：见 CHANGELOG.md」属正文引用，不算变更段
    void headerChangeLogReferencePasses();
    // 前置 include 之后带 @file 标识的文件头仍被识别
    void includeBeforeHeaderPasses();
    // 前置 include 的排版下，真正的 Change Log 段仍被拦下
    void includeBeforeHeaderChangeLogFails();
    // 前置 include 的排版下，类内标签仍被拦下
    void includeBeforeHeaderBodyTagFails();
    // 前置 include 且候选文档块漏写 @file 时，真实的 Change Log 段仍被拦下
    void missingFileFieldChangeLogFails();
    // 前置普通注释之后的类内标签仍被拦下
    void commentPrefixBodyTagFails();
    // 文件头正常提及 CHANGELOG.md 不算变更段
    void headerMentioningChangelogPasses();
    // QtNetwork 伞头与新增的套接字类符号被拦下
    void qtNetworkHeaderAndSocketSymbolsFail();
    // 注释里的类名不算引用
    void networkSymbolInCommentPasses();
    // 字符串里的类名不算引用（双引号与单引号）
    void networkSymbolInStringPasses();
    // 块注释与 #if 0 里的 #pragma once 不算有效
    void commentedPragmaOnceFails();
    // 单引号字符串里的标签文字不算注释
    void singleQuotedCommentTextPasses();
    // c/cc/hxx 后缀同样在扫描范围内
    void extraSuffixesScanned();
    // 折行字符串里的 Change Log 文字不算文件头小标题
    void wrappedChangeLogInStringPasses();
    // 文件头中的折行正文与未折行对照都通过
    void wrappedHeaderTextPasses();
    // 不同注释块与版本条目中的真实小标题被拦下
    void headerSectionContextFails();
    // QML 合规样本通过：输入处理器、property var 与 let/const
    void qmlStyleCleanSamplePasses();
    // QML 里出现 MouseArea 被拦下
    void qmlMouseAreaFails();
    // QML property 名以下划线开头被拦下
    void qmlPrivatePropertyFails();
    // JavaScript 用 var 声明变量被拦下，property var 放行
    void qmlVarStatementFails();
    // SIGNAL/SLOT 宏被拦下
    void signalSlotMacroFails();
    // 三参数 lambda connect 缺少上下文被拦下，四参数形态放行
    void lambdaConnectWithoutContextFails();
    // 重写虚函数缺 virtual 被拦下
    void overrideWithoutVirtualFails();
    // 指针初始化用 NULL 或 0 被拦下
    void pointerNullInitializationFails();
    // connectSlotsByName 被拦下
    void connectSlotsByNameFails();
};

// 合规样本通过
void StyleScriptTest::cleanSamplePasses()
{
    QVERIFY2(!QStandardPaths::findExecutable(QStringLiteral("python3")).isEmpty(),
             "未找到 python3，无法运行风格检查脚本");

    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Sample.h"), cleanSample()));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 0);
    QVERIFY(output.contains(QStringLiteral("通过")));
}

// Qt 网络类符号被拦下
void StyleScriptTest::qtNetworkSymbolFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Sample.cpp"),
                        cleanSample() + QStringLiteral("\nQTcpSocket *socket = nullptr;\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 1);
    QVERIFY(output.contains(QStringLiteral("Sample.cpp")));
}

// 类内 Doxygen 标签被拦下
void StyleScriptTest::bodyDoxygenTagFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Sample.h"), cleanSample()));
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Body.cpp"),
                        QStringLiteral("// 实现\n"
                                       "/** @brief 取名称 */\n"
                                       "int Sample::value() const { return 0; }\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 1);
    QVERIFY(output.contains(QStringLiteral("Doxygen")));
}

// 头文件缺 #pragma once 被拦下
void StyleScriptTest::missingPragmaOnceFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/NoGuard.h"),
                        QStringLiteral("// 无守卫\nclass NoGuard {};\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 1);
    QVERIFY(output.contains(QStringLiteral("#pragma once")));
}

// 各种注释写法的类内 Doxygen 标签全部被拦下
void StyleScriptTest::bodyDoxygenCommentFormsFail()
{
    // 每种注释前缀都要被识别，漏掉任何一种都会放过真实违规
    const QStringList forms{
        QStringLiteral("/// @brief 取名称"),
        QStringLiteral("//! @brief 取名称"),
        QStringLiteral("/**< @brief 取名称 */"),
        QStringLiteral("/*! @param v 取值 */"),
        QStringLiteral(" * @return 名称"),
        QStringLiteral("// @brief 取名称"),
    };

    for (const QString &form : forms) {
        QTemporaryDir sandbox;
        QVERIFY(sandbox.isValid());
        QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Form.h"),
                            QStringLiteral("#pragma once\n%1\nint value(int v);\n").arg(form)));

        QString output;
        const int exitCode = runScript(sandbox.path(), &output);
        QVERIFY2(exitCode == 1, qPrintable(QStringLiteral("未被拦下：%1 → %2").arg(form, output)));
    }
}

// 真正的三段式宏卫哨被拦下
void StyleScriptTest::ifndefGuardFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/OldGuard.h"),
                        QStringLiteral("#ifndef OLD_GUARD_H\n"
                                       "#define OLD_GUARD_H\n"
                                       "class OldGuard {};\n"
                                       "#endif\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 1);
    QVERIFY(output.contains(QStringLiteral("宏卫哨")));
}

// 普通常量宏不报卫哨
void StyleScriptTest::plainMacroPasses()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Macro.h"),
                        QStringLiteral("#pragma once\n"
                                       "#define GRIDYARD_MAX_ITEMS 8\n"
                                       "class Macro {};\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 0);
}

// 条件编译块不报卫哨
void StyleScriptTest::conditionalCompilationPasses()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Conditional.h"),
                        QStringLiteral("#pragma once\n"
                                       "#ifdef Q_OS_WIN\n"
                                       "int winOnly();\n"
                                       "#endif\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 0);
}

// 文件头 Change Log 段被拦下
void StyleScriptTest::headerChangeLogFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Old.h"),
                        QStringLiteral("/**\n"
                                       "* @file    Old.h\n"
                                       "* @brief   样例\n"
                                       "*\n"
                                       "* Change Log:\n"
                                       "* [v1.0] 初版\n"
                                       "*/\n"
                                       "\n"
                                       "#pragma once\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 1);
    QVERIFY(output.contains(QStringLiteral("Change Log")));
}

// 行尾注释里的 Doxygen 标签被拦下
void StyleScriptTest::trailingDoxygenCommentFails()
{
    // 声明行尾的注释同样属于类内说明，两种写法都要拦
    const QStringList forms{
        QStringLiteral("int value; ///< @brief 取名称\n"),
        QStringLiteral("int value; /**< @brief 取名称 */\n"),
    };

    for (const QString &form : forms) {
        QTemporaryDir sandbox;
        QVERIFY(sandbox.isValid());
        QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Trailing.h"),
                            QStringLiteral("#pragma once\n%1").arg(form)));

        QString output;
        const int exitCode = runScript(sandbox.path(), &output);
        QVERIFY2(exitCode == 1, qPrintable(QStringLiteral("行尾标签未被拦下：%1 → %2").arg(form, output)));
    }
}

// 字符串里的标签文字不算注释
void StyleScriptTest::doxygenTextInStringPasses()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Text.h"),
                        QStringLiteral("#pragma once\n"
                                       "const char *help = \"@brief 只是字符串\";\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 0);
}

// #if !defined 形式的卫哨同样被拦下
void StyleScriptTest::ifNotDefinedGuardFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/OldStyle.h"),
                        QStringLiteral("#if !defined(OLD_STYLE_H)\n"
                                       "#define OLD_STYLE_H\n"
                                       "class OldStyle {};\n"
                                       "#endif\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 1);
    QVERIFY(output.contains(QStringLiteral("宏卫哨")));
}

// 带 #pragma once 的局部 #ifndef 默认值不报卫哨
void StyleScriptTest::localIfndefDefaultPasses()
{
    // 条件块直接收在文件尾，这是最容易与整文件卫哨混淆的形态
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Default.h"),
                        QStringLiteral("#pragma once\n"
                                       "#ifndef GRIDYARD_HEIGHT\n"
                                       "#define GRIDYARD_HEIGHT 4\n"
                                       "#endif\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 0);
}

// 已写 #pragma once 时，延伸到文件尾的特性条件块也放行
void StyleScriptTest::featureBlockAtEndOfFilePasses()
{
    // 已写 #pragma once 时，两种写法的文件尾特性条件块都应放行
    const QStringList samples{
        QStringLiteral("#pragma once\n"
                       "#if !defined(GRIDYARD_TRACE)\n"
                       "#define GRIDYARD_TRACE 0\n"
                       "void trace();\n"
                       "#endif\n"),
        QStringLiteral("#pragma once\n"
                       "#ifndef GRIDYARD_TRACE\n"
                       "#define GRIDYARD_TRACE 0\n"
                       "void trace();\n"
                       "#endif\n"),
    };

    for (const QString &sample : samples) {
        QTemporaryDir sandbox;
        QVERIFY(sandbox.isValid());
        QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Feature.h"), sample));

        QString output;
        const int exitCode = runScript(sandbox.path(), &output);
        QVERIFY2(exitCode == 0, qPrintable(QStringLiteral("文件尾特性块被误报：%1").arg(output)));
    }
}

// #pragma once 排在文件头注释之前时，头里的标签不算类内标签
void StyleScriptTest::pragmaBeforeHeaderPasses()
{
    // 前置 pragma 是规范示例的写法，文件头里的标签不能被当成类内标签
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/PragmaFirst.h"),
                        QStringLiteral("#pragma once\n"
                                       "/**\n"
                                       "* @file    PragmaFirst.h\n"
                                       "* @brief   样例\n"
                                       "*\n"
                                       "* 前置 pragma 的排版。\n"
                                       "*/\n"
                                       "\n"
                                       "class PragmaFirst {};\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 0);
}

// 文件头里「变更历史：见 CHANGELOG.md」属正文引用，不算变更段
void StyleScriptTest::headerChangeLogReferencePasses()
{
    // 「变更历史：见 CHANGELOG.md」是引用说明，不是小标题
    const QStringList references{
        QStringLiteral("/**\n"
                       "* @file    A.h\n"
                       "* @brief   样例\n"
                       "*\n"
                       "* 变更历史：见根目录 CHANGELOG.md。\n"
                       "*/\n"
                       "#pragma once\n"),
        QStringLiteral("/**\n"
                       "* @file    A.h\n"
                       "* @brief   样例\n"
                       "*\n"
                       "* Change Log: 见根目录 CHANGELOG.md。\n"
                       "*/\n"
                       "#pragma once\n"),
    };

    for (const QString &reference : references) {
        QTemporaryDir sandbox;
        QVERIFY(sandbox.isValid());
        QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Ref.h"), reference));

        QString output;
        const int exitCode = runScript(sandbox.path(), &output);
        QVERIFY2(exitCode == 0, qPrintable(QStringLiteral("正文引用被误报：%1").arg(output)));
    }
}

// 前置 include 之后带 @file 标识的文件头仍被识别
void StyleScriptTest::includeBeforeHeaderPasses()
{
    // 前置 include 与普通注释之后，带 @file 标识的文件头仍应被识别
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/LateHeader.h"),
                        QStringLiteral("#include <string>\n"
                                       "// 前置说明\n"
                                       "/**\n"
                                       "* @file    LateHeader.h\n"
                                       "* @brief   样例\n"
                                       "*\n"
                                       "* 职责说明。\n"
                                       "*/\n"
                                       "\n"
                                       "#pragma once\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 0);
}

// 前置 include 的排版下，真正的 Change Log 段仍被拦下
void StyleScriptTest::includeBeforeHeaderChangeLogFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/LateChange.h"),
                        QStringLiteral("#include <string>\n"
                                       "/**\n"
                                       "* @file    LateChange.h\n"
                                       "* @brief   样例\n"
                                       "*\n"
                                       "* Change Log:\n"
                                       "* [v1.0] 初版\n"
                                       "*/\n"
                                       "#pragma once\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 1);
    QVERIFY(output.contains(QStringLiteral("Change Log")));
}

// 前置 include 的排版下，类内标签仍被拦下
void StyleScriptTest::includeBeforeHeaderBodyTagFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/LateBody.h"),
                        QStringLiteral("#include <string>\n"
                                       "/**\n"
                                       "* @file    LateBody.h\n"
                                       "* @brief   样例\n"
                                       "*/\n"
                                       "#pragma once\n"
                                       "\n"
                                       "class LateBody {\n"
                                       "    int value; ///< @brief 取名称\n"
                                       "};\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 1);
    QVERIFY(output.contains(QStringLiteral("Doxygen")));
}

// 前置 pragma 的排版下，类内标签仍要被拦住
void StyleScriptTest::pragmaBeforeHeaderBodyTagFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/PragmaBody.h"),
                        QStringLiteral("#pragma once\n"
                                       "/**\n"
                                       "* @file    PragmaBody.h\n"
                                       "* @brief   样例\n"
                                       "*/\n"
                                       "\n"
                                       "class PragmaBody {\n"
                                       "    int value; ///< @brief 取名称\n"
                                       "};\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 1);
    QVERIFY(output.contains(QStringLiteral("Doxygen")));
}

// 文件头正常提及 CHANGELOG.md 不算变更段
void StyleScriptTest::headerMentioningChangelogPasses()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Doc.h"),
                        QStringLiteral("/**\n"
                                       "* @file    Doc.h\n"
                                       "* @brief   样例\n"
                                       "*\n"
                                       "* 逐版变更见根目录 CHANGELOG.md。\n"
                                       "*/\n"
                                       "\n"
                                       "#pragma once\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 0);
}

// 前置 include 且候选文档块漏写 @file 时，真实的 Change Log 段仍被拦下
void StyleScriptTest::missingFileFieldChangeLogFails()
{
    // 候选文档块漏写 @file 时既不能当文件头，也不能让变更段静默通过
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/NoField.h"),
                        QStringLiteral("#include <string>\n"
                                       "/**\n"
                                       "* 职责说明\n"
                                       "*\n"
                                       "* Change Log:\n"
                                       "* [v1.0] 初版\n"
                                       "*/\n"
                                       "#pragma once\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 1);
    QVERIFY(output.contains(QStringLiteral("Change Log")));
}

// 前置普通注释之后的类内标签仍被拦下
void StyleScriptTest::commentPrefixBodyTagFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/PrefixBody.h"),
                        QStringLiteral("// 前置说明\n"
                                       "/** @brief 只是一个类说明 */\n"
                                       "class PrefixBody {};\n"
                                       "#pragma once\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 1);
    QVERIFY(output.contains(QStringLiteral("Doxygen")));
}

// QtNetwork 伞头与新增的套接字类符号被拦下
void StyleScriptTest::qtNetworkHeaderAndSocketSymbolsFail()
{
    // 伞头与后端套接字类都是越界写法，逐个确认能命中
    const QStringList samples{
        QStringLiteral("#pragma once\n#include <QtNetwork>\nclass A {};\n"),
        QStringLiteral("#pragma once\n#include <QtNetwork/QTcpSocket>\n"),
        QStringLiteral("#pragma once\nQLocalSocket *socket = nullptr;\n"),
        QStringLiteral("#pragma once\nQSslSocket *socket = nullptr;\n"),
        QStringLiteral("#pragma once\nQNetworkInterface *iface = nullptr;\n"),
        QStringLiteral("#pragma once\nQAbstractSocket *socket = nullptr;\n"),
    };

    for (const QString &sample : samples) {
        QTemporaryDir sandbox;
        QVERIFY(sandbox.isValid());
        QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Net.h"), sample));

        QString output;
        const int exitCode = runScript(sandbox.path(), &output);
        QVERIFY2(exitCode == 1, qPrintable(QStringLiteral("未被拦下：%1 → %2").arg(sample, output)));
    }
}

// 注释里的类名不算引用
void StyleScriptTest::networkSymbolInCommentPasses()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Note.h"),
                        QStringLiteral("#pragma once\n"
                                       "// 不使用 QTcpSocket，网络走 Asio\n"
                                       "/* QTcpSocket 与 QNetworkInterface 都不该出现 */\n"
                                       "class Note {};\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 0);
}

// 字符串里的类名不算引用（双引号与单引号）
void StyleScriptTest::networkSymbolInStringPasses()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Text.h"),
                        QStringLiteral("#pragma once\n"
                                       "const char *msg = \"QTcpSocket 不得使用\";\n")));
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Text.qml"),
                        QStringLiteral("Item {\n"
                                       "    property string note: 'QTcpSocket 不得使用'\n"
                                       "}\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 0);
}

// 块注释与 #if 0 里的 #pragma once 不算有效
void StyleScriptTest::commentedPragmaOnceFails()
{
    // 块注释里的 pragma once 不生效；#if 0 里的同理
    const QStringList samples{
        QStringLiteral("/**\n* @file A.h\n* @brief 样例\n*/\n/*\n#pragma once\n*/\nclass A {};\n"),
        QStringLiteral("#if 0\n#pragma once\n#endif\nclass A {};\n"),
    };

    for (const QString &sample : samples) {
        QTemporaryDir sandbox;
        QVERIFY(sandbox.isValid());
        QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Dead.h"), sample));

        QString output;
        const int exitCode = runScript(sandbox.path(), &output);
        QVERIFY2(exitCode == 1,
                 qPrintable(QStringLiteral("注释或 #if 0 的 pragma 被当成有效：%1").arg(output)));
        QVERIFY(output.contains(QStringLiteral("#pragma once")));
    }
}

// 单引号字符串里的标签文字不算注释
void StyleScriptTest::singleQuotedCommentTextPasses()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Quoted.qml"),
                        QStringLiteral("Item {\n"
                                       "    property string note: '// @brief 不是注释'\n"
                                       "}\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 0);
}

// c/cc/hxx 后缀同样在扫描范围内
void StyleScriptTest::extraSuffixesScanned()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/net.c"),
                        QStringLiteral("#include <QtNetwork>\nint f(void);\n")));
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/tag.cc"),
                        QStringLiteral("// 实现\n/// @brief 取名称\nint f() { return 0; }\n")));
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/plain.hxx"),
                        QStringLiteral("#pragma once\nclass Plain {};\n")));

    QString output;
    const int exitCode = runScript(sandbox.path(), &output);
    QCOMPARE(exitCode, 1);
    QVERIFY(output.contains(QStringLiteral("net.c")));
    QVERIFY(output.contains(QStringLiteral("tag.cc")));
    QVERIFY(!output.contains(QStringLiteral("plain.hxx")));
}

// 折行字符串里的 Change Log 文字不算文件头小标题
void StyleScriptTest::wrappedChangeLogInStringPasses()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/tests/wrapped.cpp"),
                        QStringLiteral("const char *text = R\"(\n"
                                       "* Change Log:\n"
                                       ")\";\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 0);
}

// 文件头中的折行正文与未折行对照都通过
void StyleScriptTest::wrappedHeaderTextPasses()
{
    const QStringList endings{
        QStringLiteral("* 写法的整文件卫哨、真正的\n* Change Log\n* 小标题都必须拦住。\n"),
        QStringLiteral("* 写法的整文件卫哨、真正的 Change Log 小标题都必须拦住。\n"),
    };
    for (const QString &ending : endings) {
        QTemporaryDir sandbox;
        QVERIFY(sandbox.isValid());
        const QString sample = QStringLiteral("/**\n"
                                              "* @file    wrapped.cpp\n"
                                              "* @version 0.1.0\n"
                                              "* @date    2026-11-24\n"
                                              "* @author  GridYard Team\n"
                                              "* @brief   风格守卫脚本的正负例\n"
                                              "*\n"
                                              "* 四条防线各自构造违规样本，确认脚本能定位到文件与行；再用合规样本\n"
                                              "* 确认不会误报：普通常量宏、带 #pragma once 的局部 #ifndef 默认值、\n"
                                              "* 延伸到文件尾的特性条件块、前置 pragma 或前置 include 的文件头、\n"
                                              "* 条件编译、字符串里的标签文字、文件头里的变更说明引用都要放行，\n"
                                              "* 而各种注释前缀（含行尾写法）的类内 Doxygen 标签、缺 pragma 时两种\n")
                               + ending + QStringLiteral("*/\nint value = 0;\n");
        QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/tests/wrapped.cpp"), sample));
        QString output;
        const int exitCode = runScript(sandbox.path(), &output);
        QVERIFY2(exitCode == 0, qPrintable(output));
    }
}

// 不同注释块与版本条目中的真实小标题被拦下
void StyleScriptTest::headerSectionContextFails()
{
    const QStringList sections{
        QStringLiteral("*\n* Change Log:\n* [v1.0] 初版\n"),
        QStringLiteral("*\n* Change Log\n* 修改说明\n"),
        QStringLiteral("* 正文结束。\n* Change Log\n* [v1.0] 初版\n"),
        QStringLiteral("* 正文结束。\n*/\n/*\n* Change Log\n* 修改说明\n"),
    };
    for (const QString &section : sections) {
        QTemporaryDir sandbox;
        QVERIFY(sandbox.isValid());
        const QString sample = QStringLiteral("/**\n"
                                              "* @file    section.cpp\n"
                                              "* @version 0.1.0\n"
                                              "* @date    2026-11-24\n"
                                              "* @author  GridYard Team\n"
                                              "* @brief   样例\n")
                               + section + QStringLiteral("*/\nint value = 0;\n");
        QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/tests/section.cpp"), sample));
        QString output;
        const int exitCode = runScript(sandbox.path(), &output);
        QVERIFY2(exitCode == 1 && output.contains(QStringLiteral("Change Log")), qPrintable(output));
    }
}

// QML 合规样本通过：输入处理器、property var 与 let/const
void StyleScriptTest::qmlStyleCleanSamplePasses()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/View.qml"),
                        QStringLiteral("import QtQuick\n"
                                       "\n"
                                       "Item {\n"
                                       "    property var rows: []\n"
                                       "    required property string title\n"
                                       "    function count(): int {\n"
                                       "        let total = 0\n"
                                       "        for (const row of rows) total += row\n"
                                       "        return total\n"
                                       "    }\n"
                                       "    TapHandler { onTapped: console.log(title) }\n"
                                       "}\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 0);
}

// QML 里出现 MouseArea 被拦下
void StyleScriptTest::qmlMouseAreaFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/View.qml"),
                        QStringLiteral("import QtQuick\n"
                                       "\n"
                                       "Item {\n"
                                       "    MouseArea { anchors.fill: parent }\n"
                                       "}\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 1);
    QVERIFY(output.contains(QStringLiteral("MouseArea")));
}

// QML property 名以下划线开头被拦下
void StyleScriptTest::qmlPrivatePropertyFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/View.qml"),
                        QStringLiteral("import QtQuick\n"
                                       "\n"
                                       "Item {\n"
                                       "    property string _hint: \"\"\n"
                                       "    readonly property bool _dirty: false\n"
                                       "}\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 1);
    QVERIFY(output.contains(QStringLiteral("下划线")));
}

// JavaScript 用 var 声明变量被拦下，property var 放行
void StyleScriptTest::qmlVarStatementFails()
{
    // property var 是类型声明，必须放行；真正的 var 变量声明要拦下
    const QStringList samples{
        QStringLiteral("Item {\n    function f() { var count = 1; return count }\n}\n"),
        QStringLiteral("Item {\n    function f() { for (var i = 0; i < 2; i++) {} }\n}\n"),
        QStringLiteral("Item {\n    property var rows: []\n    function f() { var total = rows.length }\n}\n"),
    };
    for (const QString &sample : samples) {
        QTemporaryDir sandbox;
        QVERIFY(sandbox.isValid());
        QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/View.qml"), sample));

        QString output;
        const int exitCode = runScript(sandbox.path(), &output);
        QVERIFY2(exitCode == 1, qPrintable(QStringLiteral("未被拦下：%1 → %2").arg(sample, output)));
        QVERIFY(output.contains(QStringLiteral("var")));
    }
}

// SIGNAL/SLOT 宏被拦下
void StyleScriptTest::signalSlotMacroFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Signal.cpp"),
                        QStringLiteral("void f() { QObject::connect(a, SIGNAL (timeout()), b, SLOT (handle())); }\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 1);
    QVERIFY(output.contains(QStringLiteral("SIGNAL")));

    QTemporaryDir good;
    QVERIFY(good.isValid());
    QVERIFY(writeSample(good.path(), QStringLiteral("src/client/Signal.cpp"),
                        QStringLiteral("void f(QObject *sender, QObject *target) "
                                       "{ QObject::connect(sender, &QObject::destroyed, target, "
                                       "&QObject::deleteLater); }\n")));
    QCOMPARE(runScript(good.path(), &output), 0);
}

// 三参数 lambda connect 缺少上下文被拦下，四参数形态放行
void StyleScriptTest::lambdaConnectWithoutContextFails()
{
    const QStringList samples{
        QStringLiteral("void f(QObject *sender) { QObject::connect(sender, &QObject::destroyed, [=] {}); }\n"),
        QStringLiteral("void f(QObject *sender) { QObject::connect(sender, &QObject::destroyed, [&] {}); }\n"),
    };
    for (const QString &sample : samples) {
        QTemporaryDir sandbox;
        QVERIFY(sandbox.isValid());
        QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Lambda.cpp"), sample));

        QString output;
        QCOMPARE(runScript(sandbox.path(), &output), 1);
        QVERIFY(output.contains(QStringLiteral("上下文")));
    }

    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Lambda.cpp"),
                        QStringLiteral("void f(QObject *sender) "
                                       "{ QObject::connect(sender, &QObject::destroyed, sender, [=] {}); }\n")));
    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 0);
}

// 重写虚函数缺 virtual 被拦下
void StyleScriptTest::overrideWithoutVirtualFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Override.h"),
                        QStringLiteral("#pragma once\n"
                                       "class Derived {\n"
                                       "public:\n"
                                       "    void run() override;\n"
                                       "};\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 1);
    QVERIFY(output.contains(QStringLiteral("virtual")));

    QTemporaryDir good;
    QVERIFY(good.isValid());
    QVERIFY(writeSample(good.path(), QStringLiteral("src/client/Override.h"),
                        QStringLiteral("#pragma once\n"
                                       "class Derived {\n"
                                       "public:\n"
                                       "    virtual void run() override;\n"
                                       "};\n")));
    QCOMPARE(runScript(good.path(), &output), 0);
}

// 指针初始化用 NULL 或 0 被拦下
void StyleScriptTest::pointerNullInitializationFails()
{
    const QStringList samples{
        QStringLiteral("#pragma once\nchar *name = NULL;\n"),
        QStringLiteral("#pragma once\nint *count = 0;\n"),
        QStringLiteral("#pragma once\nauto *entry = NULL;\n"),
    };
    for (const QString &sample : samples) {
        QTemporaryDir sandbox;
        QVERIFY(sandbox.isValid());
        QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/Pointer.h"), sample));

        QString output;
        QCOMPARE(runScript(sandbox.path(), &output), 1);
        QVERIFY(output.contains(QStringLiteral("nullptr")));
    }

    QTemporaryDir good;
    QVERIFY(good.isValid());
    QVERIFY(writeSample(good.path(), QStringLiteral("src/client/Pointer.h"),
                        QStringLiteral("#pragma once\nchar *name = nullptr;\nint *count = nullptr;\n")));
    QString output;
    QCOMPARE(runScript(good.path(), &output), 0);
}

// connectSlotsByName 被拦下
void StyleScriptTest::connectSlotsByNameFails()
{
    QTemporaryDir sandbox;
    QVERIFY(sandbox.isValid());
    QVERIFY(writeSample(sandbox.path(), QStringLiteral("src/client/AutoConnect.cpp"),
                        QStringLiteral("void f(QObject *owner) { QMetaObject::connectSlotsByName(owner); }\n")));

    QString output;
    QCOMPARE(runScript(sandbox.path(), &output), 1);
    QVERIFY(output.contains(QStringLiteral("connectSlotsByName")));

    QTemporaryDir good;
    QVERIFY(good.isValid());
    QVERIFY(writeSample(good.path(), QStringLiteral("src/client/AutoConnect.cpp"),
                        QStringLiteral("void f(QObject *owner, QObject *target) "
                                       "{ QObject::connect(owner, &QObject::destroyed, target, "
                                       "&QObject::deleteLater); }\n")));
    QCOMPARE(runScript(good.path(), &output), 0);
}

QTEST_APPLESS_MAIN(StyleScriptTest)

#include "test_style_script.moc"
