/**
* @file    SendSession.h
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   单文件发送会话
*
* 计算源文件摘要、等待接收方决定、按块读取并核对保存回执。
*/

#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

class SendSession {
public:
    enum class State { WaitingResponse, Sending, WaitingReceipt, Saved, Rejected, Failed };
    using HashProgressCallback = std::function<void(std::uint64_t processed, std::uint64_t total)>;
    // 打开普通文件并生成含摘要的请求，调用方应在后台线程执行
    SendSession(const std::filesystem::path &file, std::u16string session,
                std::u16string senderId, std::u16string senderName,
                const std::atomic_bool *cancelled = nullptr,
                HashProgressCallback onHashProgress = {});
    ~SendSession() = default;
    SendSession(const SendSession &) = delete;
    SendSession &operator=(const SendSession &) = delete;

    // 返回当前阶段
    State state() const;
    // 返回请求中声明的文件长度
    std::uint64_t size() const;
    // 返回待发送的请求载荷，失败时为空
    const std::string &request() const;
    // 处理对端接受或拒绝载荷
    void response(std::string_view payload);
    // 返回下一块载荷，按调用方背压安排调用
    std::vector<std::uint8_t> nextChunk();
    // 收到同会话有效保存回执时置成功
    void receipt(std::string_view payload);
    // 网络断开时结束未完成的发送
    void disconnected();

private:
    State _state{State::Failed};  // 当前阶段
    std::ifstream _file;  // 已打开的源文件
    std::u16string _session;  // 当前会话标识
    std::string _request;  // 完整请求载荷
    std::uint64_t _size{0};  // 声明文件长度
    std::uint64_t _offset{0};  // 已读取的发送偏移
};
