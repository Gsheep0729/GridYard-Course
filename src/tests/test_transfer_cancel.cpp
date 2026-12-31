/**
* @file    test_transfer_cancel.cpp
* @version 0.3.1
* @date    2026-11-19
* @author  GridYard Team
* @brief   双端取消与重发测试
*
* 使用本机 TCP 检查等待确认、双向在途取消及已有文件。
*/

#include "TransferService.h"
#include "support/poll_host.h"
#include "storage/TransferHistory.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <unistd.h>
#include <vector>

namespace {
struct Events {
    std::mutex mutex;  // 保护请求及终态
    std::condition_variable changed;  // 等待业务线程事件
    unsigned offers{0};  // 已收到请求数
    std::vector<TransferService::Result> results;  // 按顺序收到的终态
    std::vector<std::filesystem::path> paths;  // 按顺序收到的保存路径

    // 等待对应请求
    bool waitOffer(unsigned count)
    {
        std::unique_lock lock{mutex};
        return changed.wait_for(lock, std::chrono::seconds(30), [&] { return offers >= count; });
    }
    // 等待并核对对应终态
    bool waitResult(unsigned count, TransferService::Result expected)
    {
        std::unique_lock lock{mutex};
        return changed.wait_for(lock, std::chrono::seconds(30), [&] { return results.size() >= count; })
            && results.size() == count && results.back() == expected;
    }
};
}

// 以不同会话重复收发并保留接收目录中的原文件
int main()
{
    char pattern[] = "/tmp/gridyard-cancel-test-XXXXXX";
    const auto *created = ::mkdtemp(pattern);
    if (!created) return 1;
    const std::filesystem::path root{created};
    const auto target = root / "receive";
    std::filesystem::create_directory(target);
    {
        std::ofstream output{root / "large.bin", std::ios::binary};
        const std::string block(1024 * 1024, 'a');
        for (int i = 0; i < 32; ++i) output << block;
    }
    std::ofstream{root / "small.bin"} << "new";
    std::ofstream{target / "small.bin"} << "old";
    Events senderEvents, receiverEvents;
    std::atomic_int mode{0};  // 1 为发送方取消，2 为接收方取消
    int outcome = 0;
    {
        TransferHistory senderHistory{root / "sender.sqlite", {}};
        TransferHistory receiverHistory{root / "receiver.sqlite", {}};
        std::mutex gateMutex;
        std::condition_variable gateChanged;
        TransferService *senderPtr = nullptr;
        TransferService *receiverPtr = nullptr;
        TransferService receiver{0, target, [&](const auto &) {
            std::lock_guard lock{receiverEvents.mutex};
            ++receiverEvents.offers;
            receiverEvents.changed.notify_all();
        }, [&](auto result, const auto &path) {
            std::lock_guard lock{receiverEvents.mutex};
            receiverEvents.results.push_back(result);
            receiverEvents.paths.push_back(path);
            receiverEvents.changed.notify_all();
        }};
        TransferService sender{0, root, {}, [&](auto result, const auto &path) {
            std::lock_guard lock{senderEvents.mutex};
            senderEvents.results.push_back(result);
            senderEvents.paths.push_back(path);
            senderEvents.changed.notify_all();
        }};
        senderPtr = &sender;
        receiverPtr = &receiver;
        PollHost senderHost;
        senderHost.add([&] { return sender.poll(); });
        PollHost receiverHost;
        receiverHost.add([&] { return receiver.poll(); });
        const auto record = [](TransferHistory &history, const TransferService::Terminal &terminal) {
            const std::string id{terminal.session.begin(), terminal.session.end()};
            const auto state = terminal.result == TransferService::Result::Cancelled ? "cancelled"
                : terminal.result == TransferService::Result::Saved ? "saved" : "other";
            history.write(HistoryRecord{id, "file", terminal.size, terminal.outgoing ? "send" : "receive",
                                        "peer", 1, state, ""});
        };
        sender.setTerminalCallback([&](const auto &terminal) { record(senderHistory, terminal); });
        receiver.setTerminalCallback([&](const auto &terminal) { record(receiverHistory, terminal); });
        sender.setProgressCallback([&](const auto &session, auto processed, auto) {
            int expected = 1;
            if (processed > 0 && mode.compare_exchange_strong(expected, 0)) senderPtr->cancel(session);
        });
        receiver.setProgressCallback([&](const auto &session, auto processed, auto) {
            int expected = 2;
            if (processed > 0 && mode.compare_exchange_strong(expected, 0)) receiverPtr->cancel(session);
        });
        const auto send = [&](const char16_t *session, const char *file) {
            return sender.send("127.0.0.1", receiver.port(), root / file, session, u"device", u"sender");
        };
        const auto both = [&](unsigned n, TransferService::Result result) {
            return senderEvents.waitResult(n, result) && receiverEvents.waitResult(n, result);
        };
        if (!send(u"waiting", "large.bin") || !receiverEvents.waitOffer(1)) outcome = 2;
        else {
            receiver.cancel(u"old-session");
            receiver.cancel(u"waiting");
            if (!both(1, TransferService::Result::Rejected)) outcome = 3;
        }
        if (outcome == 0) {
            mode.store(1);
            if (!send(u"send-cancel", "large.bin") || !receiverEvents.waitOffer(2) || !receiver.decide(true)
                || !both(2, TransferService::Result::Cancelled)) outcome = 4;
        }
        if (outcome == 0) {
            mode.store(2);
            if (!send(u"receive-cancel", "large.bin") || !receiverEvents.waitOffer(3) || !receiver.decide(true)
                || !both(3, TransferService::Result::Cancelled)) outcome = 5;
        }
        if (outcome == 0) {
            sender.cancel(u"send-cancel");
            if (!send(u"retry", "small.bin") || !receiverEvents.waitOffer(4) || !receiver.decide(true)
                || !both(4, TransferService::Result::Saved)) outcome = 6;
        }
        if (outcome == 0) {
            receiver.setReceiptSender([&](const auto &sendReceipt) {
                sender.cancel(u"published");
                sender.setProgressCallback({});
                return sendReceipt();
            });
            if (!send(u"published", "small.bin") || !receiverEvents.waitOffer(5) || !receiver.decide(true)
                || !both(5, TransferService::Result::Saved)) outcome = 9;
        }
        if (outcome == 0) {
            std::ifstream original{target / "small.bin"};
            std::ifstream saved{target / "small (1).bin"};
            std::string oldValue, newValue;
            original >> oldValue;
            saved >> newValue;
            if (oldValue != "old" || newValue != "new") outcome = 7;
            unsigned files = 0;
            for (const auto &entry : std::filesystem::directory_iterator{target}) {
                static_cast<void>(entry);
                ++files;
            }
            if (files != 3) outcome = 8;
        }
        if (outcome == 0) {
            receiver.setReceiptSender({});
            // 单线程归属下回调内阻塞会同时挡住网络泵，改为记录两端进展后再取消
            bool senderProgress = false;
            bool receiverProgress = false;
            sender.setProgressCallback([&](const auto &, auto processed, auto) {
                if (processed == 0) return;
                std::lock_guard lock{gateMutex};
                senderProgress = true;
                gateChanged.notify_all();
            });
            receiver.setProgressCallback([&](const auto &, auto processed, auto) {
                if (processed == 0) return;
                std::lock_guard lock{gateMutex};
                receiverProgress = true;
                gateChanged.notify_all();
            });
            if (!send(u"simultaneous", "large.bin") || !receiverEvents.waitOffer(6) || !receiver.decide(true)) {
                outcome = 11;
            } else {
                std::unique_lock lock{gateMutex};
                if (!gateChanged.wait_for(lock, std::chrono::seconds(30),
                                          [&] { return senderProgress && receiverProgress; })) {
                    outcome = 12;
                }
                lock.unlock();
                if (outcome == 0) {
                    sender.cancel(u"simultaneous");
                    receiver.cancel(u"simultaneous");
                }
                if (outcome == 0 && !both(6, TransferService::Result::Cancelled)) outcome = 13;
            }
        }
        if (outcome == 0) {
            const auto checkHistory = [](TransferHistory &history, const std::string &id) {
                history.write(HistoryRecord{id, "duplicate", 0, "send", "peer", 2, "saved", ""});
                auto promise = std::make_shared<std::promise<std::optional<HistoryRecord>>>();
                auto future = promise->get_future();
                history.query(id, [promise](auto value, const auto &) { promise->set_value(std::move(value)); });
                if (future.wait_for(std::chrono::seconds(10)) != std::future_status::ready) return false;
                const auto result = future.get();
                return result && result->state == "cancelled" && result->time == 1;
            };
            if (!checkHistory(senderHistory, "send-cancel") || !checkHistory(receiverHistory, "send-cancel")
                || !checkHistory(senderHistory, "receive-cancel") || !checkHistory(receiverHistory, "receive-cancel")
                || !checkHistory(senderHistory, "simultaneous") || !checkHistory(receiverHistory, "simultaneous")) outcome = 10;
        }
    }
    std::filesystem::remove_all(root);
    return outcome;
}
