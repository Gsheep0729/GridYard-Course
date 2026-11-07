/**
* @file    ReceiveDirectory.cpp
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   默认接收目录的路径持有者实现
*
* 只按主目录拼接路径并原样返回，不触碰文件系统；目录是否存在、
* 是否可写都留给后续步骤的检查逻辑，避免装配阶段产生副作用。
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
