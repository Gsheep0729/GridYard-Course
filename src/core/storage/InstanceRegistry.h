/**
* @file    InstanceRegistry.h
* @version 1.1.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   本机实例运行期注册表
*
* 各实例把自身条目写入运行目录，供其他实例发现、过期清理与唤起窗口。
* 只做文件读写与进程存活判定，不持有网络与线程，也不依赖 Qt。
*/

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// 注册表条目，字段顺序与文件键序一致
struct RegistryEntry {
    int instance{0};  // 实例编号
    long pid{0};  // 进程号
    unsigned long long procStart{0};  // boot 以来的启动时刻
    std::string bootId;  // 内核 boot id
    std::string name;  // 实例名
    std::uint16_t port{0};  // 真实监听端口
    std::int64_t startedAt{0};  // 启动时间，Unix 秒
};

// 打开已有窗口的请求，由抢锁失败的实例写出
struct OpenRequest {
    long pid{0};  // 请求方进程号
    unsigned long long procStart{0};  // 请求方启动时刻
    std::string bootId;  // 请求方 boot id
    std::int64_t at{0};  // 请求时间，Unix 秒
    std::filesystem::path path;  // 请求文件位置，读取时填入
};

class InstanceRegistry {
public:
    // 运行目录按环境变量顺序取第一个非空值，全缺时注册表停用
    explicit InstanceRegistry(std::filesystem::path runtimeRoot = resolveRuntimeRoot());
    InstanceRegistry(const InstanceRegistry &) = delete;
    InstanceRegistry &operator=(const InstanceRegistry &) = delete;
    ~InstanceRegistry() = default;

    // 运行目录缺失时一律返回假，读写都不建目录
    bool available() const;
    // 条目目录，供人工排查
    const std::filesystem::path &instanceDirectory() const;
    // 请求目录，供人工排查
    const std::filesystem::path &requestDirectory() const;

    // 写入或覆盖本编号条目，首个写入方负责建目录
    bool writeEntry(const RegistryEntry &entry);
    // 读取全部可解析条目，损坏或格式不符的整条丢弃
    std::vector<RegistryEntry> readAll() const;
    // 删除指定编号的条目
    bool removeEntry(int instance);
    // 清理前单独检查该编号，损坏或不可读的条目不能当成已退出
    bool confirmedStopped(int instance) const;
    // 判断条目对应进程是否仍在运行，自身进程一律排除
    bool isAlive(const RegistryEntry &entry) const;
    // 判断给定进程身份是否仍有效，供请求消费与终止前复核
    bool isProcessAlive(long pid, unsigned long long procStart, const std::string &bootId) const;
    // 删除所有判为过期的条目，返回删除条数
    std::size_t pruneExpired();

    // 以当前进程身份写出打开已有窗口的请求
    bool writeOpenRequest();
    // 读取全部请求，损坏的整条丢弃
    std::vector<OpenRequest> readOpenRequests() const;
    // 删除指定请求文件
    bool removeOpenRequest(const OpenRequest &request);

    // 当前进程号
    static long currentPid();
    // 指定进程的启动时刻，读不到返回 0
    static unsigned long long processStart(long pid);
    // 当前内核 boot id，读不到返回空串
    static std::string currentBootId();
    // 运行目录，环境变量全缺时返回空路径
    static std::filesystem::path resolveRuntimeRoot();

private:
    // 严格解析条目行，键序、键名或类型不符都返回假
    static bool parseEntry(const std::string &line, RegistryEntry &entry);
    // 严格解析请求行
    static bool parseRequest(const std::string &line, OpenRequest &request);
    // 读取进程状态与启动时刻，僵尸或不存在返回假
    static bool readProcessStat(long pid, char &state, unsigned long long &start);

    std::filesystem::path _root;  // <runtime>/GridYard
    std::filesystem::path _instances;  // <runtime>/GridYard/instances
    std::filesystem::path _requests;  // <runtime>/GridYard/requests
    bool _available{false};  // 运行目录是否可用
};
