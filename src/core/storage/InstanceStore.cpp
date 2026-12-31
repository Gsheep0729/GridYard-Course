/**
* @file    InstanceStore.cpp
* @version 1.1.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   按编号枚举与清理实例数据实现
*
* 缓存仅按文件名删除。已确认独占的默认接收目录可随实例移除。
* 两级都只用标准库，不认进程号，代管者核对注册表后再清理。
*/

#include "InstanceStore.h"

#include <array>
#include <chrono>
#include <filesystem>
#include <system_error>
#include <utility>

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
    for (const std::filesystem::directory_iterator end; iterator != end && !error; iterator.increment(error)) {
        const auto &item = *iterator;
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

// 只允许直接路径，避免经符号链接删除别处的文件
bool directPath(const std::filesystem::path &path)
{
    std::error_code error;
    const auto resolved = std::filesystem::weakly_canonical(path, error);
    return !error && path.is_absolute() && resolved.native() == path.native();
}

// 默认目录只容纳扁平的普通文件，有子目录、链接或读取错误时整目录保留
bool inspectForRemoval(const std::filesystem::path &directory, std::vector<std::filesystem::path> &files)
{
    std::error_code error;
    std::filesystem::directory_iterator iterator{directory, error};
    const std::filesystem::directory_iterator end;
    while (!error && iterator != end) {
        const auto status = iterator->symlink_status(error);
        if (error || !std::filesystem::is_regular_file(status)) return false;
        if (iterator->hard_link_count(error) != 1 || error) return false;
        files.push_back(iterator->path());
        iterator.increment(error);
    }
    return !error;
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

// 先验证整组文件的类型和父路径，出错时不继续移除设置
InstanceStore::Cleanup InstanceStore::clearCache(int instance) const
{
    if (!validInstance(instance)) return Cleanup::Failed;
    const InstanceConfig config{instance};
    if (!config.settingsReadable()) return Cleanup::Failed;
    const auto &database = config.databasePath();
    const std::array<std::filesystem::path, 6> files{
        database, database.string() + "-wal", database.string() + "-shm", database.string() + "-journal",
        config.logPath(), config.configPath()};
    std::error_code error;
    std::vector<std::filesystem::path> present;
    for (const auto &path : files) {
        const auto status = std::filesystem::symlink_status(path, error);
        if (error == std::errc::no_such_file_or_directory) continue;
        if (error || !std::filesystem::is_regular_file(status) || !directPath(path)) return Cleanup::Failed;
        present.push_back(path);
    }
    if (present.empty()) return Cleanup::Empty;
    if (!config.protectSharedDirectories()) return Cleanup::Failed;
    for (const auto &file : present) {
        if (!std::filesystem::remove(file, error) || error) return Cleanup::Failed;
    }
    return Cleanup::Removed;
}

// 逐个核实其他编号的配置，任何路径不确定都不能据此删除接收文件
std::filesystem::path InstanceStore::removableDirectory(int instance) const
{
    if (!validInstance(instance)) return {};
    const InstanceConfig config{instance};
    const auto &directory = config.defaultReceivePath();
    if (!config.settingsReadable() || config.receivePath().native() != directory.native() || !directPath(directory)) {
        return {};
    }
    std::error_code error;
    const auto marker = std::filesystem::symlink_status(config.protectionPath(), error);
    if (error != std::errc::no_such_file_or_directory || std::filesystem::exists(marker)) return {};
    for (int number = 0; number <= 9; ++number) {
        if (number == instance) continue;
        const InstanceConfig other{number};
        if (!other.settingsReadable()) return {};
        const auto actual = std::filesystem::weakly_canonical(other.receivePath(), error);
        if (error || InstanceConfig::overlap(directory, actual)) return {};
    }
    std::vector<std::filesystem::path> files;
    return inspectForRemoval(directory, files) ? directory : std::filesystem::path{};
}

// 操作前再核对一次路径。确认时未列出接收目录，后来即使可删也不扩大范围
InstanceStore::Cleanup InstanceStore::removeAll(int instance, const std::filesystem::path &confirmedDirectory) const
{
    if (!validInstance(instance)) return Cleanup::Failed;
    std::vector<std::filesystem::path> files;
    if (!confirmedDirectory.empty() && (confirmedDirectory.native() != removableDirectory(instance).native()
        || !inspectForRemoval(confirmedDirectory, files))) return Cleanup::Failed;
    const auto cache = clearCache(instance);
    if (cache == Cleanup::Failed || confirmedDirectory.empty()) return cache;
    std::error_code error;
    for (const auto &file : files) {
        if (!std::filesystem::remove(file, error) || error) return Cleanup::Failed;
    }
    if (!std::filesystem::remove(confirmedDirectory, error) || error) return Cleanup::Failed;
    return Cleanup::Removed;
}
