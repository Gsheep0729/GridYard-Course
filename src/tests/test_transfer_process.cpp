/**
* @file    test_transfer_process.cpp
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   隔离进程间单文件回环传输
*
* 父子进程各持有独立服务及目录，核对终态和文件内容。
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
#include <sys/wait.h>
#include <unistd.h>

// 在两个独立进程之间传输并验证文件
int main()
{
    char pattern[] = "/tmp/gridyard-process-test-XXXXXX";
    const char *created = ::mkdtemp(pattern);
    if (!created) return 1;
    const std::filesystem::path root{created};
    const auto target = root / "receive";
    std::filesystem::create_directory(target);
    const std::string content(1024 * 1024 + 17, 'p');
    {
        std::ofstream out{root / "source", std::ios::binary};
        out << content;
    }
    int channel[2];
    int acknowledgement[2];
    if (::pipe(channel) != 0 || ::pipe(acknowledgement) != 0) return 2;
    const pid_t child = ::fork();
    if (child < 0) return 3;
    if (child == 0) {
        ::close(channel[0]);
        ::close(acknowledgement[1]);
        std::mutex mutex;
        std::condition_variable changed;
        bool finished = false;
        bool saved = false;
        TransferService *service = nullptr;
        {
            TransferService receiver{0, target, [&](const auto &) {
                service->decide(true);
            }, [&](auto state, const auto &) {
                std::lock_guard lock{mutex};
                saved = state == TransferService::Result::Saved;
                finished = true;
                changed.notify_all();
            }};
            service = &receiver;
            PollHost host;
            host.add([&] { return receiver.poll(); });
            const auto port = receiver.port();
            if (!receiver.error().empty() || ::write(channel[1], &port, sizeof(port)) != sizeof(port)) ::_exit(4);
            std::unique_lock lock{mutex};
            if (!changed.wait_for(lock, std::chrono::seconds(20), [&] { return finished; })) ::_exit(5);
            if (!saved) ::_exit(6);
            lock.unlock();
            char ack = 0;
            if (::read(acknowledgement[0], &ack, 1) != 1 || ack != 1) ::_exit(12);
        }
        ::close(acknowledgement[0]);
        ::close(channel[1]);
        ::_exit(0);
    }
    ::close(channel[1]);
    ::close(acknowledgement[0]);
    std::uint16_t port = 0;
    int outcome = 0;
    if (::read(channel[0], &port, sizeof(port)) != sizeof(port)) outcome = 7;
    ::close(channel[0]);
    std::mutex mutex;
    std::condition_variable changed;
    bool finished = false;
    bool saved = false;
    {
        TransferService sender{0, root, {}, [&](auto state, const auto &) {
            std::lock_guard lock{mutex};
            saved = state == TransferService::Result::Saved;
            finished = true;
            changed.notify_all();
        }};
        PollHost host;
        host.add([&] { return sender.poll(); });
        if (outcome == 0 && (!sender.error().empty() || !sender.send("127.0.0.1", port, root / "source",
                              u"process", u"device", u"sender"))) outcome = 8;
        if (outcome == 0) {
            std::unique_lock lock{mutex};
            if (!changed.wait_for(lock, std::chrono::seconds(20), [&] { return finished && saved; })) outcome = 9;
        }
    }
    if (outcome == 0) {
        const char ack = 1;
        if (::write(acknowledgement[1], &ack, 1) != 1) outcome = 13;
    }
    ::close(acknowledgement[1]);
    int status = 0;
    if (::waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status) != 0) outcome = 10;
    std::ifstream input{target / "source", std::ios::binary};
    const std::string actual{std::istreambuf_iterator<char>{input}, {}};
    if (outcome == 0 && actual != content) outcome = 11;
    std::filesystem::remove_all(root);
    return outcome;
}
