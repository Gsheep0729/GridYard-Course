/**
* @file    TransferHistory.h
* @version 0.2.2
* @date    2026-11-16
* @author  GridYard Team
* @brief   传输终态的同步存储与查询
*
* 连接由创建线程独占，写入和查询在调用线程内联执行；生产路径把调用
* 集中到客户端的存储 Worker，由排队顺序保持原先后关系。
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

    // 在调用线程打开数据库并初始化表结构，失败经回调报告
    TransferHistory(std::filesystem::path path, ErrorCallback error);
    // 关闭连接，无线程可等待
    ~TransferHistory();
    TransferHistory(const TransferHistory &) = delete;
    TransferHistory &operator=(const TransferHistory &) = delete;
    // 按会话标识保留首次终态，同步写入
    void write(HistoryRecord record);
    // 查询指定会话，回调在调用线程内联触发
    void query(std::string session, QueryCallback callback);

private:
    struct Impl;
    std::unique_ptr<Impl> _impl;  // 连接与初始化结果
};
