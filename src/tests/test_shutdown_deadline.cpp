/**
* @file    test_shutdown_deadline.cpp
* @version 0.3.2
* @date    2026-11-20
* @author  GridYard Team
* @brief   存储停机排空兜底测试
*
* 使用隔离子进程阻塞存储任务，验证兜底退出及错误提示。
*/

#include "storage/ShutdownDeadline.h"
#include "storage/TransferHistory.h"

#include <chrono>
#include <filesystem>
#include <memory>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

// 在子进程阻塞存储回调，检查看门线程能够结束整个进程
int main()
{
    char root[] = "/tmp/gridyard-shutdown-XXXXXX";
    if (!::mkdtemp(root)) return 1;
    int output[2];
    int ready[2];
    if (::pipe(output) != 0 || ::pipe(ready) != 0) return 2;
    const auto child = ::fork();
    if (child < 0) return 3;
    if (child == 0) {
        ::close(output[0]);
        ::dup2(output[1], STDERR_FILENO);
        ::close(output[1]);
        auto history = std::make_unique<TransferHistory>(std::filesystem::path{root} / "history.sqlite", nullptr);
        history->query("blocked", [fd = ready[1]](const auto &, const auto &) {
            const char value = 'x';
            if (::write(fd, &value, 1) != 1) std::_Exit(4);
            for (;;) ::pause();
        });
        char value = 0;
        if (::read(ready[0], &value, 1) != 1 || value != 'x') std::_Exit(5);
        ShutdownDeadline deadline{std::chrono::milliseconds{100}};
        history.reset();
        std::_Exit(6);
    }
    ::close(output[1]);
    ::close(ready[0]);
    ::close(ready[1]);
    int status = 0;
    if (::waitpid(child, &status, 0) != child) return 8;
    char buffer[512];
    const auto count = ::read(output[0], buffer, sizeof(buffer));
    ::close(output[0]);
    std::filesystem::remove_all(root);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 || count <= 0) return 9;
    return std::string{buffer, static_cast<std::size_t>(count)}.find("传输历史排空超时") == std::string::npos ? 10 : 0;
}
