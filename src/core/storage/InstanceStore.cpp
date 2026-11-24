/**
* @file    InstanceStore.cpp
* @version 1.1.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   按编号枚举与清理实例数据实现
*
* 删除动作分成两级：清缓存保留接收目录里的文件，删实例连接收目录一起移除。
* 两级都只用标准库，不认进程号，运行中判定由控制器用注册表完成。
*/

#include "InstanceStore.h"

#include <chrono>
#include <filesystem>
#include <system_error>

#include "InstanceConfig.h"
#include "ReceiveDirectory.h"

namespace {

// 编号与界面一致，只覆盖 0 与 1 至 9
bool validInstance(int instance)
{
    return instance >= 0 && instance <= 9;
}

// 编号对应的实例名，与配置目录同名
std::string instanceName(int instance)
{
    return instance == 0 ? std::string{"default"} : "instance-" + std::to_string(instance);
}

// 文件系统时钟没有稳定的纪元，按当前时刻换算到 Unix 秒
std::int64_t toUnixSeconds(std::filesystem::file_time_type time)
{
    const auto system = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
        time - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now());
    return std::chrono::duration_cast<std::chrono::seconds>(system.time_since_epoch()).count();
}

// 统计接收目录顶层的普通文件数与最新修改时间，半成品不计入
void inspectReceiveDirectory(const std::filesystem::path &directory, std::size_t &fileCount,
                             std::int64_t &lastUsedAt)
{
    std::error_code error;
    std::filesystem::directory_iterator iterator{directory, error};
    if (error) return;
    for (const auto &item : iterator) {
        std::error_code entryError;
        if (!item.is_regular_file(entryError) || entryError) continue;
        const auto name = item.path().filename().string();
        if (name.starts_with(".gridyard-")) continue;
        ++fileCount;
        std::error_code timeError;
        const auto time = item.last_write_time(timeError);
        if (timeError) continue;
        const auto seconds = toUnixSeconds(time);
        if (seconds > lastUsedAt) lastUsedAt = seconds;
    }
}

}

// 逐号枚举，存在接收目录、数据库、配置或日志的编号才算有数据
std::vector<InstanceSummary> InstanceStore::list(const InstanceConfig &rootConfig) const
{
    std::vector<InstanceSummary> summaries;
    for (int number = 0; number <= 9; ++number) {
        const InstanceConfig config = number == 0 ? rootConfig : InstanceConfig{number};
        const ReceiveDirectory directory{config.receivePath()};
        const bool receiveExists = directory.inspect() == DirectoryEntryState::Directory;
        std::error_code error;
        const bool databaseExists = std::filesystem::is_regular_file(config.databasePath(), error);
        error.clear();
        const bool configExists = std::filesystem::is_regular_file(config.configPath(), error);
        error.clear();
        const bool logExists = std::filesystem::is_regular_file(config.logPath(), error);
        if (!receiveExists && !databaseExists && !configExists && !logExists) continue;
        InstanceSummary summary;
        summary.instance = number;
        summary.name = instanceName(number);
        summary.port = static_cast<std::uint16_t>(35100 + number * 10);
        summary.hasData = true;
        if (receiveExists) inspectReceiveDirectory(config.receivePath(), summary.fileCount, summary.lastUsedAt);
        summaries.push_back(std::move(summary));
    }
    return summaries;
}

// 数据库连同日志与配置一起删除，接收目录里的文件保持原样
bool InstanceStore::clearCache(int instance) const
{
    if (!validInstance(instance)) return false;
    const InstanceConfig config{instance};
    std::error_code error;
    bool removed = false;
    const auto database = config.databasePath();
    removed = std::filesystem::remove(database, error) || removed;
    error.clear();
    removed = std::filesystem::remove(database.string() + "-wal", error) || removed;
    error.clear();
    removed = std::filesystem::remove(database.string() + "-shm", error) || removed;
    error.clear();
    removed = std::filesystem::remove(config.logPath(), error) || removed;
    error.clear();
    // 配置目录整棵删除，编号名唯一的目录不会波及其他实例
    removed = std::filesystem::remove_all(config.configPath().parent_path(), error) > 0 || removed;
    return removed;
}

// 在清缓存之外再移除接收目录整棵树
bool InstanceStore::removeAll(int instance) const
{
    if (!validInstance(instance)) return false;
    const InstanceConfig config{instance};
    bool removed = clearCache(instance);
    std::error_code error;
    removed = std::filesystem::remove_all(config.receivePath(), error) > 0 || removed;
    return removed;
}
