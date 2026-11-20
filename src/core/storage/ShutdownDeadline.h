/**
* @file    ShutdownDeadline.h
* @version 0.3.2
* @date    2026-11-20
* @author  GridYard Team
* @brief   存储排空的进程退出兜底
*
* 看门线程仅在正常排空未结束时触发进程终止。
*/

#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <fcntl.h>
#include <mutex>
#include <thread>
#include <unistd.h>

class ShutdownDeadline {
public:
    // 开始限时等待，超时后报告未排空并结束进程
    explicit ShutdownDeadline(std::chrono::milliseconds limit = std::chrono::seconds{3})
        : _watcher{[this, limit] {
            std::unique_lock lock{_mutex};
            if (_ready.wait_for(lock, limit, [this] { return _finished; })) return;
            constexpr char message[] = "传输历史排空超时，未完成记录可能缺失。\n";
            const auto flags = ::fcntl(STDERR_FILENO, F_GETFL);
            if (flags >= 0 && ::fcntl(STDERR_FILENO, F_SETFL, flags | O_NONBLOCK) == 0) {
                const auto ignored = ::write(STDERR_FILENO, message, sizeof(message) - 1);
                (void)ignored;
                ::fcntl(STDERR_FILENO, F_SETFL, flags);
            }
            std::_Exit(0);
        }}
    {
    }

    // 正常排空后结束并汇合看门线程
    ~ShutdownDeadline()
    {
        {
            std::lock_guard lock{_mutex};
            _finished = true;
        }
        _ready.notify_one();
        _watcher.join();
    }

    ShutdownDeadline(const ShutdownDeadline &) = delete;
    ShutdownDeadline &operator=(const ShutdownDeadline &) = delete;

private:
    std::mutex _mutex;  // 保护排空完成状态
    std::condition_variable _ready;  // 通知正常排空结束
    bool _finished{false};  // 排空是否已结束
    std::thread _watcher;  // 到期时结束进程
};
