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
#include <QFileInfo>
#include <QSysInfo>
#include <QUuid>
#include <QProcess>
#include <QTemporaryFile>
#include <QTimer>
#include <QVariant>
#include <QQmlApplicationEngine>
#include <QQmlEngine>

#include <filesystem>
#include <fstream>

#include "ReceiveDesk.h"
#include "TransferService.h"
#include "storage/InstanceConfig.h"
#include "storage/ReceiveDirectory.h"
#include "storage/ShutdownDeadline.h"
#include "storage/TransferHistory.h"

namespace {

AppController *g_controller = nullptr;

}

// 构造时按存储、业务的顺序装配，界面留到首次取单例时再建
AppController::AppController(QObject *parent)
    : QObject{parent}
    , _instance{qApp->property("instanceNumber").toInt()}
    , _config{std::make_unique<InstanceConfig>(_instance)}
    , _receiveDirectory{std::make_unique<ReceiveDirectory>(_config->receivePath())}
    , _receiveDesk{std::make_unique<ReceiveDesk>(*_receiveDirectory)}
{
    _history = std::make_unique<TransferHistory>(_config->databasePath(), [this](const std::string &error) {
        const auto detail = QString::fromStdString(error);
        QMetaObject::invokeMethod(this, [this, detail] {
            _historyWarning = tr("传输历史可能缺失：%1").arg(detail);
            emit historyWarningChanged();
        }, Qt::QueuedConnection);
    });
    _developerEnabled = _config->developerEnabled();
    std::error_code ec;
    std::filesystem::create_directories(_config->receivePath(), ec);
    _transfer = std::make_unique<TransferService>(static_cast<std::uint16_t>(35100 + _instance * 10),
        _config->receivePath(),
        [this](const TransferService::Offer &offer) {
            const auto name = QString::fromStdU16String(offer.name);
            const auto sender = QString::fromStdU16String(offer.sender);
            const auto size = QString::number(static_cast<qulonglong>(offer.size));
            const auto session = QString::fromStdU16String(offer.session);
            const auto generation = offer.generation;
            QMetaObject::invokeMethod(this, [this, name, sender, size, session, generation] {
                if (!_transfer->currentOffer(generation)) return;
                _progress.begin(session, size.toULongLong());
                _transferName = name;
                _transferSession = session;
                _transferPeer = sender;
                _offerSize = size;
                _transferDirection = tr("接收");
                _transferState = tr("等待确认");
                _transferPath.clear();
                _transferBusy = true;
                _offerPending = true;
                emit transferChanged();
            }, Qt::QueuedConnection);
        },
        TransferService::ResultCallback{}, _config->logPath());
    _transfer->setProgressCallback([this](const std::u16string &id, std::uint64_t processed, std::uint64_t total) {
        postTransferProgress(QString::fromStdU16String(id), processed, total);
    });
    _transfer->setHistoryCallback([this](const TransferService::Terminal &terminal, bool) {
        HistoryRecord record;
        record.session = QString::fromStdU16String(terminal.session).toStdString();
        record.name = terminal.outgoing ? terminal.source.filename().string()
                                        : QString::fromStdU16String(terminal.name).toStdString();
        record.peer = QString::fromStdU16String(terminal.peer).toStdString();
        record.size = terminal.size;
        record.direction = terminal.outgoing ? "send" : "receive";
        record.time = terminal.completedAt;
        record.state = terminal.result == TransferService::Result::Saved ? "saved"
            : terminal.result == TransferService::Result::Rejected ? "rejected"
            : terminal.result == TransferService::Result::Disconnected ? "disconnected"
            : terminal.result == TransferService::Result::Cancelled ? "cancelled" : "failed";
        if (terminal.result == TransferService::Result::Failed) record.reason = "传输失败";
        else if (terminal.result == TransferService::Result::Disconnected) record.reason = "连接中断";
        else if (terminal.result == TransferService::Result::TimedOut) record.reason = "传输超时";
        _history->write(std::move(record));
    });
    _transfer->setTerminalCallback([this](const TransferService::Terminal &terminal) {
        postTransferTerminal(QString::fromStdU16String(terminal.session),
                             QString::fromStdString(terminal.savedPath.string()),
                             terminal.processed, terminal.size,
                             terminal.result == TransferService::Result::Saved,
                             terminal.result == TransferService::Result::Rejected,
                             terminal.result == TransferService::Result::Disconnected,
                             terminal.result == TransferService::Result::Cancelled,
                             terminal.result == TransferService::Result::TimedOut);
    });
    _receiveDesk->refresh();
    ec.clear();
    std::filesystem::create_directories(_config->logPath().parent_path(), ec);
    std::ofstream log{_config->logPath(), std::ios::app};
    log << networkStatus().toStdString() << '\n';
}

// 将业务线程的字节通知排队到界面线程
void AppController::postTransferProgress(const QString &session, quint64 processed, quint64 total)
{
    QMetaObject::invokeMethod(this, [this, session, processed, total] {
        if (!_progress.update(session, processed, total)) return;
        if (!_offerPending && processed > 0) _transferState = _transferDirection == tr("发送") ? tr("正在发送") : tr("正在接收");
        emit transferChanged();
    }, Qt::QueuedConnection);
}

// 将业务终态排队到界面线程，历史写入独立处理
void AppController::postTransferTerminal(const QString &session, const QString &path, quint64 processed,
                                         quint64 total, bool saved, bool rejected, bool disconnected, bool cancelled,
                                         bool timedOut)
{
    QMetaObject::invokeMethod(this, [this, session, path, processed, total, saved, rejected, disconnected, cancelled, timedOut] {
        if (!_progress.finish(session, processed, total, saved)) return;
        _transferBusy = false;
        _offerPending = false;
        _transferPath = path;
        if (saved) _transferState = tr("已完成");
        else if (rejected) _transferState = tr("已拒绝");
        else if (disconnected) _transferState = tr("连接中断");
        else if (cancelled) _transferState = tr("已取消");
        else if (timedOut) _transferState = tr("传输超时");
        else _transferState = tr("传输失败");
        emit transferChanged();
    }, Qt::QueuedConnection);
}

// 先排空网络再销毁界面与其他对象
AppController::~AppController()
{
    _transfer.reset();
    {
        ShutdownDeadline deadline;
        _history.reset();
    }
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
    if (!_transfer->error().empty()) {
        return tr("端口 %1 监听失败：%2").arg(port).arg(QString::fromStdString(_transfer->error()));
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

// 返回设置页的路径草稿
QString AppController::settingsDraftPath() const { return _settingsDraftPath; }

// 把路径草稿转换为目录选择器地址
QUrl AppController::settingsDraftFolder() const { return QUrl::fromLocalFile(_settingsDraftPath); }

// 设置页打开时从已保存路径开始编辑
void AppController::beginSettings() { setSettingsDraftPath(receiveRootPath()); }

// 更新草稿并通知绑定
void AppController::setSettingsDraftPath(const QString &path)
{
    if (_settingsDraftPath == path) return;
    _settingsDraftPath = path;
    emit settingsDraftPathChanged();
}

// 仅接受本地目录选择结果
void AppController::setSettingsDraftFolder(const QUrl &folder)
{
    if (folder.isLocalFile()) setSettingsDraftPath(folder.toLocalFile());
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

// 目录准备及配置保存成功后才更新界面读取的路径
QString AppController::saveSettings(bool enabled, const QString &path)
{
    const std::filesystem::path requested{path.toStdString()};
    if (!requested.is_absolute() || path.contains('\n') || path.contains('\r')) {
        return tr("请输入有效的绝对路径。");
    }
    std::error_code ec;
    std::filesystem::create_directories(requested, ec);
    if (ec || !std::filesystem::is_directory(requested, ec) || ec) {
        return tr("无法准备接收目录，请检查路径。");
    }
    if (!_config->saveSettings(enabled, requested)) return tr("保存失败，请检查配置目录。");
    _receiveDesk.reset();
    _receiveDirectory = std::make_unique<ReceiveDirectory>(_config->receivePath());
    _receiveDesk = std::make_unique<ReceiveDesk>(*_receiveDirectory);
    _receiveDesk->refresh();
    _transfer->setDirectory(_config->receivePath());
    _developerEnabled = enabled;
    emit receiveRootPathChanged();
    emit receiveStatusChanged();
    emit resourcePathsChanged();
    emit developerEnabledChanged();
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
    _transfer->connectToHost(address.toStdString(), static_cast<std::uint16_t>(port),
        [this](const std::string &error) {
            const auto message = error.empty() ? tr("连接成功。")
                                               : tr("连接失败：%1").arg(QString::fromStdString(error));
            QMetaObject::invokeMethod(this, [this, message] { emit peerConnectionResult(message); },
                                      Qt::QueuedConnection);
        });
}

// 返回最近任务的文件名
QString AppController::transferName() const { return _transferName; }
// 返回当前会话标识
QString AppController::transferSession() const { return _transferSession; }
// 返回最近任务的对端
QString AppController::transferPeer() const { return _transferPeer; }
// 返回最近任务的状态
QString AppController::transferState() const { return _transferState; }
// 返回最近任务的方向
QString AppController::transferDirection() const { return _transferDirection; }
// 返回接收文件的实际路径
QString AppController::transferPath() const { return _transferPath; }
// 返回待确认文件的大小
QString AppController::offerSize() const { return _offerSize; }
// 展示准确字节数，终态仍保留
QString AppController::transferBytes() const
{
    return tr("%1 / %2 字节").arg(_progress.processed()).arg(_progress.total());
}
// 展示当前处理比例
double AppController::transferRatio() const { return _progress.ratio(); }
// 返回发送输入错误
QString AppController::sendError() const { return _sendError; }
// 返回任务占用状态
bool AppController::transferBusy() const { return _transferBusy; }
// 空闲时同时关闭准入，避免新任务与关窗交错
bool AppController::beginCloseIfIdle() { return _transfer->beginCloseIfIdle(); }
// 确认退出后禁止新任务
void AppController::beginClose() { _transfer->beginClose(); }
// 返回接收确认状态
bool AppController::offerPending() const { return _offerPending; }

// 先校验用户输入，再将文件准备交给后台服务
QString AppController::sendFile(const QString &address, int port, const QUrl &file)
{
    const auto fail = [this](const QString &message) {
        _sendError = message;
        emit transferChanged();
        return message;
    };
    if (_transferBusy) return fail(tr("已有任务正在进行。"));
    if (address.trimmed().isEmpty() || port < 1 || port > 65535) return fail(tr("请输入有效地址和端口。"));
    if (!file.isLocalFile() || file.toLocalFile().isEmpty()) return fail(tr("请选择本地文件。"));
    const auto path = file.toLocalFile();
    const auto session = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdU16String();
    auto sender = QSysInfo::machineHostName();
    if (sender.isEmpty()) sender = QStringLiteral("GridYard");
    const auto device = QStringLiteral("instance-%1").arg(_instance);
    if (!_transfer->send(address.trimmed().toStdString(), static_cast<std::uint16_t>(port),
                         std::filesystem::path{path.toStdString()}, session,
                         device.toStdU16String(), sender.toStdU16String())) return fail(tr("无法开始发送，请检查当前任务和网络状态。"));
    _sendError.clear();
    _progress.begin(QString::fromStdU16String(session), 0);
    _transferName = QFileInfo{path}.fileName();
    _transferSession = QString::fromStdU16String(session);
    _transferPeer = address.trimmed();
    _transferDirection = tr("发送");
    _transferState = tr("等待对方确认");
    _transferPath.clear();
    _offerSize.clear();
    _transferBusy = true;
    _offerPending = false;
    emit transferChanged();
    return {};
}

// 接受或拒绝请求，终态由后台通知给出
void AppController::decideOffer(bool accept)
{
    if (!_offerPending) return;
    if (_transfer->decide(accept)) {
        _offerPending = false;
        if (accept) _transferState = tr("正在接收");
        emit transferChanged();
    }
}

// 将取消意图投递到当前会话所属线程
void AppController::cancelTransfer()
{
    if (_transferBusy) _transfer->cancel(_transferSession.toStdU16String());
}

// 返回最近一次历史故障提示
QString AppController::historyWarning() const { return _historyWarning; }

// 通过存储队列查询，结果回到界面线程
void AppController::queryHistory(const QString &session)
{
    _history->query(session.toStdString(), [this](std::optional<HistoryRecord> record, const std::string &error) {
        QString message;
        if (!error.empty()) message = tr("查询失败：%1").arg(QString::fromStdString(error));
        else if (!record) message = tr("未找到该会话。");
        else message = tr("%1 · %2 · %3 字节 · %4 · %5")
            .arg(QString::fromStdString(record->session), QString::fromStdString(record->name))
            .arg(static_cast<qulonglong>(record->size))
            .arg(QString::fromStdString(record->direction), QString::fromStdString(record->state));
        QMetaObject::invokeMethod(this, [this, message] { emit historyQueryResult(message); }, Qt::QueuedConnection);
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
