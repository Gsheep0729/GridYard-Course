/**
* @file    test_transfer_timeout_policy.cpp
* @version 0.3.2
* @date    2026-11-20
* @author  GridYard Team
* @brief   无进展时限的可控时间边界测试
*
* 构造稳态时钟时间点，不依赖实际等待。
*/

#include "TransferTimeout.h"

#include <chrono>
#include <optional>

// 检查起窗、旧进展、刷新、截止边界和关闭窗口
int main()
{
    using namespace std::chrono_literals;
    using Policy = TransferTimeout;
    const Policy::TimePoint zero{};
    std::optional<Policy::TimePoint> deadline;
    if (Policy::advance(deadline, 30s, zero) != Policy::Activity::Inactive) return 1;
    deadline = Policy::begin(zero, 30s);
    if (*deadline != zero + 30s) return 2;
    if (Policy::advance(deadline, 30s, zero) != Policy::Activity::Ignored) return 3;
    if (Policy::advance(deadline, 30s, zero + 29s) != Policy::Activity::Updated) return 4;
    if (*deadline != zero + 59s) return 5;
    if (Policy::advance(deadline, 30s, zero + 10s) != Policy::Activity::Ignored) return 6;
    if (Policy::advance(deadline, 30s, zero + 59s) != Policy::Activity::Expired) return 7;
    if (*deadline != zero + 59s) return 8;
    if (Policy::advance(deadline, 30s, zero + 60s) != Policy::Activity::Expired) return 9;
    deadline.reset();
    if (Policy::advance(deadline, 30s, zero + 60s) != Policy::Activity::Inactive) return 10;
    return 0;
}
