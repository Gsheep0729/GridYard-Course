/**
* @file    StorageWorker.h
* @version 1.2.0
* @date    2026-11-28
* @author  GridYard Team
* @brief   客户端存储线程的历史读写 Worker
*
* 数据库连接由本对象在所属线程打开并独占使用，外部调用一律排队到
* 该线程执行，避免把 SQLite 连接跨线程使用。
*/

#pragma once

#include <QObject>
#include <QString>

class QThread;
class StorageBroker;

#include <filesystem>
#include <memory>
#include <string>

#include "storage/TransferHistory.h"

class StorageWorker : public QObject {
private:
    Q_OBJECT

public:
    // 记录数据库与日志路径，连接等初始化槽在所属线程执行时才打开
    StorageWorker(std::filesystem::path path, std::filesystem::path logPath);
    // 析构在所属线程由 finished→deleteLater 触发，连接随之关闭
    virtual ~StorageWorker() override;

    // 装配线程：把 Worker 交给事件循环线程
    void attachToThread(QThread *thread);
    // 在所属线程打开数据库并建表，失败经 historyWarning 通知
    void initialize();
    // 排队写入一笔终态
    void write(HistoryRecord record);
    // 排队查询，回调在所属线程内联执行
    void query(const std::string &session, TransferHistory::QueryCallback callback);
    // 排队查询并发出结果文字，供控制器转发到界面
    void queryText(const std::string &session);
    // 排队追加一行连接日志，空路径时丢弃
    void appendLog(std::string message);
    // 持有停止实例的编号锁，清库与重新打开连接在同一任务内完成
    QString cleanup(const StorageBroker &storage, int instance, bool includeStopped, const QString &directory);
    // 关闭连接并请求所属线程退出，排队调用保证历史写入先完成
    void closeAndQuit();
    // 关闭后按原路径重开，清空缓存的删除窗口内不持有连接
    void reopen();
    // 存储线程清缓存时在队列内部关库
    void close();

signals:
    // 数据库打开或写入失败的具体原因
    void historyWarning(const QString &detail);
    // 查询结果文字，经排队连接回到界面线程
    void queryFinished(const QString &message);

private:
    // 创建连接并挂接故障通知
    void open();
    // 在所属线程内联执行写入
    void writeInline(HistoryRecord record);
    // 在所属线程内联执行查询
    void queryInline(const std::string &session, TransferHistory::QueryCallback callback);

    std::filesystem::path _path;  // 实例数据库路径
    std::filesystem::path _logPath;  // 实例日志路径
    std::unique_ptr<TransferHistory> _history;  // 仅所属线程访问的连接
};
