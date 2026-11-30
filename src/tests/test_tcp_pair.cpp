/**
* @file    test_tcp_pair.cpp
* @version 0.2.0
* @date    2026-11-12
* @author  GridYard Team
* @brief   双事件循环的主动连接与退出回归
*
* 两个监听器相互建立真实回环连接，交换数据并检查关闭后的端口。
*/

#include "core/net_reactor.h"
#include "core/tcp_server_core.h"
#include "core/tcp_socket_core.h"

#include <chrono>
#include <cstdlib>
#include <future>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#define CHECK(condition) do { if (!(condition)) { std::cerr << "检查失败：" << __LINE__ << '\n'; return 1; } } while (false)

// 等待异步结果，防止失败时无限阻塞
static bool ready(std::future<void> &future)
{
    return future.wait_for(std::chrono::seconds(5)) == std::future_status::ready;
}

// 限时停泵：线程 join 在时限内完成，超时直接退出，避免测试挂死
static void stopBounded(gy::net::NetReactor &reactor)
{
    auto done = std::make_shared<std::promise<void>>();
    auto completed = done->get_future();
    std::thread stopper{[&reactor, done] {
        reactor.stop();
        done->set_value();
    }};
    if (completed.wait_for(std::chrono::seconds(5)) != std::future_status::ready) {
        stopper.detach();
        std::cerr << "检查失败：停泵超时" << '\n';
        std::_Exit(1);
    }
    stopper.join();
}

// 两个独立实例相互连接并在关停后重新绑定
int main()
{
    using namespace gy::net;
    NetReactor firstReactor;
    NetReactor secondReactor;
    TcpServerCore firstServer{firstReactor};
    TcpServerCore secondServer{secondReactor};
    TcpSocketCore firstOutgoing{firstReactor};
    TcpSocketCore secondOutgoing{secondReactor};
    std::unique_ptr<TcpSocketCore> firstIncoming;
    std::unique_ptr<TcpSocketCore> secondIncoming;
    std::string firstReceived;
    std::string secondReceived;
    std::string firstReply;
    std::string secondReply;
    std::promise<void> firstConnected;
    std::promise<void> secondConnected;
    std::promise<void> firstDone;
    std::promise<void> secondDone;
    auto firstConnectFuture = firstConnected.get_future();
    auto secondConnectFuture = secondConnected.get_future();
    auto firstDoneFuture = firstDone.get_future();
    auto secondDoneFuture = secondDone.get_future();
    std::string firstError;
    std::string secondError;

    firstServer.setConnectionCallback([&](int fd, const std::string &) {
        firstIncoming = std::make_unique<TcpSocketCore>(firstReactor);
        auto *socket = firstIncoming.get();
        socket->setReadCallback([&, socket] {
            const auto bytes = socket->readAll();
            firstReceived.append(bytes.begin(), bytes.end());
            if (firstReceived == "second") socket->write(std::vector<uint8_t>{'o', 'k', '2'});
        });
        socket->adopt(fd);
    });
    secondServer.setConnectionCallback([&](int fd, const std::string &) {
        secondIncoming = std::make_unique<TcpSocketCore>(secondReactor);
        auto *socket = secondIncoming.get();
        socket->setReadCallback([&, socket] {
            const auto bytes = socket->readAll();
            secondReceived.append(bytes.begin(), bytes.end());
            if (secondReceived == "first") socket->write(std::vector<uint8_t>{'o', 'k', '1'});
        });
        socket->adopt(fd);
    });
    firstOutgoing.setReadCallback([&] {
        const auto bytes = firstOutgoing.readAll();
        firstReply.append(bytes.begin(), bytes.end());
        if (firstReply == "ok1") firstDone.set_value();
    });
    secondOutgoing.setReadCallback([&] {
        const auto bytes = secondOutgoing.readAll();
        secondReply.append(bytes.begin(), bytes.end());
        if (secondReply == "ok2") secondDone.set_value();
    });
    CHECK(firstServer.listen(0, false));
    CHECK(secondServer.listen(0, false));
    const auto firstPort = firstServer.serverPort();
    const auto secondPort = secondServer.serverPort();
    CHECK(firstPort != secondPort);
    firstReactor.start();
    secondReactor.start();
    struct Cleanup {
        std::function<void()> close;
        ~Cleanup() { if (close) close(); }
    } cleanup{[&] {
        firstServer.close();
        secondServer.close();
        firstReactor.dispatchSync([&] { if (firstIncoming) firstIncoming->abort(); firstOutgoing.abort(); });
        secondReactor.dispatchSync([&] { if (secondIncoming) secondIncoming->abort(); secondOutgoing.abort(); });
        stopBounded(firstReactor);
        stopBounded(secondReactor);
        firstIncoming.reset();
        secondIncoming.reset();
    }};
    firstReactor.dispatchSync([&] {
        firstOutgoing.connectToHost("127.0.0.1", secondPort, [&](const std::string &error) {
            firstError = error;
            if (error.empty()) firstOutgoing.write(std::vector<uint8_t>{'f', 'i', 'r', 's', 't'});
            firstConnected.set_value();
        });
    });
    secondReactor.dispatchSync([&] {
        secondOutgoing.connectToHost("127.0.0.1", firstPort, [&](const std::string &error) {
            secondError = error;
            if (error.empty()) secondOutgoing.write(std::vector<uint8_t>{'s', 'e', 'c', 'o', 'n', 'd'});
            secondConnected.set_value();
        });
    });
    CHECK(ready(firstConnectFuture));
    CHECK(ready(secondConnectFuture));
    CHECK(firstError.empty());
    CHECK(secondError.empty());
    CHECK(ready(firstDoneFuture));
    CHECK(ready(secondDoneFuture));

    cleanup.close();
    cleanup.close = {};

    std::promise<std::string> failedConnection;
    std::promise<void> cancelledConnection;
    auto failedFuture = failedConnection.get_future();
    auto cancelledFuture = cancelledConnection.get_future();
    NetReactor failureReactor;
    TcpSocketCore failureSocket{failureReactor};
    failureReactor.start();
    Cleanup failureCleanup{[&] { failureSocket.abort(); stopBounded(failureReactor); }};
    failureReactor.dispatchSync([&] {
        failureSocket.connectToHost("127.0.0.1", firstPort, [&](const std::string &error) {
            failedConnection.set_value(error);
        });
    });
    CHECK(failedFuture.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
    CHECK(!failedFuture.get().empty());
    failureReactor.dispatchSync([&] {
        failureSocket.connectToHost("127.0.0.1", firstPort, [&](const std::string &) {
            cancelledConnection.set_value();
        });
        failureSocket.abort();
    });
    CHECK(ready(cancelledFuture));
    failureCleanup.close();
    failureCleanup.close = {};

    NetReactor checkReactor;
    TcpServerCore checkFirst{checkReactor};
    TcpServerCore checkSecond{checkReactor};
    CHECK(checkFirst.listen(firstPort, false));
    CHECK(checkSecond.listen(secondPort, false));
    return 0;
}
