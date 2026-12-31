/**
* @file    test_transfer_disconnect.cpp
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   单文件接收断连与停机测试
*
* 使用实际 TCP 连接中断数据流并核对半成品清理。
*/

#include "SendSession.h"
#include "TransferService.h"
#include "support/poll_host.h"
#include "codec/frame_codec_core.h"
#include "codec/transfer_control_parser.h"

#include <arpa/inet.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <utility>
#include <sys/socket.h>
#include <unistd.h>
#include <vector>

namespace {
// 完整写入测试帧
bool writeAll(int fd, const std::vector<std::uint8_t> &bytes)
{
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const auto count = ::send(fd, bytes.data() + offset, bytes.size() - offset, MSG_NOSIGNAL);
        if (count <= 0) return false;
        offset += static_cast<std::size_t>(count);
    }
    return true;
}

// 连接本机监听端口
int connectLocal(std::uint16_t port)
{
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    timeval timeout{10, 0};
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    if (::connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0) return fd;
    ::close(fd);
    return -1;
}
}

// 半块接收后断开，随后在接收途中销毁服务
int main()
{
    char pattern[] = "/tmp/gridyard-disconnect-test-XXXXXX";
    const auto *created = ::mkdtemp(pattern);
    if (!created) return 1;
    const std::filesystem::path root{created};
    const auto target = root / "receive";
    std::filesystem::create_directory(target);
    {
        std::ofstream out{root / "source", std::ios::binary};
        const std::string block(1024 * 1024, 'a');
        for (int i = 0; i < 5; ++i) out << block;
    }
    std::ofstream{root / "empty", std::ios::binary};
    std::mutex mutex;
    std::condition_variable changed;
    int offers = 0;
    int failed = 0;
    int disconnected = 0;
    int cancelled = 0;
    int outcome = 0;
    int second = -1;
    {
        std::mutex gateMutex;
        std::condition_variable gateChanged;
        std::function<void()> delayed;
        std::vector<TransferService::Result> terminals;
        std::atomic<int> staleOffers{0};
        std::uint16_t senderPort = 0;
        {
            TransferService receiver{0, target, [&](const auto &) { ++staleOffers; }, {}};
            TransferService sender{0, root, {}, [&](auto result, const auto &) {
                std::lock_guard lock{gateMutex};
                terminals.push_back(result);
                gateChanged.notify_all();
            }};
            senderPort = sender.port();
            PollHost receiverHost;
            receiverHost.add([&] { return receiver.poll(); });
            PollHost senderHost;
            senderHost.add([&] { return sender.poll(); });
            sender.setOpenDispatcher([&](std::function<void()> notify) {
                std::lock_guard lock{gateMutex};
                delayed = std::move(notify);
                gateChanged.notify_all();
            });
            if (!sender.send("127.0.0.1", receiver.port(), root / "source", u"closing-old", u"device", u"sender")) outcome = 26;
            {
                std::unique_lock lock{gateMutex};
                if (!gateChanged.wait_for(lock, std::chrono::seconds{10}, [&] { return bool(delayed); })) outcome = 27;
            }
            sender.cancel(u"closing-old");
            {
                std::unique_lock lock{gateMutex};
                if (!gateChanged.wait_for(lock, std::chrono::seconds{10}, [&] { return !terminals.empty(); })
                    || terminals.size() != 1 || terminals.front() != TransferService::Result::Cancelled) outcome = 28;
            }
            sender.beginClose();
            std::function<void()> old;
            {
                std::lock_guard lock{gateMutex};
                old = std::move(delayed);
            }
            if (old) old();
            sender.setProgressCallback({});
            if (sender.send("127.0.0.1", receiver.port(), root / "source", u"closing-new", u"device", u"sender")) outcome = 29;
            {
                std::lock_guard lock{gateMutex};
                if (terminals.size() != 1 || terminals.front() != TransferService::Result::Cancelled) outcome = 30;
            }
            if (staleOffers != 0 || !std::filesystem::is_empty(target)) outcome = 31;
        }
        TransferService rebound{senderPort, root, {}, {}};
        if (!rebound.error().empty()) outcome = 32;
    }
    {
        std::atomic<int> closedOffers{0};
        TransferService idle{0, target, [&](const auto &) { ++closedOffers; }, {}};
        PollHost host;
        host.add([&] { return idle.poll(); });
        if (!idle.error().empty() || !idle.beginCloseIfIdle()
            || idle.send("127.0.0.1", 1, root / "source", u"after-close", u"device", u"sender")) outcome = 22;
        const int peer = connectLocal(idle.port());
        if (peer < 0) outcome = 23;
        else {
            SendSession session{root / "source", u"inbound-after-close", u"device", u"sender"};
            const auto &request = session.request();
            const auto frame = gy::core::FrameCodecCore::build(0x0101,
                reinterpret_cast<const std::uint8_t *>(request.data()), request.size());
            bool rejected = false;
            gy::core::FrameCodecCore codec{[&](std::uint32_t type, std::vector<std::uint8_t> payload) {
                const std::string response{payload.begin(), payload.end()};
                rejected = type == 0x0102 && !gy::core::parseTransferRspInbound(response).accepted
                    && response.find("inbound-after-close") != std::string::npos;
            }, [&](const std::string &) { outcome = 24; }};
            if (!writeAll(peer, frame)) outcome = 24;
            char response[4096];
            ssize_t count = 0;
            while ((count = ::recv(peer, response, sizeof(response), 0)) > 0)
                codec.feed(reinterpret_cast<const std::uint8_t *>(response), static_cast<std::size_t>(count));
            if (count != 0 || !rejected) outcome = 24;
            ::close(peer);
        }
        // 关闭后的决定无效，之前的入站请求已经从回环收到拒绝响应
        if (idle.decide(true) || closedOffers != 0 || !std::filesystem::is_empty(target)) outcome = 25;
    }
    {
        TransferService receiver{0, target, [&](const auto &) {
            std::lock_guard lock{mutex};
            ++offers;
            changed.notify_all();
        }, [&](auto result, const auto &) {
            std::lock_guard lock{mutex};
            if (result == TransferService::Result::Failed) ++failed;
            if (result == TransferService::Result::Disconnected) ++disconnected;
            if (result == TransferService::Result::Cancelled) ++cancelled;
            changed.notify_all();
        }};
        PollHost host;
        host.add([&] { return receiver.poll(); });
        const int invalid = connectLocal(receiver.port());
        if (invalid < 0) outcome = 7;
        else {
            const std::vector<std::uint8_t> oversized{0, 0, 2, 1, 0, 128, 0, 21};
            char byte = 0;
            if (!writeAll(invalid, oversized) || ::recv(invalid, &byte, 1, 0) != 0) outcome = 8;
            ::close(invalid);
        }
        auto begin = [&](int index) {
            const int fd = connectLocal(receiver.port());
            if (fd < 0) return -1;
            SendSession session{root / "source", u"disconnect", u"device", u"sender"};
            const auto &request = session.request();
            const auto frame = gy::core::FrameCodecCore::build(0x0101,
                reinterpret_cast<const std::uint8_t *>(request.data()), request.size());
            if (!writeAll(fd, frame)) { ::close(fd); return -1; }
            {
                std::unique_lock lock{mutex};
                if (!changed.wait_for(lock, std::chrono::seconds(10), [&] { return offers >= index; })) {
                    ::close(fd);
                    return -1;
                }
            }
            if (receiver.beginCloseIfIdle()) { ::close(fd); return -1; }
            if (!receiver.decide(true)) { ::close(fd); return -1; }
            char response[4096];
            if (::recv(fd, response, sizeof(response), 0) <= 0) { ::close(fd); return -1; }
            session.response("{\"session_id\":\"disconnect\",\"accepted\":true,\"error_code\":0}");
            auto chunk = session.nextChunk();
            if (!writeAll(fd, gy::core::FrameCodecCore::build(0x0201, chunk))) { ::close(fd); return -1; }
            return fd;
        };
        int first = outcome == 0 ? begin(1) : -1;
        if (first < 0 && outcome == 0) outcome = 2;
        else if (first >= 0) {
            ::shutdown(first, SHUT_RDWR);
            ::close(first);
            std::unique_lock lock{mutex};
            if (!changed.wait_for(lock, std::chrono::seconds(10), [&] { return disconnected == 1; })) outcome = 3;
        }
        if (outcome == 0 && !std::filesystem::is_empty(target)) outcome = 4;
        if (outcome == 0) {
            const int bad = connectLocal(receiver.port());
            if (bad < 0) outcome = 9;
            else {
                SendSession session{root / "empty", u"digest", u"device", u"sender"};
                auto request = session.request();
                const std::string digest = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
                const auto pos = request.find(digest);
                if (pos == std::string::npos) outcome = 10;
                else {
                    request.replace(pos, digest.size(), std::string(64, '0'));
                    const auto frame = gy::core::FrameCodecCore::build(0x0101,
                        reinterpret_cast<const std::uint8_t *>(request.data()), request.size());
                    if (!writeAll(bad, frame)) outcome = 11;
                    {
                        std::unique_lock lock{mutex};
                        if (!changed.wait_for(lock, std::chrono::seconds(10), [&] { return offers >= 2; })) outcome = 12;
                    }
                    if (outcome == 0 && !receiver.decide(true)) outcome = 13;
                    char response[4096];
                    if (outcome == 0 && ::recv(bad, response, sizeof(response), 0) <= 0) outcome = 14;
                    session.response("{\"session_id\":\"digest\",\"accepted\":true,\"error_code\":0}");
                    if (outcome == 0 && !writeAll(bad, gy::core::FrameCodecCore::build(0x0201, session.nextChunk()))) outcome = 15;
                    {
                        std::unique_lock lock{mutex};
                        if (outcome == 0 && !changed.wait_for(lock, std::chrono::seconds(10), [&] { return failed == 1 && disconnected == 1; })) outcome = 16;
                    }
                }
                ::close(bad);
            }
        }
        if (outcome == 0 && !std::filesystem::is_empty(target)) outcome = 17;
        if (outcome == 0) {
            const int cancelling = begin(3);
            if (cancelling < 0) outcome = 18;
            else {
                const auto payload = gy::core::encodeTransferCancel(u"disconnect", u"取消");
                const auto frame = gy::core::FrameCodecCore::build(0x0401,
                    reinterpret_cast<const std::uint8_t *>(payload.data()), payload.size());
                if (!writeAll(cancelling, frame)) outcome = 19;
                {
                    std::unique_lock lock{mutex};
                    if (outcome == 0 && !changed.wait_for(lock, std::chrono::seconds(10),
                                                         [&] { return cancelled == 1; })) outcome = 20;
                }
                ::close(cancelling);
            }
        }
        if (outcome == 0 && !std::filesystem::is_empty(target)) outcome = 21;
        if (outcome == 0) {
            second = begin(4);
            if (second < 0) outcome = 5;
        }
    }
    if (second >= 0) ::close(second);
    if (outcome == 0 && !std::filesystem::is_empty(target)) outcome = 6;
    std::filesystem::remove_all(root);
    return outcome;
}
