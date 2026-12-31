/**
* @file    test_reactor_poll.cpp
* @version 1.2.0
* @date    2026-11-30
* @author  GridYard Team
* @brief   非阻塞轮询驱动的事件泵契约测试
*
* 只由调用线程反复 pollOnce 驱动引擎，检查归属线程登记、接入与收发、
* 外部同步投递、停泵后的直接执行以及 restart 后的恢复；run 形态确认
* requestStop 能在时限内让阻塞循环返回。所有等待都带时限，失败时不挂死。
*/

#include "core/net_reactor.h"
#include "core/tcp_server_core.h"
#include "core/tcp_socket_core.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

// 失败时报告测试位置
#define CHECK(condition) do { if (!(condition)) { std::cerr << "检查失败：" << __LINE__ << '\n'; return 1; } } while (false)

// 在指定时限内反复轮询，直到条件成立
static bool pumpUntil(gy::net::NetReactor &reactor, const std::function<bool()> &done,
                      std::chrono::milliseconds limit)
{
    const auto start = std::chrono::steady_clock::now();
    while (!done()) {
        reactor.pollOnce();
        if (std::chrono::steady_clock::now() - start > limit) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    return true;
}

// 在时限内等待标志成立，超时时报错并直接退出，避免挂起线程析构未完成
static void waitFlagOrExit(const std::atomic_bool &flag, std::chrono::milliseconds limit,
                           const char *message)
{
    const auto start = std::chrono::steady_clock::now();
    while (!flag.load()) {
        if (std::chrono::steady_clock::now() - start > limit) {
            std::cerr << message << '\n';
            std::_Exit(1);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
}

int main()
{
    using namespace gy::net;
    const auto mainThread = std::this_thread::get_id();
    NetReactor reactor;
    std::atomic_bool callbacksOnOwner{true};
    std::atomic_bool connected{false};
    std::atomic_bool done{false};
    std::string connectError;
    std::string received;
    std::string reply;
    TcpServerCore server{reactor};
    std::unique_ptr<TcpSocketCore> incoming;

    server.setConnectionCallback([&](int fd, const std::string &) {
        callbacksOnOwner = callbacksOnOwner.load() && std::this_thread::get_id() == mainThread;
        incoming = std::make_unique<TcpSocketCore>(reactor);
        incoming->setReadCallback([&] {
            callbacksOnOwner = callbacksOnOwner.load() && std::this_thread::get_id() == mainThread;
            const auto bytes = incoming->readAll();
            received.append(bytes.begin(), bytes.end());
            if (received == "ping") {
                incoming->write(std::vector<std::uint8_t>{'p', 'o', 'n', 'g'});
            }
        });
        incoming->adopt(fd);
    });
    CHECK(server.listen(0, false));

    TcpSocketCore outgoing{reactor};
    outgoing.setReadCallback([&] {
        callbacksOnOwner = callbacksOnOwner.load() && std::this_thread::get_id() == mainThread;
        const auto bytes = outgoing.readAll();
        reply.append(bytes.begin(), bytes.end());
        if (reply == "pong") {
            done.store(true);
        }
    });

    // 引擎尚未启动时接入事件直接挂接，轮询一次无就绪事件应返回 0
    CHECK(reactor.pollOnce() == 0);

    // 归属线程发起连接并写入，收发全过程只靠 pollOnce 推进
    const auto begin = std::chrono::steady_clock::now();
    outgoing.connectToHost("127.0.0.1", server.serverPort(), [&](const std::string &error) {
        callbacksOnOwner = callbacksOnOwner.load() && std::this_thread::get_id() == mainThread;
        connectError = error;
        connected.store(true);
        if (error.empty()) {
            outgoing.write(std::vector<std::uint8_t>{'p', 'i', 'n', 'g'});
        }
    });
    CHECK(pumpUntil(reactor, [&] { return done.load(); }, std::chrono::milliseconds{200}));
    const auto elapsed = std::chrono::steady_clock::now() - begin;
    CHECK(connected.load());
    CHECK(connectError.empty());
    CHECK(received == "ping");
    CHECK(reply == "pong");
    CHECK(callbacksOnOwner.load());
    CHECK(elapsed <= std::chrono::milliseconds{200});

    // 静默后连续轮询应返回 0，证明非阻塞形态不会空转派发
    for (int i = 0; i < 100 && reactor.pollOnce() != 0; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    CHECK(reactor.pollOnce() == 0);

    // 外部线程的同步投递恰好执行一次，且落在轮询线程上
    std::atomic_int dispatched{0};
    std::atomic_bool dispatchPosted{false};
    std::atomic_bool dispatchOnOwner{false};
    std::thread dispatcher{[&] {
        reactor.dispatchSync([&] {
            dispatched.fetch_add(1);
            dispatchOnOwner.store(std::this_thread::get_id() == mainThread);
        });
        dispatchPosted.store(true);
    }};
    if (!pumpUntil(reactor, [&] { return dispatchPosted.load(); }, std::chrono::milliseconds{5000})) {
        std::cerr << "检查失败：外部同步投递未完成" << '\n';
        std::_Exit(1);
    }
    dispatcher.join();
    CHECK(dispatched.load() == 1);
    CHECK(dispatchOnOwner.load());

    // 停泵：注销归属后同步投递退化为调用线程直接执行
    reactor.requestStop();
    CHECK(!reactor.isRunning());
    CHECK(!reactor.onReactorThread());
    std::atomic_int directExecutions{0};
    std::atomic_bool directOnCaller{false};
    std::thread direct{[&] {
        const auto caller = std::this_thread::get_id();
        reactor.dispatchSync([&, caller] {
            directExecutions.fetch_add(1);
            directOnCaller.store(std::this_thread::get_id() == caller);
        });
    }};
    direct.join();
    CHECK(directExecutions.load() == 1);
    CHECK(directOnCaller.load());

    // 重新启用后归属线程恢复，外部投递重新经轮询执行
    reactor.restart();
    CHECK(reactor.isRunning());
    CHECK(reactor.onReactorThread());
    std::atomic_bool resumedPosted{false};
    std::atomic_bool resumedOnOwner{false};
    std::thread resumed{[&] {
        reactor.dispatchSync([&] {
            resumedOnOwner.store(std::this_thread::get_id() == mainThread);
        });
        resumedPosted.store(true);
    }};
    if (!pumpUntil(reactor, [&] { return resumedPosted.load(); }, std::chrono::milliseconds{5000})) {
        std::cerr << "检查失败：重启后外部同步投递未完成" << '\n';
        std::_Exit(1);
    }
    resumed.join();
    CHECK(resumedOnOwner.load());

    // 关停连接并排空关闭完成，避免析构时仍有在途派发
    incoming->abort();
    outgoing.abort();
    for (int i = 0; i < 100 && reactor.pollOnce() != 0; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }

    // 阻塞形态：独立线程运行 run，requestStop 后应在时限内返回
    reactor.requestStop();
    std::atomic_bool runReturned{false};
    std::thread runner{[&] {
        reactor.run();
        runReturned.store(true);
    }};
    const auto runnerId = runner.get_id();
    const auto runStart = std::chrono::steady_clock::now();
    while (!reactor.isRunning()) {
        if (std::chrono::steady_clock::now() - runStart > std::chrono::milliseconds{1000}) {
            std::cerr << "检查失败：run 未进入运行状态" << '\n';
            std::_Exit(1);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    // 经一次同步投递确认 run 已进入引擎循环并登记归属线程
    std::atomic_bool runPumping{false};
    reactor.dispatchSync([&] { runPumping.store(std::this_thread::get_id() == runnerId); });
    CHECK(runPumping.load());
    reactor.requestStop();
    waitFlagOrExit(runReturned, std::chrono::milliseconds{5000}, "检查失败：run 未在时限内返回");
    runner.join();
    CHECK(!reactor.isRunning());
    CHECK(!reactor.onReactorThread());
    return 0;
}
