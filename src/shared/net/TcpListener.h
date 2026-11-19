/**
* @file    TcpListener.h
* @version 0.2.0
* @date    2026-11-12
* @author  GridYard Team
* @brief   由独立事件线程持有的 TCP 监听器
*
* 关闭时在所属事件循环取消监听和连接，并等待所有完成回调排空。
*/

#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

class TcpListener {
public:
    // 创建并启动监听，失败时保留错误文字
    explicit TcpListener(std::uint16_t port, std::filesystem::path logPath = {});
    // 等待网络事件排空后释放线程
    ~TcpListener();
    TcpListener(const TcpListener &) = delete;
    TcpListener &operator=(const TcpListener &) = delete;
    // 返回监听失败原因，空串表示成功
    const std::string &error() const;
    using PeerId = std::uint64_t;
    using OpenCallback = std::function<void(PeerId, const std::string &, bool)>;
    using DataCallback = std::function<void(PeerId, std::vector<std::uint8_t>)>;
    using CloseCallback = std::function<void(PeerId)>;
    using WrittenCallback = std::function<void(PeerId)>;

    // 回调在网络线程触发，调用方须将界面更新投递到界面线程
    void setCallbacks(OpenCallback opened, DataCallback data, CloseCallback closed, WrittenCallback written);
    // 停止监听和所有连接，事件线程仍可处理排空任务
    void stopConnections();
    // 返回实际监听端口，端口为零时用于取得系统分配的端口
    std::uint16_t port() const;
    // 在写队列有空间时投递字节，单连接队列上限为 16 MiB
    bool write(PeerId peer, const std::vector<std::uint8_t> &bytes, bool reserveControl = false);
    // 暂停或恢复连接的读取，供后台消费形成背压
    void setReadPaused(PeerId peer, bool paused);
    // 在网络线程稍后关闭连接，允许从回调中调用
    void closePeer(PeerId peer);
    // 写队列排空后关闭连接
    void finishPeer(PeerId peer);
    // 在网络线程同步执行操作，禁止与析构并发
    void dispatch(std::function<void()> task);
    // 在事件线程连接数字地址，完成时返回空串或错误说明
    void connectToHost(const std::string &address, std::uint16_t port,
                       std::function<void(const std::string &)> callback, bool notifyOpen = true,
                       OpenCallback opened = {});

private:
    struct Impl;
    std::unique_ptr<Impl> _impl;  // 事件循环及其线程
};
