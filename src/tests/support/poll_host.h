/**
* @file    poll_host.h
* @version 1.2.0
* @date    2026-11-29
* @author  GridYard Team
* @brief   测试用事件泵宿主与阻塞文件任务执行器
*
* PollHost 在一个线程内循环调用注入的泵函数，替代生产环境的 QTimer；
* ThreadedTaskRunner 为每次文件任务启动独立线程，保持「文件任务不挡
* 状态线程且互不排队」的判据；析构前须汇合全部线程。
*/

#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

// 在测试线程内反复驱动注入的泵，析构时停止并汇合
class PollHost {
public:
    // 空宿主，首次 add 时再建线程
    PollHost() = default;

    // 停止并汇合泵线程
    ~PollHost() { stop(); }

    // 追加一个泵函数并确保线程已启动
    void add(std::function<std::size_t()> pump)
    {
        std::lock_guard lock{_mutex};
        if (_stopped) return;
        _pumps.push_back(std::move(pump));
        if (!_thread.joinable()) _thread = std::thread{[this] { loop(); }};
    }

    // 停止泵线程并等待退出
    void stop()
    {
        _stopped = true;
        if (_thread.joinable()) _thread.join();
    }

private:
    // 循环调用全部泵，空闲时让出 1 ms
    void loop()
    {
        while (!_stopped.load()) {
            std::vector<std::function<std::size_t()>> pumps;
            {
                std::lock_guard lock{_mutex};
                pumps = _pumps;
            }
            bool worked = false;
            for (auto &pump : pumps) {
                if (pump && pump() != 0) worked = true;
            }
            if (!worked) std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
    }

    std::mutex _mutex;  // 保护泵列表
    std::vector<std::function<std::size_t()>> _pumps;  // 注入的泵函数
    std::thread _thread;  // 泵线程
    std::atomic_bool _stopped{false};  // 停止标志
};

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
