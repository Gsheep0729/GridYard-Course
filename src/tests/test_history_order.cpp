/**
* @file    test_history_order.cpp
* @version 1.0.0
* @date    2026-11-22
* @author  GridYard Team
* @brief   延迟文件大小与历史顺序测试
*
* 暂停一次文件大小查询，检查取消、新任务及不同会话的历史隔离。
*/

#include "TransferService.h"
#include "storage/TransferHistory.h"
#include "support/poll_host.h"

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <unistd.h>

namespace {
using namespace std::chrono_literals;
std::mutex gateMutex;
std::condition_variable gateChanged;
std::filesystem::path blockedPath;
bool entered = false;
bool released = false;
bool expired = false;

// 测试退出时放行文件操作并避免线程滞留
struct ReleaseGate {
    ~ReleaseGate()
    {
        std::lock_guard lock{gateMutex};
        released = true;
        gateChanged.notify_all();
    }
};
}

extern "C" std::uintmax_t __real__ZNSt10filesystem9file_sizeERKNS_7__cxx114pathERSt10error_code(
    const std::filesystem::path &, std::error_code &) noexcept;

// 仅在测试进程的指定文件大小调用处等待放行
extern "C" std::uintmax_t __wrap__ZNSt10filesystem9file_sizeERKNS_7__cxx114pathERSt10error_code(
    const std::filesystem::path &path, std::error_code &error) noexcept
{
    if (path == blockedPath) {
        std::unique_lock lock{gateMutex};
        if (!entered) {
            entered = true;
            gateChanged.notify_all();
            if (!gateChanged.wait_for(lock, 12s, [] { return released; })) expired = true;
        }
    }
    return __real__ZNSt10filesystem9file_sizeERKNS_7__cxx114pathERSt10error_code(path, error);
}

// 等待旧任务大小时，同会话按序写入而其他会话独立完成
int main()
{
    char pattern[] = "/tmp/gridyard-history-order-XXXXXX";
    const auto *created = ::mkdtemp(pattern);
    if (!created) return 1;
    const std::filesystem::path root{created};
    const auto target = root / "receive";
    std::filesystem::create_directory(target);
    blockedPath = root / "old.txt";
    std::ofstream{blockedPath} << "old";
    std::ofstream{root / "new.txt"} << "newer";
    std::ofstream{root / "other.txt"} << "other";
    std::mutex mutex;
    std::mutex historyMutex;  // 同一 SQLite 连接只在持有此锁时使用
    std::condition_variable changed;
    int terminals = 0;
    int otherHistory = 0;
    bool valid = true;
    int result = 0;
    std::optional<HistoryRecord> sameRow;
    ThreadedTaskRunner runner;  // 文件任务必须离开状态线程
    {
        TransferHistory history{root / "history.sqlite", {}};
        {
            ReleaseGate release;
            TransferService *receiverPtr = nullptr;
            TransferService receiver{0, target, [&](const auto &) { receiverPtr->decide(true); }, {}};
            receiverPtr = &receiver;
            receiver.setBlockingTaskRunner([&runner](std::function<void()> work) { runner(std::move(work)); });
            TransferService sender{0, root, {}, {}};
            sender.setBlockingTaskRunner([&runner](std::function<void()> work) { runner(std::move(work)); });
            PollHost receiverHost;
            receiverHost.add([&] { return receiver.poll(); });
            PollHost senderHost;
            senderHost.add([&] { return sender.poll(); });
            sender.setTerminalCallback([&](const auto &terminal) {
                std::lock_guard lock{mutex};
                ++terminals;
                if ((terminals == 1 && terminal.result != TransferService::Result::Cancelled)
                    || (terminals > 1 && terminal.result != TransferService::Result::Saved)) valid = false;
                changed.notify_all();
            });
            sender.setHistoryCallback([&](const auto &terminal, bool known) {
                const std::string id{terminal.session.begin(), terminal.session.end()};
                const auto state = terminal.result == TransferService::Result::Cancelled ? "cancelled" : "saved";
                if (known) {
                    std::lock_guard historyLock{historyMutex};
                    history.write(HistoryRecord{id, "file", terminal.size, "send", "fixture",
                                                terminal.completedAt, state, ""});
                }
                std::lock_guard lock{mutex};
                if (!known) valid = false;
                if (id == "other") ++otherHistory;
                changed.notify_all();
            });
            if (!sender.send("127.0.0.1", receiver.port(), blockedPath, u"same", u"device", u"sender")) result = 2;
            {
                std::unique_lock lock{gateMutex};
                if (!result && !gateChanged.wait_for(lock, 1500ms, [] { return entered; })) result = 3;
            }
            if (!result) sender.cancel(u"same");
            {
                std::unique_lock lock{mutex};
                if (!result && (!changed.wait_for(lock, 1500ms, [&] { return terminals == 1; }) || !valid)) result = 4;
            }
            if (!result && !sender.send("127.0.0.1", receiver.port(), root / "new.txt", u"same", u"device", u"sender")) result = 5;
            {
                std::unique_lock lock{mutex};
                if (!result && (!changed.wait_for(lock, 1500ms, [&] { return terminals == 2; }) || !valid)) result = 6;
            }
            if (!result && !sender.send("127.0.0.1", receiver.port(), root / "other.txt", u"other", u"device", u"sender")) result = 7;
            {
                std::unique_lock lock{mutex};
                if (!result && (!changed.wait_for(lock, 1500ms, [&] { return terminals == 3 && otherHistory == 1; }) || !valid)) result = 8;
            }
            const auto query = [&](const std::string &session) {
                auto promise = std::make_shared<std::promise<std::optional<HistoryRecord>>>();
                auto future = promise->get_future();
                {
                    std::lock_guard historyLock{historyMutex};
                    history.query(session, [promise](auto row, const auto &) { promise->set_value(std::move(row)); });
                }
                if (future.wait_for(1500ms) != std::future_status::ready) return std::optional<HistoryRecord>{};
                return future.get();
            };
            if (!result) {
                const auto same = query("same");
                const auto other = query("other");
                if (same || !other || other->state != "saved" || other->size != 5) result = 9;
            }
            {
                std::lock_guard lock{gateMutex};
                if (expired || released) result = 10;
                released = true;
            }
            gateChanged.notify_all();
            // 放行后先等文件任务全部结束，避免服务析构后仍有任务回投
            const bool idle = runner.waitForIdle(5s);
            if (!result && !idle) result = 15;
            // 大小补写在文件任务放行后仍经服务队列回流，服务未销毁前限时取到
            const auto rowDeadline = std::chrono::steady_clock::now() + 5s;
            while (!result && !sameRow && std::chrono::steady_clock::now() < rowDeadline) {
                std::promise<std::optional<HistoryRecord>> promise;
                auto future = promise.get_future();
                {
                    std::lock_guard historyLock{historyMutex};
                    history.query("same", [&promise](auto value, const auto &) { promise.set_value(std::move(value)); });
                }
                if (future.wait_for(1s) != std::future_status::ready) { result = 11; break; }
                sameRow = future.get();
                if (!sameRow) std::this_thread::sleep_for(10ms);
            }
        }
        if (!result && (!sameRow || sameRow->state != "cancelled" || sameRow->size != 3)) result = 12;
    }
    {
        bool failed = false;
        bool unknown = false;
        TransferService sender{0, root, {}, {}};
        sender.setBlockingTaskRunner([&runner](std::function<void()> work) { runner(std::move(work)); });
        PollHost host;
        host.add([&] { return sender.poll(); });
        sender.setTerminalCallback([&](const auto &terminal) {
            std::lock_guard lock{mutex};
            failed = terminal.result == TransferService::Result::Failed;
            changed.notify_all();
        });
        sender.setHistoryCallback([&](const auto &, bool known) {
            std::lock_guard lock{mutex};
            unknown = !known;
            changed.notify_all();
        });
        if (!result && !sender.send("127.0.0.1", 1, root / "missing", u"missing", u"device", u"sender")) result = 13;
        {
            std::unique_lock lock{mutex};
            if (!result && !changed.wait_for(lock, 1500ms, [&] { return failed && unknown; })) result = 14;
        }
        // 服务销毁前等文件任务结束，避免任务回投到已析构的会话状态
        if (!result && !runner.waitForIdle(5s)) result = 16;
    }
    std::filesystem::remove_all(root);
    return result;
}
