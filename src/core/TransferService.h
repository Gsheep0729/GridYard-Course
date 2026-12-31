/**
* @file    TransferService.h
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   单文件传输的网络入口
*
* 会话状态由调用方线程独占：调用方反复 poll() 排空投递队列并驱动
* 网络事件，阻塞文件任务交注入的执行器处理。
* 网络端点 TcpListener 是服务的值成员，随服务在归属线程构造和析构；
* 核心业务因此持有网络对象，与 Storage 由核心弱引用访问的约定不同，
* 属已登记的书面偏差，本次不改为弱引用或外部注入。
*/

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

class TransferService {
public:
    struct Offer {
        std::u16string sender;  // 来源名称
        std::u16string name;  // 单文件名
        std::uint64_t size;  // 声明长度
        std::u16string session;  // 会话标识
        std::uint64_t generation;  // 准入代次
    };
    enum class Result { Saved, Rejected, Failed, Disconnected, Cancelled, TimedOut };
    using OfferCallback = std::function<void(const Offer &)>;
    using ResultCallback = std::function<void(Result, const std::filesystem::path &)>;
    struct Terminal {
        std::u16string session;  // 会话标识
        std::u16string name;  // 接收文件名
        std::filesystem::path source;  // 发送文件路径
        std::u16string peer;  // 对端名称或地址
        std::uint64_t size{0};  // 文件大小
        bool outgoing{false};  // 发送方向
        Result result{Result::Failed};  // 收发终态
        std::uint64_t processed{0};  // 已处理字节数
        std::int64_t completedAt{0};  // 终态发生的秒级时间
        std::filesystem::path savedPath;  // 接收端保存位置
    };
    enum class SendStage { Preparing, Connecting, WaitingConfirm };
    using TerminalCallback = std::function<void(const Terminal &)>;
    using HistoryCallback = std::function<void(const Terminal &, bool)>;
    using ProgressCallback = std::function<void(const std::u16string &, std::uint64_t, std::uint64_t)>;
    using StageCallback = std::function<void(const std::u16string &, SendStage, std::uint64_t, std::uint64_t)>;
    using ReceiptSender = std::function<bool(const std::function<bool()> &)>;
    using OpenDispatcher = std::function<void(std::function<void()>)>;
    using BlockingTaskRunner = std::function<void(std::function<void()> work)>;

    // 回调和析构都在归属线程执行，界面操作须投递
    // 创建监听器并配置接收目录与事件通知
    TransferService(std::uint16_t port, std::filesystem::path directory,
                    OfferCallback offer, ResultCallback result, std::filesystem::path logPath = {},
                    std::chrono::milliseconds idleTimeout = std::chrono::seconds{30});
    // 销毁前须保证文件任务执行器已排空；会话清理在调用线程完成
    ~TransferService();
    TransferService(const TransferService &) = delete;
    TransferService &operator=(const TransferService &) = delete;
    // 归属线程：排空投递队列、驱动网络一次、检查无进展时限，返回本轮处理量
    std::size_t poll();
    // 归属线程：先应用已投递的进展，再检查无进展时限
    void checkDeadline(std::chrono::steady_clock::time_point now);
    // 停止监听与全部连接，须在归属线程调用
    void closeAll();
    // 停止反应堆引擎并注销归属，须在归属线程调用
    void requestStop();
    // 结束在途会话为失败并清空对外回调与连接表，须在归属线程调用
    void shutdownSession();
    // 归属线程：设置连接日志出口
    void setLogSink(std::function<void(const std::string &)> sink);
    // 返回监听失败说明
    const std::string &error() const;
    // 返回实际监听端口
    std::uint16_t port() const;
    // 清库前仅在空闲时暂停准入，恢复后才允许使用重置后的接收路径
    bool pauseAdmission();
    // 恢复临时暂停，不影响已开始的停机
    void resumeAdmission();
    // 空闲时原子关闭准入，返回是否可以直接退出
    bool beginCloseIfIdle();
    // 确认退出后立即关闭准入
    void beginClose();
    // 异步准备文件并连接对端，忙时返回 false
    bool send(const std::string &address, std::uint16_t port, const std::filesystem::path &file,
              std::u16string session, std::u16string senderId, std::u16string senderName);
    // 设置立即通知界面的终态回调
    void setTerminalCallback(TerminalCallback callback);
    // 设置等待文件大小后调用的历史回调
    void setHistoryCallback(HistoryCallback callback);
    // 设置归属线程的字节进度通知
    void setProgressCallback(ProgressCallback callback);
    // 设置归属线程的发送准备阶段通知
    void setStageCallback(StageCallback callback);
    // 设置同步执行的回执发送策略，空策略使用默认网络发送
    void setReceiptSender(ReceiptSender sender);
    // 配置连接打开通知的派发，延迟通知须在服务销毁前释放
    void setOpenDispatcher(OpenDispatcher dispatcher);
    // 设置阻塞文件任务执行器，空执行器在本线程直接执行，执行器须在销毁前排空
    void setBlockingTaskRunner(BlockingTaskRunner runner);
    // 测试连接可达性，结果由网络线程回调
    void connectToHost(const std::string &address, std::uint16_t port,
                       std::function<void(const std::string &)> callback);
    // 提交决定时核对来件代次，直接使用当前会话的调用者可省略代次
    bool decide(bool accept, std::uint64_t expectedGeneration = 0);
    // 异步取消指定会话，等待确认时按拒绝处理
    void cancel(std::u16string session);
    // 更新以后请求使用的接收目录
    void setDirectory(std::filesystem::path directory);

private:
    struct Impl;
    std::unique_ptr<Impl> _impl;  // 会话与网络所有权
};
