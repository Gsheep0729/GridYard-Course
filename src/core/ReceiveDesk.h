/**
* @file    ReceiveDesk.h
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   接收状态的核心业务入口
*
* 当前只给出初始状态；目录查询在后续步骤接入，届时由本类承接结果。
* 通过非拥有引用向下取路径，存储层对上层保持无知。
*/

#pragma once

#include <filesystem>
#include <string>

class ReceiveDirectory;

// 接收目录的检查状态，本步只有未检查一档
enum class ReceiveStatus {
    Unchecked  // 尚未发起检查
};

// 向界面提供接收路径与检查状态
class ReceiveDesk {
public:
    // 绑定存储层路径持有者，不接管其生命周期
    explicit ReceiveDesk(const ReceiveDirectory &directory);
    ReceiveDesk(const ReceiveDesk &) = delete;
    ReceiveDesk &operator=(const ReceiveDesk &) = delete;
    ~ReceiveDesk() = default;

    // 当前接收根路径
    const std::filesystem::path &receiveRoot() const;

    // 状态的界面文字，取 UTF-8 编码交给上层转成界面字符串
    std::string statusLabel() const;

private:
    const ReceiveDirectory &_directory;               // 存储层路径来源，非拥有引用
    ReceiveStatus _status = ReceiveStatus::Unchecked;  // 检查状态，本步固定为初值
};
