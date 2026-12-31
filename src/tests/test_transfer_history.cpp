/**
* @file    test_transfer_history.cpp
* @version 0.2.2
* @date    2026-11-16
* @author  GridYard Team
* @brief   传输历史队列与重启查询测试
*
* 在隔离目录中覆盖写入、重复、排空、隔离和存储失败。
*/

#include "storage/TransferHistory.h"

#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <unistd.h>

#define CHECK(condition) do { if (!(condition)) { std::cerr << "检查失败：" << __LINE__ << '\n'; return 1; } } while (false)

// 查询回调与调用方通过 future 交接
static std::optional<HistoryRecord> query(TransferHistory &history, const std::string &session)
{
    auto result = std::make_shared<std::promise<std::optional<HistoryRecord>>>();
    auto future = result->get_future();
    history.query(session, [result](std::optional<HistoryRecord> record, const std::string &) {
        result->set_value(std::move(record));
    });
    return future.get();
}

// 验证同一会话只保留第一次终态，并在重启后仍可查询
int main()
{
    char root[] = "/tmp/gridyard-history-XXXXXX";
    CHECK(mkdtemp(root) != nullptr);
    const auto base = std::filesystem::path{root};
    std::atomic_int errors{0};
    const HistoryRecord first{"session-one", "一.txt", 42, "send", "peer", 123, "saved", ""};
    {
        TransferHistory history{base / "one" / "history.sqlite", [&errors](const auto &) { ++errors; }};
        history.write(first);
        auto duplicate = first;
        duplicate.state = "failed";
        history.write(duplicate);
        auto found = query(history, first.session);
        CHECK(found && found->state == "saved" && found->name == first.name && found->size == 42);
        history.write(HistoryRecord{"session-two", "two", 0, "receive", "peer", 124, "rejected", ""});
        history.write(HistoryRecord{"cancelled-session", "three", 10, "receive", "peer", 125, "cancelled", ""});
        history.write(HistoryRecord{"cancelled-session", "three", 10, "receive", "peer", 126, "saved", ""});
        const auto cancelled = query(history, "cancelled-session");
        CHECK(cancelled && cancelled->state == "cancelled" && cancelled->time == 125);
    }
    CHECK(errors == 0);
    {
        TransferHistory history{base / "one" / "history.sqlite", [&errors](const auto &) { ++errors; }};
        auto found = query(history, "session-two");
        CHECK(found && found->state == "rejected" && found->direction == "receive");
        const auto original = query(history, first.session);
        CHECK(original && original->state == "saved");
    }
    {
        TransferHistory other{base / "two" / "history.sqlite", [&errors](const auto &) { ++errors; }};
        CHECK(!query(other, first.session));
    }
    CHECK(errors == 0);
    {
        std::ofstream blocked{base / "blocked"};
        blocked << "file";
    }
    {
        TransferHistory history{base / "blocked" / "history.sqlite", [&errors](const auto &) { ++errors; }};
        history.write(first);
        CHECK(!query(history, first.session));
    }
    CHECK(errors > 0);
    std::filesystem::remove_all(base);
    return 0;
}
