/**
* @file    TransferTimeout.h
* @version 0.3.2
* @date    2026-11-20
* @author  GridYard Team
* @brief   传输无进展时限的时间判定
*
* 时间由调用方提供，窗口和事件顺序由业务线程维护。
*/

#pragma once

#include <chrono>
#include <optional>

class TransferTimeout {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;
    enum class Activity { Inactive, Ignored, Updated, Expired };

    // 接受响应或开始取消等待时建立窗口
    static TimePoint begin(TimePoint now, std::chrono::milliseconds interval)
    {
        return now + interval;
    }

    // 窗口内的正向进展刷新时限，迟到事件不能复活任务
    static Activity advance(std::optional<TimePoint> &deadline, std::chrono::milliseconds interval, TimePoint at)
    {
        if (!deadline) return Activity::Inactive;
        if (at >= *deadline) return Activity::Expired;
        if (at <= *deadline - interval) return Activity::Ignored;
        deadline = at + interval;
        return Activity::Updated;
    }
};
