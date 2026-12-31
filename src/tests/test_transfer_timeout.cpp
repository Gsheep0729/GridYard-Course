/**
* @file    test_transfer_timeout.cpp
* @version 0.3.2
* @date    2026-11-20
* @author  GridYard Team
* @brief   网络无进展超时测试
*
* 使用可缩短的时限和真实回环连接核对确认等待、字节进展和半成品清理。
*/

#include "SendSession.h"
#include "TransferService.h"
#include "support/poll_host.h"
#include "codec/frame_codec_core.h"
#include "storage/TransferHistory.h"

#include <arpa/inet.h>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

// 使用本地对端分段发送，确认等待和传输期间各自检查时限
int main()
{
    using namespace std::chrono_literals;
    char root[] = "/tmp/gridyard-timeout-XXXXXX";
    if (!::mkdtemp(root)) return 1;
    const std::filesystem::path base{root};
    const auto directory = base / "receive";
    std::filesystem::create_directory(directory);
    std::ofstream{base / "source"} << "test content";
    std::ofstream{directory / "existing"} << "keep";
    std::mutex mutex;
    std::condition_variable changed;
    bool offered = false;
    int terminalCount = 0;
    TransferService::Result result = TransferService::Result::Failed;
    {
        TransferService receiver{0, directory, [&](const auto &) {
            std::lock_guard lock{mutex};
            offered = true;
            changed.notify_all();
        }, [&](auto state, const auto &) {
            std::lock_guard lock{mutex};
            result = state;
            ++terminalCount;
            changed.notify_all();
        }, {}, 500ms};
        receiver.setTerminalCallback([&](const auto &terminal) {
            TransferHistory history{base / "history.sqlite", nullptr};
            history.write(HistoryRecord{"timeout", "source", terminal.size, "receive", "peer", 0,
                                         terminal.result == TransferService::Result::TimedOut ? "timed_out" : "failed",
                                         terminal.result == TransferService::Result::TimedOut ? "超时" : "其他"});
        });
        PollHost host;
        host.add([&] { return receiver.poll(); });
        const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) return 2;
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(receiver.port());
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (::connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0) return 3;
        SendSession session{base / "source", u"timeout", u"device", u"sender"};
        const auto request = session.request();
        const auto frame = gy::core::FrameCodecCore::build(0x0101,
            reinterpret_cast<const std::uint8_t *>(request.data()), request.size());
        if (::send(fd, frame.data(), frame.size(), MSG_NOSIGNAL) != static_cast<ssize_t>(frame.size())) return 4;
        {
            std::unique_lock lock{mutex};
            if (!changed.wait_for(lock, 5s, [&] { return offered; })) return 5;
            if (changed.wait_for(lock, 700ms, [&] { return terminalCount != 0; })) return 6;
        }
        if (!receiver.decide(true)) return 7;
        char response[4096];
        if (::recv(fd, response, sizeof(response), 0) <= 0) return 8;
        const unsigned char partial[] = {0, 0, 2};
        for (const auto byte : partial) {
            std::this_thread::sleep_for(200ms);
            if (::send(fd, &byte, 1, MSG_NOSIGNAL) != 1) return 9;
            std::lock_guard lock{mutex};
            if (terminalCount != 0) return 10;
        }
        {
            std::unique_lock lock{mutex};
            if (!changed.wait_for(lock, 5s, [&] { return terminalCount != 0; })) return 11;
            if (terminalCount != 1 || result != TransferService::Result::TimedOut) return 12;
        }
        ::close(fd);
    }
    {
        TransferHistory reopened{base / "history.sqlite", nullptr};
        std::promise<std::optional<HistoryRecord>> found;
        auto future = found.get_future();
        reopened.query("timeout", [&found](auto record, const auto &) { found.set_value(std::move(record)); });
        const auto record = future.get();
        if (!record || record->state != "timed_out" || record->reason != "超时") return 14;
    }
    std::ifstream existing{directory / "existing"};
    std::string contents;
    existing >> contents;
    if (contents != "keep" || std::distance(std::filesystem::directory_iterator{directory},
                                             std::filesystem::directory_iterator{}) != 1) return 13;
    std::filesystem::remove_all(base);
    return 0;
}
