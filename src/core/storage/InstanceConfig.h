/**
* @file    InstanceConfig.h
* @version 0.2.0
* @date    2026-11-12
* @author  GridYard Team
* @brief   实例路径及开发者开关存储
*
* 路径在进程启动时确定，接收目录与数据库仅推导而不创建。
*/

#pragma once

#include <filesystem>

class InstanceConfig {
public:
    // 根据实例号与环境确定资源路径
    explicit InstanceConfig(int instance);
    // 读取已保存的开发者入口开关
    bool developerEnabled() const;
    // 保存开关，失败时返回假
    bool saveDeveloperEnabled(bool enabled) const;
    // 返回配置文件路径
    const std::filesystem::path &configPath() const;
    // 返回日志文件路径
    const std::filesystem::path &logPath() const;
    // 返回接收目录路径
    const std::filesystem::path &receivePath() const;
    // 返回预定数据库路径
    const std::filesystem::path &databasePath() const;

private:
    std::filesystem::path _configPath;  // 配置文件
    std::filesystem::path _logPath;  // 日志文件
    std::filesystem::path _receivePath;  // 接收目录
    std::filesystem::path _databasePath;  // 后续历史数据库
};
