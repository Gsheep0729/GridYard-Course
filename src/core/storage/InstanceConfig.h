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
    // 启动和清理须争用同一把实例锁
    static std::filesystem::path lockDirectory();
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
    // 由编号确定的原始接收路径，清理时不信任覆盖设置
    const std::filesystem::path &defaultReceivePath() const;
    // 读取设置失败或内容损坏时禁止推断目录归属
    bool settingsReadable() const;
    // 按路径分量判断两个已解析的目录是否相等或嵌套
    static bool overlap(const std::filesystem::path &left, const std::filesystem::path &right);
    // 曾被共享的默认目录在程序数据区留有保护标记
    std::filesystem::path protectionPath() const;
    // 覆盖或移除旧设置前保留共享关系
    bool protectSharedDirectories() const;
    // 返回预定数据库路径
    const std::filesystem::path &databasePath() const;

private:
    std::filesystem::path _configPath;  // 配置文件
    std::filesystem::path _logPath;  // 日志文件
    std::filesystem::path _receivePath;  // 接收目录
    std::filesystem::path _defaultReceivePath;  // 保留编号对应的缺省位置
    std::filesystem::path _databasePath;  // 历史数据库
    bool _settingsReadable{true};  // 未创建配置与无法读取已有配置分别处理
};
