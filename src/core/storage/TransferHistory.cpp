/**
* @file    TransferHistory.cpp
* @version 0.2.2
* @date    2026-11-16
* @author  GridYard Team
* @brief   传输历史队列和数据库操作
*
* 连接和语句只在存储线程使用，关闭时处理完已接收的任务。
*/

#include "storage/TransferHistory.h"
#include "core/storage/sqlite_conn.h"
#include "core/storage/sqlite_stmt.h"
#include "core/storage/sqlite_tx.h"

#include <condition_variable>
#include <deque>
#include <limits>
#include <mutex>
#include <thread>
#include <utility>

struct TransferHistory::Impl {
    std::filesystem::path path;  // 实例数据库路径
    ErrorCallback error;  // 存储故障通知
    std::mutex mutex;  // 队列锁
    std::condition_variable ready;  // 队列唤醒
    std::deque<std::function<void(gy::storage::SqliteConn *, const std::string &)>> queue;  // 待执行任务
    bool stopped{false};  // 不再接收任务
    std::thread worker;  // 连接所属线程

    // 初始化库版本并运行排队任务
    void run()
    {
        std::string failure;
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) failure = ec.message();
        std::optional<gy::storage::SqliteConn> conn;
        if (failure.empty()) {
            auto opened = gy::storage::SqliteConn::open(path.string());
            if (opened) conn.emplace(std::move(*opened));
            else failure = opened.error().message;
        }
        if (conn) {
            std::int64_t number = -1;
            {
                gy::storage::SqliteStmt version{*conn, "PRAGMA user_version"};
                auto step = version.step();
                if (!step || !*step) failure = step ? "无法读取数据库版本" : step.error().message;
                else number = version.columnInt64(0);
            }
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
        if (!failure.empty() && error) error(failure);
        for (;;) {
            std::function<void(gy::storage::SqliteConn *, const std::string &)> task;
            {
                std::unique_lock lock{mutex};
                ready.wait(lock, [this] { return stopped || !queue.empty(); });
                if (queue.empty() && stopped) break;
                task = std::move(queue.front());
                queue.pop_front();
            }
            task(failure.empty() ? &*conn : nullptr, failure);
        }
    }

    // 将任务加入队列并唤醒存储线程
    void post(std::function<void(gy::storage::SqliteConn *, const std::string &)> task)
    {
        {
            std::lock_guard lock{mutex};
            if (stopped) return;
            queue.push_back(std::move(task));
        }
        ready.notify_one();
    }
};

// 启动独立存储线程
TransferHistory::TransferHistory(std::filesystem::path path, ErrorCallback error)
    : _impl{std::make_unique<Impl>()}
{
    _impl->path = std::move(path);
    _impl->error = std::move(error);
    _impl->worker = std::thread([impl = _impl.get()] { impl->run(); });
}

// 按顺序排空队列并关闭线程内连接
TransferHistory::~TransferHistory()
{
    {
        std::lock_guard lock{_impl->mutex};
        _impl->stopped = true;
    }
    _impl->ready.notify_one();
    _impl->worker.join();
}

// 写入首次终态，重复会话不修改已有数据
void TransferHistory::write(HistoryRecord record)
{
    _impl->post([impl = _impl.get(), record = std::move(record)](auto *conn, const std::string &failure) {
        if (!conn) {
            if (impl->error) impl->error(failure);
            return;
        }
        if (record.size > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            if (impl->error) impl->error("文件大小超出数据库范围");
            return;
        }
        gy::storage::SqliteStmt stmt{*conn, "INSERT INTO transfer_history "
            "(session_id,name,size,direction,peer,time,state,reason) VALUES (?,?,?,?,?,?,?,?) "
            "ON CONFLICT(session_id) DO NOTHING"};
        stmt.bind(1, record.session).bind(2, record.name).bind(3, static_cast<std::int64_t>(record.size))
            .bind(4, record.direction).bind(5, record.peer).bind(6, record.time)
            .bind(7, record.state).bind(8, record.reason);
        if (auto result = stmt.step(); !result && impl->error) impl->error(result.error().message);
    });
}

// 根据会话标识返回唯一记录或查询错误
void TransferHistory::query(std::string session, QueryCallback callback)
{
    _impl->post([session = std::move(session), callback = std::move(callback)](auto *conn, const std::string &failure) {
        if (!callback) return;
        if (!conn) { callback(std::nullopt, failure); return; }
        gy::storage::SqliteStmt stmt{*conn, "SELECT session_id,name,size,direction,peer,time,state,reason "
            "FROM transfer_history WHERE session_id=?"};
        stmt.bind(1, session);
        auto result = stmt.step();
        if (!result) { callback(std::nullopt, result.error().message); return; }
        if (!*result) { callback(std::nullopt, {}); return; }
        HistoryRecord record{stmt.columnText(0), stmt.columnText(1), static_cast<std::uint64_t>(stmt.columnInt64(2)),
                             stmt.columnText(3), stmt.columnText(4), stmt.columnInt64(5),
                             stmt.columnText(6), stmt.columnText(7)};
        callback(std::move(record), {});
    });
}
