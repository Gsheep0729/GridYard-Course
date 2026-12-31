/**
* @file    test_transfer_poll_deadline.cpp
* @version 1.2.0
* @date    2026-12-01
* @author  GridYard Team
* @brief   轮询驱动与无进展时限接线测试
*
* 只调用 poll() 时无连接返回零且不改变状态；真实入站请求能产生处理量；
* checkDeadline 在边界前不终结、到点只终结一次。
*/

#include "SendSession.h"
#include "TransferService.h"
#include "codec/frame_codec_core.h"

#include <arpa/inet.h>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <iostream>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

// 失败时报告测试位置
#define CHECK(condition) do { if (!(condition)) { std::cerr << "检查失败：" << __LINE__ << '\n'; return 1; } } while (false)

// 在时限内反复轮询，直到条件成立
static bool pumpUntil(TransferService &service, const std::function<bool()> &done,
                      std::chrono::milliseconds limit, std::size_t *worked = nullptr)
{
    const auto start = std::chrono::steady_clock::now();
    while (!done()) {
        const auto count = service.poll();
        if (worked && count != 0) *worked += count;
        if (std::chrono::steady_clock::now() - start > limit) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    return true;
}

// 只调 poll 检查零处理、入站处理量与时限边界
int main()
{
    using namespace std::chrono_literals;
    char root[] = "/tmp/gridyard-poll-deadline-XXXXXX";
    if (!::mkdtemp(root)) return 1;
    const std::filesystem::path base{root};
    const auto directory = base / "receive";
    std::filesystem::create_directory(directory);
    std::ofstream{base / "source"} << "abc";
    int offered = 0;
    int terminals = 0;
    std::uint64_t generation = 0;
    TransferService::Result terminal = TransferService::Result::Failed;
    {
        TransferService service{0, directory, [&](const auto &offer) {
                                    ++offered;
                                    generation = offer.generation;
                                },
                                [&](auto state, const auto &) {
                                    terminal = state;
                                    ++terminals;
                                }, {}, 200ms};
        CHECK(service.error().empty());
        CHECK(service.pauseAdmission());
        CHECK(!service.send("127.0.0.1", service.port(), base / "source", u"paused", u"device", u"sender"));
        service.resumeAdmission();
        CHECK(service.port() != 0);
        // 无连接时轮询不产生处理量，也不改变会话状态
        for (int index = 0; index < 5; ++index) {
            CHECK(service.poll() == 0);
        }
        CHECK(offered == 0);
        CHECK(terminals == 0);
        const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
        CHECK(fd >= 0);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(service.port());
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        CHECK(::connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0);
        SendSession session{base / "source", u"poll", u"device", u"sender"};
        const auto &request = session.request();
        const auto frame = gy::core::FrameCodecCore::build(0x0101,
            reinterpret_cast<const std::uint8_t *>(request.data()), request.size());
        CHECK(::send(fd, frame.data(), frame.size(), MSG_NOSIGNAL) == static_cast<ssize_t>(frame.size()));
        std::size_t worked = 0;
        CHECK(pumpUntil(service, [&] { return offered != 0; }, 5s, &worked));
        CHECK(worked != 0);
        CHECK(!service.pauseAdmission());
        CHECK(generation != 0 && !service.decide(false, generation + 1));
        CHECK(service.decide(true, generation));
        // 接受决定经投递任务落地，轮询一次让时限窗口建立
        for (int index = 0; index < 5 && terminals == 0; ++index) service.poll();
        // 边界前不终结；到点后只终结一次
        service.checkDeadline(std::chrono::steady_clock::now());
        CHECK(terminals == 0);
        // 临界前到达的半个帧头已构成进展，本轮不能按旧时限判超时
        const auto previous = std::chrono::steady_clock::now();
        std::this_thread::sleep_for(40ms);
        const unsigned char firstByte = 0;
        CHECK(::send(fd, &firstByte, 1, MSG_NOSIGNAL) == 1);
        CHECK(service.poll() != 0);
        service.checkDeadline(previous + 202ms);
        CHECK(terminals == 0);
        std::this_thread::sleep_for(250ms);
        service.checkDeadline(std::chrono::steady_clock::now());
        CHECK(terminals == 1);
        CHECK(terminal == TransferService::Result::TimedOut);
        service.checkDeadline(std::chrono::steady_clock::now());
        CHECK(terminals == 1);
        ::close(fd);
        // 关闭前已排队或关闭后才进来的调用都不能卡在 future 上
        std::promise<void> entering;
        auto started = entering.get_future();
        auto waiting = std::async(std::launch::async, [&] {
            entering.set_value();
            return service.decide(false);
        });
        started.wait();
        service.shutdownSession();
        CHECK(waiting.wait_for(1s) == std::future_status::ready && !waiting.get());
        auto stopped = std::async(std::launch::async, [&] { return service.decide(false); });
        CHECK(stopped.wait_for(1s) == std::future_status::ready && !stopped.get());
    }
    std::filesystem::remove_all(base);
    return 0;
}
