/**
* @file    test_transfer_loopback.cpp
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   单文件会话的 TCP 回环测试
*
* 检查接收决定、保存回执、同名避让、忙时拒绝和失败后重发。
*/

#include "TransferService.h"
#include "support/poll_host.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <utility>
#include <vector>
#include <unistd.h>

namespace {
struct Events {
    std::mutex mutex;  // 保护事件列表
    std::condition_variable changed;  // 等待跨线程通知
    unsigned offers{0};  // 接收请求数
    bool probeDone{false};  // 探针是否完成
    bool probeOk{false};  // 探针是否成功
    std::vector<TransferService::Result> results;  // 终态列表
    std::vector<std::filesystem::path> paths;  // 发布路径列表
    std::vector<TransferService::Terminal> terminals;  // 持久化入口收到的终态
    std::vector<std::uint64_t> progress;  // 已处理字节通知

    // 等待指定数量的请求
    bool waitOffers(unsigned count)
    {
        std::unique_lock lock{mutex};
        return changed.wait_for(lock, std::chrono::seconds(20), [&] { return offers >= count; });
    }
    // 等待指定数量的终态
    bool waitResults(unsigned count)
    {
        std::unique_lock lock{mutex};
        return changed.wait_for(lock, std::chrono::seconds(20), [&] { return results.size() >= count; });
    }
    // 记录终态及路径
    void add(TransferService::Result result, const std::filesystem::path &path)
    {
        std::lock_guard lock{mutex};
        results.push_back(result);
        paths.push_back(path);
        changed.notify_all();
    }
};
}

// 通过三个监听器实际收发并核对发布文件
int main()
{
    char pattern[] = "/tmp/gridyard-transfer-test-XXXXXX";
    const auto *created = ::mkdtemp(pattern);
    if (created == nullptr) return 1;
    const std::filesystem::path root{created};
    const auto source = root / "source";
    const auto target = root / "target";
    std::filesystem::create_directories(source);
    std::filesystem::create_directories(target);
    {
        std::ofstream out{source / "sample.bin", std::ios::binary};
        const std::string block(1024 * 1024, 'x');
        for (int i = 0; i < 9; ++i) out << block;
    }
    std::ofstream{source / "empty.bin", std::ios::binary};
    Events senderEvents, receiverEvents, otherEvents;
    int outcome = 0;
    {
        TransferService receiver{0, target,
            [&](const auto &) {
                std::lock_guard lock{receiverEvents.mutex};
                ++receiverEvents.offers;
                receiverEvents.changed.notify_all();
            }, [&](auto result, const auto &path) { receiverEvents.add(result, path); }};
        TransferService sender{0, source, {}, [&](auto result, const auto &path) { senderEvents.add(result, path); }};
        TransferService other{0, source, {}, [&](auto result, const auto &path) { otherEvents.add(result, path); }};
        PollHost receiverHost;
        receiverHost.add([&] { return receiver.poll(); });
        PollHost senderHost;
        senderHost.add([&] { return sender.poll(); });
        PollHost otherHost;
        otherHost.add([&] { return other.poll(); });
        receiver.setProgressCallback([&](const auto &, auto processed, auto) {
            std::lock_guard lock{receiverEvents.mutex};
            receiverEvents.progress.push_back(processed);
        });
        sender.setProgressCallback([&](const auto &, auto processed, auto) {
            std::lock_guard lock{senderEvents.mutex};
            senderEvents.progress.push_back(processed);
        });
        receiver.setTerminalCallback([&](const auto &terminal) {
            std::lock_guard lock{receiverEvents.mutex};
            receiverEvents.terminals.push_back(terminal);
        });
        std::vector<std::pair<TransferService::SendStage, std::uint64_t>> stages;
        sender.setStageCallback([&](const auto &, auto stage, auto processed, auto) {
            std::lock_guard lock{senderEvents.mutex};
            stages.emplace_back(stage, processed);
        });
        sender.setTerminalCallback([&](const auto &terminal) {
            std::lock_guard lock{senderEvents.mutex};
            senderEvents.terminals.push_back(terminal);
        });
        if (!receiver.error().empty() || !sender.error().empty() || !other.error().empty()) return 2;
        auto send = [&](TransferService &service, const std::filesystem::path &file) {
            return service.send("127.0.0.1", receiver.port(), file, u"session", u"device", u"sender");
        };
        auto run = [&](const std::filesystem::path &file, unsigned n, bool accept) {
            if (!send(sender, file) || !receiverEvents.waitOffers(n) || !receiver.decide(accept)
                || !senderEvents.waitResults(n) || !receiverEvents.waitResults(n)) return false;
            const auto expected = accept ? TransferService::Result::Saved : TransferService::Result::Rejected;
            return senderEvents.results[n - 1] == expected && receiverEvents.results[n - 1] == expected;
        };
        auto probe = [&] {
            sender.connectToHost("127.0.0.1", receiver.port(), [&](const std::string &error) {
                std::lock_guard lock{senderEvents.mutex};
                senderEvents.probeOk = error.empty();
                senderEvents.probeDone = true;
                senderEvents.changed.notify_all();
            });
            std::unique_lock lock{senderEvents.mutex};
            return senderEvents.changed.wait_for(lock, std::chrono::seconds(10), [&] { return senderEvents.probeDone; })
                && senderEvents.probeOk;
        };
        if (!run(source / "sample.bin", 1, true)) outcome = 3;
        else if (senderEvents.terminals.size() != 1 || receiverEvents.terminals.size() != 1
                 || senderEvents.terminals[0].session != u"session" || !senderEvents.terminals[0].outgoing
                 || senderEvents.terminals[0].size != 9 * 1024 * 1024
                 || receiverEvents.terminals[0].session != u"session" || receiverEvents.terminals[0].outgoing
                 || receiverEvents.terminals[0].name != u"sample.bin"
                 || senderEvents.terminals[0].processed != 9 * 1024 * 1024
                 || receiverEvents.terminals[0].processed != 9 * 1024 * 1024
                 || senderEvents.progress.size() < 3 || receiverEvents.progress.size() < 3
                 || senderEvents.progress.back() != 9 * 1024 * 1024
                 || receiverEvents.progress.back() != 9 * 1024 * 1024
                 || stages.size() < 3
                 || stages.front().first != TransferService::SendStage::Preparing
                 || [&] {
                     int last = -1;
                     bool sawConnecting = false;
                     bool sawWaiting = false;
                     bool sawFullHash = false;
                     for (const auto &[stage, processed] : stages) {
                         const int rank = static_cast<int>(stage);
                         if (rank < last) return true;
                         last = rank;
                         if (stage == TransferService::SendStage::Preparing && processed == 9 * 1024 * 1024) sawFullHash = true;
                         if (stage == TransferService::SendStage::Connecting) sawConnecting = true;
                         if (stage == TransferService::SendStage::WaitingConfirm) sawWaiting = true;
                     }
                     return !sawFullHash || !sawConnecting || !sawWaiting;
                 }()) outcome = 20;
        else if (std::filesystem::file_size(receiverEvents.paths[0]) != 9 * 1024 * 1024) outcome = 4;
        else if (!run(source / "empty.bin", 2, true) || std::filesystem::file_size(receiverEvents.paths[1]) != 0) outcome = 5;
        else if (!run(source / "sample.bin", 3, true) || receiverEvents.paths[0] == receiverEvents.paths[2]) outcome = 6;
        else if (!run(source / "empty.bin", 4, false)) outcome = 7;
        else if (!send(sender, source / "empty.bin") || !receiverEvents.waitOffers(5)) outcome = 8;
        else if (!probe()) outcome = 17;
        else if (send(sender, source / "empty.bin")) outcome = 9;
        else if (!send(other, source / "empty.bin") || !otherEvents.waitResults(1)
                 || otherEvents.results[0] != TransferService::Result::Failed) outcome = 10;
        else if ([&] { std::lock_guard lock{receiverEvents.mutex}; return receiverEvents.offers != 5; }()) outcome = 18;
        else if (!receiver.decide(true) || !senderEvents.waitResults(5) || !receiverEvents.waitResults(5)
                 || senderEvents.results[4] != TransferService::Result::Saved
                 || receiverEvents.results[4] != TransferService::Result::Saved) outcome = 11;
        else if (!send(other, source / "empty.bin") || !receiverEvents.waitOffers(6) || !receiver.decide(true)
                 || !otherEvents.waitResults(2) || !receiverEvents.waitResults(6)
                 || otherEvents.results[1] != TransferService::Result::Saved
                 || receiverEvents.results[5] != TransferService::Result::Saved
                 || std::filesystem::file_size(receiverEvents.paths[5]) != 0) outcome = 19;
        else if (!send(sender, source / "missing") || !senderEvents.waitResults(6)
                 || senderEvents.results[5] != TransferService::Result::Failed) outcome = 12;
        else if (!sender.send("invalid", receiver.port(), source / "empty.bin", u"session", u"device", u"sender")
                 || !senderEvents.waitResults(7) || senderEvents.results[6] != TransferService::Result::Failed) outcome = 13;
        else {
            receiver.setDirectory(root / "missing-directory");
            if (!send(sender, source / "empty.bin") || !receiverEvents.waitOffers(7) || !receiver.decide(true)
                || !senderEvents.waitResults(8) || !receiverEvents.waitResults(7)
                || senderEvents.results[7] != TransferService::Result::Failed
                || receiverEvents.results[6] != TransferService::Result::Failed) outcome = 15;
            receiver.setDirectory(target);
            if (outcome == 0 && (!send(sender, source / "empty.bin") || !receiverEvents.waitOffers(8)
                || !receiver.decide(true) || !senderEvents.waitResults(9) || !receiverEvents.waitResults(8)
                || senderEvents.results[8] != TransferService::Result::Saved)) outcome = 16;
        }
        if (outcome == 0) {
            std::ifstream original{source / "sample.bin", std::ios::binary};
            std::ifstream saved{receiverEvents.paths[0], std::ios::binary};
            const std::string a{std::istreambuf_iterator<char>{original}, {}};
            const std::string b{std::istreambuf_iterator<char>{saved}, {}};
            if (a != b) outcome = 14;
        }
    }
    std::filesystem::remove_all(root);
    return outcome;
}
