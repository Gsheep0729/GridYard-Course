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
    // 删除数据库、日志与配置目录，接收目录内容一律不动
    bool clearCache(int instance) const;
    // 删除全部实例数据，含接收目录；调用方须先确认实例已停止
    bool removeAll(int instance) const;
};
