/**
* @file    StorageBroker.cpp
* @version 1.2.0
* @date    2026-12-02
* @author  GridYard Team
* @brief   数据层代管者的实现
*
* 文件清理、配置保存与注册表读写在本对象内完成；数据库连接的关闭与重开
* 经注入的出口转交存储 Worker，保证连接只在 Worker 线程内创建和销毁。
*/

#include "StorageBroker.h"

#include <fstream>
#include <system_error>
#include <utility>

// 装配配置、注册表与实例目录，并准备接收与日志目录
StorageBroker::StorageBroker(int instance)
    : _instance{instance}
    , _config{instance}
    , _registry{}
    , _store{}
{
    ensureDirectories();
}

// 设置历史查询与清库钩子，供存储 Worker 接管连接生命周期
void StorageBroker::setHistorySink(HistoryQuerySink query, HistoryCloseHook close, HistoryReopenHook reopen)
{
    _historyQuery = std::move(query);
    _historyClose = std::move(close);
    _historyReopen = std::move(reopen);
}

// 返回配置文件路径
const std::filesystem::path &StorageBroker::configPath() const { return _config.configPath(); }
// 返回日志文件路径
const std::filesystem::path &StorageBroker::logPath() const { return _config.logPath(); }
// 返回接收目录路径
const std::filesystem::path &StorageBroker::receivePath() const { return _config.receivePath(); }
// 返回历史数据库路径
const std::filesystem::path &StorageBroker::databasePath() const { return _config.databasePath(); }
// 缺失或损坏按开启处理，沿用配置对象的口径
bool StorageBroker::developerEnabled() const { return _config.developerEnabled(); }

// 先校验绝对路径与换行，再准备目录并落盘；错误分层供界面给出准确提示
StorageBroker::SettingsResult StorageBroker::saveSettings(bool enabled, const std::string &path)
{
    const std::filesystem::path requested{path};
    if (!requested.is_absolute() || path.find_first_of("\r\n") != std::string::npos) {
        return SettingsResult::InvalidPath;
    }
    std::error_code error;
    std::filesystem::create_directories(requested, error);
    if (error || !std::filesystem::is_directory(requested, error) || error) {
        return SettingsResult::DirectoryError;
    }
    if (!_config.saveSettings(enabled, requested)) return SettingsResult::SaveFailed;
    return SettingsResult::Ok;
}

// 追加一行实例日志，与配置写入共用同一路径口径
void StorageBroker::appendLog(const std::string &line) const
{
    std::error_code error;
    std::filesystem::create_directories(_config.logPath().parent_path(), error);
    std::ofstream out{_config.logPath(), std::ios::app};
    out << line << '\n';
}

// 注册表运行目录是否可用
bool StorageBroker::registryAvailable() const { return _registry.available(); }
// 读取全部注册表条目
std::vector<RegistryEntry> StorageBroker::registryEntries() const { return _registry.readAll(); }
// 判断条目对应进程是否仍在运行
bool StorageBroker::registryIsAlive(const RegistryEntry &entry) const { return _registry.isAlive(entry); }
// 判断给定进程身份是否仍有效
bool StorageBroker::registryIsProcessAlive(long pid, unsigned long long procStart, const std::string &bootId) const
{
    return _registry.isProcessAlive(pid, procStart, bootId);
}
// 删除过期条目并返回条数
std::size_t StorageBroker::pruneRegistry() { return _registry.pruneExpired(); }
// 删除指定编号的注册表条目
bool StorageBroker::removeRegistryEntry(int instance) { return _registry.removeEntry(instance); }
// 读取打开窗口请求
std::vector<OpenRequest> StorageBroker::openRequests() const { return _registry.readOpenRequests(); }
// 删除指定打开请求
bool StorageBroker::removeOpenRequest(const OpenRequest &request) { return _registry.removeOpenRequest(request); }
// 当前进程号，转交给注册表的静态实现
long StorageBroker::currentPid() { return InstanceRegistry::currentPid(); }

// 枚举存在数据的实例编号，0 号路径取当前配置
std::vector<InstanceSummary> StorageBroker::listInstances() const { return _store.list(InstanceConfig{0}); }
// 删除实例全部数据，调用方须先确认实例已停止
bool StorageBroker::removeInstanceData(int instance) const { return _store.removeAll(instance); }

// 清空本实例缓存：先关库再删文件，最后重建配置并重开，接收目录一律不动
void StorageBroker::clearCache(bool includeStopped)
{
    // 连接还在时删库会让后续写入落到已删除的文件上，必须先同步关库
    if (_historyClose) _historyClose();
    const auto database = _config.databasePath();
    const auto logPath = _config.logPath();
    std::error_code error;
    std::filesystem::remove(database, error);
    error.clear();
    std::filesystem::remove(database.string() + "-wal", error);
    error.clear();
    std::filesystem::remove(database.string() + "-shm", error);
    error.clear();
    std::filesystem::remove(logPath, error);
    error.clear();
    std::filesystem::remove_all(_config.configPath().parent_path(), error);
    error.clear();
    if (includeStopped) {
        for (const auto &summary : _store.list(InstanceConfig{0})) {
            if (summary.instance == _instance) continue;
            bool alive = false;
            if (_registry.available()) {
                for (const auto &entry : _registry.readAll()) {
                    if (entry.instance == summary.instance && _registry.isAlive(entry)) alive = true;
                }
            }
            // 运行中的子实例由它自己管理，跳过
            if (alive) continue;
            _store.clearCache(summary.instance);
        }
    }
    // 目录被删后内存里的路径不再可靠，按实例号重建配置再补建目录
    _config = InstanceConfig{_instance};
    ensureDirectories();
    if (_historyReopen) _historyReopen();
}

// 历史查询转发到同一个存储 Worker，结果仍由 Worker 的既有信号回界面
void StorageBroker::queryHistory(const std::string &session) const
{
    if (_historyQuery) _historyQuery(session);
}

// 补建接收目录与日志父目录，构造与清库后共用
void StorageBroker::ensureDirectories() const
{
    std::error_code error;
    std::filesystem::create_directories(_config.receivePath(), error);
    error.clear();
    std::filesystem::create_directories(_config.logPath().parent_path(), error);
}
