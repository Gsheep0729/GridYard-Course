/**
* @file    StorageWorker.cpp
* @version 1.2.0
* @date    2026-11-28
* @author  GridYard Team
* @brief   客户端存储线程的历史读写实现
*
* 非所属线程的调用统一投递到事件队列，连接只在 Worker 线程内打开和关闭。
*/

#include "StorageWorker.h"

#include <QMetaObject>
#include <QThread>

#include <fstream>
#include <optional>
#include <system_error>
#include <utility>

// 保存数据库与日志路径，连接留到 initialize 在所属线程打开
StorageWorker::StorageWorker(std::filesystem::path path, std::filesystem::path logPath)
    : _path{std::move(path)}
    , _logPath{std::move(logPath)}
{
}

// 连接在成员析构时关闭
StorageWorker::~StorageWorker() = default;

// 装配线程：把 Worker 交给事件循环线程
void StorageWorker::attachToThread(QThread *thread)
{
    moveToThread(thread);
}

// 在所属线程打开数据库，其他线程的调用排队执行
void StorageWorker::initialize()
{
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this] { initialize(); }, Qt::QueuedConnection);
        return;
    }
    if (!_history) open();
}

// 创建连接并挂接故障通知
void StorageWorker::open()
{
    _history = std::make_unique<TransferHistory>(_path, [this](const std::string &error) {
        emit historyWarning(QString::fromStdString(error));
    });
}

// 排队写入，事务在所属线程执行
void StorageWorker::write(HistoryRecord record)
{
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, record = std::move(record)]() mutable {
            writeInline(std::move(record));
        }, Qt::QueuedConnection);
        return;
    }
    writeInline(std::move(record));
}

// 在所属线程内联写库
void StorageWorker::writeInline(HistoryRecord record)
{
    if (!_history) return;
    _history->write(std::move(record));
}

// 排队查询，回调随写入顺序在所属线程触发
void StorageWorker::query(const std::string &session, TransferHistory::QueryCallback callback)
{
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, session, callback = std::move(callback)]() mutable {
            queryInline(session, std::move(callback));
        }, Qt::QueuedConnection);
        return;
    }
    queryInline(session, std::move(callback));
}

// 在所属线程内联查询
void StorageWorker::queryInline(const std::string &session, TransferHistory::QueryCallback callback)
{
    if (!_history) {
        if (callback) callback(std::nullopt, "数据库未打开");
        return;
    }
    _history->query(session, std::move(callback));
}

// 查询并把结果整理成界面文字，经信号回到界面线程
void StorageWorker::queryText(const std::string &session)
{
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, session] { queryText(session); }, Qt::QueuedConnection);
        return;
    }
    queryInline(session, [this](std::optional<HistoryRecord> record, const std::string &error) {
        QString message;
        if (!error.empty()) message = tr("查询失败：%1").arg(QString::fromStdString(error));
        else if (!record) message = tr("未找到该会话。");
        else message = tr("%1 · %2 · %3 字节 · %4 · %5")
            .arg(QString::fromStdString(record->session), QString::fromStdString(record->name))
            .arg(static_cast<qulonglong>(record->size))
            .arg(QString::fromStdString(record->direction), QString::fromStdString(record->state));
        emit queryFinished(message);
    });
}

// 排队追加一行连接日志，日志写入与历史共用同一事件队列
void StorageWorker::appendLog(std::string message)
{
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, message = std::move(message)]() mutable {
            appendLog(std::move(message));
        }, Qt::QueuedConnection);
        return;
    }
    if (_logPath.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(_logPath.parent_path(), ec);
    std::ofstream out{_logPath, std::ios::app};
    out << message << '\n';
}

// 关闭连接后请求线程退出，已排队的写入先于关闭执行
void StorageWorker::closeAndQuit()
{
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this] { closeAndQuit(); }, Qt::QueuedConnection);
        return;
    }
    _history.reset();
    QThread::currentThread()->quit();
}

// 关闭后按原路径重开，供清空缓存重建数据库
void StorageWorker::reopen()
{
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this] { reopen(); }, Qt::QueuedConnection);
        return;
    }
    _history.reset();
    open();
}

// 同步关闭连接，调用方用限时兜底包住等待
void StorageWorker::close()
{
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this] { close(); }, Qt::BlockingQueuedConnection);
        return;
    }
    _history.reset();
}
