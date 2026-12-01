/**
* @file    test_listener_transport.cpp
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   监听器的回环传输入口测试
*
* 两个监听器交换字节并检查队列上限和连接关闭通知。
*/

#include "TcpListener.h"
#include "support/poll_host.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <vector>

// 通过真实回环连接检查跨线程收发
int main()
{
    using namespace std::chrono_literals;
    std::mutex mutex;
    std::condition_variable changed;
    TcpListener::PeerId outgoing = 0;
    bool received = false;
    bool closed = false;
    std::vector<std::uint8_t> incoming;
    {
        TcpListener receiver;
        TcpListener sender;
        if (!receiver.listen(0) || !sender.listen(0)) return 1;
        PollHost host;
        host.add([&] { return receiver.pollOnce(); });
        host.add([&] { return sender.pollOnce(); });
        receiver.setCallbacks({}, [&](auto id, auto bytes) {
            incoming.insert(incoming.end(), bytes.begin(), bytes.end());
            if (incoming.size() >= 3) {
                std::lock_guard lock{mutex};
                received = incoming == std::vector<std::uint8_t>{1, 2, 3};
                changed.notify_all();
                receiver.closePeer(id);
            }
        }, {}, {});
        sender.setCallbacks([&](auto id, const auto &, bool) {
            std::lock_guard lock{mutex};
            outgoing = id;
            changed.notify_all();
        }, {}, [&](auto) {
            std::lock_guard lock{mutex};
            closed = true;
            changed.notify_all();
        }, {});
        sender.connectToHost("127.0.0.1", receiver.port(), {});
        {
            std::unique_lock lock{mutex};
            if (!changed.wait_for(lock, 5s, [&] { return outgoing != 0; })) return 2;
        }
        if (sender.write(outgoing, std::vector<std::uint8_t>(16 * 1024 * 1024 + 1))) return 3;
        if (!sender.write(outgoing, {1, 2, 3})) return 4;
        {
            std::unique_lock lock{mutex};
            if (!changed.wait_for(lock, 5s, [&] { return received && closed; })) return 5;
        }
        if (sender.write(outgoing, {4})) return 6;
    }
    return 0;
}
