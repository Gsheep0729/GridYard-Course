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

// 检查动作尚未接入，本步只可能落到未检查这一档
std::string ReceiveDesk::statusLabel() const
{
    switch (_status) {
    case ReceiveStatus::Unchecked:
    default:
        return "尚未检查接收目录";
    }
}
