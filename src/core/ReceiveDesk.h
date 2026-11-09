/**
* @file    ReceiveDesk.h
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   接收状态的核心业务入口
*
* 通过非拥有引用获取路径并检查元数据，将查询结果归纳为业务状态。
*/

#pragma once

#include <filesystem>
#include <string>

class ReceiveDirectory;

// 接收目录的业务检查状态
enum class ReceiveStatus {
    Unchecked,
    Directory,
    Missing,
    Other,
    Error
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

    // 重新读取目录状态
    void refresh();

    // 返回最近一次检查结果
    ReceiveStatus status() const;

    // 状态的界面文字，取 UTF-8 编码交给上层转成界面字符串
    std::string statusLabel() const;

private:
    const ReceiveDirectory &_directory;               // 存储层路径来源，非拥有引用
    ReceiveStatus _status = ReceiveStatus::Unchecked;  // 最近一次检查状态
};
