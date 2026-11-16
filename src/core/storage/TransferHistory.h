/**
* @file    TransferHistory.h
* @version 0.2.2
* @date    2026-11-16
* @author  GridYard Team
* @brief   传输终态的异步存储与查询
*
* 单线程持有连接，写入和查询按投递顺序执行。
*/

#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

struct HistoryRecord {
    std::string session;  // 会话标识
    std::string name;  // 文件名
    std::uint64_t size{0};  // 文件大小
    std::string direction;  // 发送或接收
    std::string peer;  // 对端名称或地址
    std::int64_t time{0};  // 终态时间，Unix 秒
    std::string state;  // 终态
    std::string reason;  // 失败原因
};

class TransferHistory {
public:
    using ErrorCallback = std::function<void(const std::string &)>;
    using QueryCallback = std::function<void(std::optional<HistoryRecord>, const std::string &)>;

    // 启动持有数据库连接的线程
    TransferHistory(std::filesystem::path path, ErrorCallback error);
    // 排空所有已投递任务后关闭连接
    ~TransferHistory();
    TransferHistory(const TransferHistory &) = delete;
    TransferHistory &operator=(const TransferHistory &) = delete;
    // 按会话标识保留首次终态
    void write(HistoryRecord record);
    // 在已投递写入之后查询指定会话
    void query(std::string session, QueryCallback callback);

private:
    struct Impl;
    std::unique_ptr<Impl> _impl;  // 队列与存储线程
};
