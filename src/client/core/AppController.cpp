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
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSemaphore>
#include <QSet>
#include <QSysInfo>
#include <QTemporaryFile>
#include <QThread>
#include <QTimer>
#include <QUuid>
#include <QVariant>
#include <QWindow>
#include <QQmlApplicationEngine>
#include <QQmlEngine>

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <unistd.h>
#include <vector>

#include "FileWorker.h"
#include "ReceiveDesk.h"
#include "StorageWorker.h"
#include "TransferWorker.h"
#include "storage/ReceiveDirectory.h"
#include "storage/ShutdownDeadline.h"
#include "storage/StorageBroker.h"

namespace {

AppController *controllerInstance = nullptr;
bool restartRequested = false;  // 关闭开发者模式后要求进程重启

// 限时等待线程退出，超时写 stderr 并按停机例外直接结束进程
void waitThreadBounded(QThread *thread, QDeadlineTimer deadline, const char *message)
{
    if (!thread) return;
    if (thread->wait(deadline)) return;
    std::fprintf(stderr, "%s\n", message);
    std::_Exit(0);
}

// 判断点分十进制 IPv4 是否合法，不借助网络类
bool isIpv4Address(const QString &address)
{
    const auto parts = address.split(QLatin1Char('.'));
    if (parts.size() != 4) return false;
    for (const auto &part : parts) {
        if (part.isEmpty() || part.size() > 3) return false;
        for (const auto c : part) {
            if (c < QLatin1Char('0') || c > QLatin1Char('9')) return false;
        }
        bool ok = false;
        const int value = part.toInt(&ok);
        if (!ok || value < 0 || value > 255) return false;
        if (part.size() > 1 && part.startsWith(QLatin1Char('0'))) return false;
    }
    return true;
}

}

// 构造时按存储、业务的顺序装配，界面留到首次取单例时再建
AppController::AppController(QObject *parent)
    : QObject{parent}
    , _instance{qApp->property("instanceNumber").toInt()}
    , _fixture{qApp->property("fixture").toBool()}
    , _storage{std::make_unique<StorageBroker>(_instance)}
    , _receiveDirectory{std::make_unique<ReceiveDirectory>(_storage->receivePath())}
    , _receiveDesk{std::make_unique<ReceiveDesk>(*_receiveDirectory)}
{
    startStorage();
    startFileWorker();
    startTransfer();
    _localDeviceName = QSysInfo::machineHostName();
    if (_localDeviceName.isEmpty()) _localDeviceName = QStringLiteral("GridYard");
    _developerEnabled = _storage->developerEnabled();
    // 草稿从已保存值起步，打开设置前不会误报未保存修改
    _settingsDraftPath = receiveRootPath();
    _settingsDraftDeveloper = _developerEnabled;
    _receiveDesk->refresh();
    // 首行记录监听状态，接收与日志目录由代管者构造时准备
    _storage->appendLog(networkStatus().toStdString());
    // 轮询常驻，不随开关启停；开关只门控条目同步与自动拉起
    _pollTimer = new QTimer{this};
    connect(_pollTimer, &QTimer::timeout, this, &AppController::pollInstances);
    _pollTimer->start(2000);
    refreshInstanceList();
}

// 创建存储 Worker 与所属线程，故障经信号提示界面
void AppController::startStorage()
{
    _storageThread = std::make_unique<QThread>();
    _storageWorker = new StorageWorker{_storage->databasePath(), _storage->logPath()};
    _storageWorker->attachToThread(_storageThread.get());
    // 历史查询和清库经代管者转交同一工作对象，终态由会话线程直接排队写入
    _storage->setHistorySink(
        [worker = _storageWorker](const std::string &session) { worker->queryText(session); },
        [worker = _storageWorker] { worker->close(); },
        [worker = _storageWorker] { worker->reopen(); });
    // 删除连接先于线程启动建立，线程收尾时在 Worker 线程完成析构
    connect(_storageThread.get(), &QThread::finished, _storageWorker, &QObject::deleteLater);
    connect(_storageWorker, &StorageWorker::historyWarning, this, [this](const QString &detail) {
        _storageWarning = tr("传输历史可能缺失：%1").arg(detail);
        emit historyWarningChanged();
    });
    connect(_storageWorker, &StorageWorker::queryFinished, this, &AppController::historyQueryResult,
            Qt::QueuedConnection);
    QMetaObject::invokeMethod(_storageWorker, [worker = _storageWorker] { worker->initialize(); },
                              Qt::QueuedConnection);
    _storageThread->start();
}

// 创建文件 Worker 与所属线程，承载阻塞文件任务
void AppController::startFileWorker()
{
    _fileThread = std::make_unique<QThread>();
    _fileWorker = new FileWorker;
    _fileWorker->attachToThread(_fileThread.get());
    // 删除连接先于线程启动建立，线程收尾时在 Worker 线程完成析构
    connect(_fileThread.get(), &QThread::finished, _fileWorker, &QObject::deleteLater);
    _fileThread->start();
}

// 创建会话 Worker、完成启动握手并连接准入与任务信号
void AppController::startTransfer()
{
    _transferThread = std::make_unique<QThread>();
    _transferWorker = new TransferWorker{_fileWorker, _storageWorker};
    _transferWorker->attachToThread(_transferThread.get());
    // 删除连接先于线程启动建立，线程收尾时在 Worker 线程完成析构
    connect(_transferThread.get(), &QThread::finished, _transferWorker, &QObject::deleteLater);
    connect(_transferWorker, &TransferWorker::offerReceived, this, &AppController::onTransferOffer,
            Qt::QueuedConnection);
    connect(_transferWorker, &TransferWorker::sendStageChanged, this, &AppController::onTransferStage,
            Qt::QueuedConnection);
    connect(_transferWorker, &TransferWorker::progress, this, &AppController::onTransferProgress,
            Qt::QueuedConnection);
    connect(_transferWorker, &TransferWorker::terminal, this, &AppController::onTransferTerminal,
            Qt::QueuedConnection);
    connect(_transferWorker, &TransferWorker::currentOfferGenerationChanged, this,
            [this](quint64 generation) {
                _currentOfferGeneration = generation;
                emit currentOfferGenerationChanged(generation);
            });
    connect(_transferWorker, &TransferWorker::sendAdmissionResult, this, &AppController::applySendAdmission,
            Qt::QueuedConnection);
    connect(_transferWorker, &TransferWorker::offerDecisionApplied, this, &AppController::applyOfferDecision,
            Qt::QueuedConnection);
    connect(_transferWorker, &TransferWorker::peerConnectionResult, this, &AppController::peerConnectionResult,
            Qt::QueuedConnection);
    _transferThread->start();
    // 启动握手：结果按值捕获，超时不读启动结构并按端口 0 继续
    auto startup = std::make_shared<TransferWorkerStartup>();
    auto ready = std::make_shared<QSemaphore>();
    const auto port = static_cast<std::uint16_t>(35100 + _instance * 10);
    const auto directory = _storage->receivePath();
    const auto logPath = _storage->logPath();
    QMetaObject::invokeMethod(_transferWorker,
                              [worker = _transferWorker, port, directory, logPath, startup, ready] {
                                  *startup = worker->initialize(port, directory, logPath);
                                  ready->release();
                              },
                              Qt::QueuedConnection);
    // 启动握手预算可由测试覆盖，默认 2 s；超时不读取启动结构
    int startupTimeoutMs = 2000;
    bool timeoutConfigured = false;
    const int configuredTimeout = qEnvironmentVariableIntValue("GRIDYARD_STARTUP_TIMEOUT_MS", &timeoutConfigured);
    if (timeoutConfigured && configuredTimeout > 0) startupTimeoutMs = std::min(configuredTimeout, 2000);
    if (!ready->tryAcquire(1, startupTimeoutMs)) {
        _networkError = tr("网络初始化超时");
        _boundPort = 0;
        std::fprintf(stderr, "网络初始化超时\n");
    } else {
        _networkError = startup->error;
        _boundPort = startup->port;
    }
}

// 将会话线程的字节通知排队到界面线程
void AppController::postTransferProgress(const QString &session, quint64 processed, quint64 total)
{
    QMetaObject::invokeMethod(this, [this, session, processed, total] {
        if (!_progress.update(session, processed, total)) return;
        if (!_offerPending && processed > 0) {
            _transferState = _transferDirection == tr("发送") ? tr("正在发送") : tr("正在接收");
            _sendStageRank = 3;
        }
        emit transferChanged();
        // 接收会话的标题副行直接取任务状态，随进度一并刷新
        if (!_selectedKey.isEmpty() && !selectionIsDevice()) emit selectionChanged();
    }, Qt::AutoConnection);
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
        _prepareProcessed = 0;
        _prepareTotal = 0;
        _sendStageRank = 0;
        _transferPath = path;
        if (saved) _transferState = tr("已完成");
        else if (rejected) _transferState = tr("已拒绝");
        else if (disconnected) _transferState = tr("连接中断");
        else if (cancelled) _transferState = tr("已取消");
        else if (timedOut) _transferState = tr("传输超时");
        else _transferState = tr("传输失败");
        emit transferChanged();
        // 接收会话的标题副行直接取任务状态，随终态一并刷新
        if (!_selectedKey.isEmpty() && !selectionIsDevice()) emit selectionChanged();
    }, Qt::AutoConnection);
}

// 新的接收请求到达，仅在代次仍有效时展示确认
void AppController::onTransferOffer(quint64 generation, const QString &name, const QString &sender,
                                    const QString &session, quint64 size)
{
    if (generation == 0 || generation != _currentOfferGeneration) return;
    _progress.begin(session, size);
    _transferName = name;
    _transferSession = session;
    _transferPeer = sender;
    _receivePeerName = sender;
    _offerSize = QString::number(size);
    _transferDirection = tr("接收");
    _transferState = tr("等待确认");
    _transferPath.clear();
    _transferBusy = true;
    _offerPending = true;
    _prepareProcessed = 0;
    _prepareTotal = 0;
    _sendStageRank = 0;
    // 来件无法核实对应设备条目，统一归入以文件会话标识命名的临时会话
    _taskOwnerKey = receiveKey(session);
    emit transferChanged();
    if (!_selectedKey.isEmpty() && !selectionIsDevice()) emit selectionChanged();
}

// 会话 Worker 的发送准备阶段到达界面线程，按单调顺序更新提示
void AppController::onTransferStage(const QString &session, int stage, quint64 processed, quint64 total)
{
    if (!_transferBusy || session != _transferSession || _transferDirection != tr("发送")) return;
    if (stage < 0 || stage > 2 || stage < _sendStageRank) return;
    if (total > 0 && _progress.processed() == 0) _progress.update(session, 0, total);
    if (stage == 0) {
        if (total > 0) _prepareTotal = total;
        if (processed > _prepareProcessed) _prepareProcessed = processed;
        _transferState = tr("正在准备");
    } else if (stage == 1) {
        if (total > 0) {
            _prepareTotal = total;
            _prepareProcessed = total;
        }
        _transferState = tr("正在连接");
    } else {
        _transferState = tr("等待对方确认");
    }
    _sendStageRank = stage;
    emit transferChanged();
}

// 会话 Worker 的字节进度转给界面
void AppController::onTransferProgress(const QString &session, quint64 processed, quint64 total)
{
    postTransferProgress(session, processed, total);
}

// 会话 Worker 的任务终态转给界面
void AppController::onTransferTerminal(const QString &session, const QString &path, quint64 processed,
                                       quint64 total, bool saved, bool rejected, bool disconnected,
                                       bool cancelled, bool timedOut)
{
    postTransferTerminal(session, path, processed, total, saved, rejected, disconnected, cancelled, timedOut);
}

// 发送准入失败时回退乐观状态并给出提示
void AppController::applySendAdmission(const QString &session, bool accepted, const QString &message)
{
    if (_pendingSendSession == session) {
        _pendingSendSession.clear();
        if (accepted) {
            // 选择器可能已经重新打开，保留打开时冻结的目标
            _pendingPath.clear();
            emit pendingChanged();
        }
    }
    if (session != _transferSession || _transferDirection != tr("发送") || !_transferBusy) return;
    if (!accepted) {
        _sendError = message;
        _transferBusy = false;
        _prepareProcessed = 0;
        _prepareTotal = 0;
        _sendStageRank = 0;
        _transferState = tr("传输失败");
        emit transferChanged();
    }
    emit sendAdmissionResult(accepted, message);
}

// 接收决定未生效时恢复等待确认，终态信号会再覆盖
void AppController::applyOfferDecision(quint64 generation, bool applied)
{
    if (!applied && generation == _currentOfferGeneration && _transferBusy && !_offerPending
        && _transferDirection == tr("接收")) {
        _offerPending = true;
        _transferState = tr("等待确认");
        emit transferChanged();
    }
    emit offerDecisionApplied(applied);
}

// 先关闭网络，再排空文件与会话任务，最后收束存储线程和界面
AppController::~AppController()
{
    // S0：界面侧关准入，后续到达的请求由会话线程拒绝
    _closing = true;
    if (_transferWorker) _transferWorker->requestCloseAdmission();
    // S1：会话线程内关准入、清会话、关网络并停泵，界面有界等待
    if (_transferWorker) {
        auto done = std::make_shared<QSemaphore>();
        QMetaObject::invokeMethod(_transferWorker, [worker = _transferWorker, done] {
            worker->stopNetwork();
            done->release();
        }, Qt::QueuedConnection);
        if (!done->tryAcquire(1, 2000)) {
            std::fprintf(stderr, "网络停止超时，未完成记录可能缺失。\n");
            std::_Exit(0);
        }
    }
    // S2/S3 共用两秒。排在所有文件任务之后的通知允许会话线程销毁服务，
    // 两个事件循环随即分别退出，避免仍在执行的文件任务回投到已释放的服务。
    const QDeadlineTimer deadline{2000};
    QMetaObject::invokeMethod(_fileWorker, [worker = _transferWorker] {
        QMetaObject::invokeMethod(worker, &TransferWorker::finishShutdown, Qt::QueuedConnection);
        QThread::currentThread()->quit();
    }, Qt::QueuedConnection);
    waitThreadBounded(_fileThread.get(), deadline, "文件任务排空超时，未完成记录可能缺失。");
    waitThreadBounded(_transferThread.get(), deadline, "会话线程停止超时，未完成记录可能缺失。");
    _fileWorker = nullptr;
    _transferWorker = nullptr;
    // S4：存储线程在槽内关闭连接后再退出，已排队的历史写入先于关闭执行
    {
        ShutdownDeadline deadline{std::chrono::milliseconds{2000}};
        QMetaObject::invokeMethod(_storageWorker, [worker = _storageWorker] { worker->closeAndQuit(); },
                                  Qt::QueuedConnection);
        _storageThread->wait();
    }
    _storageWorker = nullptr;
    _storage->appendLog("网络已停止");
}

// 进程内唯一实例，首次调用时完成装配并加载窗口
AppController *AppController::singleton()
{
    if (controllerInstance == nullptr) {
        // 先登记实例再初始化界面：QML 加载期间单例会回调 create()，
        // 此时必须拿到同一对象而不是再次装配；无父对象，由 shutdown() 显式销毁
        controllerInstance = new AppController{nullptr};
        QQmlEngine::setObjectOwnership(controllerInstance, QQmlEngine::CppOwnership);
        controllerInstance->initializeUi();
    }
    return controllerInstance;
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

// 本机名称启动时解析并缓存，与发送侧自报名同一来源
QString AppController::localDeviceName() const
{
    return _localDeviceName;
}

// 汇总实例身份与监听端口，供左栏与偏好设置页头展示
QString AppController::localEndpointText() const
{
    const auto endpoint = tr("TCP %1").arg(listenPort());
    return _instance > 0 ? tr("实例 #%1 · %2").arg(_instance).arg(endpoint) : endpoint;
}

// 设备条目只在本进程内有效，字段与列表卡一一对应
QVariantList AppController::devices() const
{
    return _devices;
}

// 本机实例条目单独成组，不并入手动设备
QVariantList AppController::localInstances() const
{
    return _localInstances;
}

// 实例列表取最近一次扫描的快照
QVariantList AppController::instanceList() const
{
    return _instanceList;
}

// 编号耗尽或拉起失败的原因供设置页常驻展示
QString AppController::instanceLimitReason() const
{
    return _instanceLimitReason;
}

// 会话键空串表示右侧回到未选择状态
QString AppController::selectedKey() const
{
    return _selectedKey;
}

// 选中的设备用地址作标题，本机实例用「实例 #N」，接收会话用文件名
QString AppController::selectedName() const
{
    if (selectionIsDevice()) {
        const auto entry = peerEntry(_selectedKey);
        // 本机实例的地址都是回环，改用实例名区分
        if (entry.value(QStringLiteral("section")).toString() == QStringLiteral("local")) {
            return entry.value(QStringLiteral("name")).toString();
        }
        return entry.value(QStringLiteral("address")).toString();
    }
    return _transferName.isEmpty() ? tr("接收会话") : _transferName;
}

// 设备条目的副行说明端口与验证状态，接收会话说明自报来源
QString AppController::selectedSubtitle() const
{
    if (selectionIsDevice()) {
        const auto entry = peerEntry(_selectedKey);
        if (entry.isEmpty()) return {};
        const auto port = entry.value(QStringLiteral("port")).toInt();
        if (entry.value(QStringLiteral("section")).toString() == QStringLiteral("local")) {
            return tr("本机实例 · TCP 端口 %1").arg(port);
        }
        return tr("TCP 端口 %1").arg(port);
    }
    return tr("来自 %1").arg(_receivePeerName.isEmpty() ? _transferPeer : _receivePeerName);
}

// 手填条目固定展示未验证，本机实例展示运行中，接收会话展示当前任务状态
QString AppController::selectedStatus() const
{
    if (selectionIsDevice()) {
        const auto entry = peerEntry(_selectedKey);
        return entry.value(QStringLiteral("section")).toString() == QStringLiteral("local")
            ? tr("运行中") : tr("未验证");
    }
    return _transferState;
}

// 设备键与接收会话键前缀不同，据此区分两类选中项
bool AppController::selectionIsDevice() const
{
    return _selectedKey.startsWith(QStringLiteral("device:"));
}

// 任务在别的会话时给出回退入口，避免切换设备后找不到在途任务
bool AppController::activeTaskReachable() const
{
    return _transferBusy && !_taskOwnerKey.isEmpty() && _taskOwnerKey != _selectedKey;
}

// 入口文字带上任务所属会话，菜单里能直接看出去向
QString AppController::activeTaskLabel() const
{
    const auto entry = peerEntry(_taskOwnerKey);
    if (!entry.isEmpty()) {
        return tr("回到 %1").arg(entry.value(QStringLiteral("name")).toString());
    }
    return tr("回到正在接收的会话");
}

// 暂存文件存在时，底部发送区展示文件名与目标
bool AppController::pendingFileReady() const
{
    return !_pendingPath.isEmpty();
}

// 暂存文件名取路径末段
QString AppController::pendingFileName() const
{
    return _pendingPath.isEmpty() ? QString{} : QFileInfo{_pendingPath}.fileName();
}

// 目标固定为打开选择器时冻结的端点，不随选中变化
QString AppController::pendingTargetLabel() const
{
    if (_pendingKey.isEmpty()) return {};
    const auto entry = peerEntry(_pendingKey);
    if (entry.isEmpty()) return _pendingKey;
    return entry.value(QStringLiteral("name")).toString();
}

// 当前或最近任务所属会话键，任务卡据此判断是否在当前会话显示
QString AppController::taskOwnerKey() const
{
    return _taskOwnerKey;
}

// 暂存文件冻结的目标会话键，用于核对发送目标
QString AppController::pendingTargetKey() const
{
    return _pendingKey;
}

// 同一地址不同端口是不同条目，键里同时带地址与端口
QString AppController::deviceKey(const QString &address, int port)
{
    return QStringLiteral("device:%1:%2").arg(address).arg(port);
}

// 接收会话按文件会话标识生成键
QString AppController::receiveKey(const QString &session)
{
    return QStringLiteral("receive:%1").arg(session);
}

// 返回设备条目在列表中的下标，找不到返回 -1
int AppController::deviceIndex(const QString &key) const
{
    for (int index = 0; index < _devices.size(); ++index) {
        if (_devices.at(index).toMap().value(QStringLiteral("key")).toString() == key) return index;
    }
    return -1;
}

// 手动条目与本机实例条目共用会话键，查找时两边都要看
QVariantMap AppController::peerEntry(const QString &key) const
{
    const int index = deviceIndex(key);
    if (index >= 0) return _devices.at(index).toMap();
    for (const auto &item : _localInstances) {
        const auto entry = item.toMap();
        if (entry.value(QStringLiteral("key")).toString() == key) return entry;
    }
    return {};
}

// 新增条目先校验端点，重复端点直接定位原条目
QString AppController::addDevice(const QString &address, int port)
{
    const auto trimmed = address.trimmed();
    if (!isIpv4Address(trimmed)) return tr("请输入有效的 IPv4 地址。");
    if (port < 1024 || port > 65535) return tr("端口需在 1024 至 65535 之间。");
    const auto key = deviceKey(trimmed, port);
    const int existing = deviceIndex(key);
    if (existing >= 0) {
        selectDevice(key);
        return {};
    }
    QVariantMap entry;
    entry.insert(QStringLiteral("key"), key);
    entry.insert(QStringLiteral("name"), QStringLiteral("%1:%2").arg(trimmed).arg(port));
    entry.insert(QStringLiteral("address"), trimmed);
    entry.insert(QStringLiteral("port"), port);
    entry.insert(QStringLiteral("status"), tr("未验证"));
    // 段字段与注册表条目区分开，中栏据此分段
    entry.insert(QStringLiteral("section"), QStringLiteral("manual"));
    _devices.append(entry);
    emit devicesChanged();
    selectDevice(key);
    return {};
}

// 切换选中会话，未知键不改变当前选择
void AppController::selectDevice(const QString &key)
{
    if (key == _selectedKey) return;
    if (!key.isEmpty() && !key.startsWith(QStringLiteral("device:")) && key != _taskOwnerKey) return;
    // 本机实例条目与手动条目同键，靠 peerEntry 一并放行
    if (!key.isEmpty() && key.startsWith(QStringLiteral("device:")) && peerEntry(key).isEmpty()) return;
    _selectedKey = key;
    refreshSelection();
}

// 打开选择器前冻结当时的 IPv4 与端口，后续选择与发送都沿用该目标
bool AppController::beginPickFile()
{
    if (!selectionIsDevice()) return false;
    const auto entry = peerEntry(_selectedKey);
    if (entry.isEmpty()) return false;
    // 换了目标就丢弃上一台设备的暂存文件，避免把 A 的文件发给 B
    if (_pendingKey != _selectedKey) _pendingPath.clear();
    _pendingKey = _selectedKey;
    _pendingAddress = entry.value(QStringLiteral("address")).toString();
    _pendingPort = entry.value(QStringLiteral("port")).toInt();
    emit pendingChanged();
    return true;
}

// 选择结果只更新文件本身，目标保持冻结值
QString AppController::setPendingFile(const QUrl &file)
{
    if (_pendingKey.isEmpty()) return tr("请先选择一台设备。");
    if (!file.isLocalFile() || file.toLocalFile().isEmpty()) return tr("请选择本地文件。");
    // 上一笔发送的准入回报不能清掉用户刚选的文件
    _pendingSendSession.clear();
    _pendingPath = file.toLocalFile();
    emit pendingChanged();
    return {};
}

// 放弃暂存文件并解除冻结目标
void AppController::cancelPendingFile()
{
    if (_pendingPath.isEmpty() && _pendingKey.isEmpty()) return;
    _pendingSendSession.clear();
    _pendingPath.clear();
    _pendingKey.clear();
    _pendingAddress.clear();
    _pendingPort = 0;
    emit pendingChanged();
}

// 发送暂存文件，等会话线程准入后才清除选择，未准入时保留供重试
QString AppController::sendPendingFile()
{
    if (_pendingPath.isEmpty() || _pendingKey.isEmpty()) return tr("请先选择文件和设备。");
    if (_transferBusy) return tr("已有任务正在进行。");
    const auto address = _pendingAddress;
    const int port = _pendingPort;
    const auto owner = _pendingKey;
    const auto error = sendFile(address, port, QUrl::fromLocalFile(_pendingPath));
    if (!error.isEmpty()) return error;
    _taskOwnerKey = owner;
    _pendingSendSession = _transferSession;
    emit selectionChanged();
    return {};
}

// 从菜单回到正在处理的会话
bool AppController::selectActiveTask()
{
    if (_taskOwnerKey.isEmpty()) return false;
    _selectedKey = _taskOwnerKey;
    refreshSelection();
    return true;
}

// 选中字段整体重算，通知界面一次刷新；活动任务入口同时看选中与任务归属
void AppController::refreshSelection()
{
    emit selectionChanged();
    emit transferChanged();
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

// 监听端口按实例号偏移，与其他入口取自同一算式
int AppController::listenPort() const { return 35100 + _instance * 10; }

// 注册表只登记启动握手得到的真实端口，超时或失败时为 0
std::uint16_t AppController::boundPort() const
{
    return _boundPort;
}

// 启动握手错误直接呈现给用户
QString AppController::networkStatus() const
{
    if (!_networkError.isEmpty()) {
        return tr("端口 %1 监听失败：%2").arg(listenPort()).arg(_networkError);
    }
    if (_boundPort == 0) return tr("正在初始化网络");
    return tr("正在监听 TCP 端口 %1").arg(_boundPort);
}

// 开关只代表最近一次成功保存的值
bool AppController::developerEnabled() const { return _developerEnabled; }

// 汇总隔离路径供界面查看
QString AppController::resourcePaths() const
{
    return tr("配置：%1\n日志：%2\n接收：%3\n数据库：%4")
        .arg(QString::fromStdString(_storage->configPath().string()),
             QString::fromStdString(_storage->logPath().string()),
             QString::fromStdString(_storage->receivePath().string()),
             QString::fromStdString(_storage->databasePath().string()));
}

// 返回设置页的路径草稿
QString AppController::settingsDraftPath() const { return _settingsDraftPath; }

// 把路径草稿转换为目录选择器地址
QUrl AppController::settingsDraftFolder() const { return QUrl::fromLocalFile(_settingsDraftPath); }

// 返回设置页的开发者开关草稿
bool AppController::settingsDraftDeveloper() const { return _settingsDraftDeveloper; }

// 草稿与已保存值不一致即为有未保存修改
bool AppController::settingsModified() const
{
    return _settingsDraftPath != receiveRootPath() || _settingsDraftDeveloper != _developerEnabled;
}

// 设置页打开时从已保存值开始编辑
void AppController::beginSettings()
{
    setSettingsDraftPath(receiveRootPath());
    setSettingsDraftDeveloper(_developerEnabled);
}

// 更新草稿并通知绑定
void AppController::setSettingsDraftPath(const QString &path)
{
    if (_settingsDraftPath == path) return;
    _settingsDraftPath = path;
    emit settingsDraftPathChanged();
    emit settingsModifiedChanged();
}

// 更新开发者开关草稿并通知绑定
void AppController::setSettingsDraftDeveloper(bool enabled)
{
    if (_settingsDraftDeveloper == enabled) return;
    _settingsDraftDeveloper = enabled;
    emit settingsDraftDeveloperChanged();
    emit settingsModifiedChanged();
}

// 仅接受本地目录选择结果
void AppController::setSettingsDraftFolder(const QUrl &folder)
{
    if (folder.isLocalFile()) setSettingsDraftPath(folder.toLocalFile());
}

// 单开关保存复用同一条保存路径，关闭时也要走终止与重启时序
QString AppController::saveDeveloperEnabled(bool enabled)
{
    return saveSettings(enabled, receiveRootPath());
}

// 目录准备及配置保存成功后才更新界面读取的路径
QString AppController::saveSettings(bool enabled, const QString &path)
{
    if (_cleanupPending || _stoppingChildren) return tr("实例正在清理或退出，请稍后重试。");
    const auto result = _storage->saveSettings(enabled, path.toStdString());
    if (result == StorageBroker::SettingsResult::InvalidPath) return tr("请输入有效的绝对路径。");
    if (result == StorageBroker::SettingsResult::DirectoryError) return tr("无法准备接收目录，请检查路径。");
    if (result == StorageBroker::SettingsResult::SaveFailed) return tr("保存失败，请检查配置目录。");
    // 先落盘再收尾，写反会让新进程读到旧开关
    const bool closingDeveloper = _developerEnabled && !enabled;
    syncSettings(enabled);
    if (closingDeveloper) {
        syncLocalInstances();
        stopChildInstances();
    }
    return {};
}

// 配置保存和缓存重置后都要同步目录、开关和设置页草稿
void AppController::syncSettings(bool enabled)
{
    _receiveDesk.reset();
    _receiveDirectory = std::make_unique<ReceiveDirectory>(_storage->receivePath());
    _receiveDesk = std::make_unique<ReceiveDesk>(*_receiveDirectory);
    _receiveDesk->refresh();
    // 目录更新排到会话线程，仅供之后的接收请求使用
    const auto directory = _storage->receivePath();
    QMetaObject::invokeMethod(_transferWorker, [worker = _transferWorker, directory] { worker->setDirectory(directory); },
                              Qt::QueuedConnection);
    _developerEnabled = enabled;
    // 落盘后草稿回到已保存值，未保存标记随之归零
    _settingsDraftPath = receiveRootPath();
    _settingsDraftDeveloper = _developerEnabled;
    emit receiveRootPathChanged();
    emit receiveStatusChanged();
    emit resourcePathsChanged();
    emit developerEnabledChanged();
    emit settingsDraftPathChanged();
    emit settingsDraftDeveloperChanged();
    emit settingsModifiedChanged();
}

// 派生一个子实例并轮询回执，编号用尽时把原因留给设置页
QString AppController::launchDeveloperInstance()
{
    if (!_developerEnabled) return tr("请先开启开发者模式。");
    if (_launchPending) return tr("正在启动实例，请稍候。");
    return spawnChild({});
}

// 清理和退出期间暂停自动拉起，正常运行时检查启动条件
bool AppController::fixtureLaunchAllowed() const
{
    if (_cleanupPending || _stoppingChildren) return false;
    if (_instance != 0 || _fixture) return false;  // 只有普通实例拉起，测试实例自身不再拉起
    if (!_developerEnabled) return false;  // 关闭开关后不再拉起
    if (!_networkError.isEmpty() || _boundPort == 0) return false;  // 监听失败时拉起的对端也连不上
    if (_launchPending) return false;  // 一次拉起在途时不派生第二个
    if (_fixtureFailures >= 2) return false;  // 拉起失败后同一运行内最多再试一次
    if (!_storage->registryAvailable()) return false;
    for (const auto &entry : _storage->registryEntries()) {
        if (entry.instance == _instance) continue;
        if (_storage->registryIsAlive(entry)) return false;  // 已有存活实例不再拉起
    }
    return true;
}

// 闸门成立时自动拉起一个测试实例，失败原因由收尾统一登记
void AppController::maybeLaunchFixture()
{
    if (!fixtureLaunchAllowed()) return;
    const auto error = spawnChild({QStringLiteral("--fixture")});
    if (!error.isEmpty()) finishChildLaunch(error);
}

// 回执与超时都在同一处收尾，手动与自动两条入口共用
QString AppController::spawnChild(const QStringList &extraArguments)
{
    auto report = std::make_shared<QTemporaryFile>();
    if (!report->open()) return tr("无法准备实例启动结果。");
    const auto reportPath = report->fileName();
    report->close();
    QStringList arguments{QStringLiteral("--instance=auto"),
                          QStringLiteral("--launch-report=") + reportPath};
    arguments += extraArguments;
    // 预算只统计自动拉起的失败次数，手动启动与成功拉起都不消耗
    _launchIsFixture = extraArguments.contains(QStringLiteral("--fixture"));
    const bool started = _childLauncher ? _childLauncher(arguments)
        : QProcess::startDetached(QCoreApplication::applicationFilePath(), arguments);
    if (!started) return tr("启动实例失败。");
    _launchPending = true;
    auto elapsed = std::make_shared<QElapsedTimer>();
    elapsed->start();
    auto *timer = new QTimer{this};
    connect(timer, &QTimer::timeout, this, [this, timer, report, reportPath, elapsed] {
        // 已经由别处收尾（手动结束或失败）时不再重复计数
        if (!_launchPending) {
            timer->deleteLater();
            return;
        }
        QFile file{reportPath};
        if (!file.open(QIODevice::ReadOnly)) {
            finishChildLaunch(tr("无法读取实例启动结果。"));
            timer->deleteLater();
            return;
        }
        const auto result = file.readAll();
        if (!result.contains('\n')) {
            if (elapsed->elapsed() < 10000) return;
            finishChildLaunch(tr("未收到实例启动结果，请检查实例窗口。"));
            timer->deleteLater();
            return;
        }
        if (result == "exhausted\n") finishChildLaunch(tr("实例编号已用尽，请删除不再使用的实例。"));
        else if (result == "error\n") finishChildLaunch(tr("启动实例失败，请检查实例目录。"));
        else if (result == "ok\n") finishChildLaunch({});
        else finishChildLaunch(tr("实例启动结果无法识别。"));
        timer->deleteLater();
    });
    timer->start(100);
    return {};
}

// 收尾只改在途标志与常驻原因，条目等下一轮轮询自然出现
void AppController::finishChildLaunch(const QString &reason)
{
    _launchPending = false;
    // 成功后预算清零，用户关掉测试实例后仍能再次拉起；失败才消耗一次重试
    if (_launchIsFixture) {
        _fixtureFailures = reason.isEmpty() ? 0 : _fixtureFailures + 1;
        _launchIsFixture = false;
    }
    if (_instanceLimitReason != reason) {
        _instanceLimitReason = reason;
        emit instanceLimitReasonChanged();
    }
    emit developerLaunchResult(reason);
}

// 两秒一轮：先清过期，再按开关同步条目与拉起，最后消费打开请求
void AppController::pollInstances()
{
    if (_storage->registryAvailable()) _storage->pruneRegistry();
    syncLocalInstances();
    if (_developerEnabled && !_fixture) maybeLaunchFixture();
    // 请求消费不受开关门控：关闭开关后的实例同样要能被唤起
    if (_instance == 0 && _storage->registryAvailable()) {
        for (const auto &request : _storage->openRequests()) {
            const auto path = QString::fromStdString(request.path.string());
            if (!_storage->registryIsProcessAlive(request.pid, request.procStart, request.bootId)) {
                // 请求方已退出，直接丢弃，避免下轮再触发
                _storage->removeOpenRequest(request);
                _handledRequests.remove(path);
                continue;
            }
            if (!_handledRequests.contains(path)) {
                _handledRequests.insert(path);
                emit openRequestHandled();
            }
            if (_storage->removeOpenRequest(request)) _handledRequests.remove(path);
        }
    }
}

// 把注册表中存活的其他实例同步为本机测试条目
void AppController::syncLocalInstances()
{
    QVariantList entries;
    if (_developerEnabled && _storage->registryAvailable()) {
        for (const auto &entry : _storage->registryEntries()) {
            if (entry.instance == _instance || !_storage->registryIsAlive(entry)) continue;
            // 监听失败的实例没有可连端口，列出来只会误导
            if (entry.port == 0) continue;
            QVariantMap item;
            item.insert(QStringLiteral("key"), deviceKey(QStringLiteral("127.0.0.1"), entry.port));
            item.insert(QStringLiteral("name"), tr("实例 #%1").arg(entry.instance));
            item.insert(QStringLiteral("address"), QStringLiteral("127.0.0.1"));
            item.insert(QStringLiteral("port"), static_cast<int>(entry.port));
            item.insert(QStringLiteral("status"), tr("运行中"));
            item.insert(QStringLiteral("instance"), entry.instance);
            item.insert(QStringLiteral("startedAt"), static_cast<qlonglong>(entry.startedAt));
            item.insert(QStringLiteral("section"), QStringLiteral("local"));
            entries.append(item);
        }
    }
    if (entries != _localInstances) {
        _localInstances = entries;
        emit localInstancesChanged();
        // 选中的本机实例退出后清掉选择，右栏不停在已消失的条目上
        if (selectionIsDevice() && peerEntry(_selectedKey).isEmpty()) {
            _selectedKey.clear();
            refreshSelection();
        }
    }
    // 已有存活实例时编号不再算耗尽，原因随条目出现一起清掉
    if (!entries.isEmpty() && !_instanceLimitReason.isEmpty()) {
        _instanceLimitReason.clear();
        emit instanceLimitReasonChanged();
    }
}

// 关闭开发者模式只终止测试实例，定时复核进程身份，不在界面线程睡眠
void AppController::stopChildInstances()
{
    _stoppingChildren = true;
    std::vector<RegistryEntry> targets;
    for (const auto &entry : _storage->registryEntries()) {
        if (entry.instance == 0 || entry.instance == _instance || !_storage->registryIsAlive(entry)) continue;
        targets.push_back(entry);
        ::kill(static_cast<pid_t>(entry.pid), SIGTERM);
    }
    const int interval = targets.empty() ? 0 : 25;
    auto *timer = new QTimer{this};
    QElapsedTimer elapsed;
    elapsed.start();
    connect(timer, &QTimer::timeout, this, [this, timer, elapsed, targets = std::move(targets), forced = false]() mutable {
        bool pending = false;
        const auto ms = elapsed.elapsed();
        for (const auto &target : targets) {
            if (!_storage->registryIsAlive(target)) continue;
            pending = true;
            if (ms >= 3000 && !forced) ::kill(static_cast<pid_t>(target.pid), SIGKILL);
        }
        if (ms >= 3000) forced = true;
        if (pending && ms < 4000) return;
        timer->stop();
        timer->deleteLater();
        _storage->pruneRegistry();
        _stoppingChildren = false;
        requestRestart();
    });
    timer->start(interval);
}

// 请求按正常关窗流程退出，让在途任务仍能走既有确认框
void AppController::requestRestart()
{
    restartRequested = true;
    if (_engine && !_engine->rootObjects().isEmpty()) {
        if (auto *window = qobject_cast<QWindow *>(_engine->rootObjects().front())) {
            window->close();
            return;
        }
    }
    QCoreApplication::quit();
}

// 用户在确认框里取消时作废重启，开关已落盘为关不影响一致性
void AppController::cancelRestart() { restartRequested = false; }

// 取走并清除重启标志，进程入口据此决定是否拉起新进程
bool AppController::takeRestartRequest()
{
    const bool requested = restartRequested;
    restartRequested = false;
    return requested;
}

// 扫描数据目录与注册表，生成实例管理弹窗需要的快照
void AppController::refreshInstanceList()
{
    QVariantList list;
    std::vector<int> running{_instance};
    if (_storage->registryAvailable()) {
        for (const auto &entry : _storage->registryEntries()) {
            if (entry.instance != _instance && _storage->registryIsAlive(entry)) running.push_back(entry.instance);
        }
    }
    const auto runningState = [&running](int instance) {
        return std::find(running.begin(), running.end(), instance) != running.end();
    };
    for (const auto &summary : _storage->listInstances()) {
        QVariantMap item;
        item.insert(QStringLiteral("instance"), summary.instance);
        item.insert(QStringLiteral("name"), summary.instance == 0
                                                ? tr("默认实例")
                                                : tr("实例 #%1").arg(summary.instance));
        item.insert(QStringLiteral("port"), static_cast<int>(summary.port));
        item.insert(QStringLiteral("fileCount"), static_cast<qlonglong>(summary.fileCount));
        item.insert(QStringLiteral("lastUsedAt"), static_cast<qlonglong>(summary.lastUsedAt));
        item.insert(QStringLiteral("running"), runningState(summary.instance));
        const bool stopped = !runningState(summary.instance) && _storage->confirmedStopped(summary.instance);
        item.insert(QStringLiteral("stopped"), stopped);
        item.insert(QStringLiteral("status"), runningState(summary.instance) ? tr("运行中")
                                                                          : stopped ? tr("已停止") : tr("状态未知"));
        list.append(item);
    }
    // 运行中但还没有数据目录的实例也列出来，便于查看与重开
    for (const int number : running) {
        const bool listed = std::any_of(list.cbegin(), list.cend(), [number](const QVariant &item) {
            return item.toMap().value(QStringLiteral("instance")).toInt() == number;
        });
        if (listed) continue;
        QVariantMap item;
        item.insert(QStringLiteral("instance"), number);
        item.insert(QStringLiteral("name"), number == 0 ? tr("默认实例") : tr("实例 #%1").arg(number));
        item.insert(QStringLiteral("port"), 35100 + number * 10);
        item.insert(QStringLiteral("fileCount"), 0);
        item.insert(QStringLiteral("lastUsedAt"), 0);
        item.insert(QStringLiteral("running"), true);
        item.insert(QStringLiteral("stopped"), false);
        item.insert(QStringLiteral("status"), tr("运行中"));
        list.append(item);
    }
    if (list != _instanceList) {
        _instanceList = list;
        emit instanceListChanged();
    }
}

// 缓存和删除操作共用一个存储队列
bool AppController::cleanupPending() const { return _cleanupPending; }

// 清空本实例缓存，可选已停止的子实例，均保留接收文件
QString AppController::clearCache(bool includeStopped)
{
    if (_transferBusy || _offerPending) return tr("有任务正在进行，暂时不能清空缓存。");
    if (includeStopped && !_storage->registryAvailable()) return tr("无法核实其他实例的运行状态。");
    return queueCleanup(-1, includeStopped, {});
}

// 在存储线程持有与启动入口相同的编号锁，防止刚检查完状态就有新进程启动
QString AppController::queueCleanup(int instance, bool includeStopped, const QString &directory)
{
    if (_cleanupPending || _stoppingChildren || _closing) return tr("实例正在清理或退出，请稍后重试。");
    if (instance < 0 && !_transferWorker->pauseAdmission()) return tr("当前有任务或网络尚未就绪，暂时不能清空缓存。");
    _cleanupPending = true;
    emit cleanupPendingChanged();
    auto *storage = _storage.get();
    const bool queued = QMetaObject::invokeMethod(_storageWorker,
        [this, worker = _storageWorker, storage, instance, includeStopped, directory] {
            const auto message = worker->cleanup(*storage, instance, includeStopped, directory);
            QMetaObject::invokeMethod(this, [this, instance, message] {
                finishCleanup(instance, message);
            }, Qt::QueuedConnection);
        }, Qt::QueuedConnection);
    if (queued) return {};
    if (instance < 0) QMetaObject::invokeMethod(_transferWorker, &TransferWorker::resumeAdmission, Qt::QueuedConnection);
    _cleanupPending = false;
    emit cleanupPendingChanged();
    return tr("无法提交清理任务。");
}

// 清库后先恢复配置和准入，删除其他实例只需刷新列表
void AppController::finishCleanup(int instance, const QString &message)
{
    const auto finished = [this, instance, message] {
        _cleanupPending = false;
        emit cleanupPendingChanged();
        refreshInstanceList();
        emit cleanupFinished(instance, message);
    };
    if (instance >= 0) {
        finished();
        return;
    }
    _storage->reloadSettings();
    syncSettings(_storage->developerEnabled());
    syncLocalInstances();
    // 目录切换和准入恢复按队列顺序生效后，界面才允许下一次清理
    QMetaObject::invokeMethod(_transferWorker, [this, worker = _transferWorker, finished] {
        worker->resumeAdmission();
        QMetaObject::invokeMethod(this, finished, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

// 按编号重开，10 秒内未见存活条目才提示失败
QString AppController::reopenInstance(int instance)
{
    if (instance < 1 || instance > 9) return tr("实例编号需在 1 至 9 之间。");
    if (_storage->registryAvailable()) {
        for (const auto &entry : _storage->registryEntries()) {
            if (entry.instance == instance
                && (entry.pid == StorageBroker::currentPid() || _storage->registryIsAlive(entry))) {
                return tr("实例 #%1 正在运行。").arg(instance);
            }
        }
    }
    if (!QProcess::startDetached(QCoreApplication::applicationFilePath(),
                                 {QStringLiteral("--instance=%1").arg(instance)})) {
        return tr("未能重开实例 %1。").arg(instance);
    }
    auto *timer = new QTimer{this};
    timer->setSingleShot(true);
    connect(timer, &QTimer::timeout, this, [this, timer, instance] {
        bool found = false;
        if (_storage->registryAvailable()) {
            for (const auto &entry : _storage->registryEntries()) {
                if (entry.instance == instance && _storage->registryIsAlive(entry)) found = true;
            }
        }
        if (!found) {
            _instanceLimitReason = tr("未能重开实例 %1。").arg(instance);
            emit instanceLimitReasonChanged();
        }
        refreshInstanceList();
        timer->deleteLater();
    });
    timer->start(10000);
    return {};
}

// 自定义和共享目录不参与删除，弹窗显示实际会被移除的路径
QString AppController::removableDirectory(int instance) const
{
    return QString::fromStdString(_storage->removableDirectory(instance).string());
}

// 仅接受与二次确认一致的路径，存储线程持锁后还会再次检查
QString AppController::removeInstance(int instance, const QString &confirmedDirectory)
{
    if (instance < 0 || instance > 9) return tr("实例编号无效。");
    if (!_storage->confirmedStopped(instance)) return tr("无法确认实例 #%1 已停止。").arg(instance);
    if (removableDirectory(instance) != confirmedDirectory) return tr("接收目录已变化，请重新确认。");
    return queueCleanup(instance, false, confirmedDirectory);
}

// 连接结果回到界面线程，再通知调用方
void AppController::connectToPeer(const QString &address, int port)
{
    if (port < 1 || port > 65535) {
        emit peerConnectionResult(tr("端口无效。"));
        return;
    }
    QMetaObject::invokeMethod(_transferWorker,
                              [worker = _transferWorker, address = address.toStdString(),
                               port = static_cast<std::uint16_t>(port)] {
                                  worker->connectToHost(address, port);
                              },
                              Qt::QueuedConnection);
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
// 已处理字节数，供卡片按统一格式显示
quint64 AppController::transferProcessed() const { return _progress.processed(); }
// 声明总字节数，供卡片按统一格式显示
quint64 AppController::transferTotal() const { return _progress.total(); }
// 发送前已校验字节数
quint64 AppController::prepareProcessed() const { return _prepareProcessed; }
// 发送前校验进度比例
double AppController::prepareRatio() const
{
    return _prepareTotal == 0 ? 0.0 : std::min(1.0, double(_prepareProcessed) / double(_prepareTotal));
}
// 返回发送输入错误
QString AppController::sendError() const { return _sendError; }

// 把本地化状态词归入稳定阶段标识，供任务卡按统一配色取色
QString AppController::transferPhase() const
{
    if (_transferState == tr("正在准备")) return QStringLiteral("preparing");
    if (_transferState == tr("正在连接")) return QStringLiteral("connecting");
    if (_transferState == tr("等待对方确认") || _transferState == tr("等待确认")) return QStringLiteral("waiting_confirm");
    if (_transferState == tr("正在发送") || _transferState == tr("正在接收")) return QStringLiteral("transferring");
    if (_transferState == tr("已完成")) return QStringLiteral("completed");
    if (_transferState == tr("已拒绝")) return QStringLiteral("rejected");
    if (_transferState == tr("已取消")) return QStringLiteral("cancelled");
    if (_transferState.isEmpty()) return {};
    return QStringLiteral("failed");
}

// 方向标识沿用协议侧口径，发送为 send，其余按接收
QString AppController::transferTaskType() const
{
    return _transferDirection == tr("发送") ? QStringLiteral("send") : QStringLiteral("receive");
}
// 返回任务占用状态
bool AppController::transferBusy() const { return _transferBusy; }
// 界面空闲后再核对业务层的准入锁，避免新任务与关窗交错
bool AppController::beginCloseIfIdle()
{
    if (_closing) return true;
    if (_transferBusy || _offerPending) return false;
    if (_transferWorker && !_transferWorker->requestCloseAdmission(true)) return false;
    _closing = true;
    return true;
}

// 确认退出后禁止新任务
void AppController::beginClose()
{
    _closing = true;
    if (_transferWorker) _transferWorker->requestCloseAdmission();
}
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
    if (_cleanupPending || _closing) return fail(tr("实例正在清理或退出，请稍后重试。"));
    if (address.trimmed().isEmpty() || port < 1 || port > 65535) return fail(tr("请输入有效地址和端口。"));
    if (!file.isLocalFile() || file.toLocalFile().isEmpty()) return fail(tr("请选择本地文件。"));
    const auto path = file.toLocalFile();
    auto filePath = QFileInfo{path}.filesystemFilePath();
    const auto session = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdU16String();
    auto sender = QSysInfo::machineHostName();
    if (sender.isEmpty()) sender = QStringLiteral("GridYard");
    const auto device = QStringLiteral("instance-%1").arg(_instance);
    // 准入在会话 Worker 内完成，结果经 sendAdmissionResult 回到界面
    QMetaObject::invokeMethod(_transferWorker,
                              [worker = _transferWorker, address = address.trimmed().toStdString(),
                               port = static_cast<std::uint16_t>(port), path = std::move(filePath),
                               session, device = device.toStdU16String(), sender = sender.toStdU16String()]() mutable {
                                  worker->send(std::move(address), port, std::move(path), std::move(session),
                                               std::move(device), std::move(sender));
                              },
                              Qt::QueuedConnection);
    _sendError.clear();
    _progress.begin(QString::fromStdU16String(session), 0);
    _transferName = QFileInfo{path}.fileName();
    _transferSession = QString::fromStdU16String(session);
    _transferPeer = address.trimmed();
    _transferDirection = tr("发送");
    // 摘要计算与建连尚未完成，先进入准备态，待请求入队后再转等待对方确认
    _transferState = tr("正在准备");
    _prepareProcessed = 0;
    _prepareTotal = 0;
    _sendStageRank = 0;
    _transferPath.clear();
    _offerSize.clear();
    _transferBusy = true;
    _offerPending = false;
    // 任务归属在创建时固定：之后切到别的会话，回执、进度与取消仍作用于本任务
    _taskOwnerKey = selectionIsDevice() ? _selectedKey
                                        : deviceKey(address.trimmed(), port);
    emit transferChanged();
    return {};
}

// 界面保留按下按钮时对应的来件身份
quint64 AppController::currentOfferGeneration() const { return _currentOfferGeneration; }

// 双重核对界面选择和会话线程当前的来件，避免操作后来到达的文件
void AppController::decideOffer(bool accept, quint64 generation)
{
    if (!_offerPending || generation == 0 || generation != _currentOfferGeneration) return;
    _offerPending = false;
    if (accept) {
        _transferState = tr("正在接收");
        // 来件无法核实设备条目，接受后直接展示这条临时接收会话
        _selectedKey = _taskOwnerKey;
        refreshSelection();
    }
    emit transferChanged();
    QMetaObject::invokeMethod(_transferWorker, [worker = _transferWorker, accept, generation] {
        worker->decide(accept, generation);
    }, Qt::QueuedConnection);
}

// 将取消意图投递到会话 Worker
void AppController::cancelTransfer()
{
    if (!_transferBusy) return;
    const auto session = _transferSession.toStdU16String();
    QMetaObject::invokeMethod(_transferWorker, [worker = _transferWorker, session] { worker->cancel(session); },
                              Qt::QueuedConnection);
}

// 返回最近一次历史故障提示
QString AppController::historyWarning() const { return _storageWarning; }

// 排队到代管者，由其转交存储 Worker，结果文字经信号回到界面线程
void AppController::queryHistory(const QString &session)
{
    _storage->queryHistory(session.toStdString());
}

// 根对象为空说明 QML 加载失败，入口据此避免进入无窗口的事件循环
bool AppController::uiReady() const
{
    return _engine != nullptr && !_engine->rootObjects().isEmpty();
}

// 显式拆解组合根，使引擎先于应用对象析构
void AppController::shutdown()
{
    delete controllerInstance;
    controllerInstance = nullptr;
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
