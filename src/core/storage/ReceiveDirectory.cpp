/**
* @file    ReceiveDirectory.cpp
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   默认接收目录的路径持有者实现
*
* 按主目录拼接默认路径，只读查询文件元数据，不判断目录是否可写。
*/

#include "ReceiveDirectory.h"

#include <cstdlib>
#include <system_error>
#include <utility>

// 接管调用方给的路径，构造过程不访问文件系统
ReceiveDirectory::ReceiveDirectory(std::filesystem::path rootPath)
    : _rootPath{std::move(rootPath)}
{
}

// 只读访问，返回的引用与对象同寿命
const std::filesystem::path &ReceiveDirectory::rootPath() const
{
    return _rootPath;
}

// 查询只读取元数据，缺失与其余查询错误分开处理
DirectoryEntryState ReceiveDirectory::inspect() const
{
    std::error_code error;
    const auto status = std::filesystem::status(_rootPath, error);
    if (error == std::errc::no_such_file_or_directory) {
        return DirectoryEntryState::Missing;
    }
    if (error) {
        return DirectoryEntryState::Error;
    }
    if (!std::filesystem::exists(status)) {
        return DirectoryEntryState::Missing;
    }
    return std::filesystem::is_directory(status) ? DirectoryEntryState::Directory : DirectoryEntryState::Other;
}

// 默认路径固定为主目录下两级：GridYard/document
std::filesystem::path ReceiveDirectory::defaultRootPathUnder(const std::filesystem::path &homeDirectory)
{
    return homeDirectory / "GridYard" / "document";
}

// 由 HOME 推默认路径，HOME 缺失时退回当前目录以免界面空着
std::filesystem::path ReceiveDirectory::defaultRootPath()
{
    const char *home = std::getenv("HOME");
    if (home != nullptr && home[0] != '\0') {
        return defaultRootPathUnder(std::filesystem::path{home});
    }

    // HOME 缺失只会出现在非常规启动环境，此时给出当前目录下的路径供界面展示，
    // 不据此读写任何文件
    std::error_code error;
    const std::filesystem::path fallback = std::filesystem::current_path(error);
    if (error) {
        return {};
    }
    return defaultRootPathUnder(fallback);
}
