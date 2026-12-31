/**
* @file    test_transfer_receipt.cpp
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   TCP 回执校验与重发测试
*
* 对端发送错误会话的保存回执，随后向真实接收端重发。
*/

#include "TransferService.h"
#include "support/poll_host.h"
#include "codec/frame_codec_core.h"

#include <arpa/inet.h>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {
// 收齐指定长度的数据
bool readExact(int fd, std::uint8_t *data, std::size_t size)
{
    while (size != 0) {
        const auto count = ::recv(fd, data, size, 0);
        if (count <= 0) return false;
        data += count;
        size -= static_cast<std::size_t>(count);
    }
    return true;
}

// 读取一个受限测试帧
bool readFrame(int fd, std::uint32_t expected)
{
    std::uint8_t header[8];
    if (!readExact(fd, header, sizeof(header))) return false;
    const auto view = gy::core::FrameCodecCore::peekHeader(header);
    if (!view || view->type != expected || view->length > 1024 * 1024) return false;
    std::vector<std::uint8_t> payload(view->length);
    return readExact(fd, payload.data(), payload.size());
}

// 写出完整的控制帧
bool writeFrame(int fd, std::uint32_t type, const std::string &text)
{
    const auto frame = gy::core::FrameCodecCore::build(type,
        reinterpret_cast<const std::uint8_t *>(text.data()), text.size());
    std::size_t offset = 0;
    while (offset < frame.size()) {
        const auto count = ::send(fd, frame.data() + offset, frame.size() - offset, MSG_NOSIGNAL);
        if (count <= 0) return false;
        offset += static_cast<std::size_t>(count);
    }
    return true;
}
}

// 拒绝不属于当前会话的回执，检查后续传输可成功
int main()
{
    char pattern[] = "/tmp/gridyard-receipt-test-XXXXXX";
    const char *created = ::mkdtemp(pattern);
    if (!created) return 1;
    const std::filesystem::path root{created};
    std::ofstream{root / "empty", std::ios::binary};
    const auto target = root / "receive";
    std::filesystem::create_directory(target);
    const int server = ::socket(AF_INET, SOCK_STREAM, 0);
    if (server < 0) return 2;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(server, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0 || ::listen(server, 1) != 0) return 3;
    socklen_t length = sizeof(address);
    if (::getsockname(server, reinterpret_cast<sockaddr *>(&address), &length) != 0) return 4;
    bool peerOk = false;
    std::thread peer{[&] {
        const int fd = ::accept(server, nullptr, nullptr);
        if (fd < 0) return;
        timeval timeout{10, 0};
        ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        peerOk = readFrame(fd, 0x0101)
            && writeFrame(fd, 0x0102, "{\"session_id\":\"expected\",\"accepted\":true,\"error_code\":0}")
            && readFrame(fd, 0x0201)
            && writeFrame(fd, 0x0301, "{\"session_id\":\"other\",\"verified\":true,\"saved\":true,\"error_code\":0,\"file_index\":0}");
        ::close(fd);
    }};
    std::mutex mutex;
    std::condition_variable changed;
    std::vector<TransferService::Result> results;
    TransferService *receivePtr = nullptr;
    int outcome = 0;
    {
        TransferService receiver{0, target, [&](const auto &) { receivePtr->decide(true); }, {}};
        receivePtr = &receiver;
        TransferService sender{0, root, {}, [&](auto result, const auto &) {
            std::lock_guard lock{mutex};
            results.push_back(result);
            changed.notify_all();
        }};
        PollHost receiverHost;
        receiverHost.add([&] { return receiver.poll(); });
        PollHost senderHost;
        senderHost.add([&] { return sender.poll(); });
        auto wait = [&](std::size_t count) {
            std::unique_lock lock{mutex};
            return changed.wait_for(lock, std::chrono::seconds(20), [&] { return results.size() >= count; });
        };
        if (!sender.send("127.0.0.1", ntohs(address.sin_port), root / "empty", u"expected", u"id", u"sender")
            || !wait(1) || results[0] != TransferService::Result::Failed) outcome = 5;
        if (outcome == 0 && (!sender.send("127.0.0.1", receiver.port(), root / "empty", u"retry", u"id", u"sender")
            || !wait(2) || results[1] != TransferService::Result::Saved)) outcome = 6;
    }
    peer.join();
    ::close(server);
    if (!peerOk) outcome = 7;
    if (outcome == 0 && (!std::filesystem::exists(target / "empty") || std::filesystem::file_size(target / "empty") != 0)) outcome = 8;
    std::filesystem::remove_all(root);
    return outcome;
}
