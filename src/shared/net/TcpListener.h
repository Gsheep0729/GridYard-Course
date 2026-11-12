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
    // 在事件线程连接数字地址，完成时返回空串或错误说明
    void connectToHost(const std::string &address, std::uint16_t port,
                       std::function<void(const std::string &)> callback);

private:
    struct Impl;
    std::unique_ptr<Impl> _impl;  // 事件循环及其线程
};
