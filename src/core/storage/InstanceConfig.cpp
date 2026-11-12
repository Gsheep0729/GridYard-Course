/**
* @file    InstanceConfig.cpp
* @version 0.2.0
* @date    2026-11-12
* @author  GridYard Team
* @brief   实例资源路径与开发者开关持久化
*
* 各实例使用独立路径，保存失败不会覆盖当前界面状态。
*/

#include "InstanceConfig.h"

#include <cstdlib>
#include <fstream>
#include <string>
#include <system_error>

namespace {
// 读取有效的环境路径，缺失时使用调用方给出的默认路径
std::filesystem::path envPath(const char *name, const std::filesystem::path &fallback)
{
    const char *value = std::getenv(name);
    return value != nullptr && value[0] != '\0' ? std::filesystem::path{value} : fallback;
}
}

// 构造路径不创建接收目录或数据库
InstanceConfig::InstanceConfig(int instance)
{
    const auto home = envPath("HOME", std::filesystem::current_path());
    const auto config = envPath("XDG_CONFIG_HOME", home / ".config");
    const auto data = envPath("XDG_DATA_HOME", home / ".local/share");
    const auto state = envPath("XDG_STATE_HOME", home / ".local/state");
    const auto name = instance == 0 ? std::string{"default"} : "instance-" + std::to_string(instance);
    _configPath = config / "GridYard" / name / "settings.conf";
    _logPath = state / "GridYard" / name / "gridyard.log";
    _databasePath = data / "GridYard" / name / "history.sqlite";
    _receivePath = instance == 0 ? home / "GridYard/document" : home / "GridYard" / name / "document";
}

// 缺失或损坏的配置按关闭处理
bool InstanceConfig::developerEnabled() const
{
    std::ifstream in{_configPath};
    std::string value;
    return static_cast<bool>(std::getline(in, value)) && value == "developer=1";
}

// 写临时文件并原子替换，避免写入失败损坏原配置
bool InstanceConfig::saveDeveloperEnabled(bool enabled) const
{
    std::error_code ec;
    std::filesystem::create_directories(_configPath.parent_path(), ec);
    if (ec) return false;
    auto temporary = _configPath;
    temporary += ".tmp";
    {
        std::ofstream out{temporary, std::ios::trunc};
        out << (enabled ? "developer=1\n" : "developer=0\n");
        out.close();
        if (!out) {
            std::filesystem::remove(temporary, ec);
            return false;
        }
    }
    std::filesystem::rename(temporary, _configPath, ec);
    if (ec) {
        std::filesystem::remove(temporary, ec);
        return false;
    }
    return true;
}

// 返回配置路径
const std::filesystem::path &InstanceConfig::configPath() const { return _configPath; }
// 返回日志路径
const std::filesystem::path &InstanceConfig::logPath() const { return _logPath; }
// 返回接收目录路径
const std::filesystem::path &InstanceConfig::receivePath() const { return _receivePath; }
// 返回数据库路径
const std::filesystem::path &InstanceConfig::databasePath() const { return _databasePath; }
