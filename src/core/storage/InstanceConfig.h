/**
* @file    InstanceConfig.h
* @version 0.2.0
* @date    2026-11-12
* @author  GridYard Team
* @brief   实例路径及开发者开关存储
*
* 各实例的接收路径与开发者开关保存在同一配置文件中。
*/

#pragma once

#include <filesystem>

class InstanceConfig {
public:
    // 根据实例号与环境确定资源路径
    explicit InstanceConfig(int instance);
    // 读取已保存的开发者入口开关，无配置或配置损坏时视为开启
    bool developerEnabled() const;
    // 保存开关，失败时返回假
    bool saveDeveloperEnabled(bool enabled) const;
    // 一次保存路径和开关，成功后更新当前路径
    bool saveSettings(bool enabled, const std::filesystem::path &receivePath);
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
