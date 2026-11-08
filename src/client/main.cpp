/**
* @file    main.cpp
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   GridYard 客户端程序入口
*
* 入口只做启动准备：设置应用身份、解析启动参数、引导组合根。
* 版本与用法参数在构造图形应用之前处理，因此没有显示服务时也能正常输出并退出。
* 窗口与各层对象都由 AppController 装配，入口不持有引擎。
*/

#include <QGuiApplication>
#include <QIcon>

#include <cstdio>
#include <cstring>

#include "core/AppController.h"

namespace {

// 判断参数是否请求版本或帮助，这两种请求都不需要图形环境
bool isInformationalRequest(int argc, char *argv[], bool &showVersion)
{
    showVersion = false;
    for (int index = 1; index < argc; ++index) {
        if (std::strcmp(argv[index], "--version") == 0 || std::strcmp(argv[index], "-v") == 0) {
            showVersion = true;
            return true;
        }
        if (std::strcmp(argv[index], "--help") == 0 || std::strcmp(argv[index], "-h") == 0) {
            return true;
        }
    }
    return false;
}

// 输出版本或用法，均为纯文本，不触碰窗口系统
void printInformational(bool showVersion, const char *programName)
{
    if (showVersion) {
        std::printf("%s %s\n", qPrintable(QGuiApplication::applicationName()),
                    qPrintable(QGuiApplication::applicationVersion()));
    } else {
        std::printf("用法：%s [--version]\n", programName);
        std::printf("  --version, -v   输出程序版本后退出\n");
        std::printf("  --help, -h      输出本说明后退出\n");
    }
    std::fflush(stdout);
}

}

// 程序主入口，完成启动准备后把窗口生命周期交给组合根
int main(int argc, char *argv[])
{
    // 这两行同时是版本声明的读取位置，与工程、README、打包脚本四处对齐
    QCoreApplication::setApplicationName("GridYard");
    QCoreApplication::setApplicationVersion("0.1.1");

    // 参数必须先于 QGuiApplication 构造处理：没有显示服务时也要输出版本并退出 0
    bool showVersion = false;
    if (isInformationalRequest(argc, argv, showVersion)) {
        printInformational(showVersion, argv[0]);
        return 0;
    }

    QGuiApplication app{argc, argv};
    QGuiApplication::setWindowIcon(QIcon(":/qt/qml/cqnu/gridyard/client/icons/gridyard.png"));

    AppController *controller = AppController::singleton();
    if (!controller->uiReady()) {
        // 根窗口没建起来也要按同一次序收尾，否则引擎仍会在应用对象析构途中拆解
        AppController::shutdown();
        return -1;
    }

    const int exitCode = app.exec();
    // 先拆组合根再让应用对象析构，退出顺序与启动顺序相反
    AppController::shutdown();
    return exitCode;
}
