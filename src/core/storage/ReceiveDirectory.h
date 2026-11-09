/**
* @file    ReceiveDirectory.h
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   默认接收目录的路径持有者
*
* 保存路径并只读查询文件元数据，不提供创建或修改目录的操作。
*/

#pragma once

#include <filesystem>

// 文件系统查询结果，不推断目录是否可写
enum class DirectoryEntryState {
    Directory,
    Missing,
    Other,
    Error
};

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

    // 读取路径元数据并区分目录、缺失、其他对象和错误
    DirectoryEntryState inspect() const;

    // 在给定主目录下拼出默认接收路径 GridYard/document
    static std::filesystem::path defaultRootPathUnder(const std::filesystem::path &homeDirectory);

    // 由 HOME 推出的默认接收路径，HOME 缺失时退回当前工作目录以保证路径可展示
    static std::filesystem::path defaultRootPath();

private:
    std::filesystem::path _rootPath;  // 接收根路径，查询时只读访问
};
