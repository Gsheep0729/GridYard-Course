/**
* @file    StorageBroker.h
* @version 1.2.0
* @date    2026-12-02
* @author  GridYard Team
* @brief   数据层代管者，集中实例配置、注册表与缓存清理
*
* 控制器只通过本对象访问数据层：路径与开关、本机实例注册表、实例目录枚举
* 与清理都收在这里；数据库连接和历史读写仍由客户端的存储 Worker 持有，
* 历史查询与清库前后的关库、重开经同一个 Worker 的出口转发，控制器不再
* 直接拼装文件系统调用。
*/

#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "InstanceConfig.h"
#include "InstanceRegistry.h"
#include "InstanceStore.h"

class StorageBroker {
public:
    // 配置保存结果，供控制器映射为界面提示
    enum class SettingsResult { Ok, InvalidPath, DirectoryError, SaveFailed };
    // 历史查询出口，指向持有数据库连接的存储 Worker
    using HistoryQuerySink = std::function<void(const std::string &)>;
    // 清库前同步关库、删除后重开的出口
    using HistoryCloseHook = std::function<void()>;
    using HistoryReopenHook = std::function<void()>;

    // 按实例号装配配置、注册表与实例目录，并准备接收与日志目录
    explicit StorageBroker(int instance);
    StorageBroker(const StorageBroker &) = delete;
    StorageBroker &operator=(const StorageBroker &) = delete;
    ~StorageBroker() = default;

    // 设置历史查询与清库钩子，均指向同一个存储 Worker
    void setHistorySink(HistoryQuerySink query, HistoryCloseHook close, HistoryReopenHook reopen);

    // 配置文件路径
    const std::filesystem::path &configPath() const;
    // 日志文件路径
    const std::filesystem::path &logPath() const;
    // 接收目录路径
    const std::filesystem::path &receivePath() const;
    // 历史数据库路径
    const std::filesystem::path &databasePath() const;
    // 已保存的开发者入口开关
    bool developerEnabled() const;

    // 校验路径后一起保存开关与接收路径，并更新当前路径
    SettingsResult saveSettings(bool enabled, const std::string &path);
    // 追加一行实例日志，配置目录缺失时先补建
    void appendLog(const std::string &line) const;

    // 注册表运行目录是否可用
    bool registryAvailable() const;
    // 读取全部注册表条目
    std::vector<RegistryEntry> registryEntries() const;
    // 判断条目对应进程是否仍在运行
    bool registryIsAlive(const RegistryEntry &entry) const;
    // 判断给定进程身份是否仍有效
    bool registryIsProcessAlive(long pid, unsigned long long procStart, const std::string &bootId) const;
    // 删除过期条目并返回条数
    std::size_t pruneRegistry();
    // 删除指定编号的注册表条目
    bool removeRegistryEntry(int instance);
    // 读取打开窗口请求
    std::vector<OpenRequest> openRequests() const;
    // 删除指定打开请求
    bool removeOpenRequest(const OpenRequest &request);
    // 当前进程号，供打开请求与重开核对使用
    static long currentPid();

    // 枚举各编号的数据，0 号始终取默认实例配置
    std::vector<InstanceSummary> listInstances() const;
    // 当前编号、注册表不可用或条目损坏时不允许删除
    bool confirmedStopped(int instance) const;
    // 供二次确认显示的默认目录，空路径表示仅清缓存
    std::filesystem::path removableDirectory(int instance) const;
    // 持有编号锁后复核注册表和用户确认的目录
    InstanceStore::Cleanup removeInstanceData(int instance, const std::filesystem::path &confirmedDirectory) const;
    // 在存储线程关库清理本实例，重开后再清理已锁定的子实例
    bool clearCache(const std::vector<int> &stopped) const;
    // 清理完成后由调用线程重新读取本实例的设置
    void reloadSettings();
    // 历史查询经注入的出口转发到存储 Worker
    void queryHistory(const std::string &session) const;

private:
    // 补建接收目录与日志父目录，构造与清库后共用
    void ensureDirectories() const;

    int _instance{0};  // 本实例单独清理，不能当作已停止的子实例
    InstanceConfig _config;  // 当前实例的路径与开关
    InstanceRegistry _registry;  // 本机实例注册表
    InstanceStore _store;  // 实例目录枚举与清理
    HistoryQuerySink _historyQuery;  // 历史查询出口，指存储 Worker
    HistoryCloseHook _historyClose;  // 清库前同步关库出口
    HistoryReopenHook _historyReopen;  // 删除后重开出口
};
