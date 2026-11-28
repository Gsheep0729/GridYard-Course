/**
* @file    TransferHistory.cpp
* @version 0.2.2
* @date    2026-11-16
* @author  GridYard Team
* @brief   传输历史同步读写与库初始化
*
* 连接和语句只在创建线程使用，写入与查询在调用线程内联执行。
*/

#include "storage/TransferHistory.h"
#include "core/storage/sqlite_conn.h"
#include "core/storage/sqlite_stmt.h"
#include "core/storage/sqlite_tx.h"

#include <limits>
#include <optional>
#include <utility>

struct TransferHistory::Impl {
    std::filesystem::path path;  // 实例数据库路径
    ErrorCallback error;  // 存储故障通知
    std::optional<gy::storage::SqliteConn> conn;  // 创建线程独占的连接
    std::string failure;  // 打开或建表失败原因

    // 创建目录、打开连接并核对库版本
    void open()
    {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) failure = ec.message();
        if (failure.empty()) {
            auto opened = gy::storage::SqliteConn::open(path.string());
            if (opened) conn.emplace(std::move(*opened));
            else failure = opened.error().message;
        }
        if (!conn) return;
        std::int64_t number = -1;
        {
            gy::storage::SqliteStmt version{*conn, "PRAGMA user_version"};
            auto step = version.step();
            if (!step) failure = step.error().message;
            else if (!*step) failure = "无法读取数据库版本";
            else number = version.columnInt64(0);
        }
        if (!failure.empty()) return;
        if (number > 1) failure = "数据库版本过新";
        else if (number == 0) {
            gy::storage::SqliteTx tx{*conn};
            if (!tx.isActive()) {
                auto result = tx.commit();
                failure = result.error().message;
            } else {
                auto schema = conn->exec("CREATE TABLE IF NOT EXISTS transfer_history ("
                    "session_id TEXT PRIMARY KEY NOT NULL, name TEXT NOT NULL, size INTEGER NOT NULL, "
                    "direction TEXT NOT NULL, peer TEXT NOT NULL, time INTEGER NOT NULL, "
                    "state TEXT NOT NULL, reason TEXT NOT NULL); PRAGMA user_version = 1");
                if (!schema) failure = schema.error().message;
                else if (auto committed = tx.commit(); !committed) failure = committed.error().message;
            }
        }
    }
};

// 打开数据库并报告初始化失败
TransferHistory::TransferHistory(std::filesystem::path path, ErrorCallback error)
    : _impl{std::make_unique<Impl>()}
{
    _impl->path = std::move(path);
    _impl->error = std::move(error);
    _impl->open();
    if (!_impl->failure.empty() && _impl->error) _impl->error(_impl->failure);
}

// 连接随成员析构关闭
TransferHistory::~TransferHistory() = default;

// 写入首次终态，重复会话不修改已有数据
void TransferHistory::write(HistoryRecord record)
{
    auto &impl = *_impl;
    if (!impl.conn || !impl.failure.empty()) {
        if (impl.error) impl.error(impl.failure);
        return;
    }
    if (record.size > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        if (impl.error) impl.error("文件大小超出数据库范围");
        return;
    }
    gy::storage::SqliteStmt stmt{*impl.conn, "INSERT INTO transfer_history "
        "(session_id,name,size,direction,peer,time,state,reason) VALUES (?,?,?,?,?,?,?,?) "
        "ON CONFLICT(session_id) DO NOTHING"};
    stmt.bind(1, record.session).bind(2, record.name).bind(3, static_cast<std::int64_t>(record.size))
        .bind(4, record.direction).bind(5, record.peer).bind(6, record.time)
        .bind(7, record.state).bind(8, record.reason);
    if (auto result = stmt.step(); !result && impl.error) impl.error(result.error().message);
}

// 根据会话标识返回唯一记录或查询错误，回调在调用线程内联执行
void TransferHistory::query(std::string session, QueryCallback callback)
{
    auto &impl = *_impl;
    if (!callback) return;
    if (!impl.conn || !impl.failure.empty()) {
        callback(std::nullopt, impl.failure);
        return;
    }
    gy::storage::SqliteStmt stmt{*impl.conn, "SELECT session_id,name,size,direction,peer,time,state,reason "
        "FROM transfer_history WHERE session_id=?"};
    stmt.bind(1, session);
    auto result = stmt.step();
    if (!result) {
        callback(std::nullopt, result.error().message);
        return;
    }
    if (!*result) {
        callback(std::nullopt, {});
        return;
    }
    HistoryRecord record{stmt.columnText(0), stmt.columnText(1), static_cast<std::uint64_t>(stmt.columnInt64(2)),
                         stmt.columnText(3), stmt.columnText(4), stmt.columnInt64(5),
                         stmt.columnText(6), stmt.columnText(7)};
    callback(std::move(record), {});
}
