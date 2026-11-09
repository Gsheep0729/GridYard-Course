/**
* @file    AppController.cpp
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   应用逻辑层的组合根与 QML 单例实现
*
* 构造时按启动顺序装配存储与业务对象，首次取单例时再加载 QML 模块，
* 使依赖关系与停机次序都在同一处可见。
*/

#include "core/AppController.h"

#include <QCoreApplication>
#include <QQmlApplicationEngine>
#include <QQmlEngine>

#include "ReceiveDesk.h"
#include "storage/ReceiveDirectory.h"

namespace {

AppController *g_controller = nullptr;

}

// 构造时按存储、业务的顺序装配，界面留到首次取单例时再建
AppController::AppController(QObject *parent)
    : QObject{parent}
    , _receiveDirectory{std::make_unique<ReceiveDirectory>(ReceiveDirectory::defaultRootPath())}
    , _receiveDesk{std::make_unique<ReceiveDesk>(*_receiveDirectory)}
{
    _receiveDesk->refresh();
}

AppController::~AppController() = default;

// 进程内唯一实例，首次调用时完成装配并加载窗口
AppController *AppController::singleton()
{
    if (g_controller == nullptr) {
        // 先登记实例再初始化界面：QML 加载期间单例会回调 create()，
        // 此时必须拿到同一对象而不是再次装配
        g_controller = new AppController{qApp};
        QQmlEngine::setObjectOwnership(g_controller, QQmlEngine::CppOwnership);
        g_controller->initializeUi();
    }
    return g_controller;
}

// QML 单例工厂，转交给 singleton() 保证两侧同一对象
AppController *AppController::create(QQmlEngine *engine, QJSEngine *scriptEngine)
{
    Q_UNUSED(engine);
    Q_UNUSED(scriptEngine);
    return singleton();
}

// 应用名直接取应用对象上的静态声明，避免两处各存一份
QString AppController::applicationName() const
{
    return QCoreApplication::applicationName();
}

// 应用版本同样取自应用对象，--version 与窗口共用同一来源
QString AppController::applicationVersion() const
{
    return QCoreApplication::applicationVersion();
}

// 把核心层的路径转成界面可直接绑定的字符串
QString AppController::receiveRootPath() const
{
    return QString::fromStdString(_receiveDesk->receiveRoot().string());
}

// 状态文字由核心层给出，控制器只做转发
QString AppController::receiveStatus() const
{
    return QString::fromStdString(_receiveDesk->statusLabel());
}

// 检查后发布状态，让界面绑定读取最新结果
void AppController::refreshReceiveDirectory()
{
    _receiveDesk->refresh();
    emit receiveStatusChanged();
}

// 根对象为空说明 QML 加载失败，入口据此避免进入无窗口的事件循环
bool AppController::uiReady() const
{
    return _engine != nullptr && !_engine->rootObjects().isEmpty();
}

// 显式拆解组合根，使引擎先于应用对象析构
void AppController::shutdown()
{
    delete g_controller;
    g_controller = nullptr;
}

// 建引擎并加载主窗口，重复调用直接返回
void AppController::initializeUi()
{
    if (_engine != nullptr) {
        return;
    }
    _engine = std::make_unique<QQmlApplicationEngine>();
    _engine->loadFromModule("cqnu.gridyard.client", "Main");
}
