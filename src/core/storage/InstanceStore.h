/**
* @file    InstanceStore.h
* @version 1.1.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   按编号枚举与清理实例数据
*
* 只做文件系统操作，路径口径由 InstanceConfig 决定：0 号为 default，
* 1 至 9 为 instance-N。是否仍在运行由调用方用注册表判定。
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

class InstanceConfig;

// 一个编号的数据概览，供实例列表展示
struct InstanceSummary {
    int instance{0};  // 实例编号
    std::string name;  // 实例名
    std::uint16_t port{0};  // 按编号推算的端口，仅作展示
    std::size_t fileCount{0};  // 接收目录中的文件数
    std::int64_t lastUsedAt{0};  // 接收目录中最新的修改时间，Unix 秒
    bool hasData{false};  // 是否存在实例数据
};

class InstanceStore {
public:
    InstanceStore() = default;
    InstanceStore(const InstanceStore &) = delete;
    InstanceStore &operator=(const InstanceStore &) = delete;
    ~InstanceStore() = default;

    // 枚举存在数据的编号；0 号路径取传入配置，其余编号按环境重新推导
    std::vector<InstanceSummary> list(const InstanceConfig &rootConfig) const;
    // 区分无数据、实际删除和清理失败，避免部分失败也报成功
    enum class Cleanup { Empty, Removed, Failed };
    // 仅清理指定的历史、设置和日志文件
    Cleanup clearCache(int instance) const;
    // 只有确认独占的默认接收目录才出现在删除确认中
    std::filesystem::path removableDirectory(int instance) const;
    // 调用方持有已停止实例的编号锁，并传回弹窗确认过的路径
    Cleanup removeAll(int instance, const std::filesystem::path &confirmedDirectory) const;
};
