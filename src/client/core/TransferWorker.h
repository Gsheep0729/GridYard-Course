/**
* @file    TransferWorker.h
* @version 1.2.0
* @date    2026-12-01
* @author  GridYard Team
* @brief   会话与网络事件所在的客户端 Worker
*
* 在所属线程构造 TransferService 并用自适应 QTimer 驱动 poll()，网络事件、
* 会话状态与阻塞文件任务分属三个 Worker；停机时先在所属线程关闭网络，
* 再由控制器结束线程事件循环。
*/

#pragma once

#include <QObject>
#include <QString>
#include <QtGlobal>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

#include "TransferService.h"

class FileWorker;
class StorageWorker;
class QThread;
class QTimer;

// 启动握手结果：错误文字空且端口非零表示监听成功
struct TransferWorkerStartup {
    QString error;  // 监听失败或初始化错误
    quint16 port{0};  // 实际监听端口
};

class TransferWorker : public QObject {
private:
    Q_OBJECT

public:
    // 记录文件与存储 Worker，文件任务与连接日志经它们排队执行
    TransferWorker(FileWorker *fileWorker, StorageWorker *storageWorker);
    // 析构在所属线程由 finished→deleteLater 触发，服务对象随之释放
    virtual ~TransferWorker() override;
    TransferWorker(const TransferWorker &) = delete;
    TransferWorker &operator=(const TransferWorker &) = delete;

    // 装配线程：把 Worker 交给事件循环线程
    void attachToThread(QThread *thread);
    // 所属线程：创建服务、安装回调并启动两个定时器
    TransferWorkerStartup initialize(std::uint16_t port, std::filesystem::path directory,
                                     std::filesystem::path logPath);
    // 所属线程：关准入、清会话、关网络并停止泵
    void stopNetwork();
    // 所属线程：关闭新任务准入
    void beginClose();
    // 任意线程：只置服务准入闸门，供界面在会话线程忙时立即止血
    void requestCloseAdmission();
    // 所属线程：开始一次发送，准入结果经信号通知
    void send(std::string address, std::uint16_t port, std::filesystem::path file,
              std::u16string session, std::u16string senderId, std::u16string senderName);
    // 所属线程：接受或拒绝当前接收请求
    void decide(bool accept);
    // 所属线程：取消指定会话
    void cancel(std::u16string session);
    // 所属线程：探测数字地址可达性
    void connectToHost(std::string address, std::uint16_t port);
    // 所属线程：更新后续请求使用的接收目录
    void setDirectory(std::filesystem::path directory);
    // 所属线程：替换回执发送策略，供失败路径测试使用
    void setReceiptSender(TransferService::ReceiptSender sender);
    // 所属线程：在进度通知前插入测试屏障，空函数表示移除
    void setProgressInterceptor(std::function<void(const std::u16string &, std::uint64_t, std::uint64_t)> interceptor);

signals:
    // 新的接收请求，代次用于丢弃已失效的排队通知
    void offerReceived(quint64 generation, const QString &name, const QString &sender,
                       const QString &session, quint64 size);
    // 发送准备阶段变化：0 准备校验、1 正在连接、2 等待对方确认
    void sendStageChanged(const QString &session, int stage, quint64 processed, quint64 total);
    // 字节进度
    void progress(const QString &session, quint64 processed, quint64 total);
    // 任务终态
    void terminal(const QString &session, const QString &path, quint64 processed, quint64 total,
                  bool saved, bool rejected, bool disconnected, bool cancelled, bool timedOut);
    // 当前准入代次变化，0 表示没有待确认的接收请求
    void currentOfferGenerationChanged(quint64 generation);
    // 发送准入结果
    void sendAdmissionResult(bool accepted, const QString &message);
    // 接收决定是否生效
    void offerDecisionApplied(bool applied);
    // 连接探测结果文字
    void peerConnectionResult(const QString &message);

private:
    // 自适应泵：有事件连续以 0 间隔运行，空闲退到 20 ms
    void pump();
    // 定时检查无进展时限
    void checkDeadline();

    FileWorker *_fileWorker{nullptr};  // 阻塞文件任务执行器，不拥有
    StorageWorker *_storageWorker{nullptr};  // 历史与连接日志出口，不拥有
    std::unique_ptr<TransferService> _service;  // 会话与网络所有权
    std::atomic<TransferService *> _serviceHandle{nullptr};  // 跨线程只读的服务地址，仅供准入闸门
    QTimer *_pumpTimer{nullptr};  // 按处理量调整间隔的泵定时器
    QTimer *_deadlineTimer{nullptr};  // 无进展时限检查定时器
    int _interval{0};  // 当前泵间隔毫秒
    std::function<void(const std::u16string &, std::uint64_t, std::uint64_t)> _progressInterceptor;  // 测试进度屏障
};
