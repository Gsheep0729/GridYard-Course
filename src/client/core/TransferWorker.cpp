/**
* @file    TransferWorker.cpp
* @version 1.2.0
* @date    2026-12-01
* @author  GridYard Team
* @brief   会话与网络事件 Worker 的实现
*
* 会话状态与网络由所属线程维护，界面只跨线程操作准入锁。两个定时器在 initialize 内创建，
* 网络泵按本轮处理量调整间隔，另一定时器独立检查无进展时限。
*/

#include "TransferWorker.h"

#include <QThread>
#include <QTimer>

#include <algorithm>
#include <chrono>
#include <utility>

#include "FileWorker.h"
#include "StorageWorker.h"
#include "storage/TransferHistory.h"

// 记录文件与存储 Worker，服务留到 initialize 在所属线程创建
TransferWorker::TransferWorker(FileWorker *fileWorker, StorageWorker *storageWorker)
    : _fileWorker{fileWorker}
    , _storageWorker{storageWorker}
{
}

// 服务与定时器均在所属线程析构
TransferWorker::~TransferWorker() = default;

// 装配线程：把 Worker 交给事件循环线程
void TransferWorker::attachToThread(QThread *thread)
{
    moveToThread(thread);
}

// 在所属线程创建服务、安装回调并启动泵与时限定时器
TransferWorkerStartup TransferWorker::initialize(std::uint16_t port, std::filesystem::path directory,
                                                 std::filesystem::path logPath)
{
    Q_ASSERT(QThread::currentThread() == thread());
    // 测试可用启动延时覆盖握手超时分支，生产默认不等待
    bool delayConfigured = false;
    const int delayMs = qEnvironmentVariableIntValue("GRIDYARD_STARTUP_DELAY_MS", &delayConfigured);
    if (delayConfigured && delayMs > 0) QThread::msleep(static_cast<unsigned long>(delayMs));
    TransferWorkerStartup startup;
    if (_service) {
        startup.error = tr("网络已初始化。");
        return startup;
    }
    _service = std::make_unique<TransferService>(port, std::move(directory),
        [this](const TransferService::Offer &offer) {
            emit currentOfferGenerationChanged(offer.generation);
            emit offerReceived(offer.generation, QString::fromStdU16String(offer.name),
                               QString::fromStdU16String(offer.sender),
                               QString::fromStdU16String(offer.session), offer.size);
        },
        TransferService::ResultCallback{}, std::move(logPath));
    _serviceHandle.store(_service.get());
    _service->setLogSink([this](const std::string &message) {
        if (_storageWorker) _storageWorker->appendLog(message);
    });
    _service->setBlockingTaskRunner([worker = _fileWorker](std::function<void()> work) {
        if (worker) worker->execute(std::move(work));
        else work();
    });
    _service->setStageCallback([this](const std::u16string &session, TransferService::SendStage stage,
                                      std::uint64_t processed, std::uint64_t total) {
        emit sendStageChanged(QString::fromStdU16String(session), static_cast<int>(stage), processed, total);
    });
    _service->setProgressCallback([this](const std::u16string &session, std::uint64_t processed,
                                         std::uint64_t total) {
        if (_progressInterceptor) _progressInterceptor(session, processed, total);
        emit progress(QString::fromStdU16String(session), processed, total);
    });
    _service->setHistoryCallback([this](const TransferService::Terminal &terminal, bool) {
        if (!_storageWorker) return;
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
            : terminal.result == TransferService::Result::Cancelled ? "cancelled"
            : terminal.result == TransferService::Result::TimedOut ? "timed_out" : "failed";
        if (terminal.result == TransferService::Result::Failed) record.reason = "传输失败";
        else if (terminal.result == TransferService::Result::Disconnected) record.reason = "连接中断";
        else if (terminal.result == TransferService::Result::TimedOut) record.reason = "传输超时";
        _storageWorker->write(std::move(record));
    });
    _service->setTerminalCallback([this](const TransferService::Terminal &value) {
        emit terminal(QString::fromStdU16String(value.session),
                      QString::fromStdString(value.savedPath.string()),
                      value.processed, value.size,
                      value.result == TransferService::Result::Saved,
                      value.result == TransferService::Result::Rejected,
                      value.result == TransferService::Result::Disconnected,
                      value.result == TransferService::Result::Cancelled,
                      value.result == TransferService::Result::TimedOut);
        emit currentOfferGenerationChanged(0);
    });
    // 两个定时器随 Worker 在所属线程创建，父对象保证同线程析构
    _pumpTimer = new QTimer{this};
    connect(_pumpTimer, &QTimer::timeout, this, &TransferWorker::pump);
    _deadlineTimer = new QTimer{this};
    connect(_deadlineTimer, &QTimer::timeout, this, [this] {
        checkDeadline(std::chrono::steady_clock::now());
    });
    _pumpTimer->start(0);
    _deadlineTimer->start(100);
    startup.error = QString::fromStdString(_service->error());
    startup.port = _service->port();
    return startup;
}

// 所属线程：关准入、清会话、关网络并停止泵
void TransferWorker::stopNetwork()
{
    Q_ASSERT(QThread::currentThread() == thread());
    if (!_service) return;
    _service->shutdownSession();
    _service->closeAll();
    _service->requestStop();
    if (_pumpTimer) _pumpTimer->stop();
    if (_deadlineTimer) _deadlineTimer->stop();
}

// 只触及准入锁，不等待会话线程处理完正在执行的文件块
bool TransferWorker::requestCloseAdmission(bool onlyIfIdle)
{
    if (auto *service = _serviceHandle.load()) {
        if (onlyIfIdle) return service->beginCloseIfIdle();
        service->beginClose();
    }
    return true;
}

// 获取临时准入闸门，不在界面线程等待网络回调
bool TransferWorker::pauseAdmission()
{
    auto *service = _serviceHandle.load();
    return service && service->pauseAdmission();
}

// 归属线程已更新清理后的接收目录，允许新任务进入
void TransferWorker::resumeAdmission()
{
    Q_ASSERT(QThread::currentThread() == thread());
    if (_service) _service->resumeAdmission();
}

// 此时文件线程已交回全部任务，服务析构可以安全排空末批历史通知
void TransferWorker::finishShutdown()
{
    Q_ASSERT(QThread::currentThread() == thread());
    _serviceHandle.store(nullptr);
    _service.reset();
    QThread::currentThread()->quit();
}

// 所属线程：开始一次发送并把准入结果送回界面
void TransferWorker::send(std::string address, std::uint16_t port, std::filesystem::path file,
                          std::u16string session, std::u16string senderId, std::u16string senderName)
{
    Q_ASSERT(QThread::currentThread() == thread());
    const auto key = QString::fromStdU16String(session);
    bool accepted = false;
    if (_service) {
        accepted = _service->send(address, port, file, std::move(session),
                                  std::move(senderId), std::move(senderName));
    }
    emit sendAdmissionResult(key, accepted, accepted ? QString{}
                                                : tr("无法开始发送，请检查当前任务和网络状态。"));
}

// 所属线程：接受或拒绝当前接收请求
void TransferWorker::decide(bool accept, quint64 generation)
{
    Q_ASSERT(QThread::currentThread() == thread());
    const bool applied = _service && generation != 0 && _service->decide(accept, generation);
    if (applied) emit currentOfferGenerationChanged(0);
    emit offerDecisionApplied(generation, applied);
}

// 所属线程：取消指定会话
void TransferWorker::cancel(std::u16string session)
{
    Q_ASSERT(QThread::currentThread() == thread());
    if (_service) _service->cancel(std::move(session));
}

// 所属线程：探测数字地址可达性
void TransferWorker::connectToHost(std::string address, std::uint16_t port)
{
    Q_ASSERT(QThread::currentThread() == thread());
    if (!_service) {
        emit peerConnectionResult(tr("网络未初始化。"));
        return;
    }
    _service->connectToHost(address, port, [this](const std::string &error) {
        emit peerConnectionResult(error.empty() ? tr("连接成功。")
                                                : tr("连接失败：%1").arg(QString::fromStdString(error)));
    });
}

// 所属线程：更新后续请求使用的接收目录
void TransferWorker::setDirectory(std::filesystem::path directory)
{
    Q_ASSERT(QThread::currentThread() == thread());
    if (_service) _service->setDirectory(std::move(directory));
}

// 所属线程：替换回执发送策略
void TransferWorker::setReceiptSender(TransferService::ReceiptSender sender)
{
    Q_ASSERT(QThread::currentThread() == thread());
    if (_service) _service->setReceiptSender(std::move(sender));
}

// 所属线程：安装或移除进度测试屏障
void TransferWorker::setProgressInterceptor(
    std::function<void(const std::u16string &, std::uint64_t, std::uint64_t)> interceptor)
{
    Q_ASSERT(QThread::currentThread() == thread());
    _progressInterceptor = std::move(interceptor);
}

// 自适应泵：有事件连续以 0 间隔运行，空闲退到 20 ms
void TransferWorker::pump()
{
    Q_ASSERT(QThread::currentThread() == thread());
    if (!_service) return;
    const auto worked = _service->poll();
    _interval = worked != 0 ? 0 : std::min(20, _interval != 0 ? _interval * 2 : 1);
    _pumpTimer->start(_interval);
}

// 定时检查无进展时限，网络由泵单独驱动
void TransferWorker::checkDeadline(std::chrono::steady_clock::time_point now)
{
    Q_ASSERT(QThread::currentThread() == thread());
    if (_service) _service->checkDeadline(now);
}
