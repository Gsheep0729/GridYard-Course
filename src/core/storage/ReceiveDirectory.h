/**
* @file    ReceiveDirectory.h
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   默认接收目录的路径持有者
*
* 只保存路径，不读取元数据也不创建目录。目录存在性检查属于后续步骤的
* 业务范围，自动创建与可配置路径尚未排期，因此这里刻意不提供任何写操作。
*/

#pragma once

#include <filesystem>

// 接收根路径的持有者，构造后不再变化
class ReceiveDirectory {
public:
    // 用给定根路径构造，路径由上层装配时决定
    explicit ReceiveDirectory(std::filesystem::path rootPath);
    ReceiveDirectory(const ReceiveDirectory &) = delete;
    ReceiveDirectory &operator=(const ReceiveDirectory &) = delete;
    ~ReceiveDirectory() = default;

    // 当前接收根路径
    const std::filesystem::path &rootPath() const;

    // 在给定主目录下拼出默认接收路径 GridYard/document
    static std::filesystem::path defaultRootPathUnder(const std::filesystem::path &homeDirectory);

    // 由 HOME 推出的默认接收路径，HOME 缺失时退回当前工作目录以保证路径可展示
    static std::filesystem::path defaultRootPath();

private:
    std::filesystem::path _rootPath;  // 接收根路径，仅保存不访问
};
