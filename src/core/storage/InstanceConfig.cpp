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

// 进程锁与历史库共用数据根目录，不受设置中接收路径的影响
std::filesystem::path InstanceConfig::lockDirectory()
{
    const auto home = envPath("HOME", std::filesystem::current_path());
    return envPath("XDG_DATA_HOME", home / ".local/share") / "GridYard/instance-locks";
}

// 读取默认路径并应用已保存的有效接收路径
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
    _defaultReceivePath = instance == 0 ? home / "GridYard/document" : home / "GridYard" / name / "document";
    _receivePath = _defaultReceivePath;
    std::error_code error;
    const auto status = std::filesystem::symlink_status(_configPath, error);
    if (error == std::errc::no_such_file_or_directory) return;
    if (error || !std::filesystem::is_regular_file(status)) {
        _settingsReadable = false;
        return;
    }
    std::ifstream in{_configPath};
    bool received = false;
    bool hasSettings = false;
    std::string line;
    while (std::getline(in, line)) {
        hasSettings = true;
        if (line.starts_with("receive=")) {
            const std::filesystem::path path{line.substr(8)};
            if (received || !path.is_absolute() || line.find('\0') != std::string::npos) {
                _settingsReadable = false;
                continue;
            }
            received = true;
            _receivePath = path;
        } else if (line != "developer=1" && line != "developer=0") {
            _settingsReadable = false;
        }
    }
    if (!hasSettings || !in.eof() || in.bad()) _settingsReadable = false;
}

// 缺失、读不到或损坏的配置按开启处理，显式 developer=0 仍为关闭
bool InstanceConfig::developerEnabled() const
{
    if (!_settingsReadable) return true;
    std::ifstream in{_configPath};
    std::string value;
    while (std::getline(in, value)) {
        if (value == "developer=1") return true;
        if (value == "developer=0") return false;
    }
    return true;
}

// 写临时文件并原子替换，避免写入失败损坏原配置
bool InstanceConfig::saveDeveloperEnabled(bool enabled) const
{
    auto copy = *this;
    return copy.saveSettings(enabled, _receivePath);
}

// 按路径分量检查相等或嵌套，避免把相同前缀当成同一目录
bool InstanceConfig::overlap(const std::filesystem::path &left, const std::filesystem::path &right)
{
    auto a = left.begin();
    auto b = right.begin();
    while (a != left.end() && b != right.end()) {
        if (*a != *b) return false;
        ++a;
        ++b;
    }
    return true;
}

// 清掉共享路径的配置后仍保留保护标记，不把原共享目录重新当成独占目录
std::filesystem::path InstanceConfig::protectionPath() const
{
    return _databasePath.parent_path() / "preserve-document";
}

// 标记只存于程序数据区，不向用户指定的接收目录写文件
bool InstanceConfig::protectSharedDirectories() const
{
    if (_receivePath.native() == _defaultReceivePath.native()) return true;
    std::error_code error;
    const auto actual = std::filesystem::weakly_canonical(_receivePath, error);
    if (error) return false;
    for (int number = 0; number <= 9; ++number) {
        const InstanceConfig other{number};
        const auto candidate = std::filesystem::weakly_canonical(other.defaultReceivePath(), error);
        if (error) return false;
        if (!overlap(actual, candidate)) continue;
        const auto marker = other.protectionPath();
        const auto resolved = std::filesystem::weakly_canonical(marker, error);
        if (error || !marker.is_absolute() || resolved.native() != marker.native()) return false;
        std::filesystem::create_directories(marker, error);
        if (error) return false;
    }
    return true;
}

// 校验路径后一起保存，确保旧配置不会被单项设置覆盖
bool InstanceConfig::saveSettings(bool enabled, const std::filesystem::path &receivePath)
{
    const auto path = receivePath.string();
    if (!receivePath.is_absolute() || path.find_first_of("\r\n") != std::string::npos) return false;
    if (receivePath.native() != _receivePath.native() && !protectSharedDirectories()) return false;
    std::error_code ec;
    std::filesystem::create_directories(_configPath.parent_path(), ec);
    if (ec) return false;
    auto temporary = _configPath;
    temporary += ".tmp";
    {
        std::ofstream out{temporary, std::ios::trunc};
        out << (enabled ? "developer=1\n" : "developer=0\n") << "receive=" << path << '\n';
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
    _receivePath = receivePath;
    _settingsReadable = true;
    return true;
}

// 返回配置路径
const std::filesystem::path &InstanceConfig::configPath() const { return _configPath; }
// 返回日志路径
const std::filesystem::path &InstanceConfig::logPath() const { return _logPath; }
// 返回接收目录路径
const std::filesystem::path &InstanceConfig::receivePath() const { return _receivePath; }
// 缺省位置不随用户设置变化
const std::filesystem::path &InstanceConfig::defaultReceivePath() const { return _defaultReceivePath; }
// 配置有歧义时保留文件
bool InstanceConfig::settingsReadable() const { return _settingsReadable; }
// 返回数据库路径
const std::filesystem::path &InstanceConfig::databasePath() const { return _databasePath; }
