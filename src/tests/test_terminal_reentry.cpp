/**
* @file    test_terminal_reentry.cpp
* @version 1.0.0
* @date    2026-11-22
* @author  GridYard Team
* @brief   终态回调重入与会话历史测试
*
* 旧任务取消时立即启动新任务，验证历史与迟到连接不会接管新会话。
*/

#include "TransferService.h"
#include "support/poll_host.h"

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <utility>
#include <unistd.h>
#include <vector>

// 在旧任务终态回调中启动新任务并核对双方结果
int main()
{
    using namespace std::chrono_literals;
    char pattern[] = "/tmp/gridyard-terminal-reentry-XXXXXX";
    const auto *created = ::mkdtemp(pattern);
    if (!created) return 1;
    const std::filesystem::path root{created};
    const auto target = root / "receive";
    std::filesystem::create_directory(target);
    std::ofstream{root / "old.txt"} << "old";
    std::ofstream{root / "new.txt"} << "newer";
    std::mutex mutex;
    std::condition_variable changed;
    std::function<void()> delayed;
    int dispatches = 0;
    bool offered = false;
    bool restarted = false;
    std::vector<TransferService::Terminal> terminals;
    std::vector<TransferService::Terminal> histories;
    int result = 0;
    {
        TransferService receiver{0, target, [&](const auto &) {
            std::lock_guard lock{mutex};
            offered = true;
            changed.notify_all();
        }, {}};
        TransferService sender{0, root, {}, {}};
        PollHost receiverHost;
        receiverHost.add([&] { return receiver.poll(); });
        PollHost senderHost;
        senderHost.add([&] { return sender.poll(); });
        sender.setOpenDispatcher([&](std::function<void()> notify) {
            {
                std::lock_guard lock{mutex};
                if (++dispatches == 1) {
                    delayed = std::move(notify);
                    changed.notify_all();
                    return;
                }
            }
            notify();
        });
        sender.setHistoryCallback([&](const auto &terminal, bool sizeKnown) {
            std::lock_guard lock{mutex};
            if (sizeKnown) histories.push_back(terminal);
            changed.notify_all();
        });
        sender.setTerminalCallback([&](const auto &terminal) {
            bool started = false;
            if (terminal.session == u"old") {
                started = sender.send("127.0.0.1", receiver.port(), root / "new.txt", u"new", u"device", u"sender");
            }
            std::lock_guard lock{mutex};
            if (terminal.session == u"old") restarted = started;
            terminals.push_back(terminal);
            changed.notify_all();
        });
        if (!sender.send("127.0.0.1", receiver.port(), root / "old.txt", u"old", u"device", u"sender")) result = 2;
        {
            std::unique_lock lock{mutex};
            if (!result && !changed.wait_for(lock, 10s, [&] { return bool(delayed); })) result = 3;
        }
        if (!result) sender.cancel(u"old");
        {
            std::unique_lock lock{mutex};
            if (!result && (!changed.wait_for(lock, 10s, [&] { return restarted && offered; })
                || terminals.size() != 1 || terminals[0].session != u"old"
                || terminals[0].result != TransferService::Result::Cancelled)) result = 4;
        }
        std::function<void()> old;
        {
            std::lock_guard lock{mutex};
            old = std::move(delayed);
        }
        if (old) old();
        if (!result && !receiver.decide(true)) result = 5;
        {
            std::unique_lock lock{mutex};
            if (!result && (!changed.wait_for(lock, 20s, [&] { return terminals.size() >= 2 && histories.size() >= 2; })
                || terminals.size() != 2 || terminals[1].session != u"new"
                || terminals[1].result != TransferService::Result::Saved || histories.size() != 2)) result = 6;
            if (!result && (histories[0].session != u"old" || histories[0].size != 3
                || histories[0].completedAt <= 0 || histories[0].completedAt != terminals[0].completedAt
                || histories[1].session != u"new" || histories[1].size != 5
                || histories[1].completedAt != terminals[1].completedAt)) result = 7;
        }
        std::ifstream saved{target / "new.txt"};
        std::string content;
        saved >> content;
        if (!result && content != "newer") result = 8;
    }
    std::filesystem::remove_all(root);
    return result;
}
