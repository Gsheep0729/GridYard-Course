/**
* @file    ReceiveDesk.cpp
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   接收状态的核心业务入口实现
*
* 把存储层的路径与内部状态翻译成上层可直接展示的形式，
* 让界面不必知道路径从哪里来、状态如何判定。
*/

#include "ReceiveDesk.h"

#include "storage/ReceiveDirectory.h"

// 只记下路径来源，不复制也不接管其生命周期
ReceiveDesk::ReceiveDesk(const ReceiveDirectory &directory)
    : _directory{directory}
{
}

// 直接转发存储层的路径，业务层不另行缓存
const std::filesystem::path &ReceiveDesk::receiveRoot() const
{
    return _directory.rootPath();
}

// 将存储层元数据结果归纳为业务状态
void ReceiveDesk::refresh()
{
    switch (_directory.inspect()) {
    case DirectoryEntryState::Directory:
        _status = ReceiveStatus::Directory;
        break;
    case DirectoryEntryState::Missing:
        _status = ReceiveStatus::Missing;
        break;
    case DirectoryEntryState::Other:
        _status = ReceiveStatus::Other;
        break;
    case DirectoryEntryState::Error:
        _status = ReceiveStatus::Error;
        break;
    }
}

// 返回最近一次检查结果
ReceiveStatus ReceiveDesk::status() const
{
    return _status;
}

// 状态文字只描述检查所得，不代表目录可写
std::string ReceiveDesk::statusLabel() const
{
    switch (_status) {
    case ReceiveStatus::Directory:
        return "接收目录存在";
    case ReceiveStatus::Missing:
        return "接收目录不存在";
    case ReceiveStatus::Other:
        return "接收路径不是目录";
    case ReceiveStatus::Error:
        return "无法检查接收目录";
    case ReceiveStatus::Unchecked:
    default:
        return "尚未检查接收目录";
    }
}
