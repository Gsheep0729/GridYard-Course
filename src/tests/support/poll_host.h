/**
* @file    poll_host.h
* @version 1.2.0
* @date    2026-11-29
* @author  GridYard Team
* @brief   测试用阻塞文件任务执行器
*
* 在测试进程内为每次文件任务启动独立线程，保持「文件任务不挡状态
* 线程且互不排队」的判据；析构前须汇合全部线程。
*/

#pragma once

#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

class ThreadedTaskRunner {
public:
    // 空执行器起步，任务到达时再建线程
    ThreadedTaskRunner() = default;

    // 汇合所有已接收任务后退出
    ~ThreadedTaskRunner()
    {
        std::vector<std::thread> threads;
        {
            std::lock_guard lock{_mutex};
            _stopped = true;
            threads = std::move(_threads);
        }
        for (auto &thread : threads) {
            if (thread.joinable()) thread.join();
        }
    }

    ThreadedTaskRunner(const ThreadedTaskRunner &) = delete;
    ThreadedTaskRunner &operator=(const ThreadedTaskRunner &) = delete;

    // 为一次阻塞任务启动独立线程
    void operator()(std::function<void()> work)
    {
        std::lock_guard lock{_mutex};
        if (_stopped) return;
        ++_active;
        _threads.emplace_back([this, work = std::move(work)] {
            work();
            {
                std::lock_guard lock{_mutex};
                --_active;
            }
            _idle.notify_all();
        });
    }

    // 等待已接收任务全部结束并汇合线程，超时返回 false
    bool waitForIdle(std::chrono::milliseconds timeout)
    {
        {
            std::unique_lock lock{_mutex};
            if (!_idle.wait_for(lock, timeout, [this] { return _active == 0; })) return false;
        }
        std::vector<std::thread> threads;
        {
            std::lock_guard lock{_mutex};
            threads = std::move(_threads);
            _threads.clear();
        }
        for (auto &thread : threads) {
            if (thread.joinable()) thread.join();
        }
        return true;
    }

private:
    std::mutex _mutex;  // 保护线程列表与任务计数
    std::condition_variable _idle;  // 任务全部结束的通知
    std::vector<std::thread> _threads;  // 尚未汇合的任务线程
    int _active{0};  // 已接收未结束的任务数
    bool _stopped{false};  // 不再接收任务
};
