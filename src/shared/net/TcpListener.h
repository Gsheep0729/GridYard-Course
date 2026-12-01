/**
* @file    TcpListener.h
* @version 0.2.0
* @date    2026-11-12
* @author  GridYard Team
* @brief   由会话 Worker 线程持有并驱动的一次事件泵轮询
*
* 监听器不再自建线程：在归属线程构造并监听，由调用方的定时器反复调用
* pollOnce() 推进网络事件；停机时在归属线程关闭监听与全部连接。
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

class TcpListener {
public:
    // 构造空监听器，监听与回调在归属线程配置
    TcpListener();
    // 停机：停止引擎并关闭监听与全部连接；应在归属线程调用
    ~TcpListener();
    TcpListener(const TcpListener &) = delete;
    TcpListener &operator=(const TcpListener &) = delete;
    // 在归属线程绑定并开始接入，失败原因见 error()
    bool listen(std::uint16_t port, bool dualStack = false);
    // 返回监听失败原因，空串表示成功
    const std::string &error() const;
    using PeerId = std::uint64_t;
    using OpenCallback = std::function<void(PeerId, const std::string &, bool)>;
    using DataCallback = std::function<void(PeerId, std::vector<std::uint8_t>)>;
    using CloseCallback = std::function<void(PeerId)>;
    using WrittenCallback = std::function<void(PeerId)>;

    // 回调在归属线程触发，调用方须把界面更新投递到界面线程
    void setCallbacks(OpenCallback opened, DataCallback data, CloseCallback closed, WrittenCallback written);
    // 在归属线程设置连接日志出口，空出口丢弃日志
    void setLogSink(std::function<void(const std::string &)> sink);
    // 返回实际监听端口，端口为零时用于取得系统分配的端口
    std::uint16_t port() const;
    // 在写队列有空间时投递字节，单连接队列上限为 16 MiB
    bool write(PeerId peer, const std::vector<std::uint8_t> &bytes, bool reserveControl = false);
    // 暂停或恢复连接的读取，供后台消费形成背压
    void setReadPaused(PeerId peer, bool paused);
    // 在归属线程稍后关闭连接，允许从回调中调用
    void closePeer(PeerId peer);
    // 写队列排空后关闭连接
    void finishPeer(PeerId peer);
    // 在归属线程同步执行操作
    void dispatch(std::function<void()> task);
    // 在归属线程连接数字地址，完成时返回空串或错误说明
    void connectToHost(const std::string &address, std::uint16_t port,
                       std::function<void(const std::string &)> callback, bool notifyOpen = true,
                       OpenCallback opened = {});
    // 在归属线程驱动一次引擎，返回执行的处理函数数
    std::size_t pollOnce();
    // 在归属线程停止引擎并注销归属，之后 pollOnce 不再推进
    void requestStop();
    // 在归属线程停监听、断全部连接并清空回调
    void closeAll();

private:
    struct Impl;
    std::unique_ptr<Impl> _impl;  // 事件循环、监听与连接
};
