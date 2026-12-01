/**
* @file    test_directory_async.cpp
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   接收目录更新的异步与顺序测试
*
* 暂停业务回调，验证目录更新不等待该线程并保持已有会话路径。
*/

#include "TransferService.h"
#include "support/poll_host.h"

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <mutex>
#include <unistd.h>

// 暂停业务线程，检查目录更新立即返回及后续会话生效
int main()
{
    using namespace std::chrono_literals;
    char pattern[] = "/tmp/gridyard-directory-XXXXXX";
    if (::mkdtemp(pattern) == nullptr) return 1;
    const std::filesystem::path root{pattern};
    const auto oldPath = root / "old";
    const auto newPath = root / "new";
    std::filesystem::create_directory(oldPath);
    std::filesystem::create_directory(newPath);
    std::ofstream{root / "file", std::ios::binary};
    std::mutex mutex;
    std::condition_variable changed;
    int offers = 0;
    int sent = 0;
    int received = 0;
    bool release = false;
    bool successful = true;
    int outcome = 0;
    {
        TransferService receiver{0, oldPath, [&](const auto &) {
            std::unique_lock lock{mutex};
            ++offers;
            changed.notify_all();
            if (offers == 1) changed.wait(lock, [&] { return release; });
        }, [&](auto state, const auto &) {
            std::lock_guard lock{mutex};
            successful = successful && state == TransferService::Result::Saved;
            ++received;
            changed.notify_all();
        }};
        TransferService sender{0, root, {}, [&](auto state, const auto &) {
            std::lock_guard lock{mutex};
            successful = successful && state == TransferService::Result::Saved;
            ++sent;
            changed.notify_all();
        }};
        PollHost receiverHost;
        receiverHost.add([&] { return receiver.poll(); });
        PollHost senderHost;
        senderHost.add([&] { return sender.poll(); });
        if (!receiver.error().empty() || !sender.error().empty()) outcome = 2;
        if (outcome == 0 && !sender.send("127.0.0.1", receiver.port(), root / "file", u"first", u"id", u"sender")) outcome = 3;
        if (outcome == 0) {
            std::unique_lock lock{mutex};
            if (!changed.wait_for(lock, 10s, [&] { return offers == 1; })) outcome = 4;
        }
        if (outcome == 0) {
            auto update = std::async(std::launch::async, [&] { receiver.setDirectory(newPath); });
            const bool returned = update.wait_for(500ms) == std::future_status::ready;
            {
                std::lock_guard lock{mutex};
                release = true;
            }
            changed.notify_all();
            update.get();
            if (!returned) outcome = 5;
        } else {
            std::lock_guard lock{mutex};
            release = true;
            changed.notify_all();
        }
        if (outcome == 0 && !receiver.decide(true)) outcome = 6;
        if (outcome == 0) {
            std::unique_lock lock{mutex};
            if (!changed.wait_for(lock, 10s, [&] { return sent >= 1 && received >= 1; }) || !successful) outcome = 7;
        }
        if (outcome == 0 && (!std::filesystem::exists(oldPath / "file") || std::filesystem::exists(newPath / "file"))) outcome = 8;
        if (outcome == 0 && !sender.send("127.0.0.1", receiver.port(), root / "file", u"second", u"id", u"sender")) outcome = 9;
        if (outcome == 0) {
            std::unique_lock lock{mutex};
            if (!changed.wait_for(lock, 10s, [&] { return offers >= 2; })) outcome = 10;
        }
        if (outcome == 0 && !receiver.decide(true)) outcome = 11;
        if (outcome == 0) {
            std::unique_lock lock{mutex};
            if (!changed.wait_for(lock, 10s, [&] { return sent >= 2 && received >= 2; }) || !successful) outcome = 12;
        }
        if (outcome == 0 && !std::filesystem::exists(newPath / "file")) outcome = 13;
    }
    std::filesystem::remove_all(root);
    return outcome;
}
