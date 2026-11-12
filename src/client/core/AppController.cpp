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
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QTemporaryFile>
#include <QTimer>
#include <QVariant>
#include <QQmlApplicationEngine>
#include <QQmlEngine>

#include <filesystem>
#include <fstream>

#include "ReceiveDesk.h"
#include "TcpListener.h"
#include "storage/InstanceConfig.h"
#include "storage/ReceiveDirectory.h"

namespace {

AppController *g_controller = nullptr;

}

// 构造时按存储、业务的顺序装配，界面留到首次取单例时再建
AppController::AppController(QObject *parent)
    : QObject{parent}
    , _instance{qApp->property("instanceNumber").toInt()}
    , _config{std::make_unique<InstanceConfig>(_instance)}
    , _listener{std::make_unique<TcpListener>(static_cast<std::uint16_t>(35100 + _instance * 10), _config->logPath())}
    , _receiveDirectory{std::make_unique<ReceiveDirectory>(_config->receivePath())}
    , _receiveDesk{std::make_unique<ReceiveDesk>(*_receiveDirectory)}
{
    _developerEnabled = _config->developerEnabled();
    _receiveDesk->refresh();
    std::error_code ec;
    std::filesystem::create_directories(_config->logPath().parent_path(), ec);
    std::ofstream log{_config->logPath(), std::ios::app};
    log << networkStatus().toStdString() << '\n';
}

// 先排空网络再销毁界面与其他对象
AppController::~AppController()
{
    _listener.reset();
    std::ofstream log{_config->logPath(), std::ios::app};
    log << "网络已停止\n";
}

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

// 返回启动参数确定的实例编号
int AppController::instanceNumber() const { return _instance; }

// 监听错误直接呈现给用户
QString AppController::networkStatus() const
{
    const auto port = 35100 + _instance * 10;
    if (!_listener->error().empty()) {
        return tr("端口 %1 监听失败：%2").arg(port).arg(QString::fromStdString(_listener->error()));
    }
    return tr("正在监听 TCP 端口 %1").arg(port);
}

// 开关只代表最近一次成功保存的值
bool AppController::developerEnabled() const { return _developerEnabled; }

// 汇总隔离路径供界面查看
QString AppController::resourcePaths() const
{
    return tr("配置：%1\n日志：%2\n接收：%3\n数据库：%4")
        .arg(QString::fromStdString(_config->configPath().string()),
             QString::fromStdString(_config->logPath().string()),
             QString::fromStdString(_config->receivePath().string()),
             QString::fromStdString(_config->databasePath().string()));
}

// 保存成功后才通知界面改变启动入口
QString AppController::saveDeveloperEnabled(bool enabled)
{
    if (!_config->saveDeveloperEnabled(enabled)) return tr("保存失败，请检查配置目录。");
    if (_developerEnabled != enabled) {
        _developerEnabled = enabled;
        emit developerEnabledChanged();
    }
    return {};
}

// 启动独立进程并在编号用尽时提示
QString AppController::launchDeveloperInstance()
{
    if (!_developerEnabled) return tr("请先开启开发者模式。");
    auto report = std::make_shared<QTemporaryFile>();
    if (!report->open()) return tr("无法准备实例启动结果。");
    const auto reportPath = report->fileName();
    report->close();
    if (!QProcess::startDetached(QCoreApplication::applicationFilePath(),
                                 {QStringLiteral("--instance=auto"),
                                  QStringLiteral("--launch-report=") + reportPath})) {
        return tr("启动实例失败。");
    }
    auto elapsed = std::make_shared<QElapsedTimer>();
    elapsed->start();
    auto *timer = new QTimer{this};
    connect(timer, &QTimer::timeout, this, [this, timer, report, reportPath, elapsed] {
        QFile file{reportPath};
        if (!file.open(QIODevice::ReadOnly)) {
            emit developerLaunchResult(tr("无法读取实例启动结果。"));
            timer->deleteLater();
            return;
        }
        const auto result = file.readAll();
        if (result.contains('\n')) {
            if (result == "exhausted\n") emit developerLaunchResult(tr("实例编号已用尽。"));
            else if (result == "error\n") emit developerLaunchResult(tr("启动实例失败，请检查实例目录。"));
            else if (result == "ok\n") emit developerLaunchResult({});
            else emit developerLaunchResult(tr("实例启动结果无法识别。"));
            timer->deleteLater();
        } else if (elapsed->elapsed() >= 10000) {
            emit developerLaunchResult(tr("未收到实例启动结果，请检查实例窗口。"));
            timer->deleteLater();
        }
    });
    timer->start(100);
    return {};
}

// 连接结果回到界面线程，再通知调用方
void AppController::connectToPeer(const QString &address, int port)
{
    if (port < 1 || port > 65535) {
        emit peerConnectionResult(tr("端口无效。"));
        return;
    }
    _listener->connectToHost(address.toStdString(), static_cast<std::uint16_t>(port),
        [this](const std::string &error) {
            const auto message = error.empty() ? tr("连接成功。")
                                               : tr("连接失败：%1").arg(QString::fromStdString(error));
            QMetaObject::invokeMethod(this, [this, message] { emit peerConnectionResult(message); },
                                      Qt::QueuedConnection);
        });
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
