/**
* @file    test_cancel_stale_connection.cpp
* @version 0.3.1
* @date    2026-11-19
* @author  GridYard Team
* @brief   迟到连接和重发测试
*
* 延迟旧连接打开通知，取消后发起新会话并释放旧通知。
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

// 用受控派发顺序验证旧连接不能接管新会话
int main()
{
    using namespace std::chrono_literals;
    char pattern[] = "/tmp/gridyard-stale-connect-XXXXXX";
    const auto *created = ::mkdtemp(pattern);
    if (!created) return 1;
    const std::filesystem::path root{created};
    const auto target = root / "receive";
    std::filesystem::create_directory(target);
    std::ofstream{root / "file"} << "payload";
    std::mutex mutex;
    std::condition_variable changed;
    std::function<void()> delayed;
    unsigned dispatches = 0;
    std::vector<std::u16string> offers;
    std::vector<TransferService::Result> senderResults, receiverResults;
    int outcome = 0;
    {
        TransferService receiver{0, target, [&](const auto &offer) {
            std::lock_guard lock{mutex};
            offers.push_back(offer.session);
            changed.notify_all();
        }, [&](auto result, const auto &) {
            std::lock_guard lock{mutex};
            receiverResults.push_back(result);
            changed.notify_all();
        }};
        TransferService sender{0, root, {}, [&](auto result, const auto &) {
            std::lock_guard lock{mutex};
            senderResults.push_back(result);
            changed.notify_all();
        }};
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
        const auto send = [&](const char16_t *session) {
            return sender.send("127.0.0.1", receiver.port(), root / "file", session, u"device", u"sender");
        };
        if (!send(u"old")) outcome = 2;
        {
            std::unique_lock lock{mutex};
            if (outcome == 0 && !changed.wait_for(lock, 10s, [&] { return bool(delayed); })) outcome = 3;
        }
        if (outcome == 0) sender.cancel(u"old");
        {
            std::unique_lock lock{mutex};
            if (outcome == 0 && (!changed.wait_for(lock, 10s, [&] { return senderResults.size() == 1; })
                                 || senderResults[0] != TransferService::Result::Cancelled)) outcome = 4;
        }
        if (outcome == 0 && !send(u"new")) outcome = 5;
        {
            std::unique_lock lock{mutex};
            if (outcome == 0 && (!changed.wait_for(lock, 10s, [&] { return !offers.empty(); })
                                 || offers.size() != 1 || offers[0] != u"new")) outcome = 6;
        }
        std::function<void()> old;
        {
            std::lock_guard lock{mutex};
            old = std::move(delayed);
        }
        if (old) old();
        sender.setProgressCallback({});
        if (outcome == 0 && !receiver.decide(true)) outcome = 7;
        {
            std::unique_lock lock{mutex};
            if (outcome == 0 && (!changed.wait_for(lock, 20s, [&] {
                    return senderResults.size() >= 2 && !receiverResults.empty();
                }) || senderResults.size() != 2 || senderResults[1] != TransferService::Result::Saved
                    || receiverResults.size() != 1 || receiverResults[0] != TransferService::Result::Saved
                    || offers.size() != 1)) outcome = 8;
        }
        std::ifstream saved{target / "file"};
        std::string value;
        saved >> value;
        if (outcome == 0 && value != "payload") outcome = 9;
    }
    std::filesystem::remove_all(root);
    return outcome;
}
