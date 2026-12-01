/**
* @file    test_tcp_backpressure.cpp
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   慢接收端下的写队列测试
*
* 暂停对端读取以填满队列，再读取数据验证写入恢复。
*/

#include "TcpListener.h"
#include "support/poll_host.h"

#include <arpa/inet.h>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <sys/socket.h>
#include <unistd.h>
#include <vector>

// 通过真实回环连接制造背压并验证恢复
int main()
{
    const int server = ::socket(AF_INET, SOCK_STREAM, 0);
    if (server < 0) return 1;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(server, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0 || ::listen(server, 1) != 0) return 2;
    socklen_t length = sizeof(address);
    if (::getsockname(server, reinterpret_cast<sockaddr *>(&address), &length) != 0) return 3;
    std::mutex mutex;
    std::condition_variable changed;
    TcpListener::PeerId peer = 0;
    int outcome = 0;
    {
        TcpListener sender;
        if (!sender.listen(0)) return 8;
        PollHost host;
        host.add([&] { return sender.pollOnce(); });
        sender.setCallbacks([&](auto id, const auto &, bool) {
            std::lock_guard lock{mutex};
            peer = id;
            changed.notify_all();
        }, {}, {}, {});
        sender.connectToHost("127.0.0.1", ntohs(address.sin_port), {});
        const int receiver = ::accept(server, nullptr, nullptr);
        if (receiver < 0) return 4;
        timeval timeout{10, 0};
        ::setsockopt(receiver, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        {
            std::unique_lock lock{mutex};
            if (!changed.wait_for(lock, std::chrono::seconds(10), [&] { return peer != 0; })) outcome = 5;
        }
        const std::vector<std::uint8_t> block(1024 * 1024, 0x5a);
        bool full = false;
        if (outcome == 0) {
            for (int i = 0; i < 128; ++i) {
                if (!sender.write(peer, block)) { full = true; break; }
            }
            if (!full) outcome = 6;
        }
        bool resumed = false;
        std::vector<std::uint8_t> received(1024 * 1024);
        while (outcome == 0 && !resumed) {
            if (::recv(receiver, received.data(), received.size(), 0) <= 0) { outcome = 7; break; }
            resumed = sender.write(peer, block);
        }
        sender.closePeer(peer);
        ::close(receiver);
    }
    ::close(server);
    return outcome;
}
